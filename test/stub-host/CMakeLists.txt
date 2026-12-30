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
    answers.c echo_description.c host.c lock.c record.c run_file.c scope.c values.c)
target_link_libraries(stub_host_objects PUBLIC weivel_standard)
target_include_directories(stub_host_objects PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(stub_host_objects PUBLIC STUB_HOST_BUILDING PRIVATE _CRT_SECURE_NO_WARNINGS)
set_target_properties(stub_host_objects PROPERTIES POSITION_INDEPENDENT_CODE ON C_VISIBILITY_PRESET hidden)
conformance_strict_warnings(stub_host_objects)
if(NOT WIN32)
    find_package(Threads REQUIRED)
    target_link_libraries(stub_host_objects PUBLIC Threads::Threads m)
endif()

set(standard_headers ${weivel_standard_SOURCE_DIR}/include/weivel)
set(standard_text ${weivel_standard_SOURCE_DIR}/contracts/recorded.contracts)

# The text of `weivel.host` takes its revision from the standard's header, and so do the declarations naming it. All of
# them stand in declarations/ of this project's build directory, where a suite reads them.
file(STRINGS ${standard_headers}/host.h WEIVEL_HOST_REVISION REGEX "@revision [0-9]+")
string(REGEX REPLACE ".*@revision ([0-9]+).*" "\\1" WEIVEL_HOST_REVISION "${WEIVEL_HOST_REVISION}")
if(NOT WEIVEL_HOST_REVISION MATCHES "^[0-9]+$")
    message(FATAL_ERROR "${standard_headers}/host.h states no @revision")
endif()
file(GLOB declarations CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.json)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${standard_headers}/host.h ${declarations})
foreach(declaration ${declarations})
    get_filename_component(name ${declaration} NAME)
    file(READ ${declaration} stated)
    string(REPLACE "\"@WEIVEL_HOST_REVISION@\"" "${WEIVEL_HOST_REVISION}" stated "${stated}")
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/declarations/${name} "${stated}")
endforeach()

# Each declaration beside this file names a text of its own, since a declaration and its text say the same.
set(serving_the_host DEFINITION weivel_standard_host ANSWERED_BY stub_host_definition
    HEADERS ${standard_headers}/services.h ${standard_headers}/scope.h ${standard_headers}/host.h
    TEXT_OF ${standard_text})
set(serving_the_scope DEFINITION weivel_standard_scopes ANSWERED_BY stub_host_scopes_definition
    HEADERS ${standard_headers}/services.h ${standard_headers}/scope.h
    TEXT_OF ${standard_text})
weivel_contract(stub_host_objects weivel.host ${serving_the_host})
weivel_contract(stub_host_objects weivel.scope ${serving_the_scope})
weivel_contract(stub_host_objects stub-host.echo DEFINITION stub_host_echo MADE_AT_RUN_TIME
    HEADERS ${standard_headers}/services.h stub_host_echo.h)
weivel_carry_contracts(stub_host_objects FUNCTION stub_host_contracts EXPORT STUB_HOST_API INCLUDE stub_host.h)

add_library(stub-host SHARED)
target_link_libraries(stub-host PRIVATE stub_host_objects)
if(UNIX AND NOT APPLE)
    target_link_options(stub-host PRIVATE LINKER:--exclude-libs,ALL)
endif()

# stub_host_text(<name> <id> <weivel_contract's arguments after the id>...) begins the text stub_host_<name>_contracts.
function(stub_host_text name)
    set(target stub_host_${name}_text)
    if(NOT TARGET ${target})
        add_library(${target} OBJECT)
        target_include_directories(${target} PRIVATE $<TARGET_PROPERTY:weivel_standard,INTERFACE_INCLUDE_DIRECTORIES>)
        target_compile_definitions(${target} PRIVATE STUB_HOST_BUILDING)
        set_target_properties(${target} PROPERTIES POSITION_INDEPENDENT_CODE ON C_VISIBILITY_PRESET hidden)
        target_sources(stub-host PRIVATE $<TARGET_OBJECTS:${target}>)
    endif()
    weivel_contract(${target} ${ARGN})
endfunction()

function(stub_host_text_ends name)
    weivel_carry_contracts(stub_host_${name}_text FUNCTION stub_host_${name}_contracts
        EXPORT STUB_HOST_API INCLUDE stub_host.h)
endfunction()

stub_host_text(unscoped weivel.host ${serving_the_host})
stub_host_text_ends(unscoped)
stub_host_text(scope weivel.scope ${serving_the_scope})
stub_host_text_ends(scope)
set(serving_the_log DEFINITION weivel_standard_log ANSWERED_BY stub_host_log_definition
    HEADERS ${standard_headers}/services.h)
stub_host_text(log weivel.log ${serving_the_log})
stub_host_text_ends(log)
stub_host_text(events weivel.events ${serving_the_log})
stub_host_text_ends(events)
stub_host_text(private stub-host.log ${serving_the_log})
stub_host_text_ends(private)
stub_host_text(tally stub-host.log ${serving_the_log})
stub_host_text(tally stub-host.tally DEFINITION stub_host_tally PROVIDED_BY_PLUGINS
    HEADERS ${standard_headers}/services.h stub_host_tally.h)
stub_host_text_ends(tally)
stub_host_text(relay stub-host.relay DEFINITION stub_host_relay PROVIDED_BY_PLUGINS
    HEADERS ${standard_headers}/services.h stub_host_relay.h)
stub_host_text_ends(relay)
foreach(id stub-host.relay stub-host.relay-also)
    stub_host_text(relays ${id} DEFINITION stub_host_relay PROVIDED_BY_PLUGINS
        HEADERS ${standard_headers}/services.h stub_host_relay.h)
endforeach()
stub_host_text_ends(relays)
