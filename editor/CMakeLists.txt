# SPDX-License-Identifier: MIT

# openmugen-editor: a character editor in Qt Widgets, on top of libmugen. Built with -DOM_EDITOR=ON (needs Qt 6).
find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Test)
qt_standard_project_setup()

# The editor's windows, in a library of their own so the tests can drive them.
qt_add_library(om_editor_ui STATIC
    src/main_window.cpp
    src/preview.cpp
    src/character_files.cpp
    src/states_page.cpp
    src/commands_page.cpp
    src/text_files.cpp
    src/stage_view.cpp
    src/stage_window.cpp
    src/paths.hpp)
target_include_directories(om_editor_ui PUBLIC src)
target_link_libraries(om_editor_ui PUBLIC Qt6::Widgets mugen::formats mugen::document mugen::game)

qt_add_executable(openmugen-editor src/main.cpp)
target_link_libraries(openmugen-editor PRIVATE om_editor_ui)

# Edits a copy of Kung Fu Man through the window, without a display.
qt_add_executable(om_editor_tests tests/editor_tests.cpp)
target_link_libraries(om_editor_tests PRIVATE om_editor_ui Qt6::Test)
add_test(NAME editor COMMAND om_editor_tests WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(editor PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
