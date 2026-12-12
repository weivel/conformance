#ifndef CONFORMANCE_BENCHMARKS_ENGINE_ROWS_H
#define CONFORMANCE_BENCHMARKS_ENGINE_ROWS_H

#include <stdint.h>

#define ENGINE_WARMUP_CALLS 1000
#define ENGINE_CALLS 10000
#define ENGINE_LARGE_BYTES (1024 * 1024)
#define ENGINE_LARGE_WARMUP_CALLS 5
#define ENGINE_LARGE_CALLS 100

/** What the engine's round trips between two driver processes read, in nanoseconds. */
typedef struct engine_round_trips {
    double small_median;
    double small_p99;
    double large_median;
} engine_round_trips;

/**
 * Measures the probe's `scalars`, then its `reflect` carrying ENGINE_LARGE_BYTES each way, called by a C caller through
 * a driver's stand-in on a C provider a driver serves in another process; 1 on success.
 */
int engine_round_trips_measure(engine_round_trips *result);

/** The other process of engine_round_trips_measure: serves the probe at `endpoint` until its one connection ends. */
int engine_serve(const char *endpoint, const uint8_t *secret);

/**
 * Measures the probe's `scalars` called through one engine on a C provider another engine serves, both in this
 * process and on this thread, the bytes each writes fed straight to the other: the engine's own cost; 1 on success.
 */
int engine_loopback_measure(double *median);

#endif
