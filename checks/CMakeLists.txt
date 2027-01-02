add_library(checks_tree STATIC src/tree.c src/languages.c src/tool.c)
target_include_directories(checks_tree PUBLIC src)
conformance_strict_warnings(checks_tree)

foreach(check purity names parity layers core_gate)
    string(REPLACE "_" "-" program ${check})
    add_executable(weivel-${program} src/${check}.c)
    target_link_libraries(weivel-${program} PRIVATE checks_tree)
    conformance_strict_warnings(weivel-${program})
endforeach()
target_sources(weivel-core-gate PRIVATE src/core_rules.c src/core_sources.c src/core_header.c src/header_tokens.c)
if(MSVC)
    set(core_gate_msvc_style 1)
else()
    set(core_gate_msvc_style 0)
endif()
target_compile_definitions(weivel-core-gate PRIVATE
    CORE_GATE_C_COMPILER="${CMAKE_C_COMPILER}" CORE_GATE_MSVC_STYLE=${core_gate_msvc_style})
target_sources(weivel-names PRIVATE src/lockfile.c)
target_link_libraries(weivel-names PRIVATE weivel_standard)

set(checks_test_scenarios
    purity_rejects_a_typescript_file_in_a_c_repo
    purity_rejects_a_c_file_in_a_java_repo
    purity_rejects_a_generated_js_file_in_a_java_repo
    purity_accepts_a_clean_c_repo
    purity_accepts_a_clean_java_repo
    purity_accepts_a_clean_typescript_repo_and_rejects_a_stray_script
    purity_accepts_the_job_files_of_a_repository_and_nothing_beside_them
    purity_skips_build_output
    purity_skips_by_name_only_at_the_root
    purity_allows_the_docs_version_file_only_in_docs
    purity_refuses_an_empty_directory
    purity_rejects_editor_and_cache_directories
    purity_rejects_language_build_files_in_a_c_repo
    purity_refuses_an_unknown_role
    purity_accepts_a_c_layer_and_rejects_a_typescript_file_in_it
    purity_refuses_a_native_role_when_the_list_names_no_native_language
    purity_lets_any_language_stand_in_the_proof_folder_of_the_kit
    purity_rejects_a_rust_file_beside_the_proof_folder
    purity_rejects_another_language_directly_in_the_proof_folder
    purity_rejects_a_built_file_in_a_folder_of_the_proof
    purity_opens_no_proof_folder_in_another_role
    purity_accepts_a_text_of_contracts_in_every_role
    names_rejects_a_forbidden_name_in_a_c_layer
    names_rejects_a_header_and_prose_but_not_tool_state
    names_accepts_a_clean_tree
    names_skips_build_output_binary_files_and_the_words_file
    names_skips_by_name_only_at_the_root
    names_reads_text_beside_a_binary_file
    names_prints_each_skipped_binary_file
    names_reads_a_text_file_whose_first_nul_comes_late
    names_refuses_an_empty_directory
    names_refuses_an_empty_word_list
    names_rejects_a_forbidden_package_key_in_a_lockfile
    names_rejects_a_forbidden_origin_in_a_lockfile
    names_reads_no_funding_license_or_integrity_in_a_lockfile
    names_refuses_a_lockfile_it_cannot_read
    names_skips_a_copy_of_its_word_list
    names_reads_a_list_that_is_not_its_word_list
    parity_rejects_a_missing_module
    parity_rejects_a_module_not_on_the_list
    parity_accepts_every_module_with_or_without_the_optional_one
    parity_finds_java_modules_under_its_package_root
    parity_rejects_a_java_file_outside_its_package_root
    parity_refuses_a_source_base_that_does_not_hold_the_root
    parity_reads_no_java_file_beside_its_source_base
    parity_rejects_an_empty_directory_beside_the_package_root
    parity_rejects_an_empty_directory_beside_a_package_on_the_way
    parity_reads_the_modules_the_language_pins
    parity_refuses_a_repository_without_its_pinned_core
    parity_counts_a_module_present_only_under_the_second_java_root
    parity_rejects_a_java22_file_outside_its_package_root
    parity_rejects_a_stray_module_and_directory_under_the_second_java_root
    parity_refuses_source_roots_and_bases_that_do_not_pair
    parity_names_a_missing_source_root_and_its_line
    parity_rejects_a_java_source_outside_every_source_base
    purity_accepts_a_java_layer_with_its_test_plugins
    layers_reads_java_tests_and_no_test_plugin
    parity_rejects_an_empty_module_directory
    parity_refuses_an_empty_directory
    parity_refuses_an_empty_module_list
    parity_refuses_a_language_it_does_not_know
    parity_refuses_a_language_without_a_source_root
    parity_refuses_to_run_without_the_languages_file
    parity_rejects_a_loose_file_under_the_source_root
    parity_accepts_a_c_layer
    parity_rejects_a_c_layer_missing_a_module
    parity_rejects_a_loose_c_file_under_the_source_root
    parity_rejects_a_public_header_of_no_module
    parity_refuses_a_c_layer_without_its_public_headers
    parity_reads_no_header_root_a_language_does_not_name
    parity_reads_every_directory_under_the_header_root
    parity_refuses_a_header_root_holding_no_file
    parity_rejects_a_public_header_without_the_language_extension
    parity_refuses_a_header_root_whose_language_has_no_extension
    parity_counts_no_build_output_as_a_module_file
    parity_allows_the_rust_crate_root_and_no_other_loose_file
    parity_refuses_a_crate_root_missing_on_disk
    parity_refuses_a_crate_root_in_no_source_root
    purity_accepts_a_rust_layer_and_rejects_its_build_files_elsewhere
    layers_reads_rust_tests
    layers_demands_a_vector_under_any_directory_name
    layers_counts_no_build_output_under_the_test_root
    purity_rejects_a_file_named_only_by_a_pattern_suffix
    layers_reads_c_tests_and_no_build_script
    layers_accepts_a_suite_naming_every_vector
    layers_rejects_a_vector_no_test_names
    layers_sets_aside_a_directory_the_language_is_exempt_from
    layers_refuses_an_exemption_no_vector_lies_under
    languages_skips_a_comment_line
    layers_does_not_count_an_id_inside_a_longer_one
    layers_reads_only_the_test_root
    layers_ignores_a_vector_copied_under_the_test_root
    layers_refuses_a_language_it_does_not_know
    layers_refuses_a_language_without_a_test_root
    layers_refuses_a_directory_without_vectors
    layers_refuses_a_repository_without_its_test_root)

foreach(scenario IN LISTS checks_test_scenarios)
    add_test(NAME ${scenario}
        COMMAND ${CMAKE_COMMAND} -DSCENARIO=${scenario} -DWORK=${PROJECT_BINARY_DIR}/checks-work
            -DPURITY=$<TARGET_FILE:weivel-purity> -DNAMES=$<TARGET_FILE:weivel-names>
            -DPARITY=$<TARGET_FILE:weivel-parity> -DLAYERS=$<TARGET_FILE:weivel-layers>
            -DLANGUAGES=${CMAKE_CURRENT_SOURCE_DIR}/languages.txt -DWORDS=${CMAKE_CURRENT_SOURCE_DIR}/names.txt
            -DMODULES=${PROJECT_SOURCE_DIR}/siblings/core/MODULES
            -DOPAQUE=${PROJECT_SOURCE_DIR}/test/fixtures/opaque-bytes
            -P ${PROJECT_SOURCE_DIR}/test/checks_test.cmake)
endforeach()

add_test(NAME kit_is_pure
    COMMAND weivel-purity ${PROJECT_SOURCE_DIR} kit ${CMAKE_CURRENT_SOURCE_DIR}/languages.txt)
add_test(NAME kit_names_no_foreign_word
    COMMAND weivel-names ${PROJECT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/names.txt)
configure_file(names.txt ${PROJECT_BINARY_DIR}/pinned-kit/names.txt COPYONLY)
add_test(NAME kit_names_no_foreign_word_with_a_pinned_list
    COMMAND weivel-names ${PROJECT_SOURCE_DIR} ${PROJECT_BINARY_DIR}/pinned-kit/names.txt)
add_test(NAME names_list_holds_the_four_words
    COMMAND ${CMAKE_COMMAND} -DWORDS=${CMAKE_CURRENT_SOURCE_DIR}/names.txt
        -P ${PROJECT_SOURCE_DIR}/test/names_list_test.cmake)
add_test(NAME languages_list_holds_the_pinned_lines
    COMMAND ${CMAKE_COMMAND} -DLANGUAGES=${CMAKE_CURRENT_SOURCE_DIR}/languages.txt
        -P ${PROJECT_SOURCE_DIR}/test/languages_list_test.cmake)
add_test(NAME core_is_pure
    COMMAND weivel-purity ${PROJECT_SOURCE_DIR}/siblings/core core ${CMAKE_CURRENT_SOURCE_DIR}/languages.txt)

set(core_words ${CMAKE_CURRENT_SOURCE_DIR}/names.txt)
if(EXISTS ${PROJECT_SOURCE_DIR}/siblings/core/test/names.txt)
    set(core_words ${PROJECT_SOURCE_DIR}/siblings/core/test/names.txt)
endif()
add_test(NAME core_names_no_foreign_word
    COMMAND weivel-names ${PROJECT_SOURCE_DIR}/siblings/core ${core_words})

if(MSVC)
    set(core_gate_platform windows)
    set(core_gate_format msvc)
    get_filename_component(compiler_directory "${CMAKE_C_COMPILER}" DIRECTORY)
    get_filename_component(linker_directory "${CMAKE_LINKER}" DIRECTORY)
    find_program(CORE_GATE_DUMPBIN dumpbin HINTS "${compiler_directory}" "${linker_directory}" NO_DEFAULT_PATH)
    if(NOT CORE_GATE_DUMPBIN)
        message(FATAL_ERROR "dumpbin was found neither beside the compiler (${compiler_directory}) nor beside the "
            "linker (${linker_directory}), so the core gate cannot read a DLL's import table")
    endif()
    set(core_gate_tool "${CORE_GATE_DUMPBIN}")
else()
    if(APPLE)
        set(core_gate_platform macos)
        set(core_gate_format apple)
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        set(core_gate_platform linux)
        set(core_gate_format gnu)
    else()
        message(FATAL_ERROR "the core gate knows no import reader for ${CMAKE_SYSTEM_NAME} with ${CMAKE_C_COMPILER_ID}")
    endif()
    if(NOT CMAKE_NM)
        message(FATAL_ERROR "no nm found, so the core gate cannot read the core's imports")
    endif()
    set(core_gate_tool "${CMAKE_NM}")
    set(THREADS_PREFER_PTHREAD_FLAG ON)
    find_package(Threads REQUIRED)
endif()

set(core_gate_rules ${CMAKE_CURRENT_SOURCE_DIR}/core_gate.txt)
set(core_gate_fixtures ${PROJECT_SOURCE_DIR}/test/fixtures/core-gate)

add_library(core_gate_parser_provider SHARED ${core_gate_fixtures}/parser_provider.c)
conformance_strict_warnings(core_gate_parser_provider)

add_executable(core_gate_silent_tool ${core_gate_fixtures}/silent_tool.c)
conformance_strict_warnings(core_gate_silent_tool)

function(core_gate_fixture plant)
    foreach(kind SHARED STATIC)
        string(TOLOWER ${kind} suffix)
        set(target core_gate_${plant}_${suffix})
        add_library(${target} ${kind}
            ${core_gate_fixtures}/base.c ${core_gate_fixtures}/mutex.c ${core_gate_fixtures}/plant_${plant}.c)
        conformance_strict_warnings(${target})
        target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)
        if(NOT WIN32)
            target_link_libraries(${target} PRIVATE Threads::Threads)
        endif()
        if(plant STREQUAL "parser_import")
            target_link_libraries(${target} PRIVATE core_gate_parser_provider)
        endif()
    endforeach()
endfunction()

set(core_gate_scenarios
    accepts_a_clean_fixture:nothing
    refuses_getenv:getenv
    refuses_fopen:fopen
    refuses_time:time
    refuses_an_import_off_the_allow_list:qsort
    refuses_a_parser_it_imports:parser_import
    refuses_a_parser_inside_it:parser_inside
    refuses_a_lock_call_outside_the_mutex:lock_elsewhere
    says_where_lock_calls_cannot_be_attributed:lock_elsewhere
    clears_a_startup_clock_only_through_the_objects:nothing
    refuses_a_tool_that_reads_nothing:nothing
    refuses_a_tool_it_cannot_run:nothing
    reads_a_library_whose_path_holds_a_space_and_a_quote:nothing
    refuses_objects_the_library_was_not_built_from:nothing
    refuses_an_object_without_a_symbol_table:nothing
    source_scan_refuses_each_pattern:nothing
    source_scan_accepts_lookalikes_and_the_mutex_file:nothing
    source_scan_refuses_an_empty_tree:nothing
    source_scan_refuses_a_function_pointer_in_the_public_header:nothing
    source_scan_accepts_a_public_header_without_function_pointers:nothing
    source_scan_refuses_a_tree_without_its_public_header:nothing
    source_scan_refuses_a_header_its_preprocessor_rejects:nothing)
set(core_gate_scenarios_on_windows_only
    clears_a_startup_clock_only_through_the_objects refuses_an_object_without_a_symbol_table)
set(core_gate_scenarios_alike_everywhere
    refuses_a_tool_that_reads_nothing refuses_a_tool_it_cannot_run reads_a_library_whose_path_holds_a_space_and_a_quote
    source_scan_refuses_each_pattern source_scan_accepts_lookalikes_and_the_mutex_file
    source_scan_refuses_an_empty_tree source_scan_refuses_a_function_pointer_in_the_public_header
    source_scan_accepts_a_public_header_without_function_pointers source_scan_refuses_a_tree_without_its_public_header
    source_scan_refuses_a_header_its_preprocessor_rejects)

set(core_gate_plants "")
foreach(entry IN LISTS core_gate_scenarios)
    string(REPLACE ":" ";" parts ${entry})
    list(GET parts 1 plant)
    list(APPEND core_gate_plants ${plant})
endforeach()
list(REMOVE_DUPLICATES core_gate_plants)
foreach(plant IN LISTS core_gate_plants)
    core_gate_fixture(${plant})
endforeach()

add_library(core_gate_nothing_missing_an_object STATIC ${core_gate_fixtures}/base.c ${core_gate_fixtures}/mutex.c)
conformance_strict_warnings(core_gate_nothing_missing_an_object)
set(core_gate_opaque_objects none)
if(MSVC)
    add_library(core_gate_nothing_whole_program STATIC
        ${core_gate_fixtures}/base.c ${core_gate_fixtures}/mutex.c ${core_gate_fixtures}/plant_nothing.c)
    conformance_strict_warnings(core_gate_nothing_whole_program)
    target_compile_options(core_gate_nothing_whole_program PRIVATE /GL)
    set(core_gate_opaque_objects $<TARGET_FILE:core_gate_nothing_whole_program>)
endif()

foreach(entry IN LISTS core_gate_scenarios)
    string(REPLACE ":" ";" parts ${entry})
    list(GET parts 0 scenario)
    list(GET parts 1 plant)
    set(platforms linux macos windows)
    if(scenario IN_LIST core_gate_scenarios_on_windows_only)
        set(platforms windows)
    elseif(scenario IN_LIST core_gate_scenarios_alike_everywhere)
        set(platforms ${core_gate_platform})
    endif()
    foreach(platform IN LISTS platforms)
        set(name core_gate_${scenario}_on_${platform})
        if(scenario IN_LIST core_gate_scenarios_alike_everywhere)
            set(name core_gate_${scenario})
        endif()
        add_test(NAME ${name}
            COMMAND ${CMAKE_COMMAND} -DSCENARIO=${scenario} -DPLATFORM=${platform} -DCURRENT=${core_gate_platform}
                -DGATE=$<TARGET_FILE:weivel-core-gate> -DRULES=${core_gate_rules} -DFORMAT=${core_gate_format}
                -DTOOL=${core_gate_tool} -DSILENT=$<TARGET_FILE:core_gate_silent_tool>
                -DSHARED=$<TARGET_FILE:core_gate_${plant}_shared> -DOBJECTS=$<TARGET_FILE:core_gate_${plant}_static>
                -DWORK=${PROJECT_BINARY_DIR}/checks-work
                -DMISSING_AN_OBJECT=$<TARGET_FILE:core_gate_nothing_missing_an_object>
                -DOPAQUE_OBJECTS=${core_gate_opaque_objects} -DCORE_SHARED=$<TARGET_FILE:weivel_core_shared>
                -P ${PROJECT_SOURCE_DIR}/test/core_gate_test.cmake)
        set_tests_properties(${name} PROPERTIES SKIP_RETURN_CODE 77)
    endforeach()
endforeach()

add_test(NAME core_reads_nothing_of_the_world
    COMMAND weivel-core-gate ${core_gate_rules} ${core_gate_format} ${core_gate_tool}
        $<TARGET_FILE:weivel_core_shared> $<TARGET_FILE:weivel_core>)
add_test(NAME core_sources_read_nothing_of_the_world
    COMMAND weivel-core-gate --sources ${core_gate_rules} ${PROJECT_SOURCE_DIR}/siblings/core)
