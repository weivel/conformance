# Builds this library as its author does; proof/build.cmake says what it is given and what it leaves. On Windows nothing
# but Cargo's own folder is on the path, so no C compiler is; elsewhere rustc links through `cc` and compiles no C.
find_program(CARGO cargo)
if(NOT CARGO)
    message(FATAL_ERROR "cargo is needed to build ${SOURCE}")
endif()
set(built ${CMAKE_COMMAND} -E env CARGO_TARGET_DIR=${WORK})
if(WIN32)
    get_filename_component(cargo_folder ${CARGO} DIRECTORY)
    refuse_a_c_compiler(${cargo_folder})
    list(APPEND built PATH=${cargo_folder})
endif()
run(${built} ${CARGO} build --release --locked --offline WORKING_DIRECTORY ${SOURCE})
install_from(${WORK}/release words)
