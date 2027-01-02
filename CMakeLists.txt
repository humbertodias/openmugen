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

option(OM_LIBRETRO "Build the OpenMugen libretro core" OFF)
if(OM_LIBRETRO)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
endif()

option(OM_EDITOR "Build openmugen-editor, the character editor (needs Qt 6)" OFF)

# The version the game and the editor show: a release's tag, or what git describes (see tools/version.cmake),
# written to openmugen_version.hpp at every build. om_use_version(target) lets a target include it.
set(OM_PACKAGE_VERSION dev CACHE STRING "Version in the package's name, such as v1.2.0")
set(om_generated ${CMAKE_BINARY_DIR}/generated)
set(om_version_command ${CMAKE_COMMAND} -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR} -DFALLBACK=${OM_PACKAGE_VERSION}
                       -DOUTPUT=${om_generated}/openmugen_version.hpp -P ${CMAKE_CURRENT_SOURCE_DIR}/tools/version.cmake)
execute_process(COMMAND ${om_version_command})
add_custom_target(om_version ALL COMMAND ${om_version_command} BYPRODUCTS ${om_generated}/openmugen_version.hpp
                  COMMENT "Version: git describe" VERBATIM)
function(om_use_version target)
    add_dependencies(${target} om_version)
    target_include_directories(${target} PRIVATE ${om_generated})
endfunction()

if(EMSCRIPTEN AND OM_EDITOR)
    # The editor's web build, with Qt for WebAssembly's qt-cmake: libmugen and the editor only, not the game. One link
    # can't mix exceptions of two kinds: libmugen and the editor use the Qt's, native Wasm exceptions when it was
    # built with them (as tools/qt_wasm.sh builds it), Emscripten's JavaScript ones otherwise (Qt's prebuilt).
    find_package(Qt6 6.5 REQUIRED COMPONENTS Core)
    if(QT_FEATURE_wasm_exceptions)
        set(OM_WEB_FLAGS -fwasm-exceptions)
    else()
        set(OM_WEB_FLAGS -fexceptions)
    endif()
    message(STATUS "Editor for the web, exceptions: ${OM_WEB_FLAGS}")
    add_subdirectory(libmugen)
    add_subdirectory(editor)
    return()
elseif(EMSCRIPTEN)
    # Web build: SDL3 comes from the Emscripten ports and exceptions use native Wasm exceptions.
    set(OM_WEB_FLAGS -sUSE_SDL=3 -fwasm-exceptions)
    set(OM_MAIN src/platform/main_web.cpp)
else()
    # A portable build is the one the packages ship: SDL built into the game, and the C++ runtime too,
    # so it needs nothing the player's system doesn't have. See tools/package.cmake.
    option(OM_PORTABLE "Build SDL into the game, and the C++ runtime on Windows and Linux, as the packages need" OFF)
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

option(OM_LUA "Characters can have states written in Lua (needs Lua 5.3 or later)" OFF)

# The engine without SDL, see libmugen/CMakeLists.txt.
add_subdirectory(libmugen)

set(OM_GAME_SOURCES
    src/platform/video.cpp
    src/platform/audio.cpp
    src/app/render.cpp
    src/app/round.cpp
    src/app/game.cpp
    src/app/roster.cpp
    src/app/menu.cpp
    src/app/debug.cpp
    src/platform/input.cpp
    src/app/test_player.cpp
    src/app/settings.cpp
    src/app/i18n.cpp
    src/app/char_sheet.cpp
    src/app/editor_menu.cpp
    src/app/scripts.cpp)
add_executable(openmugen ${OM_MAIN} src/platform/app.cpp ${OM_GAME_SOURCES})
if(OM_LIBRETRO)
    add_library(openmugen_libretro SHARED src/libretro/core.cpp ${OM_GAME_SOURCES})
    set_target_properties(openmugen_libretro PROPERTIES PREFIX "" CXX_VISIBILITY_PRESET hidden)
    target_compile_definitions(openmugen_libretro PRIVATE SDL_MAIN_HANDLED OM_LIBRETRO)
    target_include_directories(openmugen_libretro PRIVATE src/platform src/app)
    target_link_libraries(openmugen_libretro PRIVATE mugen::mugen mugen::testing SDL3::SDL3)
    om_use_version(openmugen_libretro)
    configure_file(src/libretro/openmugen_libretro.info openmugen_libretro.info COPYONLY)
endif()
# Keep our own main: app.cpp includes SDL_main.h for SDL_SetMainReady, which without this would rename main to
# SDL_main. startApp calls SDL_SetMainReady instead.
target_compile_definitions(openmugen PRIVATE SDL_MAIN_HANDLED)
target_include_directories(openmugen PRIVATE src/platform src/app)
om_use_version(openmugen)
option(OM_GPU "Optional renderer on SDL_GPU: Vulkan, Metal or Direct3D 12" OFF)
if(OM_GPU AND NOT EMSCRIPTEN)
    # cgltf reads the glTF models mods draw with draw_model{}: one C header, MIT.
    include(FetchContent)
    FetchContent_Declare(cgltf
        URL https://github.com/jkuhlmann/cgltf/archive/refs/tags/v1.15.tar.gz
        URL_HASH SHA256=84e352092e5cd6aab7f66de62ddb66beb5e6f18d412ca9d12950d7a55bfef25a)
    FetchContent_MakeAvailable(cgltf)
    enable_language(C)
    add_library(om_cgltf STATIC src/platform/cgltf.c)
    set_target_properties(om_cgltf PROPERTIES COMPILE_WARNING_AS_ERROR OFF)
    target_include_directories(om_cgltf SYSTEM PUBLIC ${cgltf_SOURCE_DIR})
    target_sources(openmugen PRIVATE src/platform/gpu.cpp src/platform/model.cpp)
    target_compile_definitions(openmugen PRIVATE OM_GPU)
    target_link_libraries(openmugen PRIVATE om_cgltf)
endif()
if(EMSCRIPTEN)
    # Produces index.js, index.wasm and index.data (the data folder), next to web/index.html.
    set_target_properties(openmugen PROPERTIES OUTPUT_NAME index SUFFIX .js)
    target_link_libraries(openmugen PRIVATE mugen::mugen mugen::testing)
    target_link_options(openmugen PRIVATE ${OM_WEB_FLAGS}
        -sALLOW_MEMORY_GROWTH=1
        --preload-file ${CMAKE_CURRENT_SOURCE_DIR}/data@/data)
    add_custom_command(TARGET openmugen POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_CURRENT_SOURCE_DIR}/web/index.html ${CMAKE_CURRENT_SOURCE_DIR}/web/logo.png
                $<TARGET_FILE_DIR:openmugen>)
else()
    target_link_libraries(openmugen PRIVATE mugen::mugen mugen::testing SDL3::SDL3)
endif()

if(EMSCRIPTEN)
    return()
endif()

if(OM_PORTABLE AND MINGW)
    set(om_runtime -static)  # libstdc++, libgcc and winpthread
elseif(OM_PORTABLE AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # libstdc++ and libgcc in the executable, so that it needs no newer libstdc++ than the player's. glibc stays
    # shared, as the system's video and sound libraries the game uses through SDL are linked to it.
    set(om_runtime -static-libstdc++ -static-libgcc)
endif()
if(om_runtime)
    target_link_options(openmugen PRIVATE ${om_runtime})
    if(OM_LIBRETRO)
        target_link_options(openmugen_libretro PRIVATE ${om_runtime})
    endif()
endif()

# The package: the game and the notices in one folder. cpack (tools/package.cmake) names it
# openmugen-<OM_PACKAGE_VERSION>-<system>-<arch>. The data folder is a package of its own, the same for every system
# (tools/package_data.cmake), which goes next to the game: scripts/install.sh and install.ps1 put them together.
install(TARGETS openmugen RUNTIME DESTINATION .)
install(FILES LICENSE README.md CREDITS.md DESTINATION .)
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

# Keep the core separate from the desktop package used by the installers.
if(OM_LIBRETRO)
    set(om_core_dir ${CMAKE_BINARY_DIR}/libretro)
    file(MAKE_DIRECTORY ${om_core_dir})
    if(WIN32)
        set(om_archive zip)
        set(om_tar cf)
        set(om_tar_format --format=zip)
    else()
        set(om_archive tar.gz)
        set(om_tar czf)
    endif()
    set(om_core_archive ${CPACK_PACKAGE_FILE_NAME}-libretro.${om_archive})
    add_custom_target(package_libretro
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:openmugen_libretro>
                ${CMAKE_BINARY_DIR}/openmugen_libretro.info ${CMAKE_SOURCE_DIR}/LICENSE ${CMAKE_SOURCE_DIR}/CREDITS.md .
        COMMAND ${CMAKE_COMMAND} -E tar ${om_tar} ${om_core_archive} ${om_tar_format}
                $<TARGET_FILE_NAME:openmugen_libretro> openmugen_libretro.info LICENSE CREDITS.md
        DEPENDS openmugen_libretro
        WORKING_DIRECTORY ${om_core_dir}
        VERBATIM)
endif()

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
    tests/test_lua.cpp
    tests/test_document.cpp
    src/app/settings.cpp
    src/app/char_sheet.cpp)
# The options file and the select grid are the app's, tested here too.
target_include_directories(om_tests PRIVATE tests src/app)
target_link_libraries(om_tests PRIVATE mugen::mugen mugen::testing)
set(OM_TEST_AREAS
    random expressions commands palfx screenpack select sprite_colors sprite_and_sound_writers sprite_writer_v2 options png hostile_files
    kfm_files kfm_moves juggle palm hd_characters
    controllers air_physics_lands_a_hit_state size_scales_hit_boxes power_max_comes_from_data controllers_known triggers_known required_parameters inspect explods helpers projectiles targets ai simul
    stage_layers zoom hd_stages
    storyboards music
    documents air_documents states_documents commands_documents constants_documents constant_uses air_and_def_diagnostics stage_documents mod_info char_sheet font_enye)
if(OM_LUA)
    list(APPEND OM_TEST_AREAS lua scene_script)
endif()
if(OM_GPU AND NOT EMSCRIPTEN)
    target_sources(om_tests PRIVATE tests/test_model.cpp src/platform/model.cpp)
    target_include_directories(om_tests PRIVATE src/platform)
    target_compile_definitions(om_tests PRIVATE OM_GPU)
    target_link_libraries(om_tests PRIVATE om_cgltf)
    list(APPEND OM_TEST_AREAS models)
endif()

enable_testing()
if(OM_LIBRETRO)
    add_executable(om_libretro_test tests/libretro.cpp)
    target_include_directories(om_libretro_test PRIVATE src/libretro)
    target_compile_definitions(om_libretro_test PRIVATE RETRO_IMPORT_SYMBOLS)
    target_link_libraries(om_libretro_test PRIVATE openmugen_libretro)
    add_test(NAME libretro COMMAND om_libretro_test ${CMAKE_CURRENT_SOURCE_DIR}/data/system.def)
endif()

# The character editor (editor/), on libmugen and Qt 6 Widgets, with its test. Off by default: the game doesn't need
# Qt. Its web build is configured above.
if(OM_EDITOR)
    add_subdirectory(editor)
endif()

foreach(area ${OM_TEST_AREAS})
    add_test(NAME engine_${area} COMMAND om_tests ${area} WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endforeach()
add_test(NAME engine_areas COMMAND om_tests --expect ${OM_TEST_AREAS} WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

# Scripted move tests, one ctest per tests/fighters/*.test file (see docs/testing.md).
# A new .test file needs CMake to run again (cmake -S . -B build) to be picked up.
add_executable(om_fighter_tests tests/fighter_tests.cpp)
target_link_libraries(om_fighter_tests PRIVATE mugen::testing)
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
    foreach(target png music expr command sff air snd fnt ini)
        string(TOUPPER ${target} upper)
        add_executable(om_fuzz_${target} tests/fuzz/fuzz.cpp)
        target_compile_definitions(om_fuzz_${target} PRIVATE OM_FUZZ_${upper})
        target_link_libraries(om_fuzz_${target} PRIVATE mugen::mugen)
        target_link_options(om_fuzz_${target} PRIVATE -fsanitize=fuzzer)
    endforeach()
endif()
