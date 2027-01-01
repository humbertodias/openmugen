# SPDX-License-Identifier: MIT

# Tests openmugen --check: cmake -DOPENMUGEN=<executable> -P tests/check.cmake, from the repository root.
# Each case runs it and checks both the exit status and the output.

function(check expected_status expected_output)
    list(JOIN ARGN " " arguments)
    execute_process(COMMAND ${OPENMUGEN} ${ARGN} RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE error)
    if(NOT status EQUAL expected_status OR NOT output MATCHES "${expected_output}")
        message(FATAL_ERROR "openmugen ${arguments}: exit status ${status} (expected ${expected_status}), output:\n${output}${error}")
    endif()
    message(STATUS "ok   openmugen ${arguments}")
endfunction()

# The version alone; and first in --check's report, for bug reports.
check(0 "^OpenMugen [^ \n]+\n$" --version)
check(0 "^OpenMugen [^ \n]+\nkfm \\(.*kfm\\.def\\): ok\n" --check kfm)
check(1 "unknown \\(tests/check/unknown\\.def\\): 2 problems
  tests/check/unknown\\.cns:5:8: warning: unknown controller 'madeup'
  tests/check/unknown\\.cns:6:12: warning: unknown trigger 'gametime'
" --check tests/check/unknown.def)
# Where each problem is, as file:line:column: indented headers, a tab, comments, and a CMD's commands.
check(1 "places \\(tests/check/places\\.def\\): 4 problems
  tests/check/places\\.cns:5:3: warning: controller without a type: the game skips it
  tests/check/places\\.cns:10:12: error: can't read the expression '\\(1 \\+'
  tests/check/places\\.cns:11:18: warning: unknown trigger 'madeup'
  tests/check/places\\.cmd:8:13: warning: command 'madeup' never fires: the game can't read its keys
" --check tests/check/places.def)
check(1 "missing \\(tests/check/missing\\.def\\): not loaded: cannot open .*nosuch\\.sff" --check tests/check/missing.def)
check(1 "kfm \\(.*\\): ok\nnosuch: not found\n" --check kfm --check nosuch)
