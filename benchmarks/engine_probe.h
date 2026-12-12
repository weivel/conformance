#ifndef CONFORMANCE_BENCHMARKS_ENGINE_PROBE_H
#define CONFORMANCE_BENCHMARKS_ENGINE_PROBE_H

#include <stdint.h>

#include "probe.h"
#include "weivel/wire_engine.h"

#define ENGINE_PROBE_CAPABILITY "probe"
#define ENGINE_PROBE_SCALARS 3u

/** `scalars` answers each scalar as the standard's own tests do; `reflect` answers the sample it was handed. */
probe engine_probe_provider(void);

/** 1 when `scalars` answered what `engine_probe_provider` answers for these inputs. */
int engine_probe_scalars_answered(uint32_t flags, uint64_t big, int64_t delta, double ratio, size_t amount,
                                  uint32_t inverted, uint64_t doubled, int64_t negated, double half, size_t grown);

/**
 * Hands the engine the probe's contract, makes an export of it and provides `provider` there, served by the engine
 * through libffi; 1 on success.
 */
int engine_probe_export(const weivel_standard_wire_engine_functions *api, weivel_standard_wire_engine *engine,
                        const probe *provider, uint64_t *export_id, uint64_t *provider_id);

#endif
