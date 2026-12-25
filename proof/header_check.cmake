# -DDESCRIBE=<weivel-describe> -DHEADER=<c/words.h> -DTEXT=<words.contracts> -DWORK=<scratch folder>
#
# The header an author in C keeps and the text every author carries say the same.
set(made ${WORK}/words-from-the-header.txt)
execute_process(COMMAND ${DESCRIBE} --text ${made} --contract example.words --definition words_table
    --answered-by words_table_of --refusal words_refusal ${HEADER} RESULT_VARIABLE code ERROR_VARIABLE errors)
if(NOT code STREQUAL "0")
    message(FATAL_ERROR "weivel-describe exited ${code}: ${errors}")
endif()
file(READ ${made} from_header)
file(READ ${TEXT} text)
foreach(side from_header text)
    string(REPLACE "\r" "" ${side} "${${side}}")
endforeach()
if(NOT from_header STREQUAL text)
    message(FATAL_ERROR "the header says another contract than words.contracts:\n${from_header}")
endif()
