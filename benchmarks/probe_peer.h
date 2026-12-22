#ifndef CONFORMANCE_BENCHMARKS_PROBE_PEER_H
#define CONFORMANCE_BENCHMARKS_PROBE_PEER_H

#include <stdint.h>

#include "probe.h"

/**
 * The probe with every operation served, each call and each release printing one line on stdout as it happens, so a
 * language's suite in another program reads what its calls reached: `called <operation>`, with the key, label or root
 * label it was handed for `find`, `open`, `step` and `outline`, and `released <answer>`, with the cursor's label for a
 * cursor. A name is printed with each control character and line separator as `\uXXXX` and each backslash doubled, so
 * it never ends its line. A missing input is refused, a missing name left off its line. Every answer but a cursor
 * points into the inputs, which the engine holds until it has encoded the answer.
 */
probe probe_peer_provider(void);

/** Serves the peer's probe at `endpoint` until its one connection ends; 1 when it ended that way. */
int probe_peer_serve(const char *endpoint, const uint8_t *secret);

#endif
