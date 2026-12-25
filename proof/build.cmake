# -DLANGUAGE=<a folder beside this file> -DPLANT=<none|members|functions> -DWORK=<scratch folder> -DOUTPUT=<folder>
# -DCORE_INCLUDE=<the core's include folder> [-DC_FLAGS=<flags>] [-DC_PLATFORM=<generator platform>] [-DDOWNLOADS=<folder>]
#
# Builds one author's library and leaves in OUTPUT what a user gets, the shared library with its library.json, and
# beside it in OUTPUT/layout the author's program that prints its layout. The folder's own build.cmake does the work.
# It is built from a copy, in which PLANT may put two members of one struct, or two functions of the table, in each
# other's place, as the folder's planted.cmake names them. Nothing here knows which language a folder holds.

cmake_minimum_required(VERSION 3.19)

function(run)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE code OUTPUT_VARIABLE printed ERROR_VARIABLE printed)
    if(NOT code STREQUAL "0")
        message(FATAL_ERROR "${ARGN}\nexited ${code}:\n${printed}")
    endif()
endfunction()

function(refuse_a_c_compiler folders)
    foreach(compiler cl clang clang-cl cc gcc tcc icx)
        unset(found CACHE)
        find_program(found ${compiler} PATHS ${folders} NO_DEFAULT_PATH)
        if(found)
            message(FATAL_ERROR "${found} is a C compiler, and this build must show it needs none")
        endif()
    endforeach()
endfunction()

# Moves the library `name` and the program `<name>_layout` a build left in `folder` to OUTPUT.
function(install_from folder name)
    foreach(library ${name}.dll lib${name}.so lib${name}.dylib)
        if(EXISTS ${folder}/${library})
            file(COPY ${folder}/${library} DESTINATION ${OUTPUT})
        endif()
    endforeach()
    foreach(program ${name}_layout ${name}_layout.exe)
        if(EXISTS ${folder}/${program})
            file(COPY ${folder}/${program} DESTINATION ${OUTPUT})
        endif()
    endforeach()
endfunction()

function(plant_a_fault)
    include(${SOURCE}/planted.cmake)
    set(file ${SOURCE}/${${PLANT}_file})
    file(READ ${file} text)
    string(REPLACE "\r" "" text "${text}")
    string(FIND "${text}" "${${PLANT}_right}" found)
    string(FIND "${text}" "${${PLANT}_right}" last REVERSE)
    if(found EQUAL -1 OR NOT found EQUAL last)
        message(FATAL_ERROR "${file} does not hold once:\n${${PLANT}_right}")
    endif()
    string(REPLACE "${${PLANT}_right}" "${${PLANT}_wrong}" text "${text}")
    file(WRITE ${file} "${text}")
endfunction()

file(REMOVE_RECURSE ${OUTPUT} ${WORK}/copy)
file(MAKE_DIRECTORY ${OUTPUT})
set(SOURCE ${WORK}/copy/${LANGUAGE})
file(COPY ${CMAKE_CURRENT_LIST_DIR}/${LANGUAGE} ${CMAKE_CURRENT_LIST_DIR}/words.contracts DESTINATION ${WORK}/copy)
if(NOT PLANT STREQUAL "none")
    plant_a_fault()
endif()
set(WORK ${WORK}/build)
include(${SOURCE}/build.cmake)

file(COPY ${CMAKE_CURRENT_LIST_DIR}/library.json DESTINATION ${OUTPUT})
file(GLOB layouts ${OUTPUT}/words_layout*)
file(COPY ${layouts} DESTINATION ${OUTPUT}/layout)
file(REMOVE ${layouts})
