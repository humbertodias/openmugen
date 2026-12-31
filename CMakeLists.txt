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
    # Web build: SDL2 comes from the Emscripten ports and exceptions use native Wasm exceptions.
    set(OM_WEB_FLAGS -sUSE_SDL=2 -fwasm-exceptions)
    set(OM_MAIN src/platform/main_web.cpp)
else()
    find_package(SDL2 REQUIRED)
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
# Keep our own main: otherwise SDL.h renames it to SDL_main on Windows and SDL2main must provide
# the entry point, which not every SDL2 package ships. startApp calls SDL_SetMainReady instead.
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
elseif(TARGET SDL2::SDL2)
    target_link_libraries(openmugen PRIVATE om_core SDL2::SDL2)
else()
    target_include_directories(openmugen PRIVATE ${SDL2_INCLUDE_DIRS})
    target_link_libraries(openmugen PRIVATE om_core ${SDL2_LIBRARIES})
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
