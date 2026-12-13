# -DPROGRAM=<exe>
#
# Runs the program's `serve-engine` and its `call` mode at one endpoint at once, as two commands of one
# execute_process, which CMake starts together, and holds the caller to both rows and their repetitions.

string(RANDOM LENGTH 16 ALPHABET 0123456789abcdef unique)
string(RANDOM LENGTH 64 ALPHABET 0123456789abcdef secret)
set(ENV{WEIVEL_BENCHMARK_CROSS_PROCESS_SECRET} ${secret})
if(WIN32)
    set(endpoint "\\\\.\\pipe\\weivel-call-test-${unique}")
else()
    set(sockets /tmp/wc-${unique})
    file(MAKE_DIRECTORY ${sockets})
    file(CHMOD ${sockets} DIRECTORY_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
    set(endpoint ${sockets}/call)
endif()

execute_process(
    COMMAND ${PROGRAM} serve-engine ${endpoint}
    COMMAND ${PROGRAM} call ${endpoint}
    RESULTS_VARIABLE exits
    OUTPUT_VARIABLE output
    ERROR_VARIABLE errors
    TIMEOUT 110)
if(sockets)
    file(REMOVE_RECURSE ${sockets})
endif()

if(NOT exits STREQUAL "0;0")
    message(FATAL_ERROR "the server and the caller exited ${exits}\n${output}\n${errors}")
endif()
foreach(row call-round-trip-64 call-callback)
    if(NOT output MATCHES "\n${row} [0-9]+\n")
        message(FATAL_ERROR "the caller printed no ${row}\n${output}")
    endif()
    if(NOT output MATCHES "\nrepetitions ${row} [0-9]+ [0-9]+ [0-9]+ [0-9]+ [0-9]+\n")
        message(FATAL_ERROR "the caller printed no five repetitions of ${row}\n${output}")
    endif()
endforeach()
