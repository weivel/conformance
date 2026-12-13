#include "tick_rows.h"

#include <stdio.h>
#include <string.h>

#include "cross_process_platform.h"
#include "tick_world.h"
#include "weivel/wire_driver.h"

#define TICK_CAPABILITY "tick_world"
#define SETUP_MILLISECONDS 10000u
#define SERVE_MILLISECONDS 300000u
#define CONNECT_RETRY_MILLISECONDS 5u
#define FRAMES_DEADLINE_MILLISECONDS 120000u
#define SERVER_EXIT_MILLISECONDS 10000u

/** What a driver reported through its callbacks, each field 0 until it happened, guarded by `lock`. */
typedef struct tick_host {
    platform_lock *lock;
    weivel_standard_wire_driver *driver;
    uint64_t entry;
    uint64_t withdrawn;
    uint64_t accepted;
    uint64_t idle;
    uint64_t ended;
} tick_host;

typedef struct watched_connection {
    weivel_standard_wire_driver *driver;
    uint64_t connection;
} watched_connection;

static const weivel_standard_wire_engine_functions *engine_api(void) {
    return weivel_standard_wire_driver_api();
}

static weivel_standard_wire_engine *engine_of(tick_host *host) {
    return weivel_standard_wire_driver_engine(host->driver);
}

static void host_set(tick_host *host, uint64_t *field, uint64_t value) {
    platform_lock_acquire(host->lock);
    *field = value;
    platform_lock_release(host->lock);
}

static uint64_t host_read(tick_host *host, const uint64_t *field) {
    uint64_t value;
    platform_lock_acquire(host->lock);
    value = *field;
    platform_lock_release(host->lock);
    return value;
}

static int host_await(tick_host *host, const uint64_t *field, unsigned milliseconds) {
    unsigned waited;
    for (waited = 0; host_read(host, field) == 0; waited++) {
        if (waited >= milliseconds) {
            return 0;
        }
        platform_pause(1);
    }
    return 1;
}

/** Stands the server's one provider of `tick_world`; any other mirror is refused. */
static void on_mirror(void *context, uint64_t connection, uint64_t mirror, const char *import_name,
                      const char *identity, size_t count, const weivel_standard_wire_driver_capability *capabilities) {
    tick_host *host = context;
    int standing = count == 1 && strcmp(capabilities[0].capability, TICK_CAPABILITY) == 0;
    (void)connection;
    (void)import_name;
    (void)identity;
    engine_api()->mirrored(engine_of(host), mirror,
                           standing ? WEIVEL_STANDARD_WIRE_ENGINE_MIRROR_ACTIVE
                                    : WEIVEL_STANDARD_WIRE_ENGINE_MIRROR_REFUSED);
    if (standing) {
        host_set(host, &host->entry, capabilities[0].entry);
    }
}

static void on_withdrawn(void *context, uint64_t mirror) {
    tick_host *host = context;
    engine_api()->forget(engine_of(host), mirror);
    host_set(host, &host->withdrawn, mirror);
}

static void on_idle(void *context, uint64_t provider) {
    tick_host *host = context;
    host_set(host, &host->idle, provider);
}

static void on_ended(void *context, uint64_t connection, uint32_t why, const char *detail) {
    tick_host *host = context;
    (void)why;
    (void)detail;
    host_set(host, &host->ended, connection);
}

static void on_connected(void *context, uint64_t connection, uint64_t export_id) {
    tick_host *host = context;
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

/** Makes a driver that already knows the `tick_world` contract. */
static int host_make(tick_host *made) {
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
           weivel_standard_wire_driver_create(&options, &made->driver) == WEIVEL_STANDARD_WIRE_ENGINE_DONE &&
           engine_api()->contract(engine_of(made), TICK_CAPABILITY, tick_world_description(), NULL) ==
               WEIVEL_STANDARD_WIRE_ENGINE_DONE;
}

static void host_free(tick_host *host) {
    if (host->driver != NULL) {
        weivel_standard_wire_driver_destroy(host->driver);
    }
    platform_lock_destroy(host->lock);
}

static int export_provider(tick_host *exporter, const tick_world *provider, uint64_t *export_id,
                           uint64_t *provider_id) {
    static const char *const CAPABILITIES[1] = {TICK_CAPABILITY};
    const void *definitions[1];
    weivel_standard_host_export planned;
    weivel_standard_wire_engine_provider described;
    definitions[0] = provider;
    memset(&planned, 0, sizeof planned);
    planned.capabilities = CAPABILITIES;
    planned.capability_count = 1;
    memset(&described, 0, sizeof described);
    described.size = (uint32_t)sizeof described;
    described.import_name = "tick";
    described.identity = "tick.identity";
    described.serving = WEIVEL_STANDARD_WIRE_ENGINE_SERVED_BY_ENGINE;
    described.capabilities = CAPABILITIES;
    described.definitions = definitions;
    described.capability_count = 1;
    return engine_api()->export_capabilities(engine_of(exporter), &planned, export_id) ==
               WEIVEL_STANDARD_WIRE_ENGINE_DONE &&
           engine_api()->provide(engine_of(exporter), *export_id, &described, provider_id) ==
               WEIVEL_STANDARD_WIRE_ENGINE_DONE;
}

int tick_serve(const char *endpoint, const uint8_t *secret) {
    tick_host exporter;
    tick_world provider = tick_world_provider();
    uint64_t export_id = 0;
    uint64_t provider_id = 0;
    int served = host_make(&exporter) && export_provider(&exporter, &provider, &export_id, &provider_id) &&
                 weivel_standard_wire_driver_listen(exporter.driver, export_id, endpoint, secret, SERVER_SECRET_BYTES,
                                                    NULL) == WEIVEL_STANDARD_WIRE_ENGINE_DONE &&
                 host_await(&exporter, &exporter.accepted, SERVE_MILLISECONDS) &&
                 host_await(&exporter, &exporter.ended, SERVE_MILLISECONDS);
    if (provider_id != 0) {
        served = engine_api()->withdraw(engine_of(&exporter), provider_id) == WEIVEL_STANDARD_WIRE_ENGINE_DONE &&
                 served && host_await(&exporter, &exporter.idle, SETUP_MILLISECONDS);
    }
    host_free(&exporter);
    return served;
}

static int connect_import(tick_host *importer, server_process *server, uint64_t *connection) {
    unsigned waited;
    for (waited = 0; waited < SETUP_MILLISECONDS && server_is_running(server); waited += CONNECT_RETRY_MILLISECONDS) {
        if (weivel_standard_wire_driver_connect(importer->driver, server->endpoint, server->secret,
                                                SERVER_SECRET_BYTES, connection,
                                                NULL) == WEIVEL_STANDARD_WIRE_ENGINE_DONE) {
            return 1;
        }
        platform_pause(CONNECT_RETRY_MILLISECONDS);
    }
    fprintf(stderr, "no engine connection to the tick server at %s\n", server->endpoint);
    return 0;
}

static int stand_mirror(tick_host *importer, const tick_world **mirror) {
    if (!host_await(importer, &importer->entry, SETUP_MILLISECONDS)) {
        fprintf(stderr, "the server's tick_world was never mirrored\n");
        return 0;
    }
    return engine_api()->stand_in(engine_of(importer), host_read(importer, &importer->entry),
                                  (const void **)mirror) == WEIVEL_STANDARD_WIRE_ENGINE_DONE;
}

/** Ending the connection answers every call waiting on it, so a hung server fails the run rather than hanging it. */
static void end_hung_frames(void *context) {
    watched_connection *watched = context;
    fprintf(stderr, "the frames across processes took over %u ms, so the server is taken as hung\n",
            FRAMES_DEADLINE_MILLISECONDS);
    weivel_standard_wire_driver_end(watched->driver, watched->connection);
}

static int time_repetitions(const tick_world *mirror, const tick_counts *counts, tick_reading *readings) {
    int repetition;
    for (repetition = 0; repetition < REPETITIONS; repetition++) {
        if (!tick_time_frames(tick_frame_described, (void *)mirror, counts->bodies, counts->crossing_warmup_frames,
                              counts->crossing_frames, &readings[repetition])) {
            return 0;
        }
    }
    return 1;
}

static int measure_watched(tick_host *importer, uint64_t connection, const tick_counts *counts,
                           tick_reading *readings) {
    watched_connection watched;
    const tick_world *mirror = NULL;
    platform_watchdog *watchdog;
    int usable;
    watched.driver = importer->driver;
    watched.connection = connection;
    watchdog = platform_watchdog_start(FRAMES_DEADLINE_MILLISECONDS, end_hung_frames, &watched);
    usable = watchdog != NULL && stand_mirror(importer, &mirror) && time_repetitions(mirror, counts, readings);
    platform_watchdog_stop(watchdog);
    return usable;
}

static int measure_with_server(server_process *server, const tick_counts *counts, tick_reading *readings) {
    tick_host importer;
    uint64_t connection = 0;
    int usable = host_make(&importer) && connect_import(&importer, server, &connection) &&
                 measure_watched(&importer, connection, counts, readings);
    if (connection != 0) {
        weivel_standard_wire_driver_end(importer.driver, connection);
        if (host_read(&importer, &importer.entry) != 0 &&
            !host_await(&importer, &importer.withdrawn, SETUP_MILLISECONDS)) {
            fprintf(stderr, "the tick_world mirror was never withdrawn once its connection ended\n");
            usable = 0;
        }
    }
    host_free(&importer);
    return usable;
}

int tick_crossing_measure(const tick_counts *counts, tick_reading *readings) {
    server_process server;
    int usable = server_prepare(&server) && server_start(&server, "serve-tick", tick_serve) &&
                 measure_with_server(&server, counts, readings);
    if (!server_finish(&server, SERVER_EXIT_MILLISECONDS)) {
        fprintf(stderr, "the tick server did not end cleanly (exit %d)\n", server.exit_code);
        usable = 0;
    }
    return usable;
}
