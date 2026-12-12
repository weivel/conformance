#include "engine_probe.h"

#include <string.h>

static weivel_status scalars(void *context, uint32_t flags, uint64_t big, int64_t delta, double ratio, size_t amount,
                             uint32_t *inverted, uint64_t *doubled, int64_t *negated, double *half, size_t *grown) {
    (void)context;
    *inverted = ~flags;
    *doubled = big * 2;
    *negated = -delta;
    *half = ratio / 2;
    *grown = amount + 1;
    return WEIVEL_STATUS_OK;
}

/** The answer points into the inputs, which the engine holds until it has encoded the answer. */
static weivel_status reflect(void *context, const probe_sample *sample, probe_reflection *reflection,
                             weivel_standard_service_refusal *refusal) {
    (void)context;
    (void)refusal;
    reflection->sample = *sample;
    return WEIVEL_STATUS_OK;
}

static void release_nothing(void *context, void *answer) {
    (void)context;
    (void)answer;
}

probe engine_probe_provider(void) {
    probe made;
    memset(&made, 0, sizeof made);
    made.size = (uint32_t)sizeof made;
    made.scalars = scalars;
    made.reflect = reflect;
    made.release_reflection = (void (*)(void *, probe_reflection *))release_nothing;
    made.release_tree = (void (*)(void *, weivel_standard_value_tree *))release_nothing;
    made.release_outline = (void (*)(void *, probe_outline *))release_nothing;
    made.release_cursor = (void (*)(void *, probe_cursor *))release_nothing;
    made.release_refusal = (void (*)(void *, weivel_standard_service_refusal *))release_nothing;
    return made;
}

int engine_probe_scalars_answered(uint32_t flags, uint64_t big, int64_t delta, double ratio, size_t amount,
                                  uint32_t inverted, uint64_t doubled, int64_t negated, double half, size_t grown) {
    return inverted == ~flags && doubled == big * 2 && negated == -delta && half == ratio / 2 && grown == amount + 1;
}

static weivel_status subscribe_refused(void *context, uint64_t topic, const listener *heard) {
    (void)context;
    (void)topic;
    (void)heard;
    return WEIVEL_STATUS_REFUSED;
}

static weivel_status visit(void *context, uint64_t values, const listener *visitor) {
    uint64_t at;
    (void)context;
    for (at = 0; at < values; at++) {
        weivel_status status = visitor->hear(visitor->context, at);
        if (status != WEIVEL_STATUS_OK) {
            return status;
        }
    }
    return WEIVEL_STATUS_OK;
}

takes_definition engine_takes_provider(void) {
    takes_definition made;
    memset(&made, 0, sizeof made);
    made.size = (uint32_t)sizeof made;
    made.subscribe = subscribe_refused;
    made.visit = visit;
    return made;
}

int engine_probe_export(const weivel_standard_wire_engine_functions *api, weivel_standard_wire_engine *engine,
                        const probe *provider, const takes_definition *takes, uint64_t *export_id,
                        uint64_t *provider_id) {
    static const char *const CAPABILITIES[2] = {ENGINE_PROBE_CAPABILITY, ENGINE_TAKES_CAPABILITY};
    const void *definitions[2];
    weivel_standard_host_export planned;
    weivel_standard_wire_engine_provider described;
    size_t count = takes == NULL ? 1 : 2;
    definitions[0] = provider;
    definitions[1] = takes;
    memset(&planned, 0, sizeof planned);
    planned.capabilities = CAPABILITIES;
    planned.capability_count = count;
    memset(&described, 0, sizeof described);
    described.size = (uint32_t)sizeof described;
    described.import_name = "benchmark";
    described.identity = "benchmark.identity";
    described.serving = WEIVEL_STANDARD_WIRE_ENGINE_SERVED_BY_ENGINE;
    described.capabilities = CAPABILITIES;
    described.definitions = definitions;
    described.capability_count = count;
    return api->contract(engine, ENGINE_PROBE_CAPABILITY, wire_probe_description(), NULL) ==
               WEIVEL_STANDARD_WIRE_ENGINE_DONE &&
           (takes == NULL || api->contract(engine, ENGINE_TAKES_CAPABILITY, wire_takes_definition_description(),
                                           NULL) == WEIVEL_STANDARD_WIRE_ENGINE_DONE) &&
           api->export_capabilities(engine, &planned, export_id) == WEIVEL_STANDARD_WIRE_ENGINE_DONE &&
           api->provide(engine, *export_id, &described, provider_id) == WEIVEL_STANDARD_WIRE_ENGINE_DONE;
}
