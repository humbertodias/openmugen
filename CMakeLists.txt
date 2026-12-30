# OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
# C++20 engine, 2026, by TheVixcho.
# SPDX-License-Identifier: MIT

cmake_minimum_required(VERSION 3.16)
project(OpenMugenEngine CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

if(EMSCRIPTEN)
    # Web build: SDL2 comes from the Emscripten ports and exceptions use native Wasm exceptions.
    set(OM_WEB_FLAGS -sUSE_SDL=2 -fwasm-exceptions)
    set(OM_MAIN src/main_web.cpp)
else()
    find_package(SDL2 REQUIRED)
    set(OM_MAIN src/main.cpp)
endif()

add_library(om_core STATIC
    src/formats.cpp
    src/expr.cpp
    src/command.cpp
    src/character.cpp
    src/fighter.cpp
    src/match.cpp
    src/stage.cpp
    src/screenpack.cpp)
target_include_directories(om_core PUBLIC src)
target_compile_options(om_core PUBLIC -Wall -Wextra ${OM_WEB_FLAGS})

add_executable(openmugen
    ${OM_MAIN}
    src/app.cpp
    src/video.cpp
    src/audio.cpp
    src/render.cpp
    src/round.cpp
    src/menu.cpp src/debug.cpp
    src/input.cpp)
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
    # On Windows SDL.h renames main to SDL_main, which SDL2main calls.
    if(WIN32 AND TARGET SDL2::SDL2main)
        target_link_libraries(openmugen PRIVATE SDL2::SDL2main)
    endif()
    target_link_libraries(openmugen PRIVATE om_core SDL2::SDL2)
else()
    target_include_directories(openmugen PRIVATE ${SDL2_INCLUDE_DIRS})
    target_link_libraries(openmugen PRIVATE om_core ${SDL2_LIBRARIES})
endif()

if(EMSCRIPTEN)
    return()
endif()

add_executable(om_tests tests/tests.cpp)
target_link_libraries(om_tests PRIVATE om_core)

enable_testing()
add_test(NAME engine COMMAND om_tests WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
