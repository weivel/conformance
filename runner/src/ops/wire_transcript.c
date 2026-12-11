#include "adapters.h"
#include "wire_values.h"

#include <stdlib.h>
#include <string.h>

#include "kinds.h"
#include "weivel/wire_engine.h"

/**
 * @file
 * The `wire-transcript` op: one side of a connection in the standard's wire engine, opened with the vector's role,
 * secret and nonce, fed at once the bytes the vector says the other side sent, and answering every byte it wrote,
 * whether its handshake passed and whether the connection ended. A listener serves an export with nothing provided,
 * so its list is empty; a connecting side imports, and a host that forgets each mirror withdrawn as it is told.
 */

typedef struct written_bytes {
    uint8_t *bytes;
    size_t length;
    size_t capacity;
} written_bytes;

static size_t keep_written(void *context, const uint8_t *bytes, size_t length) {
    written_bytes *written = context;
    if (written->length + length > written->capacity) {
        size_t capacity = (written->length + length) * 2;
        uint8_t *grown = realloc(written->bytes, capacity);
        if (grown == NULL) {
            return 0;
        }
        written->bytes = grown;
        written->capacity = capacity;
    }
    memcpy(written->bytes + written->length, bytes, length);
    written->length += length;
    return length;
}

/** The calls the engine hands its pool, made once the bytes fed are done with, as a pool thread would. */
typedef struct queued_runs {
    uint64_t runs[64];
    size_t count;
} queued_runs;

static int queue_run(void *context, uint64_t run, uint32_t blocking) {
    queued_runs *queued = context;
    (void)blocking;
    if (queued->count == sizeof queued->runs / sizeof queued->runs[0]) {
        return 0;
    }
    queued->runs[queued->count++] = run;
    return 1;
}

static void run_queued(const weivel_standard_wire_engine_functions *api, weivel_standard_wire_engine *engine,
                       queued_runs *queued) {
    size_t at;
    for (at = 0; at < queued->count; at++) {
        api->run(engine, queued->runs[at], NULL, NULL);
    }
    queued->count = 0;
}

/* The provider an export names `answers` serves: `lend` answers this program's own listener. */

static weivel_status heard(void *context, uint64_t value) {
    (void)context;
    (void)value;
    return WEIVEL_STATUS_OK;
}

static weivel_status woke(void *context) {
    (void)context;
    return WEIVEL_STATUS_OK;
}

static const listener LENT = {(uint32_t)sizeof(listener), NULL, heard, woke};

static weivel_status lend(void *context, const listener **lent) {
    (void)context;
    *lent = &LENT;
    return WEIVEL_STATUS_OK;
}

static const answers_definition ANSWERS = {(uint32_t)sizeof(answers_definition), NULL, lend};

/** What the records said. */
typedef struct heard_records {
    int connected;
    int ended;
} heard_records;

static uint32_t get_u32(const uint8_t *at) {
    return (uint32_t)at[0] | ((uint32_t)at[1] << 8) | ((uint32_t)at[2] << 16) | ((uint32_t)at[3] << 24);
}

static uint64_t get_u64(const uint8_t *at) {
    return (uint64_t)get_u32(at) | ((uint64_t)get_u32(at + 4) << 32);
}

/** Drains the records, forgetting each mirror withdrawn as a host does; answers how many it forgot. */
static int drain(const weivel_standard_wire_engine_functions *api, weivel_standard_wire_engine *engine,
                 heard_records *heard) {
    uint8_t out[16384];
    weivel_standard_wire_engine_area area;
    uint32_t count = 0;
    uint32_t pending = 0;
    int forgot = 0;
    memset(&area, 0, sizeof area);
    area.size = (uint32_t)sizeof area;
    area.out = out;
    area.out_capacity = sizeof out;
    while (api->records(engine, &area, &count, &pending) == WEIVEL_STANDARD_WIRE_ENGINE_DONE) {
        size_t at = 0;
        while (at + 8 <= area.out_length) {
            uint32_t kind = get_u32(out + at);
            if (kind == WEIVEL_STANDARD_WIRE_ENGINE_RECORD_CONNECTED) {
                heard->connected = 1;
            } else if (kind == WEIVEL_STANDARD_WIRE_ENGINE_RECORD_ENDED) {
                heard->ended = 1;
            } else if (kind == WEIVEL_STANDARD_WIRE_ENGINE_RECORD_WITHDRAWN) {
                api->forget(engine, get_u64(out + at + 8));
                forgot++;
            }
            at += get_u32(out + at + 4);
        }
    }
    return forgot;
}

static int role_named(const char *name, uint32_t *role) {
    if (name != NULL && strcmp(name, "accepted") == 0) {
        *role = WEIVEL_STANDARD_WIRE_ENGINE_ROLE_ACCEPTED;
        return 1;
    }
    if (name != NULL && strcmp(name, "connected") == 0) {
        *role = WEIVEL_STANDARD_WIRE_ENGINE_ROLE_CONNECTED;
        return 1;
    }
    return 0;
}

static weivel_standard_wire_engine *make_engine(const weivel_standard_wire_engine_functions *api, queued_runs *queued) {
    weivel_standard_wire_engine_options options;
    weivel_standard_wire_engine *engine = NULL;
    memset(&options, 0, sizeof options);
    options.size = (uint32_t)sizeof options;
    options.version = WEIVEL_STANDARD_WIRE_ENGINE_VERSION;
    options.submit = queue_run;
    options.submit_context = queued;
    options.seed = 1;
    return api->create(&options, &engine) == WEIVEL_STANDARD_WIRE_ENGINE_DONE ? engine : NULL;
}

/** The export a listener serves: nothing, or the `answers` provider when the vector provides it. */
static uint64_t serve_export(const weivel_standard_wire_engine_functions *api, weivel_standard_wire_engine *engine,
                             int provides_answers) {
    static const char *const CAPABILITIES[1] = {"answers"};
    weivel_standard_host_export planned;
    weivel_standard_wire_engine_provider provider;
    uint64_t export_id = 0;
    uint64_t provider_id = 0;
    memset(&planned, 0, sizeof planned);
    if (provides_answers) {
        planned.capabilities = CAPABILITIES;
        planned.capability_count = 1;
        api->contract(engine, "answers", wire_answers_definition_description(), NULL);
    }
    if (api->export_capabilities(engine, &planned, &export_id) != WEIVEL_STANDARD_WIRE_ENGINE_DONE) {
        return 0;
    }
    if (provides_answers) {
        memset(&provider, 0, sizeof provider);
        provider.size = (uint32_t)sizeof provider;
        provider.capability = "answers";
        provider.import_name = "conformance";
        provider.identity = "conformance.identity";
        provider.serving = WEIVEL_STANDARD_WIRE_ENGINE_SERVED_BY_ENGINE;
        provider.definition = &ANSWERS;
        api->provide(engine, export_id, &provider, &provider_id);
    }
    return export_id;
}

/** The given's secret, nonce and the other side's bytes, each hex. */
typedef struct transcript_given {
    uint32_t role;
    uint8_t *secret;
    size_t secret_length;
    uint8_t *nonce;
    size_t nonce_length;
    uint8_t *peer;
    size_t peer_length;
    uint8_t *after;
    size_t after_length;
    int provides_answers;
} transcript_given;

static int hex_given(arena *owner, const weivel_json_value *given, const char *key, uint8_t **bytes,
                     size_t *length) {
    const char *hex = weivel_json_as_string(weivel_json_object_get(given, key));
    return hex != NULL && wire_bytes_of_hex(owner, hex, bytes, length);
}

/** The optional `after`, fed once the calls the first bytes asked for were made, and `provides`. */
static int read_after(arena *owner, const weivel_json_value *given, transcript_given *read) {
    const weivel_json_value *after = weivel_json_object_get(given, "after");
    const char *provides = weivel_json_as_string(weivel_json_object_get(given, "provides"));
    if (weivel_json_object_get(given, "provides") != NULL &&
        (provides == NULL || strcmp(provides, "answers") != 0)) {
        return 0;
    }
    read->provides_answers = provides != NULL;
    return after == NULL || hex_given(owner, given, "after", &read->after, &read->after_length);
}

static int read_given(arena *owner, const weivel_json_value *given, transcript_given *read) {
    return role_named(weivel_json_as_string(weivel_json_object_get(given, "role")), &read->role) &&
           hex_given(owner, given, "secret", &read->secret, &read->secret_length) &&
           hex_given(owner, given, "nonce", &read->nonce, &read->nonce_length) &&
           read->nonce_length == WEIVEL_STANDARD_WIRE_ENGINE_NONCE_BYTES &&
           hex_given(owner, given, "peer", &read->peer, &read->peer_length) &&
           read_after(owner, given, read);
}

static void answer_transcript(arena *owner, answer_writer *answer, int opened, const written_bytes *written,
                              size_t written_before_after, const heard_records *heard) {
    const char *hex = wire_hex_of(owner, written->bytes, written_before_after);
    const char *after = wire_hex_of(owner, written->bytes + written_before_after, written->length - written_before_after);
    answer_begin_object(answer);
    answer_key(answer, "opened");
    answer_bool(answer, opened);
    answer_key(answer, "written");
    answer_string(answer, hex == NULL ? "" : hex);
    answer_key(answer, "written_after");
    answer_string(answer, after == NULL ? "" : after);
    answer_key(answer, "connected");
    answer_bool(answer, heard->connected);
    answer_key(answer, "ended");
    answer_bool(answer, heard->ended);
    answer_end_object(answer);
}

int adapter_wire_transcript(const weivel_json_value *given, answer_writer *answer) {
    const weivel_standard_wire_engine_functions *api =
        weivel_standard_wire_engine_api(WEIVEL_STANDARD_WIRE_ENGINE_VERSION);
    weivel_standard_wire_engine *engine;
    weivel_standard_wire_engine_opening opening;
    transcript_given read;
    written_bytes written = {NULL, 0, 0};
    heard_records heard = {0, 0};
    queued_runs queued;
    uint64_t connection = 0;
    size_t written_before_after;
    arena owner;
    int opened;
    arena_init(&owner);
    memset(&read, 0, sizeof read);
    memset(&queued, 0, sizeof queued);
    engine = api == NULL ? NULL : make_engine(api, &queued);
    if (engine == NULL || !read_given(&owner, given, &read)) {
        if (engine != NULL) {
            api->destroy(engine);
        }
        arena_release(&owner);
        return 0;
    }
    memset(&opening, 0, sizeof opening);
    opening.size = (uint32_t)sizeof opening;
    opening.role = read.role;
    opening.export_id =
        read.role == WEIVEL_STANDARD_WIRE_ENGINE_ROLE_ACCEPTED ? serve_export(api, engine, read.provides_answers) : 0;
    opening.secret = read.secret;
    opening.secret_length = read.secret_length;
    opening.nonce = read.nonce;
    opening.try_write = keep_written;
    opening.try_write_context = &written;
    opened = api->open(engine, &opening, &connection) == WEIVEL_STANDARD_WIRE_ENGINE_DONE;
    if (opened && read.peer_length > 0) {
        api->feed(engine, connection, read.peer, read.peer_length, NULL, NULL, NULL);
    }
    run_queued(api, engine, &queued);
    while (drain(api, engine, &heard) > 0) {
    }
    written_before_after = written.length;
    if (opened && read.after_length > 0) {
        api->feed(engine, connection, read.after, read.after_length, NULL, NULL, NULL);
        run_queued(api, engine, &queued);
        while (drain(api, engine, &heard) > 0) {
        }
    }
    answer_transcript(&owner, answer, opened, &written, written_before_after, &heard);
    if (opened) {
        api->end(engine, connection, 0, NULL);
    }
    api->destroy(engine);
    free(written.bytes);
    arena_release(&owner);
    return 1;
}
