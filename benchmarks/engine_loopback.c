#include "engine_rows.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "benchmark_samples.h"
#include "cross_process_platform.h"
#include "engine_probe.h"

#define RECORD_AREA_BYTES (64u * 1024u)
#define TAKE_CHUNK_BYTES (64u * 1024u)
#define MOST_RUNS 64
#define SCALARS_INPUT_BYTES 36u
#define SCALARS_ANSWERED_BYTES (8u + 12u + 36u)

/** Bytes one engine wrote and the other has not been fed yet. */
typedef struct byte_queue {
    uint8_t *bytes;
    size_t length;
    size_t capacity;
} byte_queue;

/**
 * One engine and what it asked of its host: the runs `submit` handed over, which the loop makes on its own thread,
 * and the bytes `try_write` took, which the loop feeds to the other side. Each `try_write` takes every byte, so the
 * engine rarely needs an OUTGOING record and its writer.
 */
typedef struct loop_side {
    const weivel_standard_wire_engine_functions *api;
    weivel_standard_wire_engine *engine;
    uint64_t connection;
    byte_queue written;
    uint64_t runs[MOST_RUNS];
    int run_count;
    int overflowed;
    uint64_t entry;
    uint64_t mirror;
    uint64_t answered_call;
    uint8_t answered[SCALARS_ANSWERED_BYTES];
    size_t answered_length;
    int idle;
    int ended;
} loop_side;

typedef struct loop_pair {
    loop_side exporter;
    loop_side importer;
    byte_queue feeding;
    uint8_t *records;
    uint8_t *taken;
    uint64_t provider_id;
} loop_pair;

static int queue_append(byte_queue *queue, const uint8_t *bytes, size_t length) {
    if (queue->capacity - queue->length < length) {
        size_t capacity = queue->capacity == 0 ? 4096 : queue->capacity;
        uint8_t *grown;
        while (capacity - queue->length < length) {
            capacity *= 2;
        }
        grown = realloc(queue->bytes, capacity);
        if (grown == NULL) {
            return 0;
        }
        queue->bytes = grown;
        queue->capacity = capacity;
    }
    memcpy(queue->bytes + queue->length, bytes, length);
    queue->length += length;
    return 1;
}

static size_t try_write(void *context, const uint8_t *bytes, size_t length) {
    loop_side *side = context;
    return queue_append(&side->written, bytes, length) ? length : 0;
}

static int submit(void *context, uint64_t run, uint32_t flags) {
    loop_side *side = context;
    (void)flags;
    if (side->run_count == MOST_RUNS) {
        side->overflowed = 1;
        return 0;
    }
    side->runs[side->run_count++] = run;
    return 1;
}

static void wake(void *context) {
    (void)context;
}

static uint32_t get_u32(const uint8_t *at) {
    return (uint32_t)at[0] | (uint32_t)at[1] << 8 | (uint32_t)at[2] << 16 | (uint32_t)at[3] << 24;
}

static uint64_t get_u64(const uint8_t *at) {
    return (uint64_t)get_u32(at) | (uint64_t)get_u32(at + 4) << 32;
}

static void put_u32(uint8_t *at, uint32_t value) {
    at[0] = (uint8_t)value;
    at[1] = (uint8_t)(value >> 8);
    at[2] = (uint8_t)(value >> 16);
    at[3] = (uint8_t)(value >> 24);
}

static void put_u64(uint8_t *at, uint64_t value) {
    put_u32(at, (uint32_t)value);
    put_u32(at + 4, (uint32_t)(value >> 32));
}

static int side_make(loop_side *side, const weivel_standard_wire_engine_functions *api) {
    weivel_standard_wire_engine_options options;
    uint8_t seed[8];
    memset(side, 0, sizeof *side);
    side->api = api;
    memset(&options, 0, sizeof options);
    options.size = (uint32_t)sizeof options;
    options.version = WEIVEL_STANDARD_WIRE_ENGINE_VERSION;
    options.wake = wake;
    options.submit = submit;
    options.submit_context = side;
    if (!platform_random(seed, sizeof seed)) {
        return 0;
    }
    options.seed = get_u64(seed);
    return api->create(&options, &side->engine) == WEIVEL_STANDARD_WIRE_ENGINE_DONE;
}

static int side_open(loop_side *side, uint32_t role, uint64_t export_id, const uint8_t *secret) {
    weivel_standard_wire_engine_opening opening;
    uint8_t nonce[WEIVEL_STANDARD_WIRE_ENGINE_NONCE_BYTES];
    memset(&opening, 0, sizeof opening);
    opening.size = (uint32_t)sizeof opening;
    opening.role = role;
    opening.export_id = export_id;
    opening.secret = secret;
    opening.secret_length = SERVER_SECRET_BYTES;
    opening.nonce = nonce;
    opening.try_write = try_write;
    opening.try_write_context = side;
    return platform_random(nonce, sizeof nonce) &&
           side->api->open(side->engine, &opening, &side->connection) == WEIVEL_STANDARD_WIRE_ENGINE_DONE;
}

/** Notes the probe's entry from a MIRROR record and reports the mirror active; any other mirror is refused. */
static void act_on_mirror(loop_side *side, const uint8_t *record, size_t length) {
    size_t at = 24;
    int names;
    uint64_t mirror = get_u64(record + 16);
    int standing = 0;
    for (names = 0; names < 2 && at + 4 <= length; names++) {
        at += 4 + get_u32(record + at);
    }
    if (at + 4 + 8 + 4 <= length && get_u32(record + at) == 1) {
        uint32_t capability_length = get_u32(record + at + 12);
        standing = capability_length == strlen(ENGINE_PROBE_CAPABILITY) && at + 16 + capability_length <= length &&
                   memcmp(record + at + 16, ENGINE_PROBE_CAPABILITY, capability_length) == 0;
        if (standing) {
            side->entry = get_u64(record + at + 4);
            side->mirror = mirror;
        }
    }
    side->api->mirrored(side->engine, mirror,
                        standing ? WEIVEL_STANDARD_WIRE_ENGINE_MIRROR_ACTIVE
                                 : WEIVEL_STANDARD_WIRE_ENGINE_MIRROR_REFUSED);
}

static int act_on_outgoing(loop_pair *pair, loop_side *side, uint64_t connection) {
    size_t length = 0;
    size_t needed = 0;
    while (side->api->take(side->engine, connection, pair->taken, TAKE_CHUNK_BYTES, &length, &needed) ==
           WEIVEL_STANDARD_WIRE_ENGINE_DONE) {
        if (!queue_append(&side->written, pair->taken, length)) {
            return 0;
        }
    }
    side->api->writable(side->engine, connection);
    return 1;
}

static int act_on_record(loop_pair *pair, loop_side *side, const uint8_t *record, size_t length) {
    switch (get_u32(record)) {
    case WEIVEL_STANDARD_WIRE_ENGINE_RECORD_MIRROR:
        act_on_mirror(side, record, length);
        break;
    case WEIVEL_STANDARD_WIRE_ENGINE_RECORD_ANSWERED:
        side->answered_call = get_u64(record + 8);
        side->answered_length = length < sizeof side->answered ? length : sizeof side->answered;
        memcpy(side->answered, record, side->answered_length);
        break;
    case WEIVEL_STANDARD_WIRE_ENGINE_RECORD_WITHDRAWN:
        side->api->forget(side->engine, get_u64(record + 8));
        break;
    case WEIVEL_STANDARD_WIRE_ENGINE_RECORD_PROVIDER_IDLE:
        side->idle = 1;
        break;
    case WEIVEL_STANDARD_WIRE_ENGINE_RECORD_ENDED:
        side->ended = 1;
        break;
    case WEIVEL_STANDARD_WIRE_ENGINE_RECORD_OUTGOING:
        return act_on_outgoing(pair, side, get_u64(record + 8));
    default:
        break;
    }
    return 1;
}

/** Drains and acts on every queued record; answers how many it acted on, or -1 on failure. */
static int drain(loop_pair *pair, loop_side *side) {
    weivel_standard_wire_engine_area area;
    int acted = 0;
    for (;;) {
        uint32_t count = 0;
        uint32_t pending = 0;
        size_t at = 0;
        weivel_standard_wire_engine_outcome outcome;
        memset(&area, 0, sizeof area);
        area.size = (uint32_t)sizeof area;
        area.out = pair->records;
        area.out_capacity = RECORD_AREA_BYTES;
        outcome = side->api->records(side->engine, &area, &count, &pending);
        if (outcome == WEIVEL_STANDARD_WIRE_ENGINE_NONE) {
            return acted;
        }
        if (outcome != WEIVEL_STANDARD_WIRE_ENGINE_DONE) {
            return -1;
        }
        while (at + 8 <= area.out_length) {
            size_t length = get_u32(pair->records + at + 4);
            if (length < 8 || length > area.out_length - at || !act_on_record(pair, side, pair->records + at, length)) {
                return -1;
            }
            at += length;
            acted++;
        }
    }
}

static int run_submitted(loop_side *side) {
    int ran = side->run_count;
    int at;
    for (at = 0; at < ran; at++) {
        if (side->api->run(side->engine, side->runs[at], NULL, NULL) != WEIVEL_STANDARD_WIRE_ENGINE_DONE) {
            return -1;
        }
    }
    memmove(side->runs, side->runs + ran, sizeof side->runs[0] * (size_t)(side->run_count - ran));
    side->run_count -= ran;
    return side->overflowed ? -1 : ran;
}

/** Feeds `to` what `from` wrote; answers the bytes fed, or -1 on failure. */
static int deliver(loop_pair *pair, loop_side *from, loop_side *to) {
    byte_queue swapped = pair->feeding;
    weivel_standard_wire_engine_outcome outcome;
    size_t length = from->written.length;
    if (length == 0 || to->ended) {
        from->written.length = 0;
        return 0;
    }
    pair->feeding = from->written;
    from->written = swapped;
    from->written.length = 0;
    outcome = to->api->feed(to->engine, to->connection, pair->feeding.bytes, pair->feeding.length, NULL, NULL, NULL);
    pair->feeding.length = 0;
    if (outcome != WEIVEL_STANDARD_WIRE_ENGINE_DONE && outcome != WEIVEL_STANDARD_WIRE_ENGINE_PAUSE &&
        outcome != WEIVEL_STANDARD_WIRE_ENGINE_ENDED) {
        return -1;
    }
    return length > 0;
}

/** One pass over both sides; answers 1 when anything moved, 0 when nothing did, and -1 on failure. */
static int step(loop_pair *pair) {
    int moved[6];
    int at;
    int any = 0;
    moved[0] = deliver(pair, &pair->importer, &pair->exporter);
    moved[1] = run_submitted(&pair->exporter);
    moved[2] = drain(pair, &pair->exporter);
    moved[3] = deliver(pair, &pair->exporter, &pair->importer);
    moved[4] = run_submitted(&pair->importer);
    moved[5] = drain(pair, &pair->importer);
    for (at = 0; at < 6; at++) {
        if (moved[at] < 0) {
            return -1;
        }
        any |= moved[at] > 0;
    }
    return any;
}

static int settle_quiet(loop_pair *pair) {
    int moved;
    while ((moved = step(pair)) > 0) {
    }
    return moved == 0;
}

static int pair_make(loop_pair *pair, const probe *provider) {
    const weivel_standard_wire_engine_functions *api =
        weivel_standard_wire_engine_api(WEIVEL_STANDARD_WIRE_ENGINE_VERSION);
    uint8_t secret[SERVER_SECRET_BYTES];
    uint64_t export_id = 0;
    memset(pair, 0, sizeof *pair);
    pair->records = malloc(RECORD_AREA_BYTES);
    pair->taken = malloc(TAKE_CHUNK_BYTES);
    return api != NULL && pair->records != NULL && pair->taken != NULL && platform_random(secret, sizeof secret) &&
           side_make(&pair->exporter, api) && side_make(&pair->importer, api) &&
           engine_probe_export(api, pair->exporter.engine, provider, NULL, &export_id, &pair->provider_id) &&
           api->contract(pair->importer.engine, ENGINE_PROBE_CAPABILITY, wire_probe_description(), NULL) ==
               WEIVEL_STANDARD_WIRE_ENGINE_DONE &&
           side_open(&pair->exporter, WEIVEL_STANDARD_WIRE_ENGINE_ROLE_ACCEPTED, export_id, secret) &&
           side_open(&pair->importer, WEIVEL_STANDARD_WIRE_ENGINE_ROLE_CONNECTED, 0, secret);
}

static int await_entry(loop_pair *pair) {
    while (pair->importer.entry == 0) {
        if (step(pair) <= 0) {
            fprintf(stderr, "the loopback's probe was never mirrored\n");
            return 0;
        }
    }
    return 1;
}

/** Ends both sides in spec 9.6's order and destroys both engines; 1 when each destroy was clean. */
static int pair_free(loop_pair *pair) {
    int clean = 1;
    uint32_t pending = 0;
    if (pair->importer.connection != 0) {
        pair->importer.api->end(pair->importer.engine, pair->importer.connection, WEIVEL_STANDARD_WIRE_ENGINE_WHY_HOST,
                                &pending);
    }
    if (pair->provider_id != 0) {
        clean = pair->exporter.api->withdraw(pair->exporter.engine, pair->provider_id) ==
                WEIVEL_STANDARD_WIRE_ENGINE_DONE;
    }
    if (pair->exporter.connection != 0) {
        pair->exporter.api->end(pair->exporter.engine, pair->exporter.connection, WEIVEL_STANDARD_WIRE_ENGINE_WHY_HOST,
                                &pending);
    }
    clean = settle_quiet(pair) && clean && (pair->provider_id == 0 || pair->exporter.idle);
    if (pair->importer.engine != NULL) {
        clean = pair->importer.api->destroy(pair->importer.engine) == WEIVEL_STANDARD_WIRE_ENGINE_DONE && clean;
    }
    if (pair->exporter.engine != NULL) {
        clean = pair->exporter.api->destroy(pair->exporter.engine) == WEIVEL_STANDARD_WIRE_ENGINE_DONE && clean;
    }
    free(pair->exporter.written.bytes);
    free(pair->importer.written.bytes);
    free(pair->feeding.bytes);
    free(pair->records);
    free(pair->taken);
    return clean;
}

/** The scalars' inputs as the staged form lays them out: flags, big, delta, ratio and amount. */
static void stage_scalars(uint8_t *staged, uint32_t flags, uint64_t big, int64_t delta, double ratio, size_t amount) {
    uint64_t ratio_bits;
    memcpy(&ratio_bits, &ratio, sizeof ratio_bits);
    put_u32(staged, flags);
    put_u64(staged + 4, big);
    put_u64(staged + 12, (uint64_t)delta);
    put_u64(staged + 20, ratio_bits);
    put_u64(staged + 28, (uint64_t)amount);
}

/** 1 when the ANSWERED record of `call` holds OK and the scalars the provider answers. */
static int answered_scalars(const loop_side *side, uint64_t call, uint32_t flags) {
    const uint8_t *record = side->answered;
    double half;
    uint64_t half_bits = get_u64(record + 40);
    memcpy(&half, &half_bits, sizeof half);
    return side->answered_length == SCALARS_ANSWERED_BYTES && side->answered_call == call &&
           get_u32(record + 16) == WEIVEL_STATUS_OK &&
           engine_probe_scalars_answered(flags, 4, -7, 9.0, 2, get_u32(record + 20), get_u64(record + 24),
                                         (int64_t)get_u64(record + 32), half, (size_t)get_u64(record + 48));
}

static int call_scalars(loop_pair *pair, uint32_t flags) {
    uint8_t staged[SCALARS_INPUT_BYTES];
    weivel_standard_wire_engine_area area;
    uint64_t call = 0;
    stage_scalars(staged, flags, 4, -7, 9.0, 2);
    memset(&area, 0, sizeof area);
    area.size = (uint32_t)sizeof area;
    area.in = staged;
    area.in_capacity = sizeof staged;
    pair->importer.answered_call = 0;
    if (pair->importer.api->call(pair->importer.engine, &area, pair->importer.entry, ENGINE_PROBE_SCALARS, 0, &call) !=
        WEIVEL_STANDARD_WIRE_ENGINE_DONE) {
        return 0;
    }
    while (pair->importer.answered_call != call) {
        if (step(pair) <= 0) {
            return 0;
        }
    }
    return answered_scalars(&pair->importer, call, flags);
}

static int time_calls(loop_pair *pair, double *samples) {
    int done;
    for (done = 0; done < ENGINE_WARMUP_CALLS; done++) {
        if (!call_scalars(pair, (uint32_t)done)) {
            return 0;
        }
    }
    for (done = 0; done < ENGINE_CALLS; done++) {
        double start = platform_now_nanoseconds();
        int answered = call_scalars(pair, (uint32_t)done);
        samples[done] = platform_now_nanoseconds() - start;
        if (!answered || start <= 0 || samples[done] <= 0) {
            return 0;
        }
    }
    samples_sort(samples, ENGINE_CALLS);
    return 1;
}

int engine_loopback_measure(double *medians) {
    probe provider = engine_probe_provider();
    loop_pair pair;
    double *samples = malloc(sizeof(double) * ENGINE_CALLS);
    int usable;
    int repetition;
    memset(&pair, 0, sizeof pair);
    usable = samples != NULL && pair_make(&pair, &provider) && await_entry(&pair);
    for (repetition = 0; usable && repetition < REPETITIONS; repetition++) {
        usable = time_calls(&pair, samples);
        medians[repetition] = usable ? samples_percentile(samples, ENGINE_CALLS, 0.50) : 0;
    }
    if (!usable) {
        fprintf(stderr, "the engine's loopback calls failed\n");
    }
    if (!pair_free(&pair)) {
        fprintf(stderr, "the loopback's engines did not end cleanly\n");
        usable = 0;
    }
    free(samples);
    return usable;
}
