# The standard's wire_probe test library, built from the standard checkout at `wire_probe_standard` and its own
# weivel_describe call, as a language that adds the standard to its build defines it; the wire adapter and the
# cross-process benchmark read the contracts through it.
set(wire_probe_sources ${wire_probe_standard}/test/wire)
add_library(wire_probe_library SHARED)
target_compile_definitions(wire_probe_library PRIVATE WIRE_PROBE_BUILDING)
conformance_strict_warnings(wire_probe_library)
set_target_properties(wire_probe_library PROPERTIES
    OUTPUT_NAME weivel_standard_wire_probe
    C_VISIBILITY_PRESET hidden)
weivel_describe(wire_probe_library
    HEADERS ${wire_probe_standard}/include/weivel/services.h ${wire_probe_sources}/probe.h
    PREFIX wire_probe_described_
    EXPORT WIRE_PROBE_API
    SERVICE probe SYMBOL wire_probe_description)
weivel_describe(wire_probe_library
    HEADERS ${wire_probe_standard}/include/weivel/services.h ${wire_probe_sources}/kinds.h
    PREFIX wire_kinds_described_
    EXPORT WIRE_PROBE_API
    SERVICE takes_definition SYMBOL wire_takes_definition_description
    SERVICE answers_definition SYMBOL wire_answers_definition_description
    SERVICE carries_definition SYMBOL wire_carries_definition_description
    SERVICE carries_description SYMBOL wire_carries_description_description
    SERVICE ninefold SYMBOL wire_ninefold_description
    SERVICE cancellable SYMBOL wire_cancellable_description)
