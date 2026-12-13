#ifndef CONFORMANCE_BENCHMARKS_TICK_WORLD_STEP_H
#define CONFORMANCE_BENCHMARKS_TICK_WORLD_STEP_H

#include <stdint.h>

#include "weivel/core.h"

#define TICK_WORLD_WIDTH 4096.0
#define TICK_WORLD_SECONDS_A_FRAME (1.0 / 60.0)

/**
 * The world step itself, `tick_world`'s `step` with no context read. Both the benchmark program and the plugin library
 * compile it from this one source, each in a translation unit of its own and with no link-time optimisation, so a
 * direct call in the one binary is as opaque to the compiler as a call through a plugin's definition: neither path can
 * be inlined into, or vectorised across, the loop over the bodies.
 */
weivel_status tick_world_step(void *context, uint64_t frame, double x, double y, double velocity_x, double velocity_y,
                              double *next_x, double *next_y, double *next_velocity_x, double *next_velocity_y);

#endif
