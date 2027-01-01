# SPDX-License-Identifier: MIT

# A project outside the engine's build that uses an installed libmugen, as CI checks it (see docs/building.md):
#   cmake -S tests/package -B build-package -DCMAKE_PREFIX_PATH=<where libmugen was installed>
cmake_minimum_required(VERSION 3.16)
project(MugenPackageCheck CXX)

find_package(mugen 0.1 REQUIRED)

add_executable(mugen_package main.cpp)
target_link_libraries(mugen_package PRIVATE mugen::mugen)
