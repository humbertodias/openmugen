# SPDX-License-Identifier: MIT

# libmugen: everything MUGEN without SDL, in layers that each depend only on the ones before:
#   formats  the files: DEF/INI text, SFF, PCX, PNG, ACT, AIR, SND, FNT, and which music to play (MusicCue)
#   music    decoding WAV, MP3 and Ogg music, with the decoders in third_party
#   document DEF, CNS, CMD and AIR text kept as written, to edit and save (for editors)
#   game     the fight: expressions, commands, characters, fighters, match, stages
#   screens  screenpack (system.def, fight.def), storyboards and select.def
#   testing  the scripted fighter tests (.test files)
# Headers are included as <mugen/<layer>/<name>.hpp>; a layer only sees the headers of the layers it links, so
# including one from a later layer fails to build. mugen::mugen is all of them but testing.
#
# With -DOM_INSTALL_LIBMUGEN=ON, cmake --install also installs them as a CMake package, for projects outside this
# repository: find_package(mugen) gives the same mugen::<layer> targets (see docs/building.md).

set(MUGEN_VERSION 0.1.0)  # 0.x: the layers' interfaces can still change with any minor version
set(mugen_targets)

function(mugen_layer layer)
    add_library(mugen_${layer} STATIC ${ARGN})
    add_library(mugen::${layer} ALIAS mugen_${layer})
    set_target_properties(mugen_${layer} PROPERTIES EXPORT_NAME ${layer})
    target_include_directories(mugen_${layer} PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/${layer}/include>
                                                     $<INSTALL_INTERFACE:include>)
    target_compile_features(mugen_${layer} PUBLIC cxx_std_20)
    # Our warnings and the web's flags, for this repository's code only: not a user's of the installed package.
    target_compile_options(mugen_${layer} PUBLIC $<BUILD_INTERFACE:-Wall -Wextra ${OM_WEB_FLAGS}>)
    set(mugen_targets ${mugen_targets} mugen_${layer} PARENT_SCOPE)
endfunction()

mugen_layer(formats
    formats/src/formats.cpp
    formats/src/png.cpp
    formats/src/font.cpp
    formats/src/music_cue.cpp)

# Only what plays music needs this one: the game and the screens name the music but don't decode it.
mugen_layer(music
    music/src/music.cpp
    music/src/decoders.cpp)
target_link_libraries(mugen_music PUBLIC mugen::formats)
# The third-party decoders are kept as they come: their warnings are not ours.
set_source_files_properties(music/src/decoders.cpp PROPERTIES COMPILE_OPTIONS -w)

# For tools that edit files: the game reads them through formats.
mugen_layer(document
    document/src/ini.cpp
    document/src/air.cpp
    document/src/states.cpp
    document/src/stage.cpp
    document/src/commands.cpp
    document/src/constants.cpp)
target_link_libraries(mugen_document PUBLIC mugen::formats)

mugen_layer(game
    game/src/expr.cpp
    game/src/command.cpp
    game/src/controllers.cpp
    game/src/triggers.cpp
    game/src/character.cpp
    game/src/fighter.cpp
    game/src/match.cpp
    game/src/inspect.cpp
    game/src/stage.cpp
    game/src/scene_layers.cpp
    game/src/mod_info.cpp)
target_link_libraries(mugen_game PUBLIC mugen::formats)
if(OM_LUA)
    if(NOT OM_PORTABLE AND NOT EMSCRIPTEN)
        find_package(Lua 5.3)
    endif()
    if(NOT LUA_FOUND)
        message(STATUS "Building Lua 5.4.8 from source into the game")
        include(FetchContent)
        FetchContent_Declare(lua
            URL https://www.lua.org/ftp/lua-5.4.8.tar.gz
            URL_HASH SHA256=4f18ddae154e793e46eeab727c59ef1c0c0c2b744e7b94219710d76f530629ae)
        FetchContent_MakeAvailable(lua)
        enable_language(C)
        file(GLOB om_lua_sources ${lua_SOURCE_DIR}/src/*.c)
        list(REMOVE_ITEM om_lua_sources ${lua_SOURCE_DIR}/src/lua.c ${lua_SOURCE_DIR}/src/luac.c)
        add_library(om_lua STATIC ${om_lua_sources})
        set_target_properties(om_lua PROPERTIES COMPILE_WARNING_AS_ERROR OFF)
        target_compile_options(om_lua PRIVATE ${OM_WEB_FLAGS})
        if(UNIX AND NOT EMSCRIPTEN)
            target_compile_definitions(om_lua PRIVATE LUA_USE_POSIX)
            target_link_libraries(om_lua PUBLIC m)
        endif()
        set(LUA_INCLUDE_DIR ${lua_SOURCE_DIR}/src)
        set(LUA_LIBRARIES om_lua)
    endif()
    target_sources(mugen_game PRIVATE game/src/lua_script.cpp game/src/mods.cpp game/src/scene_script.cpp)
    target_compile_definitions(mugen_game PUBLIC OM_LUA)
    # Only its sources include Lua's headers: its own headers name lua_State and no more.
    target_include_directories(mugen_game PRIVATE ${LUA_INCLUDE_DIR})
    target_link_libraries(mugen_game PUBLIC ${LUA_LIBRARIES})
    if(TARGET om_lua)
        list(APPEND mugen_targets om_lua)  # built here, so it goes with the package
    endif()
endif()

mugen_layer(screens
    screens/src/screenpack.cpp
    screens/src/storyboard.cpp
    screens/src/select.cpp)
target_link_libraries(mugen_screens PUBLIC mugen::game)

mugen_layer(testing
    testing/src/fighter_test.cpp)
target_link_libraries(mugen_testing PUBLIC mugen::game)

add_library(mugen INTERFACE)
add_library(mugen::mugen ALIAS mugen)
target_link_libraries(mugen INTERFACE mugen::formats mugen::music mugen::document mugen::game mugen::screens)

option(OM_INSTALL_LIBMUGEN "cmake --install installs libmugen as a CMake package too" OFF)
if(OM_INSTALL_LIBMUGEN AND NOT EMSCRIPTEN)
    include(GNUInstallDirs)
    include(CMakePackageConfigHelpers)
    set(mugen_cmake_dir ${CMAKE_INSTALL_LIBDIR}/cmake/mugen)
    install(TARGETS ${mugen_targets} mugen EXPORT mugenTargets
            ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
            INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
    foreach(layer formats music document game screens testing)
        install(DIRECTORY ${layer}/include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
    endforeach()
    install(EXPORT mugenTargets NAMESPACE mugen:: DESTINATION ${mugen_cmake_dir})
    configure_package_config_file(mugenConfig.cmake.in ${CMAKE_CURRENT_BINARY_DIR}/mugenConfig.cmake
                                  INSTALL_DESTINATION ${mugen_cmake_dir})
    write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/mugenConfigVersion.cmake
                                     VERSION ${MUGEN_VERSION} COMPATIBILITY SameMinorVersion)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/mugenConfig.cmake ${CMAKE_CURRENT_BINARY_DIR}/mugenConfigVersion.cmake
            DESTINATION ${mugen_cmake_dir})
endif()
