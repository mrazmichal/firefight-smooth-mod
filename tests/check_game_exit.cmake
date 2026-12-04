# CTest PASS_REGULAR_EXPRESSION ignores normal nonzero process exit codes.
# Require both a successful exit and the expected log, with no failure marker.
cmake_minimum_required(VERSION 3.18)
set(command "")
set(after_separator FALSE)
math(EXPR last "${CMAKE_ARGC}-1")
foreach(i RANGE 0 ${last})
  if(after_separator)
    string(REPLACE ";" "\\;" arg "${CMAKE_ARGV${i}}")
    list(APPEND command "${arg}")
  elseif(CMAKE_ARGV${i} STREQUAL "--")
    set(after_separator TRUE)
  endif()
endforeach()
if(NOT command OR NOT DEFINED EXPECTED_LOG OR NOT DEFINED UNEXPECTED_LOG)
  message(FATAL_ERROR "Missing checked game command or log patterns")
endif()
# Tee the merged log while retaining it for the original assertions. If CTest
# terminates a hung replay, its progress must already be in LastTest.log.
execute_process(COMMAND ${EMULATOR} ${command}
  RESULT_VARIABLE result OUTPUT_VARIABLE log ERROR_VARIABLE log
  ECHO_OUTPUT_VARIABLE ECHO_ERROR_VARIABLE)
if(NOT "${result}" STREQUAL "0")
  message(FATAL_ERROR "Game exited with ${result}")
endif()
if(NOT log MATCHES "${EXPECTED_LOG}")
  message(FATAL_ERROR "Expected game log marker missing: ${EXPECTED_LOG}")
endif()
if(log MATCHES "${UNEXPECTED_LOG}")
  message(FATAL_ERROR "Unexpected game log marker: ${UNEXPECTED_LOG}")
endif()
