#include "adapters.h"
#include "wire_values.h"

#include <stdlib.h>
#include <string.h>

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

static int refuse_every_run(void *context, uint64_t run, uint32_t blocking) {
    (void)context;
    (void)run;
    (void)blocking;
    return 0;
}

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

static weivel_standard_wire_engine *make_engine(const weivel_standard_wire_engine_functions *api) {
    weivel_standard_wire_engine_options options;
    weivel_standard_wire_engine *engine = NULL;
    memset(&options, 0, sizeof options);
    options.size = (uint32_t)sizeof options;
    options.version = WEIVEL_STANDARD_WIRE_ENGINE_VERSION;
    options.submit = refuse_every_run;
    options.seed = 1;
    return api->create(&options, &engine) == WEIVEL_STANDARD_WIRE_ENGINE_DONE ? engine : NULL;
}

static uint64_t empty_export(const weivel_standard_wire_engine_functions *api, weivel_standard_wire_engine *engine) {
    weivel_standard_host_export planned;
    uint64_t export_id = 0;
    memset(&planned, 0, sizeof planned);
    return api->export_capabilities(engine, &planned, &export_id) == WEIVEL_STANDARD_WIRE_ENGINE_DONE ? export_id
                                                                                                        : 0;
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
} transcript_given;

static int hex_given(arena *owner, const weivel_json_value *given, const char *key, uint8_t **bytes,
                     size_t *length) {
    const char *hex = weivel_json_as_string(weivel_json_object_get(given, key));
    return hex != NULL && wire_bytes_of_hex(owner, hex, bytes, length);
}

static int read_given(arena *owner, const weivel_json_value *given, transcript_given *read) {
    return role_named(weivel_json_as_string(weivel_json_object_get(given, "role")), &read->role) &&
           hex_given(owner, given, "secret", &read->secret, &read->secret_length) &&
           hex_given(owner, given, "nonce", &read->nonce, &read->nonce_length) &&
           read->nonce_length == WEIVEL_STANDARD_WIRE_ENGINE_NONCE_BYTES &&
           hex_given(owner, given, "peer", &read->peer, &read->peer_length);
}

static void answer_transcript(arena *owner, answer_writer *answer, int opened, const written_bytes *written,
                              const heard_records *heard) {
    const char *hex = wire_hex_of(owner, written->bytes, written->length);
    answer_begin_object(answer);
    answer_key(answer, "opened");
    answer_bool(answer, opened);
    answer_key(answer, "written");
    answer_string(answer, hex == NULL ? "" : hex);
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
    uint64_t connection = 0;
    arena owner;
    int opened;
    arena_init(&owner);
    memset(&read, 0, sizeof read);
    engine = api == NULL ? NULL : make_engine(api);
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
    opening.export_id = read.role == WEIVEL_STANDARD_WIRE_ENGINE_ROLE_ACCEPTED ? empty_export(api, engine) : 0;
    opening.secret = read.secret;
    opening.secret_length = read.secret_length;
    opening.nonce = read.nonce;
    opening.try_write = keep_written;
    opening.try_write_context = &written;
    opened = api->open(engine, &opening, &connection) == WEIVEL_STANDARD_WIRE_ENGINE_DONE;
    if (opened && read.peer_length > 0) {
        api->feed(engine, connection, read.peer, read.peer_length, NULL, NULL, NULL);
    }
    while (drain(api, engine, &heard) > 0) {
    }
    answer_transcript(&owner, answer, opened, &written, &heard);
    if (opened) {
        api->end(engine, connection, 0, NULL);
    }
    api->destroy(engine);
    free(written.bytes);
    arena_release(&owner);
    return 1;
}
