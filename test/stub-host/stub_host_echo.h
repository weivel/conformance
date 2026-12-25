#ifndef CONFORMANCE_STUB_HOST_ECHO_H
#define CONFORMANCE_STUB_HOST_ECHO_H

/**
 * @file
 * The definition `stub-host` answers a plugin as a further service of its scope, made for that plugin alone, so a
 * vector observes which plugin a scope service reached. Its contract, `stub-host.echo`,
 * stands in the library's text as made at run time, since one definition is made per plugin.
 */

#include <stdint.h>

#include "weivel/core.h"
#include "weivel/description.h"

/** A definition answering the name of the plugin it was made for. First shape ends at `plugin_name`. @revision 1 */
typedef struct stub_host_echo {
    uint32_t size;
    void *context;
    /**
     * Answers the name of the plugin this definition was made for.
     *
     * @param name the name, the provider's, living as long as the run.
     */
    weivel_status (*plugin_name)(void *context, const char **name);
} stub_host_echo;

/**
 * The description of stub_host_echo, read once from the library's own text, which a scope service of kind `echo` carries
 * beside its definition. NULL when memory ran out.
 */
const weivel_standard_description *stub_host_echo_description(void);

#endif
