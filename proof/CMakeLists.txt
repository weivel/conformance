# One small library written in several languages from one text, each built in its own folder by its own build, and judged
# by one program that never learns the language (docs/proof.md). PROOF_LANGUAGES names the folders to build.
set(PROOF_LANGUAGES "c" CACHE STRING "The folders of proof/ whose library is built and judged, `;` between them")

add_executable(proof_check check.c)
target_link_libraries(proof_check PRIVATE weivel_standard ${CMAKE_DL_LIBS})
conformance_strict_warnings(proof_check)
# A stranger's host is built as a release, which is where one that breaks C's aliasing rules goes wrong.
target_compile_options(proof_check PRIVATE $<$<NOT:$<C_COMPILER_ID:MSVC>>:-O3>)

add_test(NAME proof_header_says_the_text
    COMMAND ${CMAKE_COMMAND} -DDESCRIBE=$<TARGET_FILE:weivel-describe> -DHEADER=${CMAKE_CURRENT_SOURCE_DIR}/c/words.h
        -DTEXT=${CMAKE_CURRENT_SOURCE_DIR}/words.contracts -DWORK=${CMAKE_CURRENT_BINARY_DIR}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/header_check.cmake)

foreach(language IN LISTS PROOF_LANGUAGES)
    file(GLOB_RECURSE sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${language}/*)
    foreach(plant none members functions arguments age)
        set(name ${language}_${plant})
        set(folder ${CMAKE_CURRENT_BINARY_DIR}/${name})
        add_custom_command(OUTPUT ${folder}/finished/library.json
            COMMAND ${CMAKE_COMMAND} -DLANGUAGE=${language} -DPLANT=${plant} -DWORK=${folder}
                -DOUTPUT=${folder}/finished -DCORE_INCLUDE=${PROJECT_SOURCE_DIR}/siblings/core/include
                "-DC_FLAGS=${CMAKE_C_FLAGS}" -DC_PLATFORM=${CMAKE_GENERATOR_PLATFORM}
                -DDOWNLOADS=${CMAKE_CURRENT_BINARY_DIR}/downloads -P ${CMAKE_CURRENT_SOURCE_DIR}/build.cmake
            DEPENDS ${sources} words.contracts library.json build.cmake VERBATIM)
        list(APPEND finished ${folder}/finished/library.json)
        add_test(NAME proof_${name}
            COMMAND ${CMAKE_COMMAND} -DPLANT=${plant} -DFOLDER=${folder}/finished
                -DTEXT=${CMAKE_CURRENT_SOURCE_DIR}/words.contracts
                -DCALLS=${CMAKE_CURRENT_SOURCE_DIR}/words.calls -DLIBRARY=$<TARGET_FILE:weivel-library>
                -DCHECK=$<TARGET_FILE:proof_check> -P ${CMAKE_CURRENT_SOURCE_DIR}/judge.cmake)
        set_tests_properties(proof_${name} PROPERTIES TIMEOUT 60)
    endforeach()
endforeach()
add_custom_target(proof_libraries ALL DEPENDS ${finished})
