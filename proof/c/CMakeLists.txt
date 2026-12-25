cmake_minimum_required(VERSION 3.15)
project(words C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_EXTENSIONS OFF)
set(text ${CMAKE_CURRENT_SOURCE_DIR}/../words.contracts)

add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/words_text.c
    COMMAND ${CMAKE_COMMAND} -DTEXT=${text} -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/words_text.c
        -P ${CMAKE_CURRENT_SOURCE_DIR}/embed.cmake
    DEPENDS ${text} embed.cmake VERBATIM)
add_library(words SHARED words.c ${CMAKE_CURRENT_BINARY_DIR}/words_text.c)
set_target_properties(words PROPERTIES C_VISIBILITY_PRESET hidden)
add_executable(words_layout layout.c)
foreach(target words words_layout)
    target_include_directories(${target} PRIVATE ${WEIVEL_CORE_INCLUDE})
endforeach()
install(TARGETS words words_layout RUNTIME DESTINATION . LIBRARY DESTINATION .)
