#ifndef CONFORMANCE_STUB_HOST_H
#define CONFORMANCE_STUB_HOST_H

/**
 * @file
 * The kit's stub provider of `weivel.host` and `weivel.scope` (`weivel/host.h`, `weivel/scope.h` of the standard),
 * which a language's host program is run against by the `vectors/layer/host/` vectors. Its run is read from the
 * `stub-host.json` in the directory its `start` is handed as the first argument, and everything it is told is
 * appended to `record.txt` in that directory, as `docs/vectors/layer/host.md` defines both. It is a test library only.
 */

#if defined(_WIN32)
#if defined(STUB_HOST_BUILDING)
#define STUB_HOST_API __declspec(dllexport)
#else
#define STUB_HOST_API __declspec(dllimport)
#endif
#else
#define STUB_HOST_API __attribute__((visibility("default")))
#endif

/** The weivel_standard_host the library serves under `weivel.host`. */
STUB_HOST_API const void *stub_host_definition(void);

/** The weivel_standard_scopes the library serves under `weivel.scope`. */
STUB_HOST_API const void *stub_host_scopes_definition(void);

/**
 * A weivel_standard_log that keeps no entry, which `library-declares-log.json` declares under `weivel.log`: a plan
 * library declaring a standard id beside the scope, as `weivel/host.h` says makes a scope answering it unofferable.
 */
STUB_HOST_API const void *stub_host_log_definition(void);

/* The texts, one for each declaration beside this header, written by weivel-describe. */

/** `library.json`'s: the host, the scope, and the echo a scope answers, made at run time. */
STUB_HOST_API const char *stub_host_contracts(void);

/** `library-serves-no-scope.json`'s: the host alone. */
STUB_HOST_API const char *stub_host_unscoped_contracts(void);

/** `library-serves-the-scope.json`'s: the scope alone. */
STUB_HOST_API const char *stub_host_scope_contracts(void);

/** `library-declares-log.json`'s: `weivel.log`, answered by stub_host_log_definition. */
STUB_HOST_API const char *stub_host_log_contracts(void);

/** `library-declares-events.json`'s: `weivel.events`, answered by stub_host_log_definition too. */
STUB_HOST_API const char *stub_host_events_contracts(void);

/** `library-declares-a-host-only-service.json`'s: `stub-host.log`. */
STUB_HOST_API const char *stub_host_private_contracts(void);

/** `library-declares-a-contract.json`'s: `stub-host.log`, and `stub-host.tally` for plugins to provide. */
STUB_HOST_API const char *stub_host_tally_contracts(void);

/** `library-publishes-the-relay.json`'s: `stub-host.relay` for plugins to provide. */
STUB_HOST_API const char *stub_host_relay_contracts(void);

/** `library-publishes-two-relays.json`'s: the relay again as `stub-host.relay-also` beside `stub-host.relay`. */
STUB_HOST_API const char *stub_host_relays_contracts(void);

#endif
