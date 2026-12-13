#include "engine_rows.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "benchmark_samples.h"
#include "cross_process_platform.h"
#include "driver_host.h"
#include "engine_probe.h"
#include "weivel/wire_driver.h"

#define SERVE_MILLISECONDS 120000u
#define CALLS_DEADLINE_MILLISECONDS 60000u
#define SERVER_EXIT_MILLISECONDS 10000u
#define PROBE_AT 0
#define TAKES_AT 1

/** The entry of `capability` among a mirror's capabilities, or 0. */
static uint64_t entry_named(size_t count, const weivel_standard_wire_driver_capability *capabilities,
                            const char *capability) {
    size_t at;
    for (at = 0; at < count; at++) {
        if (strcmp(capabilities[at].capability, capability) == 0) {
            return capabilities[at].entry;
        }
    }
    return 0;
}

/**
 * Stands the server's one provider of the probe, and of `takes` beside it when it lists that too; any other mirror is
 * refused. The kit's own server always lists both, and a host the `call` mode measures may list the probe alone.
 */
static int probe_standing(size_t count, const weivel_standard_wire_driver_capability *capabilities,
                          uint64_t *entries) {
    entries[PROBE_AT] = entry_named(count, capabilities, ENGINE_PROBE_CAPABILITY);
    entries[TAKES_AT] = entry_named(count, capabilities, ENGINE_TAKES_CAPABILITY);
    return entries[PROBE_AT] != 0 && count == (entries[TAKES_AT] != 0 ? 2u : 1u);
}

int engine_serve(const char *endpoint, const uint8_t *secret) {
    driver_host exporter;
    probe provider = engine_probe_provider();
    takes_definition takes = engine_takes_provider();
    uint64_t export_id = 0;
    uint64_t provider_id = 0;
    int made = driver_host_make(&exporter, probe_standing);
    int exported = made && engine_probe_export(weivel_standard_wire_driver_api(), driver_host_engine(&exporter),
                                               &provider, &takes, &export_id, &provider_id);
    int served = driver_host_serve(&exporter, exported, export_id, provider_id, endpoint, secret, SERVE_MILLISECONDS);
    driver_host_free(&exporter);
    return served;
}

/** The two stand-ins every measurement calls through. */
typedef struct mirrors {
    const probe *probe;
    const takes_definition *takes;
} mirrors;

static int stand_mirrors(driver_host *importer, mirrors *stood) {
    const weivel_standard_wire_engine_functions *api = weivel_standard_wire_driver_api();
    if (!driver_host_await(importer, &importer->entries[PROBE_AT], DRIVER_HOST_SETUP_MILLISECONDS)) {
        fprintf(stderr, "the server's probe was never mirrored\n");
        return 0;
    }
    return api->stand_in(driver_host_engine(importer), driver_host_read(importer, &importer->entries[PROBE_AT]),
                         (const void **)&stood->probe) == WEIVEL_STANDARD_WIRE_ENGINE_DONE &&
           api->stand_in(driver_host_engine(importer), driver_host_read(importer, &importer->entries[TAKES_AT]),
                         (const void **)&stood->takes) == WEIVEL_STANDARD_WIRE_ENGINE_DONE;
}

static int call_scalars(const probe *mirror, uint32_t flags) {
    uint32_t inverted = 0;
    uint64_t doubled = 0;
    int64_t negated = 0;
    double half = 0;
    size_t grown = 0;
    return mirror->scalars(mirror->context, flags, 4, -7, 9.0, 2, &inverted, &doubled, &negated, &half, &grown) ==
               WEIVEL_STATUS_OK &&
           engine_probe_scalars_answered(flags, 4, -7, 9.0, 2, inverted, doubled, negated, half, grown);
}

static int time_scalars(const probe *mirror, double *samples) {
    int done;
    for (done = 0; done < ENGINE_WARMUP_CALLS; done++) {
        if (!call_scalars(mirror, (uint32_t)done)) {
            return 0;
        }
    }
    for (done = 0; done < ENGINE_CALLS; done++) {
        double start = platform_now_nanoseconds();
        int answered = call_scalars(mirror, (uint32_t)done);
        samples[done] = platform_now_nanoseconds() - start;
        if (!answered || start <= 0 || samples[done] <= 0) {
            return 0;
        }
    }
    samples_sort(samples, ENGINE_CALLS);
    return 1;
}

/** Times one `reflect` of `sample`; the release of what it answered is not timed. */
static int reflect_once(const probe *mirror, const probe_sample *sample, double *elapsed) {
    probe_reflection reflection;
    double start;
    weivel_status status;
    int echoed;
    memset(&reflection, 0, sizeof reflection);
    reflection.size = (uint32_t)sizeof reflection;
    start = platform_now_nanoseconds();
    status = mirror->reflect(mirror->context, sample, &reflection, NULL);
    *elapsed = platform_now_nanoseconds() - start;
    if (status != WEIVEL_STATUS_OK) {
        fprintf(stderr, "reflect answered status %d\n", (int)status);
        return 0;
    }
    echoed = reflection.sample.length == sample->length && reflection.sample.bytes != NULL &&
             memcmp(reflection.sample.bytes, sample->bytes, sample->length) == 0;
    mirror->release_reflection(mirror->context, &reflection);
    return echoed && start > 0 && *elapsed > 0;
}

static int time_reflect(const probe *mirror, double *samples) {
    uint8_t *bytes = malloc(ENGINE_LARGE_BYTES);
    probe_sample sample;
    double ignored;
    int usable = bytes != NULL;
    int done;
    memset(&sample, 0, sizeof sample);
    sample.size = (uint32_t)sizeof sample;
    sample.shade = PROBE_SHADE_LIGHT;
    sample.bytes = bytes;
    sample.length = ENGINE_LARGE_BYTES;
    for (done = 0; usable && done < ENGINE_LARGE_BYTES; done++) {
        bytes[done] = (uint8_t)(done * 31u);
    }
    for (done = 0; usable && done < ENGINE_LARGE_WARMUP_CALLS; done++) {
        usable = reflect_once(mirror, &sample, &ignored);
    }
    for (done = 0; usable && done < ENGINE_LARGE_CALLS; done++) {
        usable = reflect_once(mirror, &sample, &samples[done]);
    }
    free(bytes);
    if (usable) {
        samples_sort(samples, ENGINE_LARGE_CALLS);
    }
    return usable;
}

static weivel_status hear(void *context, uint64_t value) {
    uint64_t *heard = context;
    *heard += value + 1;
    return WEIVEL_STATUS_OK;
}

/** One `visit` of one value, whose listener the provider calls back across once; 1 when it was heard once. */
static int visit_once(const takes_definition *mirror, listener *visitor, uint64_t *heard) {
    *heard = 0;
    return mirror->visit(mirror->context, 1, visitor) == WEIVEL_STATUS_OK && *heard == 1;
}

static int time_callbacks(const takes_definition *mirror, double *samples) {
    listener visitor;
    uint64_t heard = 0;
    int done;
    memset(&visitor, 0, sizeof visitor);
    visitor.size = (uint32_t)sizeof visitor;
    visitor.context = &heard;
    visitor.hear = hear;
    for (done = 0; done < ENGINE_WARMUP_CALLS; done++) {
        if (!visit_once(mirror, &visitor, &heard)) {
            return 0;
        }
    }
    for (done = 0; done < ENGINE_CALLS; done++) {
        double start = platform_now_nanoseconds();
        int answered = visit_once(mirror, &visitor, &heard);
        samples[done] = platform_now_nanoseconds() - start;
        if (!answered || start <= 0 || samples[done] <= 0) {
            return 0;
        }
    }
    samples_sort(samples, ENGINE_CALLS);
    return 1;
}

/** What every pipelined calling thread shares: how many finished warming up, and the gate the timed calls wait on. */
typedef struct pipelined_start {
    platform_lock *lock;
    platform_gate *gate;
    uint64_t ready;
} pipelined_start;

/** One of the pipelined calling threads: its warm-up, then its timed calls once the gate opens. */
typedef struct pipelined_caller {
    const probe *mirror;
    pipelined_start *start;
    platform_thread *thread;
    int answered;
} pipelined_caller;

static void call_pipelined(void *argument) {
    pipelined_caller *caller = argument;
    int done;
    int answered = 1;
    for (done = 0; answered && done < ENGINE_PIPELINED_WARMUP_CALLS; done++) {
        answered = call_scalars(caller->mirror, (uint32_t)done);
    }
    platform_lock_acquire(caller->start->lock);
    caller->start->ready++;
    platform_lock_release(caller->start->lock);
    platform_gate_wait(caller->start->gate);
    for (done = 0; answered && done < ENGINE_PIPELINED_CALLS; done++) {
        answered = call_scalars(caller->mirror, (uint32_t)done);
    }
    caller->answered = answered;
}

static uint64_t ready_callers(pipelined_start *start) {
    uint64_t ready;
    platform_lock_acquire(start->lock);
    ready = start->ready;
    platform_lock_release(start->lock);
    return ready;
}

/**
 * Waits until every started caller warmed up. A caller reports ready even when its warm-up failed, and a warm-up the
 * server never answers is ended by the watchdog, so this wait ends.
 */
static void await_ready(pipelined_start *start, int started) {
    while (ready_callers(start) < (uint64_t)started) {
        platform_pause(1);
    }
}

/**
 * Times ENGINE_PIPELINED_IN_FLIGHT threads each making its calls through one connection, from the gate's opening,
 * once every thread warmed up, to the last thread's end.
 */
static int time_pipelined(const probe *mirror, double *per_call) {
    pipelined_caller callers[ENGINE_PIPELINED_IN_FLIGHT];
    pipelined_start start;
    double began = 0;
    int started = 0;
    int usable;
    int at;
    memset(callers, 0, sizeof callers);
    start.ready = 0;
    start.lock = platform_lock_create();
    start.gate = platform_gate_create();
    usable = start.lock != NULL && start.gate != NULL;
    for (at = 0; usable && at < ENGINE_PIPELINED_IN_FLIGHT; at++) {
        callers[at].mirror = mirror;
        callers[at].start = &start;
        callers[at].thread = platform_thread_start(call_pipelined, &callers[at]);
        usable = callers[at].thread != NULL;
        started += usable;
    }
    if (start.gate != NULL) {
        await_ready(&start, started);
        began = platform_now_nanoseconds();
        platform_gate_open(start.gate);
    }
    for (at = 0; at < ENGINE_PIPELINED_IN_FLIGHT; at++) {
        platform_thread_join(callers[at].thread);
        usable = usable && callers[at].answered;
    }
    *per_call = (platform_now_nanoseconds() - began) / (ENGINE_PIPELINED_IN_FLIGHT * (double)ENGINE_PIPELINED_CALLS);
    platform_gate_destroy(start.gate);
    platform_lock_destroy(start.lock);
    return usable && began > 0 && *per_call > 0;
}

/** The sample buffers one repetition's rows are timed into. */
typedef struct call_samples {
    double *small;
    double *large;
    double *callbacks;
} call_samples;

static int measure_repetition(const mirrors *stood, call_samples *samples, engine_round_trips *result, int repetition) {
    if (!time_scalars(stood->probe, samples->small) || !time_reflect(stood->probe, samples->large) ||
        !time_callbacks(stood->takes, samples->callbacks)) {
        return 0;
    }
    result->small_median[repetition] = samples_percentile(samples->small, ENGINE_CALLS, 0.50);
    result->small_p99[repetition] = samples_percentile(samples->small, ENGINE_CALLS, 0.99);
    result->large_median[repetition] = samples_percentile(samples->large, ENGINE_LARGE_CALLS, 0.50);
    result->callback_median[repetition] = samples_percentile(samples->callbacks, ENGINE_CALLS, 0.50);
    return 1;
}

/**
 * Takes the single calls' rows in turn within each repetition, so a row's repetitions spread over the run, as its
 * noise does, then every repetition of the pipelined row: once 64 threads have called, a single call read about half
 * again as slow on Windows, so a repetition after one would measure another state than the first.
 */
static int measure_calls(const mirrors *stood, engine_round_trips *result) {
    call_samples samples;
    int usable;
    int repetition;
    samples.small = malloc(sizeof(double) * ENGINE_CALLS);
    samples.large = malloc(sizeof(double) * ENGINE_LARGE_CALLS);
    samples.callbacks = malloc(sizeof(double) * ENGINE_CALLS);
    usable = samples.small != NULL && samples.large != NULL && samples.callbacks != NULL;
    for (repetition = 0; usable && repetition < REPETITIONS; repetition++) {
        usable = measure_repetition(stood, &samples, result, repetition);
    }
    for (repetition = 0; usable && repetition < REPETITIONS; repetition++) {
        usable = time_pipelined(stood->probe, &result->pipelined_per_call[repetition]);
    }
    free(samples.small);
    free(samples.large);
    free(samples.callbacks);
    return usable;
}

static int measure_watched(driver_host *importer, uint64_t connection, engine_round_trips *result) {
    driver_host_watch watch;
    mirrors stood = {NULL, NULL};
    int usable = driver_host_watch_start(&watch, importer, connection, CALLS_DEADLINE_MILLISECONDS,
                                         "the engine's calls") &&
                 stand_mirrors(importer, &stood) && measure_calls(&stood, result);
    driver_host_watch_stop(&watch);
    return usable;
}

static int measure_with_server(server_process *server, engine_round_trips *result) {
    driver_host importer;
    uint64_t connection = 0;
    int usable = driver_host_make(&importer, probe_standing) &&
                 weivel_standard_wire_driver_api()->contract(driver_host_engine(&importer), ENGINE_PROBE_CAPABILITY,
                                                             wire_probe_description(),
                                                             NULL) == WEIVEL_STANDARD_WIRE_ENGINE_DONE &&
                 weivel_standard_wire_driver_api()->contract(driver_host_engine(&importer), ENGINE_TAKES_CAPABILITY,
                                                             wire_takes_definition_description(),
                                                             NULL) == WEIVEL_STANDARD_WIRE_ENGINE_DONE &&
                 driver_host_connect(&importer, server, server->endpoint, server->secret, "server", &connection) &&
                 measure_watched(&importer, connection, result);
    if (connection != 0 && !driver_host_end(&importer, connection, "the probe's mirror")) {
        usable = 0;
    }
    driver_host_free(&importer);
    return usable;
}

int engine_round_trips_measure(engine_round_trips *result) {
    server_process server;
    int usable = server_prepare(&server) && server_start(&server, "serve-engine", engine_serve) &&
                 measure_with_server(&server, result);
    if (!server_finish(&server, SERVER_EXIT_MILLISECONDS)) {
        fprintf(stderr, "the engine's server did not end cleanly (exit %d)\n", server.exit_code);
        usable = 0;
    }
    return usable;
}

/** Stands the host's probe, and its `takes` when it lists one, leaving `stood->takes` NULL otherwise. */
static int stand_called_mirrors(driver_host *importer, mirrors *stood) {
    const weivel_standard_wire_engine_functions *api = weivel_standard_wire_driver_api();
    uint64_t takes_entry;
    if (!driver_host_await(importer, &importer->entries[PROBE_AT], DRIVER_HOST_SETUP_MILLISECONDS)) {
        fprintf(stderr, "the host's probe was never mirrored\n");
        return 0;
    }
    takes_entry = driver_host_read(importer, &importer->entries[TAKES_AT]);
    return api->stand_in(driver_host_engine(importer), driver_host_read(importer, &importer->entries[PROBE_AT]),
                         (const void **)&stood->probe) == WEIVEL_STANDARD_WIRE_ENGINE_DONE &&
           (takes_entry == 0 ||
            api->stand_in(driver_host_engine(importer), takes_entry, (const void **)&stood->takes) ==
                WEIVEL_STANDARD_WIRE_ENGINE_DONE);
}

static int measure_called_repetition(const mirrors *stood, call_samples *samples, engine_calls *result,
                                     int repetition) {
    if (!time_scalars(stood->probe, samples->small) ||
        (stood->takes != NULL && !time_callbacks(stood->takes, samples->callbacks))) {
        return 0;
    }
    result->scalars_median[repetition] = samples_percentile(samples->small, ENGINE_CALLS, 0.50);
    if (stood->takes != NULL) {
        result->callback_median[repetition] = samples_percentile(samples->callbacks, ENGINE_CALLS, 0.50);
    }
    return 1;
}

static int measure_called(driver_host *importer, uint64_t connection, engine_calls *result) {
    driver_host_watch watch;
    mirrors stood = {NULL, NULL};
    call_samples samples;
    int watching;
    int usable;
    int repetition;
    samples.small = malloc(sizeof(double) * ENGINE_CALLS);
    samples.large = NULL;
    samples.callbacks = malloc(sizeof(double) * ENGINE_CALLS);
    watching = driver_host_watch_start(&watch, importer, connection, CALLS_DEADLINE_MILLISECONDS,
                                       "the engine's calls");
    usable = watching && samples.small != NULL && samples.callbacks != NULL &&
             stand_called_mirrors(importer, &stood);
    for (repetition = 0; usable && repetition < REPETITIONS; repetition++) {
        usable = measure_called_repetition(&stood, &samples, result, repetition);
    }
    driver_host_watch_stop(&watch);
    result->callback_measured = usable && stood.takes != NULL;
    free(samples.small);
    free(samples.callbacks);
    return usable;
}

int engine_calls_measure(const char *endpoint, const uint8_t *secret, engine_calls *result) {
    driver_host importer;
    uint64_t connection = 0;
    int usable;
    memset(result, 0, sizeof *result);
    usable = driver_host_make(&importer, probe_standing) &&
             weivel_standard_wire_driver_api()->contract(driver_host_engine(&importer), ENGINE_PROBE_CAPABILITY,
                                                         wire_probe_description(),
                                                         NULL) == WEIVEL_STANDARD_WIRE_ENGINE_DONE &&
             weivel_standard_wire_driver_api()->contract(driver_host_engine(&importer), ENGINE_TAKES_CAPABILITY,
                                                         wire_takes_definition_description(),
                                                         NULL) == WEIVEL_STANDARD_WIRE_ENGINE_DONE &&
             driver_host_connect(&importer, NULL, endpoint, secret, "host", &connection) &&
             measure_called(&importer, connection, result);
    if (connection != 0 && !driver_host_end(&importer, connection, "the probe's mirror")) {
        usable = 0;
    }
    driver_host_free(&importer);
    return usable;
}
