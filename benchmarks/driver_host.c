#include "driver_host.h"

#include <stdio.h>
#include <string.h>

#define CONNECT_RETRY_MILLISECONDS 5u

weivel_standard_wire_engine *driver_host_engine(driver_host *host) {
    return weivel_standard_wire_driver_engine(host->driver);
}

static void host_set(driver_host *host, uint64_t *field, uint64_t value) {
    platform_lock_acquire(host->lock);
    *field = value;
    platform_lock_release(host->lock);
}

uint64_t driver_host_read(driver_host *host, const uint64_t *field) {
    uint64_t value;
    platform_lock_acquire(host->lock);
    value = *field;
    platform_lock_release(host->lock);
    return value;
}

int driver_host_await(driver_host *host, const uint64_t *field, unsigned milliseconds) {
    unsigned waited;
    for (waited = 0; driver_host_read(host, field) == 0; waited++) {
        if (waited >= milliseconds) {
            return 0;
        }
        platform_pause(1);
    }
    return 1;
}

/** Sets every entry after the first before the first, since a measurement waits on the first and then reads the rest. */
static void set_entries(driver_host *host, const uint64_t *entries) {
    int at;
    for (at = DRIVER_HOST_ENTRIES - 1; at >= 0; at--) {
        host_set(host, &host->entries[at], entries[at]);
    }
}

static void on_mirror(void *context, uint64_t connection, uint64_t mirror, const char *import_name,
                      const char *identity, size_t count, const weivel_standard_wire_driver_capability *capabilities) {
    driver_host *host = context;
    uint64_t entries[DRIVER_HOST_ENTRIES];
    int standing;
    (void)connection;
    (void)import_name;
    (void)identity;
    memset(entries, 0, sizeof entries);
    standing = host->standing(count, capabilities, entries);
    weivel_standard_wire_driver_api()->mirrored(driver_host_engine(host), mirror,
                                                standing ? WEIVEL_STANDARD_WIRE_ENGINE_MIRROR_ACTIVE
                                                         : WEIVEL_STANDARD_WIRE_ENGINE_MIRROR_REFUSED);
    if (standing) {
        set_entries(host, entries);
    }
}

static void on_withdrawn(void *context, uint64_t mirror) {
    driver_host *host = context;
    weivel_standard_wire_driver_api()->forget(driver_host_engine(host), mirror);
    host_set(host, &host->withdrawn, mirror);
}

static void on_idle(void *context, uint64_t provider) {
    driver_host *host = context;
    host_set(host, &host->idle, provider);
}

static void on_ended(void *context, uint64_t connection, uint64_t export_id, uint32_t why, const char *detail) {
    driver_host *host = context;
    (void)export_id;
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

int driver_host_make(driver_host *made, driver_host_standing standing) {
    weivel_standard_wire_driver_callbacks callbacks;
    weivel_standard_wire_driver_options options;
    memset(made, 0, sizeof *made);
    made->standing = standing;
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

void driver_host_free(driver_host *host) {
    weivel_standard_wire_driver_destroy(host->driver);
    platform_lock_destroy(host->lock);
}

int driver_host_serve(driver_host *exporter, int exported, uint64_t export_id, uint64_t provider_id,
                      const char *endpoint, const uint8_t *secret, unsigned serve_milliseconds) {
    int served = exported &&
                 weivel_standard_wire_driver_listen(exporter->driver, export_id, endpoint, secret, SERVER_SECRET_BYTES,
                                                    NULL) == WEIVEL_STANDARD_WIRE_ENGINE_DONE &&
                 driver_host_await(exporter, &exporter->accepted, serve_milliseconds) &&
                 driver_host_await(exporter, &exporter->ended, serve_milliseconds);
    if (provider_id != 0) {
        served = weivel_standard_wire_driver_api()->withdraw(driver_host_engine(exporter), provider_id) ==
                     WEIVEL_STANDARD_WIRE_ENGINE_DONE &&
                 served && driver_host_await(exporter, &exporter->idle, DRIVER_HOST_SETUP_MILLISECONDS);
    }
    return served;
}

int driver_host_connect(driver_host *importer, server_process *server, const char *endpoint, const uint8_t *secret,
                        const char *peer, uint64_t *connection) {
    unsigned waited;
    for (waited = 0; waited < DRIVER_HOST_SETUP_MILLISECONDS && (server == NULL || server_is_running(server));
         waited += CONNECT_RETRY_MILLISECONDS) {
        if (weivel_standard_wire_driver_connect(importer->driver, endpoint, secret, SERVER_SECRET_BYTES, connection,
                                                NULL) == WEIVEL_STANDARD_WIRE_ENGINE_DONE) {
            return 1;
        }
        platform_pause(CONNECT_RETRY_MILLISECONDS);
    }
    fprintf(stderr, "no engine connection to the %s at %s\n", peer, endpoint);
    return 0;
}

int driver_host_end(driver_host *importer, uint64_t connection, const char *mirror) {
    weivel_standard_wire_driver_end(importer->driver, connection);
    if (driver_host_read(importer, &importer->entries[0]) != 0 &&
        !driver_host_await(importer, &importer->withdrawn, DRIVER_HOST_SETUP_MILLISECONDS)) {
        fprintf(stderr, "%s was never withdrawn once its connection ended\n", mirror);
        return 0;
    }
    return 1;
}

static void end_hung_connection(void *context) {
    driver_host_watch *watch = context;
    fprintf(stderr, "%s took over %u ms, so the server is taken as hung\n", watch->waited, watch->milliseconds);
    weivel_standard_wire_driver_end(watch->driver, watch->connection);
}

int driver_host_watch_start(driver_host_watch *watch, driver_host *importer, uint64_t connection,
                            unsigned milliseconds, const char *waited) {
    watch->driver = importer->driver;
    watch->connection = connection;
    watch->milliseconds = milliseconds;
    watch->waited = waited;
    watch->watchdog = platform_watchdog_start(milliseconds, end_hung_connection, watch);
    return watch->watchdog != NULL;
}

void driver_host_watch_stop(driver_host_watch *watch) {
    platform_watchdog_stop(watch->watchdog);
}
