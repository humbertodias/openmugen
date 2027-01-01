# SPDX-License-Identifier: MIT

# Packages the data folder apart from the game and the editor, once for every system: openmugen-data-<VERSION>.zip,
# with data/, LICENSE and CREDITS.md in a folder of that name. scripts/install.sh and install.ps1 put its data folder
# next to the game. Then checks that the package has what the game starts with, and Kung Fu Man.
#
#   cmake -DVERSION=v1.2.0 -DOUTPUT=build/package -P tools/package_data.cmake

if(NOT VERSION OR NOT OUTPUT)
    message(FATAL_ERROR "usage: cmake -DVERSION=<version> -DOUTPUT=<folder> -P tools/package_data.cmake")
endif()
get_filename_component(OUTPUT ${OUTPUT} ABSOLUTE)
get_filename_component(source ${CMAKE_CURRENT_LIST_DIR}/.. ABSOLUTE)
set(name openmugen-data-${VERSION})
set(staging ${OUTPUT}/data-staging)
set(archive ${OUTPUT}/${name}.zip)
file(REMOVE_RECURSE ${staging} ${archive})
file(MAKE_DIRECTORY ${staging}/${name})
file(COPY ${source}/data ${source}/LICENSE ${source}/CREDITS.md DESTINATION ${staging}/${name})
execute_process(COMMAND ${CMAKE_COMMAND} -E tar cf ${archive} --format=zip ${name} WORKING_DIRECTORY ${staging}
                COMMAND_ERROR_IS_FATAL ANY)
file(REMOVE_RECURSE ${staging})

# Unpack it apart, as the installers do, and look for what the game and the editor start with.
set(unpacked ${OUTPUT}/data-unpacked)
file(REMOVE_RECURSE ${unpacked})
file(ARCHIVE_EXTRACT INPUT ${archive} DESTINATION ${unpacked})
foreach(file data/system.def data/fight.def data/common1.cns data/stages/dojo.def data/chars/kfm/kfm.def LICENSE
             CREDITS.md)
    if(NOT EXISTS ${unpacked}/${name}/${file})
        message(FATAL_ERROR "${archive} has no ${file}")
    endif()
endforeach()
file(REMOVE_RECURSE ${unpacked})
file(SIZE ${archive} size)
message(STATUS "${archive}: ${size} bytes, with what the game starts with")
