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
    src/sprites_page.cpp
    src/sounds_page.cpp
    src/text_files.cpp
    src/stage_view.cpp
    src/stage_window.cpp
    src/stage_animations.cpp
    src/dialogs.cpp
    src/paths.hpp)
target_include_directories(om_editor_ui PUBLIC src)
target_link_libraries(om_editor_ui PUBLIC Qt6::Widgets mugen::formats mugen::document mugen::game)

# Its entry point: main_web.cpp in the browser, main.cpp (with its command line) on the desktop.
if(EMSCRIPTEN)
    qt_add_executable(openmugen-editor src/main_web.cpp)
else()
    qt_add_executable(openmugen-editor src/main.cpp)
endif()
target_link_libraries(openmugen-editor PRIVATE om_editor_ui)
om_use_version(om_editor_ui)
om_use_version(openmugen-editor)

if(EMSCRIPTEN)
    # In the browser: Kung Fu Man in the page's own files, to open at once, and characters the user uploads.
    target_sources(om_editor_ui PRIVATE src/web_files.cpp)
    target_compile_options(om_editor_ui PUBLIC ${OM_WEB_FLAGS})
    target_link_options(openmugen-editor PRIVATE ${OM_WEB_FLAGS} -sALLOW_MEMORY_GROWTH=1
        --js-library ${CMAKE_CURRENT_SOURCE_DIR}/web/upload.js
        --preload-file ${PROJECT_SOURCE_DIR}/data/chars/kfm@/chars/kfm)
    # Its page: ours (editor/web/index.html, with the logo) rather than the openmugen-editor.html Qt writes.
    add_custom_command(TARGET openmugen-editor POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_CURRENT_SOURCE_DIR}/web/index.html ${PROJECT_SOURCE_DIR}/web/logo.png
                $<TARGET_FILE_DIR:openmugen-editor>)
    return()
endif()

# Edits a copy of Kung Fu Man through the window, without a display.
qt_add_executable(om_editor_tests tests/editor_tests.cpp)
target_link_libraries(om_editor_tests PRIVATE om_editor_ui Qt6::Test)
om_use_version(om_editor_tests)
add_test(NAME editor COMMAND om_editor_tests WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
set_tests_properties(editor PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# The release's editor package (tools/package_editor.cmake), from a portable build: `cmake --install` of the
# component editor puts the editor in one folder with the Qt it uses, and Kung Fu Man to open. That folder can
# go in the game's folder as editor/, where the game's Open full editor looks for it. The game's own package
# leaves the component out.
if(OM_PORTABLE)
    if(APPLE)
        set_target_properties(openmugen-editor PROPERTIES MACOSX_BUNDLE ON MACOSX_BUNDLE_BUNDLE_NAME OpenMugenEditor
            MACOSX_BUNDLE_GUI_IDENTIFIER io.github.humbertodias.openmugen-editor)
        set(om_editor_program openmugen-editor.app)
    else()
        # No console window on Windows.
        set_target_properties(openmugen-editor PROPERTIES WIN32_EXECUTABLE ON)
        set(om_editor_program openmugen-editor${CMAKE_EXECUTABLE_SUFFIX})
    endif()
    set(om_editor_after_deploy "")
    set(om_editor_deploy_options "")
    if(NOT APPLE)
        # Also Qt's platform without a display, with which tools/package_editor.cmake starts it.
        set(om_editor_deploy_options "INCLUDE_PLUGINS qoffscreen")
    endif()
    if(NOT APPLE AND NOT WIN32)
        # On Linux Qt's deploy finds the libraries to copy through the installed editor's RPATH only, so it is
        # installed with the build's Qt in it too, then left with lib/ alone.
        set(om_qt_libraries "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_LIBS}")
        set_target_properties(openmugen-editor PROPERTIES INSTALL_RPATH "$ORIGIN/lib;${om_qt_libraries}")
        set(om_editor_after_deploy "file(RPATH_CHANGE FILE \"\${QT_DEPLOY_PREFIX}/${om_editor_program}\"
     OLD_RPATH \"$ORIGIN/lib:${om_qt_libraries}\" NEW_RPATH \"$ORIGIN/lib\")")
    endif()
    install(TARGETS openmugen-editor
            BUNDLE DESTINATION . COMPONENT editor EXCLUDE_FROM_ALL
            RUNTIME DESTINATION . COMPONENT editor EXCLUDE_FROM_ALL)
    # The editor in the folder's root, Qt's libraries in lib/ and its plugins in plugins/ (qt.conf says so).
    # QTP0008 (Qt 6.10 on) keeps the script's text as written here, escapes and all.
    if(QT_KNOWN_POLICY_QTP0008)
        qt_policy(SET QTP0008 NEW)
    endif()
    qt_generate_deploy_script(TARGET openmugen-editor OUTPUT_SCRIPT om_editor_deploy CONTENT "
set(QT_DEPLOY_BIN_DIR .)
set(QT_DEPLOY_LIB_DIR lib)
set(QT_DEPLOY_PLUGINS_DIR plugins)
qt_deploy_runtime_dependencies(EXECUTABLE \"${om_editor_program}\" GENERATE_QT_CONF NO_TRANSLATIONS
                               ${om_editor_deploy_options})
${om_editor_after_deploy}")
    install(SCRIPT ${om_editor_deploy} COMPONENT editor EXCLUDE_FROM_ALL)
    if(WIN32)
        # windeployqt copies Qt's own DLLs and the compiler's; the libraries Qt itself needs (MSYS2 builds Qt on
        # its own ICU, FreeType, HarfBuzz and others) are copied from next to Qt's. The plugins, in folders of their
        # own, find Qt's DLLs in the package's folder first.
        install(CODE "
if(POLICY CMP0207)
    cmake_policy(SET CMP0207 NEW)
endif()
set(folder \"\${CMAKE_INSTALL_PREFIX}\")
file(GLOB_RECURSE libraries \"\${folder}/*.dll\")
file(GET_RUNTIME_DEPENDENCIES EXECUTABLES \"\${folder}/${om_editor_program}\" LIBRARIES \${libraries}
     RESOLVED_DEPENDENCIES_VAR found UNRESOLVED_DEPENDENCIES_VAR missing
     DIRECTORIES \"\${folder}\" \"$<TARGET_FILE_DIR:Qt6::Core>\"
     PRE_EXCLUDE_REGEXES \"^api-ms-\" \"^ext-ms-\" POST_EXCLUDE_REGEXES \"[Ss]ystem32\")
foreach(library \${found})
    get_filename_component(name \"\${library}\" NAME)
    if(NOT EXISTS \"\${folder}/\${name}\")
        file(COPY \"\${library}\" DESTINATION \"\${folder}\")
    endif()
endforeach()" COMPONENT editor EXCLUDE_FROM_ALL)
    endif()
    install(FILES ${PROJECT_SOURCE_DIR}/LICENSE ${PROJECT_SOURCE_DIR}/CREDITS.md
                  ${CMAKE_CURRENT_SOURCE_DIR}/package/README.md DESTINATION .
            COMPONENT editor EXCLUDE_FROM_ALL)
endif()
