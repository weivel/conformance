#include "tick_world_step.h"

#include <math.h>

#define GRAVITY 9.81
#define BOUNCE 0.5
#define GUST 0.25
#define TERRAIN_OCTAVES 3
#define TERRAIN_SCALE 64.0
#define TERRAIN_AMPLITUDE 32.0
#define OCTAVE_OFFSET 1000003u
#define UNIT_INTERVAL (1.0 / 9007199254740992.0)

/** SplitMix64's finaliser: every bit of the answer depends on every bit of `value`. */
static uint64_t mixed(uint64_t value) {
    value ^= value >> 30;
    value *= 0xbf58476d1ce4e5b9u;
    value ^= value >> 27;
    value *= 0x94d049bb133111ebu;
    return value ^ (value >> 31);
}

/** A value in [0, 1) fixed by `point`, its top 53 bits as a double. */
static double lattice(uint64_t point) {
    return (double)(mixed(point) >> 11) * UNIT_INTERVAL;
}

static double smoothed(double fraction) {
    return fraction * fraction * (3.0 - 2.0 * fraction);
}

/** Value noise over a few octaves, the terrain world generation lays out, using no function of the platform's libm. */
static double terrain_height(double x) {
    double height = 0.0;
    double scale = TERRAIN_SCALE;
    double amplitude = TERRAIN_AMPLITUDE;
    uint64_t octave;
    for (octave = 0; octave < TERRAIN_OCTAVES; octave++) {
        double cell = floor(x / scale);
        double fraction = x / scale - cell;
        uint64_t point = (uint64_t)cell + octave * OCTAVE_OFFSET;
        double left = lattice(point);
        double right = lattice(point + 1);
        height += amplitude * (left + (right - left) * smoothed(fraction));
        scale /= 2.0;
        amplitude /= 2.0;
    }
    return height;
}

static double wrapped(double x) {
    if (x < 0.0) {
        return x + TICK_WORLD_WIDTH;
    }
    if (x >= TICK_WORLD_WIDTH) {
        return x - TICK_WORLD_WIDTH;
    }
    return x;
}

weivel_status tick_world_step(void *context, uint64_t frame, double x, double y, double velocity_x, double velocity_y,
                              double *next_x, double *next_y, double *next_velocity_x, double *next_velocity_y) {
    double gust = (lattice(frame) - 0.5) * GUST;
    double fallen = velocity_y - GRAVITY * TICK_WORLD_SECONDS_A_FRAME;
    double moved_x = wrapped(x + velocity_x * TICK_WORLD_SECONDS_A_FRAME);
    double moved_y = y + fallen * TICK_WORLD_SECONDS_A_FRAME;
    double ground = terrain_height(moved_x);
    (void)context;
    if (moved_y < ground) {
        moved_y = ground;
        fallen = -fallen * BOUNCE;
    }
    *next_x = moved_x;
    *next_y = moved_y;
    *next_velocity_x = velocity_x + gust;
    *next_velocity_y = fallen;
    return WEIVEL_STATUS_OK;
}
