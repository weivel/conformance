#ifndef CONFORMANCE_BENCHMARKS_TICK_WORLD_H
#define CONFORMANCE_BENCHMARKS_TICK_WORLD_H

/**
 * @file
 * The world step a game ticks for each of its bodies every frame, as a plugin contract: described in the text of
 * the shared library `weivel_conformance_tick_world`, which also carries the one provider, so the tick
 * benchmark calls the same step through the definition it answers, through a driver in another process, and directly.
 */

#include <stdint.h>

#include "weivel/description.h"
#include "weivel/services.h"

#if defined(_WIN32)
#if defined(TICK_WORLD_BUILDING)
#define TICK_WORLD_API __declspec(dllexport)
#else
#define TICK_WORLD_API __declspec(dllimport)
#endif
#else
#define TICK_WORLD_API __attribute__((visibility("default")))
#endif

/** The world's physics and terrain, one body a call. First shape ends at `step`. @revision 1 */
typedef struct tick_world {
    uint32_t size;
    void *context;
    /**
     * Moves one body by one frame: gravity, its motion, the wind of `frame`, and a bounce off the terrain under it.
     *
     * @param next_x answers where the body is across the world. Required.
     * @param next_y answers its height. Required.
     * @param next_velocity_x answers its speed across. Required.
     * @param next_velocity_y answers its speed upward. Required.
     */
    weivel_status (*step)(void *context, uint64_t frame, double x, double y, double velocity_x, double velocity_y,
                          double *next_x, double *next_y, double *next_velocity_x, double *next_velocity_y);
} tick_world;

/** The contract's description, read once from the library's text; NULL when memory ran out. */
TICK_WORLD_API const weivel_standard_description *tick_world_description(void);

/** The provider the library serves, whose `step` is the library's own copy of tick_world_step. */
TICK_WORLD_API tick_world tick_world_provider(void);

#endif
