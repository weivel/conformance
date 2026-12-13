#ifndef CONFORMANCE_BENCHMARKS_DRIVER_HOST_H
#define CONFORMANCE_BENCHMARKS_DRIVER_HOST_H

#include <stddef.h>
#include <stdint.h>

#include "cross_process_platform.h"
#include "weivel/wire_driver.h"

#define DRIVER_HOST_SETUP_MILLISECONDS 10000u
/** The most entries one mirror's capabilities stand. */
#define DRIVER_HOST_ENTRIES 2

/**
 * Decides whether a mirror stands: 1 when its capabilities are the ones the measurement calls, each one's entry written
 * into `entries` in the order the measurement reads them, the first the one it waits on.
 */
typedef int (*driver_host_standing)(size_t count, const weivel_standard_wire_driver_capability *capabilities,
                                    uint64_t *entries);

/** What a driver reported through its callbacks, each field 0 until it happened, guarded by `lock`. */
typedef struct driver_host {
    platform_lock *lock;
    weivel_standard_wire_driver *driver;
    driver_host_standing standing;
    uint64_t entries[DRIVER_HOST_ENTRIES];
    uint64_t withdrawn;
    uint64_t accepted;
    uint64_t idle;
    uint64_t ended;
} driver_host;

/** Makes a driver whose mirrors `standing` stands and the rest it refuses; 1 on success. */
int driver_host_make(driver_host *made, driver_host_standing standing);

void driver_host_free(driver_host *host);

weivel_standard_wire_engine *driver_host_engine(driver_host *host);

uint64_t driver_host_read(driver_host *host, const uint64_t *field);

/** Waits up to about `milliseconds` for `field` to be set; 1 once it is. */
int driver_host_await(driver_host *host, const uint64_t *field, unsigned milliseconds);

/**
 * Listens at `endpoint` for one connection to `export_id` and serves it until it ends, then withdraws `provider_id`
 * and waits for it to go idle; `exported` is 0 when making the export failed, which fails the serving.
 */
int driver_host_serve(driver_host *exporter, int exported, uint64_t export_id, uint64_t provider_id,
                      const char *endpoint, const uint8_t *secret, unsigned serve_milliseconds);

/**
 * Connects to `endpoint`, retrying for DRIVER_HOST_SETUP_MILLISECONDS while `server` runs, or for that long when it is
 * NULL; names `peer` in what it prints on failure. 1 on success.
 */
int driver_host_connect(driver_host *importer, server_process *server, const char *endpoint, const uint8_t *secret,
                        const char *peer, uint64_t *connection);

/** Ends `connection` and waits for its stood mirror to be withdrawn, naming `mirror` when it never is; 1 when it was. */
int driver_host_end(driver_host *importer, uint64_t connection, const char *mirror);

/** A watchdog ending one connection once its deadline passes, naming `waited` as what took too long. */
typedef struct driver_host_watch {
    weivel_standard_wire_driver *driver;
    uint64_t connection;
    unsigned milliseconds;
    const char *waited;
    platform_watchdog *watchdog;
} driver_host_watch;

/**
 * Starts the watchdog: ending the connection answers every call waiting on it, so a hung server fails the run rather
 * than hanging it. 1 when it started.
 */
int driver_host_watch_start(driver_host_watch *watch, driver_host *importer, uint64_t connection,
                            unsigned milliseconds, const char *waited);

void driver_host_watch_stop(driver_host_watch *watch);

#endif
