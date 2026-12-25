# -DPLANT=<none|members|functions|arguments|age> -DFOLDER=<what build.cmake left> -DTEXT=<words.contracts>
# -DCALLS=<words.calls> -DLIBRARY=<weivel-library> -DCHECK=<proof_check>
#
# Judges a finished library by the three things an author has, in their order: `weivel-library check`, the layout test
# and `weivel-library call`, which runs words.calls for a caller of today, an older and a newer one. Then a program that
# stands where a stranger's host does binds the library with the standard's public functions alone.
#
# A library without a fault passes all. Two members in each other's place are found by the layout test and not before;
# two functions of one shape in each other's place, or two arguments of one kind in the text, by the calls alone. A text
# of an earlier build than the table is found by the check, and refused by the stranger's host as well, which would crash
# otherwise. What finds a fault must say so: a program that crashed has found nothing.

cmake_minimum_required(VERSION 3.15)

set(first_to_find_members layout)
set(first_to_find_functions calls)
set(first_to_find_arguments calls)
set(first_to_find_age check)
set(finding_of_members "member words_refusal detail")
set(finding_of_functions "example.words begins: `answer` is 0, and 1 was expected")
set(finding_of_arguments "example.words begins: `answer` is 0, and 1 was expected")
set(finding_of_age "size")

function(judge step code words)
    if(PLANT STREQUAL "none" OR NOT step STREQUAL first_to_find_${PLANT})
        if(NOT code STREQUAL "0")
            message(FATAL_ERROR "${step} refused the library: ${words}")
        endif()
        return()
    endif()
    if(code STREQUAL "0")
        message(FATAL_ERROR "${step} did not find the fault of the ${PLANT}")
    endif()
    string(FIND "${words}" "${finding_of_${PLANT}}" said)
    if(NOT code MATCHES "^(1|TRUE)$" OR said EQUAL -1)
        message(FATAL_ERROR "${step} ended with ${code} and named no fault of the ${PLANT}: ${words}")
    endif()
    message(STATUS "${step} found the fault of the ${PLANT}: ${words}")
    set(is_found 1 PARENT_SCOPE)
endfunction()

# Every line the author's compiler gives must stand in the text's layout and the other way round, kinds and first
# shapes aside, which the text alone knows, and the numbers of enums, which the calls compare by their names.
function(compare_layouts code_out words_out)
    file(GLOB program ${FOLDER}/layout/words_layout*)
    execute_process(COMMAND ${program} RESULT_VARIABLE code OUTPUT_VARIABLE authors ERROR_VARIABLE errors)
    if(NOT code STREQUAL "0")
        message(FATAL_ERROR "${program} exited ${code}: ${errors}")
    endif()
    execute_process(COMMAND ${LIBRARY} layout ${TEXT} OUTPUT_VARIABLE texts)
    string(REGEX REPLACE "(^|\n)(contract|definition|entry) [^\n]*" "" texts "${texts}")
    string(REGEX REPLACE "struct ([a-z_]+) ([0-9]+) [0-9]+" "struct \\1 \\2" texts "${texts}")
    string(REGEX REPLACE "member ([a-z_]+ [a-z_]+) [a-z0-9-]+" "member \\1" texts "${texts}")
    set(differences "")
    foreach(side authors texts)
        string(REPLACE "\r" "" ${side} "${${side}}")
        string(STRIP "${${side}}" ${side})
        string(REPLACE "\n" ";" ${side} "${${side}}")
    endforeach()
    foreach(line IN LISTS authors)
        if(NOT line IN_LIST texts)
            string(APPEND differences "the author's `${line}`; ")
        endif()
    endforeach()
    foreach(line IN LISTS texts)
        if(NOT line IN_LIST authors)
            string(APPEND differences "the text's `${line}`; ")
        endif()
    endforeach()
    string(COMPARE NOTEQUAL "${differences}" "" differ)
    set(${code_out} ${differ} PARENT_SCOPE)
    set(${words_out} "${differences}" PARENT_SCOPE)
endfunction()

function(call_everything code_out words_out)
    set(all "")
    set(worst 0)
    foreach(caller "" "--caller;older" "--caller;newer")
        execute_process(COMMAND ${LIBRARY} call ${caller} ${FOLDER}/library.json ${CALLS} RESULT_VARIABLE code
            OUTPUT_VARIABLE printed ERROR_VARIABLE printed)
        string(APPEND all "${printed}")
        if(NOT code STREQUAL "0")
            set(worst "${code}")
        endif()
    endforeach()
    set(${code_out} "${worst}" PARENT_SCOPE)
    set(${words_out} "${all}" PARENT_SCOPE)
endfunction()

function(bind_as_a_stranger code_out words_out)
    file(GLOB library ${FOLDER}/*words.*)
    execute_process(COMMAND ${CHECK} ${FOLDER}/library.json ${library} RESULT_VARIABLE code OUTPUT_VARIABLE printed
        ERROR_VARIABLE printed)
    set(${code_out} "${code}" PARENT_SCOPE)
    set(${words_out} "${printed}" PARENT_SCOPE)
endfunction()

set(is_found 0)
execute_process(COMMAND ${LIBRARY} check ${FOLDER}/library.json RESULT_VARIABLE code OUTPUT_VARIABLE printed
    ERROR_VARIABLE printed)
judge(check "${code}" "${printed}")
if(NOT is_found)
    compare_layouts(code printed)
    judge(layout "${code}" "${printed}")
endif()
if(NOT is_found)
    call_everything(code printed)
    judge(calls "${code}" "${printed}")
endif()
if(NOT is_found OR PLANT STREQUAL "age")
    bind_as_a_stranger(code printed)
    set(first_to_find_age host)
    judge(host "${code}" "${printed}")
endif()
