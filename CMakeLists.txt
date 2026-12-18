cmake_minimum_required(VERSION 3.24)
project(dmgcore VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(DMGCORE_BUILD_GUI "Build SDL2 desktop GUI executable" ON)
option(DMGCORE_BUILD_TESTS "Build automated unit and integration test suite" ON)
option(DMGCORE_ENABLE_SANITIZERS "Enable ASan and UBSan (Clang)" OFF)
option(DMGCORE_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

# Link static CRT on MSVC Release builds for truly self-contained portable binaries
if(MSVC AND NOT DMGCORE_ENABLE_SANITIZERS)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

function(dmgcore_apply_warnings target_name)
    if(WIN32)
        target_compile_definitions(${target_name} PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()
    if(MSVC)
        target_compile_options(${target_name} PRIVATE /W4 /utf-8)
        if(DMGCORE_WARNINGS_AS_ERRORS)
            target_compile_options(${target_name} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target_name} PRIVATE -Wall -Wextra -Wpedantic -Wshadow)
        if(DMGCORE_WARNINGS_AS_ERRORS)
            target_compile_options(${target_name} PRIVATE -Werror)
        endif()
    endif()

    if(DMGCORE_ENABLE_SANITIZERS)
        if(CMAKE_C_COMPILER_ID MATCHES "Clang" OR CMAKE_C_COMPILER_ID STREQUAL "GNU")
            target_compile_options(${target_name} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer -g)
            target_link_options(${target_name} PRIVATE -fsanitize=address,undefined)
        elseif(MSVC)
            target_compile_options(${target_name} PRIVATE /fsanitize=address /Zi)
        endif()
    endif()
endfunction()

# Pure C17 emulation core (zero external dependencies)
add_library(dmgcore STATIC
    src/core/crc32.c
    src/core/cart.c
    src/core/mbc.c
    src/core/timer.c
    src/core/serial.c
    src/core/joypad.c
    src/core/ppu.c
    src/core/apu.c
    src/core/mmu.c
    src/core/cpu.c
    src/core/savestate.c
    src/core/gb.c
)
target_include_directories(dmgcore PUBLIC src/core)
dmgcore_apply_warnings(dmgcore)

if(UNIX)
    target_link_libraries(dmgcore PUBLIC m)
endif()

# Zero-SDL2 headless CLI runner & benchmark tool
add_executable(dmgcore_headless
    src/headless/headless_main.c
)
target_link_libraries(dmgcore_headless PRIVATE dmgcore)
dmgcore_apply_warnings(dmgcore_headless)

if(WIN32)
    target_compile_definitions(dmgcore_headless PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
endif()

# Automated unit/integration/regression tests
if(DMGCORE_BUILD_TESTS)
    enable_testing()
    add_executable(dmgcore_tests
        tests/test_main.c
        tests/test_cpu.c
        tests/test_mmu.c
        tests/test_timer.c
        tests/test_ppu.c
        tests/test_apu.c
        tests/test_mbc.c
        tests/test_savestate.c
    )
    target_include_directories(dmgcore_tests PRIVATE src/core tests)
    target_link_libraries(dmgcore_tests PRIVATE dmgcore)
    dmgcore_apply_warnings(dmgcore_tests)
    add_test(NAME dmgcore_unit_tests COMMAND dmgcore_tests)
endif()

# SDL2 desktop GUI frontend
if(DMGCORE_BUILD_GUI)
    set(SDL2_PREBUILT_DLL "")

    find_package(SDL2 QUIET CONFIG)
    if(NOT SDL2_FOUND)
        include(FetchContent)
        if(WIN32 AND (MSVC OR (CMAKE_C_COMPILER_ID MATCHES "Clang" AND CMAKE_C_COMPILER_FRONTEND_VARIANT STREQUAL "GNU" AND CMAKE_C_SIMULATE_ID STREQUAL "MSVC")))
            FetchContent_Declare(
                sdl2_prebuilt
                URL "https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/SDL2-devel-2.32.10-VC.zip"
                URL_HASH SHA256=af347939395a58b365846aaea27391e69f9ec9d4dd650d6ac40802159b418a6e
                DOWNLOAD_EXTRACT_TIMESTAMP TRUE
            )
            FetchContent_MakeAvailable(sdl2_prebuilt)
            set(SDL2_ROOT "${sdl2_prebuilt_SOURCE_DIR}")
            add_library(SDL2::SDL2 SHARED IMPORTED)
            set_target_properties(SDL2::SDL2 PROPERTIES
                IMPORTED_IMPLIB "${SDL2_ROOT}/lib/x64/SDL2.lib"
                IMPORTED_LOCATION "${SDL2_ROOT}/lib/x64/SDL2.dll"
                INTERFACE_INCLUDE_DIRECTORIES "${SDL2_ROOT}/include"
            )
            add_library(SDL2::SDL2main STATIC IMPORTED)
            set_target_properties(SDL2::SDL2main PROPERTIES
                IMPORTED_LOCATION "${SDL2_ROOT}/lib/x64/SDL2main.lib"
                INTERFACE_INCLUDE_DIRECTORIES "${SDL2_ROOT}/include"
            )
            set(SDL2_PREBUILT_DLL "${SDL2_ROOT}/lib/x64/SDL2.dll")
        elseif(WIN32 AND MINGW)
            FetchContent_Declare(
                sdl2_prebuilt
                URL "https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/SDL2-devel-2.32.10-mingw.zip"
                URL_HASH SHA256=f15cff5fca62ec9381a016ef1d42a95c638cd72d2f226ba5781c76fe43dbd1ac
                DOWNLOAD_EXTRACT_TIMESTAMP TRUE
            )
            FetchContent_MakeAvailable(sdl2_prebuilt)
            set(SDL2_ROOT "${sdl2_prebuilt_SOURCE_DIR}/x86_64-w64-mingw32")
            add_library(SDL2::SDL2 SHARED IMPORTED)
            set_target_properties(SDL2::SDL2 PROPERTIES
                IMPORTED_IMPLIB "${SDL2_ROOT}/lib/libSDL2.dll.a"
                IMPORTED_LOCATION "${SDL2_ROOT}/bin/SDL2.dll"
                INTERFACE_INCLUDE_DIRECTORIES "${SDL2_ROOT}/include/SDL2;${SDL2_ROOT}/include"
            )
            add_library(SDL2::SDL2main STATIC IMPORTED)
            set_target_properties(SDL2::SDL2main PROPERTIES
                IMPORTED_LOCATION "${SDL2_ROOT}/lib/libSDL2main.a"
                INTERFACE_INCLUDE_DIRECTORIES "${SDL2_ROOT}/include/SDL2;${SDL2_ROOT}/include"
            )
            set(SDL2_PREBUILT_DLL "${SDL2_ROOT}/bin/SDL2.dll")
        else()
            message(FATAL_ERROR "SDL2 not found. Install SDL2 or pass -DSDL2_DIR=...")
        endif()
    endif()

    set(DMGCORE_GUI_SOURCES
        src/platform/main.c
        src/platform/config.c
        src/platform/input.c
        src/platform/audio_sdl.c
        src/platform/launcher_music.c
        src/platform/launcher_covers.c
        src/platform/launcher.c
    )
    if(WIN32)
        list(APPEND DMGCORE_GUI_SOURCES src/platform/win32_ui.c)
    else()
        list(APPEND DMGCORE_GUI_SOURCES src/platform/stub_ui.c)
    endif()

    if(WIN32)
        add_executable(dmgcore_app WIN32 ${DMGCORE_GUI_SOURCES})
    else()
        add_executable(dmgcore_app ${DMGCORE_GUI_SOURCES})
    endif()

    set_target_properties(dmgcore_app PROPERTIES OUTPUT_NAME "dmgcore")
    target_include_directories(dmgcore_app PRIVATE src/core src/platform)
    target_link_libraries(dmgcore_app PRIVATE dmgcore SDL2::SDL2main SDL2::SDL2)
    if(WIN32)
        target_compile_definitions(dmgcore_app PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
        target_link_libraries(dmgcore_app PRIVATE comdlg32 comctl32 shell32 user32 gdi32 ole32)
        if(MSVC)
            target_link_options(dmgcore_app PRIVATE /SUBSYSTEM:WINDOWS)
        endif()
    endif()
    dmgcore_apply_warnings(dmgcore_app)

    if(SDL2_PREBUILT_DLL AND EXISTS "${SDL2_PREBUILT_DLL}")
        add_custom_command(TARGET dmgcore_app POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${SDL2_PREBUILT_DLL}"
                "$<TARGET_FILE_DIR:dmgcore_app>/SDL2.dll"
            COMMENT "Copying SDL2.dll next to dmgcore executable"
        )
    endif()
endif()
