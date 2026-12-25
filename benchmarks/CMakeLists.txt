# Configured on its own, the cross-process program alone builds against a standard checkout, as a language's suite
# builds it to call into its own host; its tests, and every other program, are the kit's.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    cmake_minimum_required(VERSION 3.15)
    project(weivel_conformance_benchmarks C)
    set(CMAKE_C_STANDARD 11)
    set(CMAKE_C_STANDARD_REQUIRED ON)
    set(CMAKE_C_EXTENSIONS OFF)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/bin)
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/bin)
    set(WEIVEL_STANDARD_SOURCE_DIR "" CACHE PATH "The standard checkout the program builds against")
    if(NOT EXISTS ${WEIVEL_STANDARD_SOURCE_DIR}/CMakeLists.txt)
        message(FATAL_ERROR "pass -DWEIVEL_STANDARD_SOURCE_DIR=<standard checkout>, "
            "-DWEIVEL_CORE_SOURCE_DIR=<core checkout> and -DLIBFFI_SOURCE_DIR=<libffi checkout>")
    endif()
    add_subdirectory(${WEIVEL_STANDARD_SOURCE_DIR} standard)
    function(conformance_strict_warnings target)
        if(MSVC)
            target_compile_options(${target} PRIVATE /W4 /WX /utf-8)
        else()
            target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Werror)
        endif()
    endfunction()
    find_package(Threads REQUIRED)
    set(wire_probe_standard ${WEIVEL_STANDARD_SOURCE_DIR})
    include(${CMAKE_CURRENT_SOURCE_DIR}/../runner/wire_probe_library.cmake)
    set(benchmark_standard ${WEIVEL_STANDARD_SOURCE_DIR})
    set(benchmark_standalone ON)
else()
    set(benchmark_standard ${PROJECT_SOURCE_DIR}/siblings/standard)
endif()

add_executable(weivel-benchmark-cross-process cross_process.c cross_process_platform.c benchmark_samples.c driver_host.c
    engine_loopback.c engine_probe.c engine_round_trip.c probe_peer.c)
target_link_libraries(weivel-benchmark-cross-process PRIVATE weivel_standard wire_probe_library)
target_include_directories(weivel-benchmark-cross-process PRIVATE ${benchmark_standard}/test/wire)
if(NOT WIN32)
    target_link_libraries(weivel-benchmark-cross-process PRIVATE ${CMAKE_THREAD_LIBS_INIT})
endif()
conformance_strict_warnings(weivel-benchmark-cross-process)
target_compile_definitions(weivel-benchmark-cross-process PRIVATE _CRT_SECURE_NO_WARNINGS)
if(NOT MSVC)
    target_link_libraries(weivel-benchmark-cross-process PRIVATE m)
endif()

if(benchmark_standalone)
    return()
endif()

add_library(tick_world_library SHARED tick_world_provider.c tick_world_step.c)
target_compile_definitions(tick_world_library PRIVATE TICK_WORLD_BUILDING)
conformance_strict_warnings(tick_world_library)
set_target_properties(tick_world_library PROPERTIES
    OUTPUT_NAME weivel_conformance_tick_world
    C_VISIBILITY_PRESET hidden
    INTERPROCEDURAL_OPTIMIZATION OFF)
own_standard(tick_world_library)
weivel_contract(tick_world_library tick.world DEFINITION tick_world MADE_AT_RUN_TIME
    HEADERS ${benchmark_standard}/include/weivel/services.h tick_world.h)
weivel_carry_contracts(tick_world_library FUNCTION tick_world_contracts)

add_executable(weivel-benchmark-tick tick.c tick_frames.c tick_event.c tick_cross_process.c tick_world_step.c driver_host.c
    cross_process_platform.c benchmark_samples.c)
target_link_libraries(weivel-benchmark-tick PRIVATE weivel_standard tick_world_library)
set_target_properties(weivel-benchmark-tick PROPERTIES INTERPROCEDURAL_OPTIMIZATION OFF)
conformance_strict_warnings(weivel-benchmark-tick)
target_compile_definitions(weivel-benchmark-tick PRIVATE _CRT_SECURE_NO_WARNINGS)
if(NOT WIN32)
    target_link_libraries(weivel-benchmark-tick PRIVATE ${CMAKE_THREAD_LIBS_INIT})
endif()
if(NOT MSVC)
    target_link_libraries(tick_world_library PRIVATE m)
    target_link_libraries(weivel-benchmark-tick PRIVATE m)
endif()

add_executable(weivel-benchmark-control-call control_call.c)
target_link_libraries(weivel-benchmark-control-call PRIVATE weivel_core)
conformance_strict_warnings(weivel-benchmark-control-call)
if(NOT MSVC)
    target_link_libraries(weivel-benchmark-control-call PRIVATE m)
endif()

set(benchmark_fixtures ${PROJECT_SOURCE_DIR}/test/fixtures/benchmark)
set(benchmark_script ${PROJECT_SOURCE_DIR}/test/benchmark_test.cmake)

function(benchmark_test name program expected_exit mode budget)
    add_test(NAME ${name}
        COMMAND ${CMAKE_COMMAND} -DPROGRAM=$<TARGET_FILE:${program}> -DMODE=${mode}
            -DBUDGET=${budget} -DEXPECTED_EXIT=${expected_exit} -DCONFIG=$<CONFIG> ${ARGN}
            -P ${benchmark_script})
    set_tests_properties(${name} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
endfunction()

benchmark_test(benchmark_measure_prints_the_statistics weivel-benchmark-control-call 0 measure "" -DMUST_MATCH=median_nanoseconds
    -DREPORTS_THE_FASTEST=ON)
benchmark_test(benchmark_gate_exits_over_budget weivel-benchmark-control-call 1 gate ${benchmark_fixtures}/one-nanosecond.txt)
benchmark_test(benchmark_gate_refuses_a_missing_budget weivel-benchmark-control-call 2 gate ${benchmark_fixtures}/no-such-budget.txt)
foreach(fixture not-a-number wrong-key trailing-junk empty infinite)
    benchmark_test(benchmark_gate_refuses_a_budget_that_is_${fixture} weivel-benchmark-control-call 2 gate ${benchmark_fixtures}/${fixture}.txt)
endforeach()
benchmark_test(benchmark_gate_holds_the_committed_budget weivel-benchmark-control-call 0 gate ${CMAKE_CURRENT_SOURCE_DIR}/budget.txt
    -DRELEASE_ONLY=ON)
set_tests_properties(benchmark_gate_holds_the_committed_budget PROPERTIES LABELS release-benchmark)

set(every_tick_row tick-one-binary.*tick-described.*tick-event.*tick-cross-process)
set(every_tick_ratio tick-described-over-one-binary.*tick-event-over-one-binary.*tick-cross-process-over-one-binary)
benchmark_test(tick_brief_reports_every_row weivel-benchmark-tick 0 brief ""
    -DMUST_MATCH=${every_tick_row}.*${every_tick_ratio} -DREPORTS_THE_FASTEST=ON)

set(cross_process_fixtures ${PROJECT_SOURCE_DIR}/test/fixtures/cross-process)
set(every_row round-trip-1mib-median.*engine-loopback.*engine-round-trip-1mib.*engine-callback.*engine-pipelined)
benchmark_test(cross_process_measure_prints_the_statistics weivel-benchmark-cross-process 0 measure ""
    -DMUST_MATCH=${every_row}.*engine-over-transport -DREPORTS_THE_FASTEST=ON)
add_test(NAME cross_process_call_measures_another_programs_export
    COMMAND ${CMAKE_COMMAND} -DPROGRAM=$<TARGET_FILE:weivel-benchmark-cross-process>
        -P ${PROJECT_SOURCE_DIR}/test/cross_process_call_test.cmake)
set_tests_properties(cross_process_call_measures_another_programs_export PROPERTIES TIMEOUT 120)

add_executable(probe_peer_test ${PROJECT_SOURCE_DIR}/test/probe_peer_test.c driver_host.c engine_probe.c
    cross_process_platform.c)
target_link_libraries(probe_peer_test PRIVATE weivel_standard wire_probe_library)
target_include_directories(probe_peer_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${benchmark_standard}/test/wire)
if(NOT WIN32)
    target_link_libraries(probe_peer_test PRIVATE ${CMAKE_THREAD_LIBS_INIT})
endif()
conformance_strict_warnings(probe_peer_test)
target_compile_definitions(probe_peer_test PRIVATE _CRT_SECURE_NO_WARNINGS)
add_test(NAME probe_peer_serves_every_operation_and_prints_each_call_and_release
    COMMAND ${CMAKE_COMMAND} -DPROGRAM=$<TARGET_FILE:weivel-benchmark-cross-process>
        -DCALLER=$<TARGET_FILE:probe_peer_test> -P ${PROJECT_SOURCE_DIR}/test/probe_peer_test.cmake)
set_tests_properties(probe_peer_serves_every_operation_and_prints_each_call_and_release PROPERTIES TIMEOUT 120)
benchmark_test(cross_process_gate_exits_over_budget weivel-benchmark-cross-process 1 gate
    ${cross_process_fixtures}/one-nanosecond.txt)
benchmark_test(cross_process_gate_refuses_a_missing_budget weivel-benchmark-cross-process 2 gate
    ${cross_process_fixtures}/no-such-budget.txt -DMUST_MATCH=cannot.be.opened)
benchmark_test(cross_process_gate_refuses_a_budget_that_is_empty weivel-benchmark-cross-process 2 gate
    ${cross_process_fixtures}/empty.txt -DMUST_MATCH=holds.no.line)
foreach(fixture not-a-number zero infinite unknown-measure unknown-platform extra-field repeated hexadecimal
        exponent below-one leading-space trailing-space double-space)
    benchmark_test(cross_process_gate_refuses_a_budget_that_is_${fixture} weivel-benchmark-cross-process 2 gate
        ${cross_process_fixtures}/${fixture}.txt -DMUST_MATCH=must.read)
endforeach()
if(WIN32)
    set(another_platform linux)
else()
    set(another_platform windows)
endif()
benchmark_test(cross_process_gate_holds_the_committed_budget weivel-benchmark-cross-process 0 gate
    ${CMAKE_CURRENT_SOURCE_DIR}/cross-process.txt -DRELEASE_ONLY=ON)
set_tests_properties(cross_process_gate_holds_the_committed_budget PROPERTIES LABELS release-benchmark)
set(another_platform_budget ${CMAKE_CURRENT_BINARY_DIR}/cross-process-another-platform.txt)
file(WRITE ${another_platform_budget}
    "round-trip-64-median ${another_platform} 1000000\n"
    "round-trip-64-p99 ${another_platform} 1000000\n"
    "round-trip-1mib-median ${another_platform} 1000000\n")
benchmark_test(cross_process_gate_refuses_a_budget_without_this_platform weivel-benchmark-cross-process 2 gate
    ${another_platform_budget} -DMUST_MATCH=holds.no.line)
set(crlf_budget ${CMAKE_CURRENT_BINARY_DIR}/cross-process-crlf.txt)
set(crlf_lines)
foreach(platform linux windows macos)
    foreach(measure round-trip-64-median round-trip-64-p99 round-trip-1mib-median)
        string(APPEND crlf_lines "${measure} ${platform} 60000000000\r\n")
    endforeach()
endforeach()
file(WRITE ${crlf_budget} "${crlf_lines}")
benchmark_test(cross_process_gate_reads_a_budget_with_crlf_line_ends weivel-benchmark-cross-process 0 gate
    ${crlf_budget} -DMUST_MATCH=budget.round-trip-1mib-median)

set(bare_measures round-trip-64-median round-trip-64-p99 round-trip-1mib-median)
set(engine_measures engine-loopback engine-round-trip-64 engine-round-trip-64-p99 engine-round-trip-1mib
    engine-callback engine-pipelined engine-over-transport)
set(bare_lines)
foreach(platform linux windows macos)
    foreach(measure IN LISTS bare_measures)
        string(APPEND bare_lines "${measure} ${platform} 60000000000\n")
    endforeach()
endforeach()
set(without_engine_budget ${CMAKE_CURRENT_BINARY_DIR}/cross-process-without-engine.txt)
file(WRITE ${without_engine_budget} "${bare_lines}")
set(unjudged budget.engine-loopback.none.*budget.engine-callback.none.*budget.engine-pipelined.none)
benchmark_test(cross_process_gate_reports_an_engine_row_without_judging_it weivel-benchmark-cross-process 0 gate
    ${without_engine_budget} -DMUST_MATCH=${unjudged}.*budget.engine-over-transport.none)
set(engine_one_budget ${CMAKE_CURRENT_BINARY_DIR}/cross-process-engine-one.txt)
set(engine_one_lines "${bare_lines}")
foreach(platform linux windows macos)
    foreach(measure IN LISTS engine_measures)
        string(APPEND engine_one_lines "${measure} ${platform} 1\n")
    endforeach()
endforeach()
file(WRITE ${engine_one_budget} "${engine_one_lines}")
# The ratio's budget cannot go below 1 and an engine round trip may match the bare transport's, so only the
# nanosecond rows are certain to be over; the ratio row is held to being judged against its budget.
set(over engine-loopback.[0-9]+.ns.is.over.*engine-callback.[0-9]+.ns.is.over.*engine-pipelined.[0-9]+.ns.is.over)
benchmark_test(cross_process_gate_exits_over_an_engine_budget weivel-benchmark-cross-process 1 gate
    ${engine_one_budget} -DMUST_MATCH=budget.engine-over-transport.1[.]000.*${over})
set(engine_elsewhere_budget ${CMAKE_CURRENT_BINARY_DIR}/cross-process-engine-elsewhere.txt)
file(WRITE ${engine_elsewhere_budget} "${bare_lines}engine-round-trip-64 ${another_platform} 1000000\n")
benchmark_test(cross_process_gate_refuses_an_engine_row_without_this_platform weivel-benchmark-cross-process 2 gate
    ${engine_elsewhere_budget} -DMUST_MATCH=holds.no.line.for.engine-round-trip-64)

file(GLOB language_budgets CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.txt)
list(REMOVE_ITEM language_budgets ${CMAKE_CURRENT_SOURCE_DIR}/budget.txt ${CMAKE_CURRENT_SOURCE_DIR}/cross-process.txt
    ${CMAKE_CURRENT_SOURCE_DIR}/CMakeLists.txt)
foreach(language_budget IN LISTS language_budgets)
    get_filename_component(language ${language_budget} NAME_WE)
    add_test(NAME language_budget_of_${language}_is_well_formed
        COMMAND ${CMAKE_COMMAND} -DBUDGET=${language_budget} -DEXPECTED=valid -DLANGUAGE=${language}
            -DLANGUAGES=${PROJECT_SOURCE_DIR}/checks/languages.txt
            -P ${PROJECT_SOURCE_DIR}/test/language_budget_test.cmake)
endforeach()
set(language_budget_fixtures ${PROJECT_SOURCE_DIR}/test/fixtures/language-budget)
foreach(case
        missing-a-bound:noise-margin.macos..is.missing
        unknown-platform:names.no.known.platform
        repeated:ratio-margin..is.given.twice
        not-a-number:carries.no.positive.number
        zero:carries.no.positive.number
        unknown-margin:names.no.known.margin
        extra-field:is.neither
        missing-a-platform:library-call.macos..is.missing
        missing-an-optional-gate-platform:described-call.macos..is.missing
        missing-an-optional-gate-backend:described-call-jna.linux..is.missing
        missing-a-blocking-call-platform:blocking-call.macos..is.missing
        missing-an-engine-call-platform:engine-call.windows..is.missing
        missing-an-engine-row-platform:engine-stand-in.windows..is.missing
        unknown-engine-row:names.no.ratio.gate
        missing-a-noise-platform:worst-noise.macos..is.missing
        noise-without-platform:worst-noise.0.5678..names.no.known.margin
        unknown-gate:names.no.ratio.gate
        missing-a-backend-platform:control-call-jna.macos..is.missing
        missing-a-backend-gate:library-call-jna.linux..is.missing
        unknown-backend-spelling:names.no.ratio.gate
        mixed-backends:names.ratio.gates.both.with.and.without.a.backend
        scalar-noise-margin:noise-margin.11.68..names.no.known.margin)
    string(REPLACE ":" ";" parts ${case})
    list(GET parts 0 fixture)
    list(GET parts 1 reason)
    add_test(NAME language_budget_refuses_${fixture}
        COMMAND ${CMAKE_COMMAND} -DBUDGET=${language_budget_fixtures}/${fixture}.txt -DEXPECTED=invalid
            -DMUST_MATCH=${reason} -P ${PROJECT_SOURCE_DIR}/test/language_budget_test.cmake)
endforeach()
add_test(NAME language_budget_refuses_a_binding_language_without_described_call
    COMMAND ${CMAKE_COMMAND} -DBUDGET=${language_budget_fixtures}/without-described-call.txt -DEXPECTED=invalid
        -DMUST_MATCH=described-call.linux..is.missing -DLANGUAGE=typescript
        -DLANGUAGES=${PROJECT_SOURCE_DIR}/checks/languages.txt
        -P ${PROJECT_SOURCE_DIR}/test/language_budget_test.cmake)
add_test(NAME language_budget_accepts_a_language_exempt_from_binding_without_described_call
    COMMAND ${CMAKE_COMMAND} -DBUDGET=${language_budget_fixtures}/without-described-call.txt -DEXPECTED=valid
        -DLANGUAGE=c -DLANGUAGES=${PROJECT_SOURCE_DIR}/checks/languages.txt
        -P ${PROJECT_SOURCE_DIR}/test/language_budget_test.cmake)
foreach(language typescript rust)
    add_test(NAME language_budget_accepts_every_engine_row_of_${language}
        COMMAND ${CMAKE_COMMAND} -DBUDGET=${language_budget_fixtures}/engine-rows-of-${language}.txt -DEXPECTED=valid
            -DLANGUAGE=${language} -DLANGUAGES=${PROJECT_SOURCE_DIR}/checks/languages.txt
            -P ${PROJECT_SOURCE_DIR}/test/language_budget_test.cmake)
endforeach()
foreach(language typescript rust)
    add_test(NAME language_budget_accepts_every_tick_row_of_${language}
        COMMAND ${CMAKE_COMMAND} -DBUDGET=${language_budget_fixtures}/tick-rows-of-${language}.txt -DEXPECTED=valid
            -DLANGUAGE=${language} -DLANGUAGES=${PROJECT_SOURCE_DIR}/checks/languages.txt
            -P ${PROJECT_SOURCE_DIR}/test/language_budget_test.cmake)
endforeach()
add_test(NAME language_budget_refuses_a_tick_row_of_another_language
    COMMAND ${CMAKE_COMMAND} -DBUDGET=${language_budget_fixtures}/tick-row-of-another-language.txt -DEXPECTED=invalid
        -DMUST_MATCH=names.tick-methods,.a.row.typescript.s.file.does.not.carry -DLANGUAGE=typescript
        -DLANGUAGES=${PROJECT_SOURCE_DIR}/checks/languages.txt
        -P ${PROJECT_SOURCE_DIR}/test/language_budget_test.cmake)
add_test(NAME language_budget_refuses_an_engine_row_of_another_language
    COMMAND ${CMAKE_COMMAND} -DBUDGET=${language_budget_fixtures}/engine-row-of-another-language.txt -DEXPECTED=invalid
        -DMUST_MATCH=names.engine-serve,.a.row.typescript.s.file.does.not.carry -DLANGUAGE=typescript
        -DLANGUAGES=${PROJECT_SOURCE_DIR}/checks/languages.txt
        -P ${PROJECT_SOURCE_DIR}/test/language_budget_test.cmake)
add_test(NAME language_budget_accepts_a_gate_per_backend
    COMMAND ${CMAKE_COMMAND} -DBUDGET=${language_budget_fixtures}/backends.txt -DEXPECTED=valid
        -P ${PROJECT_SOURCE_DIR}/test/language_budget_test.cmake)
