# Builds this library as its author does; proof/build.cmake says what it is given and what it leaves. Zig is one pinned
# download, checked by its hash and unpacked beside the build, and nothing but its folder is on the path, so no C
# compiler is.
set(version 0.17.1)
set(Windows-x86_64 b03f477a1943673e02aca0f570e8030dffd536ce1f45cbc4d3326ec31159562e)
set(Linux-x86_64 3581863e3cbcfd0fce0efc682ce7e9e93da96668a977791d356a26d2a7e9b17a)
set(Linux-aarch64 a1546d5646eb184437918d6635ca6b762a0e889eac09cef720ee7a1ed3fe7795)
set(Darwin-x86_64 9af07b20319fbd0c92ee46ad23e81d6a782b1aaea2cfb8dcbff35f1d2c7ddbb7)
set(Darwin-aarch64 75f1bc7a1e9852f17ec9a0c1895f767c4ec56d46bc8a834920eece1d0359dd8d)

cmake_host_system_information(RESULT system QUERY OS_NAME)
cmake_host_system_information(RESULT processor QUERY OS_PLATFORM)
# A 32-bit CMake on Windows is told of a 32-bit machine, and the real one by this variable.
if(DEFINED ENV{PROCESSOR_ARCHITEW6432})
    set(processor $ENV{PROCESSOR_ARCHITEW6432})
endif()
string(REPLACE "macOS" "Darwin" system "${system}")
string(REGEX REPLACE "^(AMD64|x64)$" "x86_64" processor "${processor}")
string(REGEX REPLACE "^(ARM64|arm64)$" "aarch64" processor "${processor}")
set(hash "${${system}-${processor}}")
if(NOT hash)
    message(FATAL_ERROR "no Zig ${version} is pinned for ${system} on ${processor}")
endif()
string(REPLACE "Darwin" "macos" system_word "${system}")
string(TOLOWER "${system_word}" system_word)
set(name zig-${processor}-${system_word}-${version})
set(archive ${name}.tar.xz)
if(WIN32)
    set(archive ${name}.zip)
endif()

# The three builds of this folder run side by side, so one at a time looks for the download.
file(MAKE_DIRECTORY ${DOWNLOADS})
file(LOCK ${DOWNLOADS}/zig.lock GUARD PROCESS TIMEOUT 600)
if(NOT EXISTS ${DOWNLOADS}/${name}.unpacked)
    file(DOWNLOAD https://ziglang.org/download/${version}/${archive} ${DOWNLOADS}/${archive} EXPECTED_HASH SHA256=${hash}
        TLS_VERIFY ON)
    run(${CMAKE_COMMAND} -E tar xf ${archive} WORKING_DIRECTORY ${DOWNLOADS})
    file(TOUCH ${DOWNLOADS}/${name}.unpacked)
endif()
file(LOCK ${DOWNLOADS}/zig.lock RELEASE)

set(zig_folder ${DOWNLOADS}/${name})
refuse_a_c_compiler(${zig_folder})
run(${CMAKE_COMMAND} -E env PATH=${zig_folder} ZIG_GLOBAL_CACHE_DIR=${WORK}/cache ZIG_LOCAL_CACHE_DIR=${WORK}/local
    ${zig_folder}/zig build --prefix ${WORK}/built -Doptimize=ReleaseSafe -Dcpu=baseline WORKING_DIRECTORY ${SOURCE})
foreach(folder bin lib)
    install_from(${WORK}/built/${folder} words)
endforeach()
