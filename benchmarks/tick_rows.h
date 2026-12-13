#ifndef CONFORMANCE_BENCHMARKS_TICK_ROWS_H
#define CONFORMANCE_BENCHMARKS_TICK_ROWS_H

#include <stdint.h>

#include "benchmark_samples.h"

/** One body of the world, as each frame steps it. */
typedef struct tick_body {
    double x;
    double y;
    double velocity_x;
    double velocity_y;
} tick_body;

/** How big the world is and how many frames each row is timed over, the brief run's smaller than the full one's. */
typedef struct tick_counts {
    int bodies;
    int warmup_frames;
    int frames;
    /** Across processes a frame costs thousands of round trips, so that row is timed over fewer frames. */
    int crossing_warmup_frames;
    int crossing_frames;
} tick_counts;

/** Steps every body by one frame along one path; 1 when every step answered OK. */
typedef int (*tick_frame_run)(void *path, tick_body *bodies, int count, uint64_t frame);

/** What one repetition of a row read: its median frame and the world it left, as a checksum. */
typedef struct tick_reading {
    double median_frame;
    uint64_t checksum;
} tick_reading;

/**
 * Seeds the world from its one fixed seed, steps it `warmup` frames, then times `frames` frames one at a time, and
 * reads the median frame in nanoseconds and the checksum of the world it left; 1 on success.
 */
int tick_time_frames(tick_frame_run run, void *path, int bodies, int warmup, int frames, tick_reading *reading);

/** The checksum of the world after `frames` frames of direct steps from the fixed seed, untimed; 1 on success. */
int tick_reference_checksum(int bodies, int frames, uint64_t *checksum);

/** Each body stepped by a plain call to tick_world_step, compiled into this program. */
int tick_frame_one_binary(void *path, tick_body *bodies, int count, uint64_t frame);

/** Each body stepped through `path`, the `tick_world` definition the plugin library answers. */
int tick_frame_described(void *path, tick_body *bodies, int count, uint64_t frame);

/** The standard's event bus, a publisher and a subscriber stepping one body for each event. */
typedef struct tick_events tick_events;

/** Makes the bus and opens its two plugins' events, the subscriber's queue holding `bodies` events; NULL on failure. */
tick_events *tick_events_open(int bodies);

/** Publishes one event for each body, whose listener steps it, then delivers them all. */
int tick_frame_event(void *path, tick_body *bodies, int count, uint64_t frame);

/** A no-op for NULL. */
void tick_events_close(tick_events *events);

/**
 * Starts this program again as the `serve-tick` server, stands its `tick_world` provider through a driver, and times
 * a frame stepping each body through the stand-in, REPETITIONS times; 1 on success.
 */
int tick_crossing_measure(const tick_counts *counts, tick_reading *readings);

/** The other process of tick_crossing_measure: serves the plugin library's provider until its one connection ends. */
int tick_serve(const char *endpoint, const uint8_t *secret);

#endif
