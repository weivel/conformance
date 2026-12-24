#ifndef CONFORMANCE_STUB_HOST_RELAY_H
#define CONFORMANCE_STUB_HOST_RELAY_H

/**
 * @file
 * The relay contract: a definition the stub host implements nowhere and publishes, in
 * `library-publishes-the-relay.json`, under the capability `stub-host.relay`, so a `host/wire/` vector has one program
 * export an implementation a plugin provides and another program call it through its mirror. Its operations cover what
 * crossing must carry: an answered struct and a refusal (`greet`), a stream behind a handle a blocking call answers
 * (`count`, `next`, `release_run`), and a blocking call another call cancels while it is in flight (`wait`, `cancel`),
 * which a connection's end cancels too, since `cancel` is tagged `@cancels wait`. What an implementation answers is
 * stated in the kit's docs/vectors/layer/host.md, so every language's plugin answers alike.
 */

#include <stdint.h>

#include "stub_host.h"
#include "weivel/services.h"

/** A greeting `greet` answered, freed by `release_greeting`. First shape ends at `storage`. */
typedef struct stub_host_relay_greeting {
    uint32_t size;
    const char *text;
    void *storage;
} stub_host_relay_greeting;

/** A run of counts being read, the implementation's from the `count` that answered it until release_run. */
typedef struct stub_host_relay_run stub_host_relay_run;

/** The relay contract. First shape ends at `release_refusal`. @revision 1 */
typedef struct stub_host_relay {
    uint32_t size;
    void *context;
    /**
     * Greets `name`.
     *
     * @param name Required.
     * @param greeting the consumer's empty answer, freed by `release_greeting`. Required.
     * @param refusal the consumer's empty refusal, or NULL for none, freed by `release_refusal`.
     */
    weivel_status (*greet)(void *context, const char *name, stub_host_relay_greeting *greeting,
                           weivel_standard_service_refusal *refusal);
    /**
     * Opens a run of the counts from `from` up to, and not including, `to`. @blocking it answers a handle as a
     * provider's stream does, which may wait on I/O.
     *
     * @param run the consumer's empty handle, freed by `release_run`. Required.
     * @param refusal the consumer's empty refusal, or NULL for none, freed by `release_refusal`.
     */
    weivel_status (*count)(void *context, uint64_t from, uint64_t to, stub_host_relay_run **run,
                           weivel_standard_service_refusal *refusal);
    /**
     * The next count of a run, or its end.
     *
     * @param run read during the call only. Required.
     * @param value answers the count. Required.
     * @param ended answers 1 once the run has no count left, `value` then 0. Required.
     */
    weivel_status (*next)(void *context, stub_host_relay_run *run, uint64_t *value, uint32_t *ended);
    /**
     * Waits until `cancel` is handed the same ticket. @blocking it waits for another call.
     *
     * @param refusal the consumer's empty refusal, or NULL for none, freed by `release_refusal`.
     */
    weivel_status (*wait)(void *context, uint64_t ticket, weivel_standard_service_refusal *refusal);
    /**
     * Cancels the wait on `ticket` in flight, if one is. @cancels wait so a connection's end cancels a wait it serves.
     *
     * @param cancelled answers 1 when a wait on the ticket was in flight and is now cancelled, else 0. Required.
     */
    weivel_status (*cancel)(void *context, uint64_t ticket, uint32_t *cancelled);
    void (*release_greeting)(void *context, stub_host_relay_greeting *greeting);
    void (*release_run)(void *context, stub_host_relay_run *run);
    void (*release_refusal)(void *context, weivel_standard_service_refusal *refusal);
} stub_host_relay;

/** The relay contract's description, written by weivel-describe. */
STUB_HOST_API const weivel_standard_description *stub_host_relay_description(void);

#endif
