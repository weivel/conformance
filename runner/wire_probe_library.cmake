# The standard's wire_probe test library, built from the standard checkout at `wire_probe_standard` and its
# text of contracts, as a language that adds the standard to its build defines it; the wire adapter and the
# cross-process benchmark read the contracts through it.
set(wire_probe_sources ${wire_probe_standard}/test/wire)
add_library(wire_probe_library SHARED)
target_compile_definitions(wire_probe_library PRIVATE WIRE_PROBE_BUILDING)
conformance_strict_warnings(wire_probe_library)
set_target_properties(wire_probe_library PROPERTIES
    OUTPUT_NAME weivel_standard_wire_probe
    C_VISIBILITY_PRESET hidden)
include(${wire_probe_standard}/test/own_standard.cmake)
include(${wire_probe_standard}/test/text_descriptions.cmake)
own_standard(wire_probe_library)
text_descriptions(wire_probe_library ${wire_probe_standard}/test/contracts/wire.contracts
    EXPORT WIRE_PROBE_API INCLUDE ${wire_probe_sources}/probe.h
    wire.probe wire_probe_description
    wire.takes-definition wire_takes_definition_description
    wire.answers-definition wire_answers_definition_description
    wire.carries-definition wire_carries_definition_description
    wire.carries-description wire_carries_description_description
    wire.ninefold wire_ninefold_description
    wire.cancellable wire_cancellable_description)
