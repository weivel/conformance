#include "tick_rows.h"

#include <stdlib.h>

#include "cross_process_platform.h"
#include "tick_world.h"
#include "tick_world_step.h"

#define WORLD_SEED 0x7469636b776f726cu
#define FNV_OFFSET 0xcbf29ce484222325u
#define FNV_PRIME 0x100000001b3u

/** SplitMix64, so every run and every path starts from the very same world. */
static uint64_t next_random(uint64_t *state) {
    uint64_t value = (*state += 0x9e3779b97f4a7c15u);
    value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9u;
    value = (value ^ (value >> 27)) * 0x94d049bb133111ebu;
    return value ^ (value >> 31);
}

static double random_between(uint64_t *state, double low, double high) {
    return low + (high - low) * ((double)(next_random(state) >> 11) / 9007199254740992.0);
}

static void world_seed(tick_body *bodies, int count) {
    uint64_t state = WORLD_SEED;
    int at;
    for (at = 0; at < count; at++) {
        bodies[at].x = random_between(&state, 0.0, TICK_WORLD_WIDTH);
        bodies[at].y = random_between(&state, 100.0, 200.0);
        bodies[at].velocity_x = random_between(&state, -50.0, 50.0);
        bodies[at].velocity_y = random_between(&state, -10.0, 10.0);
    }
}

/** FNV-1a over the world's bytes, so a path that stepped any body differently, or skipped one, reads another sum. */
static uint64_t world_checksum(const tick_body *bodies, int count) {
    const unsigned char *bytes = (const unsigned char *)bodies;
    size_t length = sizeof(tick_body) * (size_t)count;
    uint64_t hash = FNV_OFFSET;
    size_t at;
    for (at = 0; at < length; at++) {
        hash = (hash ^ bytes[at]) * FNV_PRIME;
    }
    return hash;
}

int tick_frame_one_binary(void *path, tick_body *bodies, int count, uint64_t frame) {
    int stepped = 1;
    int at;
    (void)path;
    for (at = 0; at < count; at++) {
        tick_body *body = &bodies[at];
        stepped &= tick_world_step(NULL, frame, body->x, body->y, body->velocity_x, body->velocity_y, &body->x,
                                   &body->y, &body->velocity_x, &body->velocity_y) == WEIVEL_STATUS_OK;
    }
    return stepped;
}

int tick_frame_described(void *path, tick_body *bodies, int count, uint64_t frame) {
    const tick_world *definition = path;
    int stepped = 1;
    int at;
    for (at = 0; at < count; at++) {
        tick_body *body = &bodies[at];
        stepped &= definition->step(definition->context, frame, body->x, body->y, body->velocity_x,
                                    body->velocity_y, &body->x, &body->y, &body->velocity_x,
                                    &body->velocity_y) == WEIVEL_STATUS_OK;
    }
    return stepped;
}

static int run_untimed(tick_frame_run run, void *path, tick_body *bodies, int count, uint64_t first, int frames) {
    int done;
    for (done = 0; done < frames; done++) {
        if (!run(path, bodies, count, first + (uint64_t)done)) {
            return 0;
        }
    }
    return 1;
}

static int run_timed(tick_frame_run run, void *path, tick_body *bodies, int count, uint64_t first, int frames,
                     double *samples) {
    int done;
    for (done = 0; done < frames; done++) {
        double start = platform_now_nanoseconds();
        int stepped = run(path, bodies, count, first + (uint64_t)done);
        samples[done] = platform_now_nanoseconds() - start;
        if (!stepped || start <= 0 || samples[done] <= 0) {
            return 0;
        }
    }
    return 1;
}

int tick_time_frames(tick_frame_run run, void *path, int bodies, int warmup, int frames, tick_reading *reading) {
    tick_body *world = malloc(sizeof(tick_body) * (size_t)bodies);
    double *samples = malloc(sizeof(double) * (size_t)frames);
    int usable = world != NULL && samples != NULL;
    if (usable) {
        world_seed(world, bodies);
        usable = run_untimed(run, path, world, bodies, 0, warmup) &&
                 run_timed(run, path, world, bodies, (uint64_t)warmup, frames, samples);
    }
    if (usable) {
        samples_sort(samples, frames);
        reading->median_frame = samples_percentile(samples, frames, 0.50);
        reading->checksum = world_checksum(world, bodies);
    }
    free(world);
    free(samples);
    return usable;
}

int tick_reference_checksum(int bodies, int frames, uint64_t *checksum) {
    tick_body *world = malloc(sizeof(tick_body) * (size_t)bodies);
    int usable = world != NULL;
    if (usable) {
        world_seed(world, bodies);
        usable = run_untimed(tick_frame_one_binary, NULL, world, bodies, 0, frames);
        *checksum = world_checksum(world, bodies);
    }
    free(world);
    return usable;
}
