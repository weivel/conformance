# The standard's wire_probe test library, built from the pinned standard's sources and its own weivel_describe call,
# as a language that adds the standard to its build defines it; the wire adapter reads the contracts through it.
set(wire_probe_sources ${PROJECT_SOURCE_DIR}/siblings/standard/test/wire)
add_library(wire_probe_library SHARED)
target_compile_definitions(wire_probe_library PRIVATE WIRE_PROBE_BUILDING)
conformance_strict_warnings(wire_probe_library)
set_target_properties(wire_probe_library PROPERTIES
    OUTPUT_NAME weivel_standard_wire_probe
    C_VISIBILITY_PRESET hidden)
weivel_describe(wire_probe_library
    HEADERS ${PROJECT_SOURCE_DIR}/siblings/standard/include/weivel/services.h ${wire_probe_sources}/probe.h
    PREFIX wire_probe_described_
    EXPORT WIRE_PROBE_API
    SERVICE probe SYMBOL wire_probe_description)
weivel_describe(wire_probe_library
    HEADERS ${PROJECT_SOURCE_DIR}/siblings/standard/include/weivel/services.h ${wire_probe_sources}/kinds.h
    PREFIX wire_kinds_described_
    EXPORT WIRE_PROBE_API
    SERVICE takes_definition SYMBOL wire_takes_definition_description
    SERVICE answers_definition SYMBOL wire_answers_definition_description
    SERVICE carries_definition SYMBOL wire_carries_definition_description
    SERVICE carries_description SYMBOL wire_carries_description_description
    SERVICE ninefold SYMBOL wire_ninefold_description
    SERVICE cancellable SYMBOL wire_cancellable_description)

add_library(conformance_runner STATIC
    src/answer.c
    src/match.c
    src/ops/arena.c
    src/ops/carry.c
    src/ops/cast.c
    src/ops/consume.c
    src/ops/facts.c
    src/ops/hearing.c
    src/ops/identity.c
    src/ops/json_text.c
    src/ops/library.c
    src/ops/ops.c
    src/ops/plan.c
    src/ops/reach.c
    src/ops/resolve.c
    src/ops/revoke.c
    src/ops/scope.c
    src/ops/session.c
    src/ops/standard_refusal.c
    src/ops/supports.c
    src/ops/unbound.c
    src/ops/validate.c
    src/ops/want.c
    src/ops/want_states.c
    src/ops/wire.c
    src/ops/wire_transcript.c
    src/ops/wire_values.c
    src/report.c
    src/runner.c
    src/text.c
    src/vectors.c
    src/walk.c)
target_link_libraries(conformance_runner PUBLIC weivel_standard weivel_core wire_probe_library)
target_include_directories(conformance_runner PUBLIC src PRIVATE ${wire_probe_sources})
conformance_strict_warnings(conformance_runner)

add_executable(weivel-conformance src/main.c)
target_link_libraries(weivel-conformance PRIVATE conformance_runner)
conformance_strict_warnings(weivel-conformance)
