#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cross_process_platform.h"
#include "tick_rows.h"
#include "tick_world.h"

#define EXIT_UNUSABLE 2

enum {
    ONE_BINARY,
    DESCRIBED,
    EVENT,
    CROSS_PROCESS,
    ROW_COUNT
};

static const char *const ROWS[ROW_COUNT] = {"tick-one-binary", "tick-described", "tick-event", "tick-cross-process"};

static const tick_counts FULL_COUNTS = {4096, 20, 200, 1, 2};
static const tick_counts BRIEF_COUNTS = {256, 2, 8, 1, 1};

/** Every row's repetitions in nanoseconds a frame, and the world each path must leave, as the one binary leaves it. */
typedef struct tick_measurement {
    double repetitions[ROW_COUNT][REPETITIONS];
    double fastest[ROW_COUNT];
    uint64_t checksum;
    uint64_t crossing_checksum;
} tick_measurement;

/** The in-process paths, each handed what it steps through. */
typedef struct in_process_paths {
    tick_world definition;
    tick_events *events;
} in_process_paths;

static int reading_kept(const tick_reading *reading, uint64_t expected, const char *row, double *into) {
    if (reading->checksum != expected) {
        fprintf(stderr, "%s left another world than the one binary does\n", row);
        return 0;
    }
    *into = reading->median_frame;
    return 1;
}

static int time_row(int row, tick_frame_run run, void *path, const tick_counts *counts, tick_measurement *result,
                    int repetition) {
    tick_reading reading;
    return tick_time_frames(run, path, counts->bodies, counts->warmup_frames, counts->frames, &reading) &&
           reading_kept(&reading, result->checksum, ROWS[row], &result->repetitions[row][repetition]);
}

/** Takes the rows in turn within each repetition, so a row's repetitions spread over the run, as its noise does. */
static int measure_in_process(in_process_paths *paths, const tick_counts *counts, tick_measurement *result) {
    int repetition;
    for (repetition = 0; repetition < REPETITIONS; repetition++) {
        if (!time_row(ONE_BINARY, tick_frame_one_binary, NULL, counts, result, repetition) ||
            !time_row(DESCRIBED, tick_frame_described, &paths->definition, counts, result, repetition) ||
            !time_row(EVENT, tick_frame_event, paths->events, counts, result, repetition)) {
            return 0;
        }
    }
    return 1;
}

static int measure_crossing(const tick_counts *counts, tick_measurement *result) {
    tick_reading readings[REPETITIONS];
    int repetition;
    if (!tick_crossing_measure(counts, readings)) {
        return 0;
    }
    for (repetition = 0; repetition < REPETITIONS; repetition++) {
        if (!reading_kept(&readings[repetition], result->crossing_checksum, ROWS[CROSS_PROCESS],
                          &result->repetitions[CROSS_PROCESS][repetition])) {
            return 0;
        }
    }
    return 1;
}

/**
 * Measures every path in this process before the one across processes: on Linux and macOS the server is a fork, made
 * while this process still runs no thread of its own.
 */
static int measure_into(const tick_counts *counts, tick_measurement *result) {
    in_process_paths paths;
    int usable;
    int row;
    paths.definition = tick_world_provider();
    paths.events = tick_events_open(counts->bodies);
    usable = paths.events != NULL &&
             tick_reference_checksum(counts->bodies, counts->warmup_frames + counts->frames, &result->checksum) &&
             tick_reference_checksum(counts->bodies, counts->crossing_warmup_frames + counts->crossing_frames,
                                     &result->crossing_checksum) &&
             measure_in_process(&paths, counts, result);
    tick_events_close(paths.events);
    usable = usable && measure_crossing(counts, result);
    for (row = 0; usable && row < ROW_COUNT; row++) {
        result->fastest[row] = samples_fastest(result->repetitions[row], REPETITIONS);
    }
    return usable;
}

static void print_row(int row, const tick_measurement *result) {
    int repetition;
    printf("%s %.0f\n", ROWS[row], result->fastest[row]);
    printf("repetitions %s", ROWS[row]);
    for (repetition = 0; repetition < REPETITIONS; repetition++) {
        printf(" %.0f", result->repetitions[row][repetition]);
    }
    printf("\n");
}

/** A ratio of two reported rows, each its fastest repetition; the one binary's is the target of 1. */
static void print_over_one_binary(int row, const tick_measurement *result) {
    printf("%s-over-one-binary %.3f\n", ROWS[row], result->fastest[row] / result->fastest[ONE_BINARY]);
}

static void print_measurement(const tick_counts *counts, const tick_measurement *result) {
    int row;
    printf("platform %s\n", platform_name());
    printf("repetitions_a_row %d\n", REPETITIONS);
    printf("tick_bodies %d\n", counts->bodies);
    printf("tick_warmup_frames %d\n", counts->warmup_frames);
    printf("tick_frames %d\n", counts->frames);
    printf("tick_crossing_warmup_frames %d\n", counts->crossing_warmup_frames);
    printf("tick_crossing_frames %d\n", counts->crossing_frames);
    printf("tick_world_checksum %016" PRIx64 "\n", result->checksum);
    for (row = 0; row < ROW_COUNT; row++) {
        print_row(row, result);
    }
    for (row = DESCRIBED; row < ROW_COUNT; row++) {
        print_over_one_binary(row, result);
    }
}

static int run_measure(const tick_counts *counts) {
    tick_measurement result;
    memset(&result, 0, sizeof result);
    if (!measure_into(counts, &result)) {
        fprintf(stderr, "the measurement read nothing\n");
        return EXIT_UNUSABLE;
    }
    print_measurement(counts, &result);
    return 0;
}

static int run_server(const char *endpoint) {
    uint8_t secret[SERVER_SECRET_BYTES];
    if (!server_secret_from_environment(secret)) {
        fprintf(stderr, "the server was handed no secret in %s\n", SERVER_SECRET_VARIABLE);
        return EXIT_UNUSABLE;
    }
    return tick_serve(endpoint, secret) ? 0 : EXIT_UNUSABLE;
}

int main(int argument_count, char **arguments) {
    if (argument_count == 2 && strcmp(arguments[1], "measure") == 0) {
        return run_measure(&FULL_COUNTS);
    }
    if (argument_count == 2 && strcmp(arguments[1], "brief") == 0) {
        return run_measure(&BRIEF_COUNTS);
    }
    if (argument_count == 3 && strcmp(arguments[1], "serve-tick") == 0) {
        return run_server(arguments[2]);
    }
    fprintf(stderr, "usage: weivel-benchmark-tick measure | brief\n");
    return EXIT_UNUSABLE;
}
