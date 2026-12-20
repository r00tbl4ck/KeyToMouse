# CMake toolchain file for cross-compiling KeyToMouse from Linux with a
# MinGW-w64 toolchain (llvm-mingw or GCC mingw-w64).
#
#   cmake -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64-x86_64.cmake
#
# Set MINGW_ROOT (environment or -D) if the tools are not on PATH.
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

set(_triple x86_64-w64-mingw32)
if(NOT MINGW_ROOT AND DEFINED ENV{MINGW_ROOT})
    set(MINGW_ROOT $ENV{MINGW_ROOT})
endif()
set(_hints)
if(MINGW_ROOT)
    list(APPEND _hints ${MINGW_ROOT}/bin)
endif()

find_program(_cxx NAMES ${_triple}-clang++ ${_triple}-g++ HINTS ${_hints} REQUIRED)
find_program(_cc NAMES ${_triple}-clang ${_triple}-gcc HINTS ${_hints} REQUIRED)
find_program(_rc NAMES ${_triple}-windres llvm-windres HINTS ${_hints} REQUIRED)

set(CMAKE_C_COMPILER ${_cc})
set(CMAKE_CXX_COMPILER ${_cxx})
set(CMAKE_RC_COMPILER ${_rc})

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
