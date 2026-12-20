cmake_minimum_required(VERSION 3.16)

if(WIN32 OR CMAKE_SYSTEM_NAME STREQUAL "Windows")
    project(KeyToMouse VERSION 1.0.0 LANGUAGES CXX RC)
else()
    # On non-Windows hosts only the platform-independent core and its unit
    # tests can be built (useful for CI); the application itself needs Win32.
    project(KeyToMouse VERSION 1.0.0 LANGUAGES CXX)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(KTM_BUILD_TESTS "Build unit and integration tests" ON)

# Static MSVC runtime: the .exe has no dependency on VC++ redistributables.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# --------------------------------------------------------------------------
# Platform-independent core
# --------------------------------------------------------------------------
add_library(ktm_core STATIC
    src/remap_engine.cpp
    src/key_names.cpp
    src/json.cpp
    src/config.cpp
)
target_include_directories(ktm_core PUBLIC src)

if(MSVC)
    target_compile_options(ktm_core PRIVATE /W4 /utf-8 /permissive-)
else()
    target_compile_options(ktm_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# --------------------------------------------------------------------------
# Windows application
# --------------------------------------------------------------------------
if(WIN32 OR CMAKE_SYSTEM_NAME STREQUAL "Windows")
    add_executable(KeyToMouse WIN32
        src/main.cpp
        src/app.cpp
        src/gui.cpp
        src/keyboard_hook.cpp
        src/mouse_simulator.cpp
        src/config_manager.cpp
        src/startup_manager.cpp
        src/tray_manager.cpp
        src/win_util.cpp
        resources/app.rc
    )
    target_link_libraries(KeyToMouse PRIVATE
        ktm_core
        user32 gdi32 shell32 comctl32 advapi32 dwmapi gdiplus wtsapi32 ole32 uxtheme
    )
    target_compile_definitions(KeyToMouse PRIVATE
        UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN
        _WIN32_WINNT=0x0A00 WINVER=0x0A00 NTDDI_VERSION=0x0A000006
    )

    if(MSVC)
        target_compile_options(KeyToMouse PRIVATE /W4 /utf-8 /permissive- /GS /guard:cf)
        # The manifest is embedded through app.rc.
        target_link_options(KeyToMouse PRIVATE /MANIFEST:NO /GUARD:CF /DYNAMICBASE /NXCOMPAT
                                               $<$<CONFIG:Release>:/OPT:REF /OPT:ICF>)
    else()
        target_compile_options(KeyToMouse PRIVATE -Wall -Wextra -municode)
        target_link_options(KeyToMouse PRIVATE -municode -static -static-libgcc -static-libstdc++
                                               $<$<CONFIG:Release>:-s>)
    endif()

    set_target_properties(KeyToMouse PROPERTIES OUTPUT_NAME "KeyToMouse")
endif()

# --------------------------------------------------------------------------
# Tests
# --------------------------------------------------------------------------
if(KTM_BUILD_TESTS)
    enable_testing()

    add_executable(unit_tests tests/unit_tests.cpp)
    target_link_libraries(unit_tests PRIVATE ktm_core)
    if(MINGW)
        target_link_options(unit_tests PRIVATE -static -static-libgcc -static-libstdc++)
    endif()
    add_test(NAME unit_tests COMMAND unit_tests)

    if(WIN32 OR CMAKE_SYSTEM_NAME STREQUAL "Windows")
        add_executable(integration_test tests/integration_test.cpp)
        target_compile_definitions(integration_test PRIVATE UNICODE _UNICODE)
        target_link_libraries(integration_test PRIVATE user32 advapi32)
        if(MSVC)
            target_compile_options(integration_test PRIVATE /W4 /utf-8)
        else()
            target_compile_options(integration_test PRIVATE -municode)
            target_link_options(integration_test PRIVATE -municode -static -static-libgcc -static-libstdc++)
        endif()
        # Interactive desktop required (it synthesizes real input).
        add_test(NAME integration_test COMMAND integration_test $<TARGET_FILE:KeyToMouse>)
    endif()
endif()
