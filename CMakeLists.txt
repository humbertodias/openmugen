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
    # The system's SDL3 if there is one. Otherwise (Ubuntu 24.04 has none) CMake downloads this release and builds
    # it into the game, statically; on Linux, see docs/building.md for the packages it needs to open a window.
    find_package(SDL3 3.2 CONFIG QUIET)
    if(NOT SDL3_FOUND)
        set(OM_SDL_VERSION 3.4.22)
        message(STATUS "SDL3 not found: building SDL ${OM_SDL_VERSION} from source")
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
