#ifndef CONFORMANCE_BENCHMARKS_ENGINE_ROWS_H
#define CONFORMANCE_BENCHMARKS_ENGINE_ROWS_H

#include <stdint.h>

#include "benchmark_samples.h"

#define ENGINE_WARMUP_CALLS 200
#define ENGINE_CALLS 2000
#define ENGINE_LARGE_BYTES (1024 * 1024)
#define ENGINE_LARGE_WARMUP_CALLS 5
#define ENGINE_LARGE_CALLS 100
/** The served cap of non-blocking calls on one connection, spec 9.7, each in flight on a calling thread of its own. */
#define ENGINE_PIPELINED_IN_FLIGHT 64
#define ENGINE_PIPELINED_WARMUP_CALLS 10
#define ENGINE_PIPELINED_CALLS 100

/** What each repetition of the engine's round trips between two driver processes read, in nanoseconds. */
typedef struct engine_round_trips {
    double small_median[REPETITIONS];
    double small_p99[REPETITIONS];
    double large_median[REPETITIONS];
    double callback_median[REPETITIONS];
    /** Wall time over the calls made, so a slower engine reads higher, as every other row does. */
    double pipelined_per_call[REPETITIONS];
} engine_round_trips;

/**
 * Measures the probe's `scalars`, then its `reflect` carrying ENGINE_LARGE_BYTES each way, then a `visit` of `takes`
 * that calls the listener it was lent back once, then `scalars` from ENGINE_PIPELINED_IN_FLIGHT threads at once, each
 * called by a C caller through a driver's stand-in on a C provider a driver serves in another process; each row
 * REPETITIONS times, each repetition warming up again; 1 on success.
 */
int engine_round_trips_measure(engine_round_trips *result);

/** What each repetition of the `call` mode read from a host's export, in nanoseconds. */
typedef struct engine_calls {
    double scalars_median[REPETITIONS];
    double callback_median[REPETITIONS];
    /** 1 when the export listed `takes` beside the probe, so the callback was measured too. */
    int callback_measured;
} engine_calls;

/**
 * Connects a driver to a host's export at `endpoint` with `secret`, stands the provider it lists of the probe, and of
 * `takes` when it lists that too, and measures `scalars`, and a `visit` lending a C listener the provider calls back
 * once, as engine_round_trips_measure measures them, each REPETITIONS times; 1 on success.
 */
int engine_calls_measure(const char *endpoint, const uint8_t *secret, engine_calls *result);

/** The other process of engine_round_trips_measure: serves the probe at `endpoint` until its one connection ends. */
int engine_serve(const char *endpoint, const uint8_t *secret);

/**
 * Measures the probe's `scalars` called through one engine on a C provider another engine serves, both in this
 * process and on this thread, the bytes each writes fed straight to the other: the engine's own cost, a median for
 * each of REPETITIONS repetitions, each warming up again; 1 on success.
 */
int engine_loopback_measure(double *medians);

#endif
