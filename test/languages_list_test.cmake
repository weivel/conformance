# -DLANGUAGES=<file>. The list decides what every role may hold (the `c` lines what the native roles allow, the other
# languages' build files what they refuse), so a kit commit that changes it must change this pin, where it is seen.

set(expected
    "c extension .c"
    "c extension .h"
    "c name CMakeLists.txt"
    "c pattern *.cmake"
    "c pattern *.h.in"
    "c source-root src"
    "c test-root test"
    "c header-root include/weivel/c"
    "c layer-exempt description/binding"
    "c layer-exempt host/contract"
    "java extension .java"
    "java name build.gradle"
    "java name settings.gradle"
    "java name gradle.properties"
    "java name gradlew"
    "java name gradlew.bat"
    "java prefix gradle/wrapper/"
    "java source-root src/main/java/com/weivel"
    "java source-base src/main/java"
    "java source-root src/main/java22/com/weivel"
    "java source-base src/main/java22"
    "java test-root src/test/java"
    "java layer-exempt host"
    "rust extension .rs"
    "rust name Cargo.toml"
    "rust name Cargo.lock"
    "rust name rust-toolchain.toml"
    "rust source-root src"
    "rust crate-root src/lib.rs"
    "rust test-root tests"
    "rust layer-exempt host/wire"
    "typescript extension .ts"
    "typescript name package.json"
    "typescript name package-lock.json"
    "typescript pattern tsconfig*.json"
    "typescript source-root src"
    "typescript test-root test"
    "typescript layer-exempt host/wire")

file(STRINGS "${LANGUAGES}" lines)
set(found "")
foreach(line IN LISTS lines)
    string(STRIP "${line}" trimmed)
    if(NOT trimmed STREQUAL "" AND NOT trimmed MATCHES "^#")
        list(APPEND found "${trimmed}")
    endif()
endforeach()

foreach(line IN LISTS found)
    list(FIND expected "${line}" at)
    if(at EQUAL -1)
        message(SEND_ERROR "${LANGUAGES} holds the unpinned line '${line}'")
    endif()
endforeach()
foreach(line IN LISTS expected)
    list(FIND found "${line}" at)
    if(at EQUAL -1)
        message(SEND_ERROR "${LANGUAGES} lacks the pinned line '${line}'")
    endif()
endforeach()
if(NOT found STREQUAL expected)
    message(FATAL_ERROR "${LANGUAGES} does not hold exactly the pinned lines, in their order")
endif()
list(LENGTH found count)
message(STATUS "${LANGUAGES} holds exactly the ${count} pinned lines")
