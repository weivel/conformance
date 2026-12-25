#include "tick_world.h"

#include <string.h>

#include "tick_world_step.h"
#include "weivel/contracts.h"

extern const char *tick_world_contracts(void);

const weivel_standard_description *tick_world_description(void) {
    static weivel_standard_contracts *kept;
    const char *text = tick_world_contracts();
    if (kept == NULL && weivel_standard_read_contracts(text, strlen(text), &kept, NULL) != WEIVEL_STATUS_OK) {
        return NULL;
    }
    return weivel_standard_contract_named(kept, "tick.world")->description;
}

tick_world tick_world_provider(void) {
    tick_world made;
    memset(&made, 0, sizeof made);
    made.size = (uint32_t)sizeof made;
    made.step = tick_world_step;
    return made;
}
