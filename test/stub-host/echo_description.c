#include "stub_host.h"
#include "stub_host_echo.h"

#include <string.h>

#include "weivel/contracts.h"

const weivel_standard_description *stub_host_echo_description(void) {
    static weivel_standard_contracts *kept;
    const char *text = stub_host_contracts();
    const weivel_standard_contract *echo;
    if (kept == NULL) {
        weivel_standard_read_contracts(text, strlen(text), &kept, NULL);
    }
    echo = weivel_standard_contract_named(kept, "stub-host.echo");
    return echo == NULL ? NULL : echo->description;
}
