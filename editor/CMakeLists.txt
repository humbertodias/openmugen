# SPDX-License-Identifier: MIT

# openmugen-editor: a character editor in Qt Widgets, on top of libmugen. Built with -DOM_EDITOR=ON (needs Qt 6).
if(EMSCRIPTEN)
    find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets)
else()
    find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Test)
endif()
qt_standard_project_setup()

# The editor's windows, in a library of their own so the tests can drive them.
qt_add_library(om_editor_ui STATIC
    src/main_window.cpp
    src/preview.cpp
    src/character_files.cpp
    src/states_page.cpp
    src/commands_page.cpp
    src/constants_page.cpp
    src/text_files.cpp
    src/stage_view.cpp
    src/stage_window.cpp
    src/dialogs.cpp
    src/paths.hpp)
target_include_directories(om_editor_ui PUBLIC src)
target_link_libraries(om_editor_ui PUBLIC Qt6::Widgets mugen::formats mugen::document mugen::game)

qt_add_executable(openmugen-editor src/main.cpp)
target_link_libraries(openmugen-editor PRIVATE om_editor_ui)

if(EMSCRIPTEN)
    # In the browser: Kung Fu Man in the page's own files, to open at once, and characters the user uploads.
    target_sources(om_editor_ui PRIVATE src/web_files.cpp)
    target_compile_options(om_editor_ui PUBLIC -fexceptions)
    target_link_options(openmugen-editor PRIVATE -fexceptions -sALLOW_MEMORY_GROWTH=1
        --js-library ${CMAKE_CURRENT_SOURCE_DIR}/web/upload.js
        --preload-file ${PROJECT_SOURCE_DIR}/data/chars/kfm@/chars/kfm)
    return()
endif()

# Edits a copy of Kung Fu Man through the window, without a display.
qt_add_executable(om_editor_tests tests/editor_tests.cpp)
target_link_libraries(om_editor_tests PRIVATE om_editor_ui Qt6::Test)
add_test(NAME editor COMMAND om_editor_tests WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(editor PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
