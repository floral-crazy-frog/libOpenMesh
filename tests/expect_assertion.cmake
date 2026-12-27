# SPDX-License-Identifier: MIT
execute_process(
    COMMAND "${EXECUTABLE}" ${ARGUMENT}
    RESULT_VARIABLE result
    ERROR_VARIABLE error)

if(NOT "${result}" STREQUAL "Subprocess aborted")
    message(FATAL_ERROR
        "expected ${EXECUTABLE} to abort on an assertion; result=${result}; error=${error}")
endif()

if(NOT "${error}" MATCHES "[Aa]ssertion.*[Ff]ailed")
    message(FATAL_ERROR
        "expected assertion diagnostics from ${EXECUTABLE}; result=${result}; error=${error}")
endif()
