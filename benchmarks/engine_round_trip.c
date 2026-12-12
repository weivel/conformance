#include "engine_rows.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "benchmark_samples.h"
#include "cross_process_platform.h"
#include "engine_probe.h"
#include "weivel/wire_driver.h"

#define SETUP_MILLISECONDS 10000u
#define SERVE_MILLISECONDS 120000u
#define CONNECT_RETRY_MILLISECONDS 5u
#define CALLS_DEADLINE_MILLISECONDS 60000u
#define SERVER_EXIT_MILLISECONDS 10000u

/** What a driver reported through its callbacks, each field 0 until it happened, guarded by `lock`. */
typedef struct driver_host {
    platform_lock *lock;
    weivel_standard_wire_driver *driver;
    uint64_t entry;
    uint64_t withdrawn;
    uint64_t accepted;
    uint64_t idle;
    uint64_t ended;
} driver_host;

typedef struct watched_connection {
    weivel_standard_wire_driver *driver;
    uint64_t connection;
} watched_connection;

static weivel_standard_wire_engine *engine_of(driver_host *host) {
    return weivel_standard_wire_driver_engine(host->driver);
}

static void host_set(driver_host *host, uint64_t *field, uint64_t value) {
    platform_lock_acquire(host->lock);
    *field = value;
    platform_lock_release(host->lock);
}

static uint64_t host_read(driver_host *host, const uint64_t *field) {
    uint64_t value;
    platform_lock_acquire(host->lock);
    value = *field;
    platform_lock_release(host->lock);
    return value;
}

static int host_await(driver_host *host, const uint64_t *field, unsigned milliseconds) {
    unsigned waited;
    for (waited = 0; host_read(host, field) == 0; waited++) {
        if (waited >= milliseconds) {
            return 0;
        }
        platform_pause(1);
    }
    return 1;
}

static void on_mirror(void *context, uint64_t connection, uint64_t mirror, const char *import_name,
                      const char *identity, size_t count, const weivel_standard_wire_driver_capability *capabilities) {
    driver_host *host = context;
    int standing = count == 1 && strcmp(capabilities[0].capability, ENGINE_PROBE_CAPABILITY) == 0;
    (void)connection;
    (void)import_name;
    (void)identity;
    weivel_standard_wire_driver_api()->mirrored(engine_of(host), mirror,
                                                standing ? WEIVEL_STANDARD_WIRE_ENGINE_MIRROR_ACTIVE
                                                         : WEIVEL_STANDARD_WIRE_ENGINE_MIRROR_REFUSED);
    if (standing) {
        host_set(host, &host->entry, capabilities[0].entry);
    }
}

static void on_withdrawn(void *context, uint64_t mirror) {
    driver_host *host = context;
    weivel_standard_wire_driver_api()->forget(engine_of(host), mirror);
    host_set(host, &host->withdrawn, mirror);
}

static void on_idle(void *context, uint64_t provider) {
    driver_host *host = context;
    host_set(host, &host->idle, provider);
}

static void on_ended(void *context, uint64_t connection, uint32_t why, const char *detail) {
    driver_host *host = context;
    (void)why;
    (void)detail;
    host_set(host, &host->ended, connection);
}

static void on_connected(void *context, uint64_t connection, uint64_t export_id) {
    driver_host *host = context;
    if (export_id != 0) {
        host_set(host, &host->accepted, connection);
    }
}

static void on_log(void *context, uint32_t level, const char *text) {
    (void)context;
    if (level == WEIVEL_STANDARD_WIRE_ENGINE_WARNING) {
        fprintf(stderr, "the engine warns: %s\n", text);
    }
}

static int host_make(driver_host *made) {
    weivel_standard_wire_driver_callbacks callbacks;
    weivel_standard_wire_driver_options options;
    memset(made, 0, sizeof *made);
    made->lock = platform_lock_create();
    memset(&callbacks, 0, sizeof callbacks);
    callbacks.size = (uint32_t)sizeof callbacks;
    callbacks.context = made;
    callbacks.mirror = on_mirror;
    callbacks.withdrawn = on_withdrawn;
    callbacks.provider_idle = on_idle;
    callbacks.ended = on_ended;
    callbacks.log = on_log;
    callbacks.connected = on_connected;
    memset(&options, 0, sizeof options);
    options.size = (uint32_t)sizeof options;
    options.callbacks = &callbacks;
    return made->lock != NULL &&
           weivel_standard_wire_driver_create(&options, &made->driver) == WEIVEL_STANDARD_WIRE_ENGINE_DONE;
}

static void host_free(driver_host *host) {
    weivel_standard_wire_driver_destroy(host->driver);
    platform_lock_destroy(host->lock);
}

int engine_serve(const char *endpoint, const uint8_t *secret) {
    const weivel_standard_wire_engine_functions *api = weivel_standard_wire_driver_api();
    driver_host exporter;
    probe provider = engine_probe_provider();
    uint64_t export_id = 0;
    uint64_t provider_id = 0;
    int served = host_make(&exporter) &&
                 engine_probe_export(api, engine_of(&exporter), &provider, &export_id, &provider_id) &&
                 weivel_standard_wire_driver_listen(exporter.driver, export_id, endpoint, secret, SERVER_SECRET_BYTES,
                                                    NULL) == WEIVEL_STANDARD_WIRE_ENGINE_DONE &&
                 host_await(&exporter, &exporter.accepted, SERVE_MILLISECONDS) &&
                 host_await(&exporter, &exporter.ended, SERVE_MILLISECONDS);
    if (provider_id != 0) {
        served = api->withdraw(engine_of(&exporter), provider_id) == WEIVEL_STANDARD_WIRE_ENGINE_DONE && served &&
                 host_await(&exporter, &exporter.idle, SETUP_MILLISECONDS);
    }
    host_free(&exporter);
    return served;
}

static int connect_import(driver_host *importer, server_process *server, uint64_t *connection) {
    unsigned waited;
    for (waited = 0; waited < SETUP_MILLISECONDS && server_is_running(server); waited += CONNECT_RETRY_MILLISECONDS) {
        if (weivel_standard_wire_driver_connect(importer->driver, server->endpoint, server->secret,
                                                SERVER_SECRET_BYTES, connection,
                                                NULL) == WEIVEL_STANDARD_WIRE_ENGINE_DONE) {
            return 1;
        }
        platform_pause(CONNECT_RETRY_MILLISECONDS);
    }
    fprintf(stderr, "no engine connection to the server at %s\n", server->endpoint);
    return 0;
}

static int stand_probe(driver_host *importer, const probe **mirror) {
    if (!host_await(importer, &importer->entry, SETUP_MILLISECONDS)) {
        fprintf(stderr, "the server's probe was never mirrored\n");
        return 0;
    }
    return weivel_standard_wire_driver_api()->stand_in(engine_of(importer), host_read(importer, &importer->entry),
                                                       (const void **)mirror) == WEIVEL_STANDARD_WIRE_ENGINE_DONE;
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

static int measure_calls(const probe *mirror, engine_round_trips *result) {
    double *small = malloc(sizeof(double) * ENGINE_CALLS);
    double *large = malloc(sizeof(double) * ENGINE_LARGE_CALLS);
    int usable = small != NULL && large != NULL && time_scalars(mirror, small) && time_reflect(mirror, large);
    if (usable) {
        result->small_median = samples_percentile(small, ENGINE_CALLS, 0.50);
        result->small_p99 = samples_percentile(small, ENGINE_CALLS, 0.99);
        result->large_median = samples_percentile(large, ENGINE_LARGE_CALLS, 0.50);
    }
    free(small);
    free(large);
    return usable;
}

/** Ending the connection answers every call waiting on it, so a hung server fails the run rather than hanging it. */
static void end_hung_calls(void *context) {
    watched_connection *watched = context;
    fprintf(stderr, "the engine's calls took over %u ms, so the server is taken as hung\n",
            CALLS_DEADLINE_MILLISECONDS);
    weivel_standard_wire_driver_end(watched->driver, watched->connection);
}

static int measure_watched(driver_host *importer, uint64_t connection, engine_round_trips *result) {
    watched_connection watched;
    const probe *mirror = NULL;
    platform_watchdog *watchdog;
    int usable;
    watched.driver = importer->driver;
    watched.connection = connection;
    watchdog = platform_watchdog_start(CALLS_DEADLINE_MILLISECONDS, end_hung_calls, &watched);
    usable = watchdog != NULL && stand_probe(importer, &mirror) && measure_calls(mirror, result);
    platform_watchdog_stop(watchdog);
    return usable;
}

static int measure_with_server(server_process *server, engine_round_trips *result) {
    driver_host importer;
    uint64_t connection = 0;
    int usable = host_make(&importer) &&
                 weivel_standard_wire_driver_api()->contract(engine_of(&importer), ENGINE_PROBE_CAPABILITY,
                                                             wire_probe_description(),
                                                             NULL) == WEIVEL_STANDARD_WIRE_ENGINE_DONE &&
                 connect_import(&importer, server, &connection) &&
                 measure_watched(&importer, connection, result);
    if (connection != 0) {
        weivel_standard_wire_driver_end(importer.driver, connection);
        if (host_read(&importer, &importer.entry) != 0 &&
            !host_await(&importer, &importer.withdrawn, SETUP_MILLISECONDS)) {
            fprintf(stderr, "the probe's mirror was never withdrawn once its connection ended\n");
            usable = 0;
        }
    }
    host_free(&importer);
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
