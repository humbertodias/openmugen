# SPDX-License-Identifier: MIT

# Writes openmugen_version.hpp, with the version the game and the editor show (--version, the title screen, About):
#   - a release's tag, when OM_PACKAGE_VERSION is one (v1.2.0), as the release workflow builds a tag;
#   - otherwise what git describes: the last tag, the commits since it and the commit (v1.0.4-26-g8f0656c), only the
#     commit when no tag was fetched (8f0656c), and -dirty after it with changes not committed;
#   - otherwise, without git or outside a clone, OM_PACKAGE_VERSION (dev by default).
# The file is written only when the version changes, so that only what shows it builds again.
#
#   cmake -DSOURCE=<repository> -DFALLBACK=<OM_PACKAGE_VERSION> -DOUTPUT=<file> -P tools/version.cmake

if(FALLBACK MATCHES "^v[0-9]")
    set(version ${FALLBACK})
else()
    set(version "")
    find_program(OM_GIT git)
    if(OM_GIT)
        execute_process(COMMAND ${OM_GIT} describe --tags --always --dirty WORKING_DIRECTORY ${SOURCE}
                        OUTPUT_VARIABLE version RESULT_VARIABLE status OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
        if(NOT status EQUAL 0)
            set(version "")
        endif()
    endif()
    if(version STREQUAL "")
        set(version ${FALLBACK})
    endif()
endif()

set(content "// Made by tools/version.cmake: not to be edited or committed.
#pragma once

#define OM_VERSION \"${version}\"
")
if(EXISTS ${OUTPUT})
    file(READ ${OUTPUT} before)
endif()
if(NOT before STREQUAL content)
    file(WRITE ${OUTPUT} "${content}")
endif()
