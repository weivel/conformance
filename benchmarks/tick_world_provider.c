#include "tick_world.h"

#include <string.h>

#include "tick_world_step.h"

tick_world tick_world_provider(void) {
    tick_world made;
    memset(&made, 0, sizeof made);
    made.size = (uint32_t)sizeof made;
    made.step = tick_world_step;
    return made;
}
