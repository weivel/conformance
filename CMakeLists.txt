cmake_minimum_required(VERSION 3.15)
project(weivel_conformance C)

# What users build is a release, and an optimizing compiler finds what a debug build hides.
if(NOT CMAKE_BUILD_TYPE AND CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/bin)

if(NOT EXISTS ${PROJECT_SOURCE_DIR}/siblings/core/CMakeLists.txt)
    message(FATAL_ERROR "siblings/core is missing: link or clone the core checkout there "
        "(for example a directory junction or symlink named siblings/core pointing at the core repository)")
endif()

if(NOT EXISTS ${PROJECT_SOURCE_DIR}/siblings/standard/CMakeLists.txt)
    message(FATAL_ERROR "siblings/standard is missing: link or clone the standard checkout there "
        "(for example a directory junction or symlink named siblings/standard pointing at the standard repository)")
endif()

if(NOT EXISTS ${PROJECT_SOURCE_DIR}/siblings/libffi/include/ffi.h.in)
    message(FATAL_ERROR "siblings/libffi is missing: clone the libffi commit repo.json pins there, the one the "
        "standard pins, which the standard builds its wire engine with")
endif()
set(LIBFFI_SOURCE_DIR ${PROJECT_SOURCE_DIR}/siblings/libffi CACHE PATH "The libffi checkout the standard builds from")

function(conformance_strict_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /WX /utf-8)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
endfunction()

add_subdirectory(siblings/core core)
add_subdirectory(siblings/standard standard)
add_subdirectory(runner)

enable_testing()

function(conformance_test name)
    add_executable(${name} test/${name}.c)
    target_link_libraries(${name} PRIVATE ${ARGN})
    target_include_directories(${name} PRIVATE test)
    conformance_strict_warnings(${name})
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES TIMEOUT 60)
endfunction()

conformance_test(adapters_test conformance_runner)
conformance_test(answer_test conformance_runner)
conformance_test(match_test conformance_runner)
conformance_test(runner_test conformance_runner)
conformance_test(corpus_test conformance_runner)
target_compile_definitions(corpus_test PRIVATE
    KIT_VECTORS_DIR="${PROJECT_SOURCE_DIR}/vectors"
    KIT_FIXTURES_DIR="${PROJECT_SOURCE_DIR}/test/fixtures")

add_subdirectory(test/stub-host stub-host)
set(stub_host_work ${PROJECT_BINARY_DIR}/stub-host-work)
file(MAKE_DIRECTORY ${stub_host_work})
conformance_test(stub_host_test stub_host_objects)
target_compile_definitions(stub_host_test PRIVATE
    _CRT_SECURE_NO_WARNINGS
    STUB_HOST_WORK_DIR="${stub_host_work}")
foreach(declaration library library-serves-no-scope library-serves-the-scope library-declares-log library-declares-events library-declares-a-host-only-service
        library-declares-a-contract library-publishes-the-relay library-publishes-two-relays)
    add_test(NAME stub_host_is_what_${declaration}_says
        COMMAND weivel-library check ${PROJECT_BINARY_DIR}/stub-host/declarations/${declaration}.json $<TARGET_FILE:stub-host>)
endforeach()
# A program withholds that id whatever is served under it, so a log is, which is no copy of the standard's events.
set_tests_properties(stub_host_is_what_library-declares-events_says PROPERTIES
    PASS_REGULAR_EXPRESSION "copy of `weivel.events` is not what the standard describes")

add_test(NAME runner_names_an_unknown_op
    COMMAND weivel-conformance run ${PROJECT_SOURCE_DIR}/test/fixtures/unknown-op)
set_tests_properties(runner_names_an_unknown_op PROPERTIES
    PASS_REGULAR_EXPRESSION "unknown op 'reticulate'")

add_test(NAME core_sits_its_vectors
    COMMAND weivel-conformance run ${PROJECT_SOURCE_DIR}/vectors/core)
set_tests_properties(core_sits_its_vectors PROPERTIES TIMEOUT 300)

add_test(NAME standard_sits_its_vectors
    COMMAND weivel-conformance run ${PROJECT_SOURCE_DIR}/vectors/standard)
set_tests_properties(standard_sits_its_vectors PROPERTIES TIMEOUT 300)

add_subdirectory(checks)
add_subdirectory(benchmarks)
add_subdirectory(proof)
