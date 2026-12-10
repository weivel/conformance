cmake_minimum_required(VERSION 3.15)
project(weivel_conformance_stub_host C)

# Configured on its own, the stub host builds against a standard checkout, as a language's suite builds it.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(CMAKE_C_STANDARD 11)
    set(CMAKE_C_STANDARD_REQUIRED ON)
    set(CMAKE_C_EXTENSIONS OFF)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/bin)
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/bin)
    set(WEIVEL_STANDARD_SOURCE_DIR "" CACHE PATH "The standard checkout the stub host builds against")
    if(NOT EXISTS ${WEIVEL_STANDARD_SOURCE_DIR}/CMakeLists.txt)
        message(FATAL_ERROR "pass -DWEIVEL_STANDARD_SOURCE_DIR=<standard checkout> and "
            "-DWEIVEL_CORE_SOURCE_DIR=<core checkout>")
    endif()
    add_subdirectory(${WEIVEL_STANDARD_SOURCE_DIR} standard)
    function(conformance_strict_warnings target)
        if(MSVC)
            target_compile_options(${target} PRIVATE /W4 /WX /utf-8)
        else()
            target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Werror)
        endif()
    endfunction()
endif()

add_library(stub_host_objects OBJECT
    answers.c host.c lock.c record.c run_file.c scope.c values.c)
target_link_libraries(stub_host_objects PUBLIC weivel_standard)
target_include_directories(stub_host_objects PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(stub_host_objects PUBLIC STUB_HOST_BUILDING PRIVATE _CRT_SECURE_NO_WARNINGS)
set_target_properties(stub_host_objects PROPERTIES POSITION_INDEPENDENT_CODE ON C_VISIBILITY_PRESET hidden)
conformance_strict_warnings(stub_host_objects)
if(NOT WIN32)
    find_package(Threads REQUIRED)
    target_link_libraries(stub_host_objects PUBLIC Threads::Threads m)
endif()

weivel_describe(stub_host_objects
    HEADERS ${weivel_standard_SOURCE_DIR}/include/weivel/services.h stub_host_echo.h
    PREFIX stub_host_described_echo_
    SERVICE stub_host_echo SYMBOL stub_host_echo_description)

add_library(stub-host SHARED)
target_link_libraries(stub-host PRIVATE stub_host_objects)
set(stub_host_standard_headers ${weivel_standard_SOURCE_DIR}/include/weivel)
weivel_describe(stub-host
    HEADERS ${stub_host_standard_headers}/services.h ${stub_host_standard_headers}/scope.h
        ${stub_host_standard_headers}/host.h ${stub_host_standard_headers}/descriptions.h stub_host.h
    PREFIX stub_host_served_
    EXPORT STUB_HOST_API
    SERVICE weivel_standard_host SYMBOL stub_host_description ANSWERED_BY stub_host_definition
    SERVICE weivel_standard_scopes SYMBOL stub_host_scopes_description ANSWERED_BY stub_host_scopes_definition
    DESCRIBED_ELSEWHERE weivel_standard_config weivel_standard_secrets weivel_standard_paths weivel_standard_log)
weivel_describe(stub-host
    HEADERS ${stub_host_standard_headers}/services.h stub_host.h
    PREFIX stub_host_served_log_
    EXPORT STUB_HOST_API
    SERVICE weivel_standard_log SYMBOL stub_host_log_description ANSWERED_BY stub_host_log_definition)
weivel_describe(stub-host
    HEADERS ${stub_host_standard_headers}/services.h stub_host_tally.h
    PREFIX stub_host_described_
    EXPORT STUB_HOST_API
    SERVICE stub_host_tally SYMBOL stub_host_tally_description)
weivel_describe(stub-host
    HEADERS ${stub_host_standard_headers}/services.h stub_host_relay.h
    PREFIX stub_host_described_relay_
    EXPORT STUB_HOST_API
    SERVICE stub_host_relay SYMBOL stub_host_relay_description)
