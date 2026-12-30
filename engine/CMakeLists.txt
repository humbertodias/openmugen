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

find_package(SDL2 REQUIRED)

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
target_compile_options(om_core PUBLIC -Wall -Wextra)

add_executable(openmugen
    src/main.cpp
    src/video.cpp
    src/audio.cpp
    src/render.cpp
    src/round.cpp
    src/menu.cpp src/debug.cpp
    src/input.cpp)
if(TARGET SDL2::SDL2)
    target_link_libraries(openmugen PRIVATE om_core SDL2::SDL2)
else()
    target_include_directories(openmugen PRIVATE ${SDL2_INCLUDE_DIRS})
    target_link_libraries(openmugen PRIVATE om_core ${SDL2_LIBRARIES})
endif()

add_executable(om_tests tests/tests.cpp)
target_link_libraries(om_tests PRIVATE om_core)

enable_testing()
add_test(NAME engine COMMAND om_tests WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/..)
