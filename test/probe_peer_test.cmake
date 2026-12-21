# -DPROGRAM=<cross-process exe> -DCALLER=<probe_peer_test exe>
#
# Runs the program's `serve-probe` and the caller at one endpoint at once, the peer's stdout piped into the caller,
# which calls every operation of the probe and holds what the peer printed to each call and release it made.

string(RANDOM LENGTH 16 ALPHABET 0123456789abcdef unique)
string(RANDOM LENGTH 64 ALPHABET 0123456789abcdef secret)
set(ENV{WEIVEL_BENCHMARK_CROSS_PROCESS_SECRET} ${secret})
if(WIN32)
    set(endpoint "\\\\.\\pipe\\weivel-probe-peer-${unique}")
else()
    set(sockets /tmp/wp-${unique})
    file(MAKE_DIRECTORY ${sockets})
    file(CHMOD ${sockets} DIRECTORY_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
    set(endpoint ${sockets}/peer)
endif()

execute_process(
    COMMAND ${PROGRAM} serve-probe ${endpoint}
    COMMAND ${CALLER} ${endpoint}
    RESULTS_VARIABLE exits
    OUTPUT_VARIABLE output
    ERROR_VARIABLE errors
    TIMEOUT 110)
if(sockets)
    file(REMOVE_RECURSE ${sockets})
endif()

if(NOT exits STREQUAL "0;0")
    message(FATAL_ERROR "the peer and the caller exited ${exits}\n${output}\n${errors}")
endif()
if(NOT output MATCHES "the peer served every operation and printed every call and release")
    message(FATAL_ERROR "the caller did not report every call and release heard\n${output}")
endif()
