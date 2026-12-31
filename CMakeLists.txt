# SPDX-License-Identifier: MIT

cmake_minimum_required(VERSION 3.16)
project(OpenMugenEngine CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# Fuzzing (clang only, see tools/fuzz.sh): the engine is built with coverage for libFuzzer and with the
# sanitizers, and one om_fuzz_<target> executable is made per reader of others' files.
option(OM_FUZZ "Build the libFuzzer targets in tests/fuzz (needs clang)" OFF)
if(OM_FUZZ)
    add_compile_options(-fsanitize=fuzzer-no-link,address,undefined -fno-sanitize-recover=undefined -g)
    add_link_options(-fsanitize=address,undefined)
endif()

if(EMSCRIPTEN)
    # Web build: SDL3 comes from the Emscripten ports and exceptions use native Wasm exceptions.
    set(OM_WEB_FLAGS -sUSE_SDL=3 -fwasm-exceptions)
    set(OM_MAIN src/platform/main_web.cpp)
else()
    # A portable build is the one the packages ship: SDL built into the game, and on Windows the MinGW runtime too,
    # so it needs nothing the player's system doesn't have. See tools/package.cmake.
    option(OM_PORTABLE "Build SDL into the game, and on Windows the C++ runtime, as the packages need" OFF)
    # Otherwise the system's SDL3 if there is one. Without one (Ubuntu 24.04 has none) CMake downloads this release
    # and builds it into the game, statically; on Linux, see docs/building.md for the packages it needs.
    if(NOT OM_PORTABLE)
        find_package(SDL3 3.2 CONFIG QUIET)
    endif()
    if(NOT SDL3_FOUND)
        set(OM_SDL_VERSION 3.4.22)
        message(STATUS "Building SDL ${OM_SDL_VERSION} from source into the game")
        if(POLICY CMP0135)
            cmake_policy(SET CMP0135 NEW)
        endif()
        include(FetchContent)
        FetchContent_Declare(SDL3
            URL https://github.com/libsdl-org/SDL/releases/download/release-${OM_SDL_VERSION}/SDL3-${OM_SDL_VERSION}.tar.gz
            URL_HASH SHA256=60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427)
        set(SDL_SHARED OFF CACHE BOOL "")
        set(SDL_STATIC ON CACHE BOOL "")
        set(SDL_TEST_LIBRARY OFF CACHE BOOL "")
        # SDL's warnings are not ours to fix: -DCMAKE_COMPILE_WARNING_AS_ERROR=ON applies to our code only.
        set(om_warning_as_error ${CMAKE_COMPILE_WARNING_AS_ERROR})
        set(CMAKE_COMPILE_WARNING_AS_ERROR OFF)
        FetchContent_MakeAvailable(SDL3)
        set(CMAKE_COMPILE_WARNING_AS_ERROR ${om_warning_as_error})
        # SDL leaves out, without failing, a Linux backend whose headers are missing (tools/linux_deps.sh installs
        # them): the game would then open no window or play no sound. Fatal for a portable build, which players get.
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            # SDL writes its build configuration here while configuring, and in SDL_build_config.h once generated.
            file(READ ${sdl3_BINARY_DIR}/CMakeFiles/SDL_build_config.h.intermediate om_sdl_config)
            set(om_sdl_missing "")
            foreach(backend VIDEO_DRIVER_X11 VIDEO_DRIVER_WAYLAND AUDIO_DRIVER_ALSA AUDIO_DRIVER_PULSEAUDIO
                            AUDIO_DRIVER_PIPEWIRE JOYSTICK_LINUX)
                if(NOT om_sdl_config MATCHES "#define SDL_${backend} 1")
                    list(APPEND om_sdl_missing ${backend})
                endif()
            endforeach()
            if(om_sdl_missing)
                if(OM_PORTABLE)
                    set(om_level FATAL_ERROR)
                else()
                    set(om_level WARNING)
                endif()
                message(${om_level} "SDL was built without ${om_sdl_missing}: run tools/linux_deps.sh, then delete "
                                    "the build folder and configure again")
            endif()
        endif()
    endif()
    set(OM_MAIN src/platform/main.cpp)
endif()

add_library(om_core STATIC
    src/formats/formats.cpp
    src/game/expr.cpp
    src/game/command.cpp
    src/game/controllers.cpp
    src/game/triggers.cpp
    src/game/character.cpp
    src/game/fighter.cpp
    src/game/match.cpp
    src/game/stage.cpp
    src/ui/screenpack.cpp
    src/game/settings.cpp
    src/formats/png.cpp
    src/ui/storyboard.cpp
    src/formats/music.cpp
    src/formats/decoders.cpp
    src/game/fighter_test.cpp)
# Headers are included by name; the folders only group them: formats, game and ui hold no SDL code, platform does.
target_include_directories(om_core PUBLIC src/formats src/game src/ui)
# The third-party decoders are kept as they come: their warnings are not ours.
set_source_files_properties(src/formats/decoders.cpp PROPERTIES COMPILE_OPTIONS -w)
target_compile_options(om_core PUBLIC -Wall -Wextra ${OM_WEB_FLAGS})

option(OM_LUA "Characters can have states written in Lua (needs Lua 5.3 or later)" OFF)
if(OM_LUA)
    find_package(Lua 5.3 REQUIRED)
    target_sources(om_core PRIVATE src/game/lua_script.cpp)
    target_compile_definitions(om_core PUBLIC OM_LUA)
    target_include_directories(om_core PUBLIC ${LUA_INCLUDE_DIR})
    target_link_libraries(om_core PUBLIC ${LUA_LIBRARIES})
endif()

add_executable(openmugen
    ${OM_MAIN}
    src/platform/app.cpp
    src/platform/video.cpp
    src/platform/audio.cpp
    src/ui/render.cpp
    src/ui/round.cpp
    src/ui/game.cpp
    src/ui/roster.cpp
    src/ui/menu.cpp
    src/ui/debug.cpp
    src/platform/input.cpp
    src/ui/test_player.cpp)
# Keep our own main: app.cpp includes SDL_main.h for SDL_SetMainReady, which without this would rename main to
# SDL_main. startApp calls SDL_SetMainReady instead.
target_compile_definitions(openmugen PRIVATE SDL_MAIN_HANDLED)
target_include_directories(openmugen PRIVATE src/platform)
if(EMSCRIPTEN)
    # Produces index.js, index.wasm and index.data (the data folder), next to web/index.html.
    set_target_properties(openmugen PROPERTIES OUTPUT_NAME index SUFFIX .js)
    target_link_libraries(openmugen PRIVATE om_core)
    target_link_options(openmugen PRIVATE ${OM_WEB_FLAGS}
        -sALLOW_MEMORY_GROWTH=1
        --preload-file ${CMAKE_CURRENT_SOURCE_DIR}/data@/data)
    add_custom_command(TARGET openmugen POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_CURRENT_SOURCE_DIR}/web/index.html $<TARGET_FILE_DIR:openmugen>/index.html)
else()
    target_link_libraries(openmugen PRIVATE om_core SDL3::SDL3)
endif()

if(EMSCRIPTEN)
    return()
endif()

if(OM_PORTABLE AND MINGW)
    target_link_options(openmugen PRIVATE -static)  # libstdc++, libgcc and winpthread in the executable
endif()

# The package: the game, its data and the notices in one folder, the layout it looks for its data in.
# cpack (tools/package.cmake) names it openmugen-<OM_PACKAGE_VERSION>-<system>-<arch>.
install(TARGETS openmugen RUNTIME DESTINATION .)
install(DIRECTORY data DESTINATION .)
install(FILES LICENSE README.md CREDITS.md DESTINATION .)
set(OM_PACKAGE_VERSION dev CACHE STRING "Version in the package's name, such as v1.2.0")
if(WIN32)
    set(om_system windows)
    set(CPACK_GENERATOR ZIP)
elseif(APPLE)
    set(om_system macos)
    set(CPACK_GENERATOR TGZ)
else()
    string(TOLOWER ${CMAKE_SYSTEM_NAME} om_system)
    set(CPACK_GENERATOR TGZ)
endif()
string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" om_arch)
if(om_arch MATCHES "^(amd64|x64)$")
    set(om_arch x86_64)
elseif(om_arch STREQUAL "aarch64")
    set(om_arch arm64)
endif()
set(CPACK_PACKAGE_NAME openmugen)
set(CPACK_PACKAGE_FILE_NAME openmugen-${OM_PACKAGE_VERSION}-${om_system}-${om_arch})
set(CPACK_VERBATIM_VARIABLES ON)
include(CPack)

# Unit tests, one ctest per area (engine_<area>, see tests/harness.hpp). A new OM_TEST area goes in this list:
# engine_areas fails when the list and the code disagree.
add_executable(om_tests
    tests/harness.cpp
    tests/test_core.cpp
    tests/test_kfm.cpp
    tests/test_controllers.cpp
    tests/test_stage.cpp
    tests/test_media.cpp
    tests/test_lua.cpp)
target_include_directories(om_tests PRIVATE tests)
target_link_libraries(om_tests PRIVATE om_core)
set(OM_TEST_AREAS
    random expressions commands palfx screenpack options png hostile_files
    kfm_files kfm_moves juggle palm hd_characters
    controllers controllers_known triggers_known explods helpers projectiles targets ai simul
    stage_layers zoom hd_stages
    storyboards music)
if(OM_LUA)
    list(APPEND OM_TEST_AREAS lua)
endif()

enable_testing()
foreach(area ${OM_TEST_AREAS})
    add_test(NAME engine_${area} COMMAND om_tests ${area} WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endforeach()
add_test(NAME engine_areas COMMAND om_tests --expect ${OM_TEST_AREAS} WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

# Scripted move tests, one ctest per tests/fighters/*.test file (see docs/testing.md).
# A new .test file needs CMake to run again (cmake -S . -B build) to be picked up.
add_executable(om_fighter_tests tests/fighter_tests.cpp)
target_link_libraries(om_fighter_tests PRIVATE om_core)
file(GLOB OM_FIGHTER_TESTS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/fighters/*.test)
foreach(test_file ${OM_FIGHTER_TESTS})
    get_filename_component(test_name ${test_file} NAME_WE)
    add_test(NAME fighter_${test_name} COMMAND om_fighter_tests ${test_file}
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endforeach()

# openmugen --check, on the characters in tests/check.
add_test(NAME check_command
         COMMAND ${CMAKE_COMMAND} -DOPENMUGEN=$<TARGET_FILE:openmugen> -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check.cmake
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

if(OM_FUZZ)
    foreach(target png music expr command sff air snd fnt)
        string(TOUPPER ${target} upper)
        add_executable(om_fuzz_${target} tests/fuzz/fuzz.cpp)
        target_compile_definitions(om_fuzz_${target} PRIVATE OM_FUZZ_${upper})
        target_link_libraries(om_fuzz_${target} PRIVATE om_core)
        target_link_options(om_fuzz_${target} PRIVATE -fsanitize=fuzzer)
    endforeach()
endif()
