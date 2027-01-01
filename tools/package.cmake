# SPDX-License-Identifier: MIT

# Packages a build with CPack, then checks the package as a player would get it: the game must link only to the
# system's own libraries, and start from the package's folder with the data folder next to it, as the installers put
# it. A portable build (-DOM_PORTABLE=ON) is the one that passes. The package goes in <build>/package. The data
# folder isn't in it: it is a package of its own (tools/package_data.cmake).
#
#   cmake -DBUILD=build -P tools/package.cmake

if(NOT BUILD)
    message(FATAL_ERROR "usage: cmake -DBUILD=<build folder> -P tools/package.cmake")
endif()
get_filename_component(BUILD ${BUILD} ABSOLUTE)
include(${BUILD}/CPackConfig.cmake)  # CPACK_PACKAGE_FILE_NAME and CPACK_GENERATOR

get_filename_component(cmake_folder ${CMAKE_COMMAND} DIRECTORY)
find_program(CPACK cpack HINTS ${cmake_folder} NO_DEFAULT_PATH REQUIRED)
set(output ${BUILD}/package)
file(REMOVE_RECURSE ${output})
execute_process(COMMAND ${CPACK} --config ${BUILD}/CPackConfig.cmake -B ${output} COMMAND_ERROR_IS_FATAL ANY
                OUTPUT_QUIET)
if(CPACK_GENERATOR STREQUAL "ZIP")
    set(archive ${output}/${CPACK_PACKAGE_FILE_NAME}.zip)
else()
    set(archive ${output}/${CPACK_PACKAGE_FILE_NAME}.tar.gz)
endif()

# Unpack it apart, as a player would.
set(unpacked ${output}/unpacked)
file(ARCHIVE_EXTRACT INPUT ${archive} DESTINATION ${unpacked})
set(folder ${unpacked}/${CPACK_PACKAGE_FILE_NAME})
set(game ${folder}/openmugen)
if(CMAKE_HOST_WIN32)
    set(game ${folder}/openmugen.exe)
endif()
if(NOT EXISTS ${game})
    message(FATAL_ERROR "${archive} has no game")
endif()
if(EXISTS ${folder}/data)
    message(FATAL_ERROR "${archive} has a data folder, which is a package of its own")
endif()

# The libraries the game links to, each of which the system must have.
set(foreign "")
if(CMAKE_HOST_APPLE)
    execute_process(COMMAND otool -L ${game} OUTPUT_VARIABLE listing COMMAND_ERROR_IS_FATAL ANY)
    string(REGEX MATCHALL "\n\t[^ ]+" libraries "${listing}")
    foreach(library ${libraries})
        string(STRIP "${library}" library)
        if(NOT library MATCHES "^(/usr/lib/|/System/)")
            list(APPEND foreign ${library})
        endif()
    endforeach()
elseif(CMAKE_HOST_WIN32)
    if(DEFINED ENV{SystemRoot})
        file(TO_CMAKE_PATH "$ENV{SystemRoot}" windows)
    else()
        set(windows C:/Windows)
    endif()
    execute_process(COMMAND objdump -p ${game} OUTPUT_VARIABLE listing COMMAND_ERROR_IS_FATAL ANY)
    string(REGEX MATCHALL "DLL Name: [^\r\n]+" libraries "${listing}")
    foreach(library ${libraries})
        string(REPLACE "DLL Name: " "" library "${library}")
        if(NOT library MATCHES "^api-ms-win-" AND NOT EXISTS ${windows}/System32/${library})
            list(APPEND foreign ${library})
        endif()
    endforeach()
else()
    execute_process(COMMAND ldd ${game} OUTPUT_VARIABLE listing COMMAND_ERROR_IS_FATAL ANY)
    string(REGEX MATCHALL "[^\n]+" libraries "${listing}")
    foreach(line ${libraries})
        string(STRIP "${line}" line)
        string(REGEX REPLACE " .*" "" library "${line}")
        get_filename_component(library ${library} NAME)
        if(line MATCHES "not found" OR NOT library MATCHES
                                       "^(linux-vdso|ld-linux.*|libc|libm|libpthread|libdl|librt)\\.so")
            list(APPEND foreign ${library})
        endif()
    endforeach()
endif()
if(foreign)
    list(JOIN foreign ", " foreign)
    message(FATAL_ERROR "${game} needs libraries players may not have: ${foreign}. Build it with -DOM_PORTABLE=ON.")
endif()

# Start the packaged game from its own folder, with the data folder next to it, as the installers put it.
# On Windows only Windows' own folders are searched for DLLs.
file(COPY ${CMAKE_CURRENT_LIST_DIR}/../data DESTINATION ${folder})
set(ENV{SDL_VIDEODRIVER} dummy)
set(ENV{SDL_AUDIODRIVER} dummy)
if(CMAKE_HOST_WIN32)
    set(ENV{PATH} "${windows}/System32;${windows}")
endif()
execute_process(COMMAND ${game} --headless --frames 300 --p1 kfm --stage dojo WORKING_DIRECTORY ${folder}
                RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE output TIMEOUT 300)
if(NOT status EQUAL 0)
    message(FATAL_ERROR "the packaged game didn't run (${status}):\n${output}")
endif()
file(REMOVE_RECURSE ${unpacked})
message(STATUS "${archive}: links only to the system's libraries, and runs")
