# Builds this library as its author does; proof/build.cmake says what it is given and what it leaves.
set(configured -DCMAKE_BUILD_TYPE=Release -DWEIVEL_CORE_INCLUDE=${CORE_INCLUDE} -DCMAKE_INSTALL_PREFIX=${OUTPUT}
    -DCMAKE_C_FLAGS=${C_FLAGS})
if(C_PLATFORM)
    list(APPEND configured -A ${C_PLATFORM})
endif()
run(${CMAKE_COMMAND} -S ${SOURCE} -B ${WORK} ${configured})
run(${CMAKE_COMMAND} --build ${WORK} --config Release)
run(${CMAKE_COMMAND} --build ${WORK} --config Release --target install)
