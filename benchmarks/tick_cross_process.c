#include "tick_rows.h"

#include <stdio.h>
#include <string.h>

#include "cross_process_platform.h"
#include "driver_host.h"
#include "tick_world.h"

#define TICK_CAPABILITY "tick_world"
#define SERVE_MILLISECONDS 300000u
#define FRAMES_DEADLINE_MILLISECONDS 120000u
#define SERVER_EXIT_MILLISECONDS 10000u

static const weivel_standard_wire_engine_functions *engine_api(void) {
    return weivel_standard_wire_driver_api();
}

/** Stands the server's one provider of `tick_world`; any other mirror is refused. */
static int tick_standing(size_t count, const weivel_standard_wire_driver_capability *capabilities,
                         uint64_t *entries) {
    if (count != 1 || strcmp(capabilities[0].capability, TICK_CAPABILITY) != 0) {
        return 0;
    }
    entries[0] = capabilities[0].entry;
    return 1;
}

/** Makes a driver that already knows the `tick_world` contract. */
static int host_make(driver_host *made) {
    return driver_host_make(made, tick_standing) &&
           engine_api()->contract(driver_host_engine(made), TICK_CAPABILITY, tick_world_description(), NULL) ==
               WEIVEL_STANDARD_WIRE_ENGINE_DONE;
}

static int export_provider(driver_host *exporter, const tick_world *provider, uint64_t *export_id,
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
    return engine_api()->export_capabilities(driver_host_engine(exporter), &planned, export_id) ==
               WEIVEL_STANDARD_WIRE_ENGINE_DONE &&
           engine_api()->provide(driver_host_engine(exporter), *export_id, &described, provider_id) ==
               WEIVEL_STANDARD_WIRE_ENGINE_DONE;
}

int tick_serve(const char *endpoint, const uint8_t *secret) {
    driver_host exporter;
    tick_world provider = tick_world_provider();
    uint64_t export_id = 0;
    uint64_t provider_id = 0;
    int exported = host_make(&exporter) && export_provider(&exporter, &provider, &export_id, &provider_id);
    int served = driver_host_serve(&exporter, exported, export_id, provider_id, endpoint, secret, SERVE_MILLISECONDS);
    driver_host_free(&exporter);
    return served;
}

static int stand_mirror(driver_host *importer, const tick_world **mirror) {
    if (!driver_host_await(importer, &importer->entries[0], DRIVER_HOST_SETUP_MILLISECONDS)) {
        fprintf(stderr, "the server's tick_world was never mirrored\n");
        return 0;
    }
    return engine_api()->stand_in(driver_host_engine(importer), driver_host_read(importer, &importer->entries[0]),
                                  (const void **)mirror) == WEIVEL_STANDARD_WIRE_ENGINE_DONE;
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

static int measure_watched(driver_host *importer, uint64_t connection, const tick_counts *counts,
                           tick_reading *readings) {
    driver_host_watch watch;
    const tick_world *mirror = NULL;
    int usable = driver_host_watch_start(&watch, importer, connection, FRAMES_DEADLINE_MILLISECONDS,
                                         "the frames across processes") &&
                 stand_mirror(importer, &mirror) && time_repetitions(mirror, counts, readings);
    driver_host_watch_stop(&watch);
    return usable;
}

static int measure_with_server(server_process *server, const tick_counts *counts, tick_reading *readings) {
    driver_host importer;
    uint64_t connection = 0;
    int usable = host_make(&importer) &&
                 driver_host_connect(&importer, server, server->endpoint, server->secret, "tick server",
                                     &connection) &&
                 measure_watched(&importer, connection, counts, readings);
    if (connection != 0 && !driver_host_end(&importer, connection, "the tick_world mirror")) {
        usable = 0;
    }
    driver_host_free(&importer);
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
