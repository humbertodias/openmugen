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

check(0 "kfm \\(.*kfm\\.def\\): ok\n" --check kfm)
check(1 "unknown \\(tests/check/unknown\\.def\\): 2 problems\n  controller madeup\n  trigger gametime\n"
      --check tests/check/unknown.def)
check(1 "missing \\(tests/check/missing\\.def\\): not loaded: cannot open .*nosuch\\.sff" --check tests/check/missing.def)
check(1 "kfm \\(.*\\): ok\nnosuch: not found\n" --check kfm --check nosuch)
