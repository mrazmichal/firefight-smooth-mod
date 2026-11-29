# Compare existing checksum publications, not rendered frames or wall-clock time.
file(REMOVE_RECURSE "${PREF}")
foreach(cadence IN ITEMS 1 10 0)
  execute_process(
    COMMAND ${EMULATOR} "${FIREFIGHT}" --data "${DATA}" --pref "${PREF}/${cadence}"
      --headless --fast --demo level1 smooth=2 simulation_trace=1 mission_render_every=${cadence}
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE output)
  file(MAKE_DIRECTORY "${PREF}")
  file(WRITE "${PREF}/cadence_${cadence}.log" "${output}")
  if(NOT "${result}" STREQUAL "0" OR NOT output MATCHES "in sync to the end" OR output MATCHES "without object_deleted")
    message(FATAL_ERROR "demo failed at cadence ${cadence}; see ${PREF}/cadence_${cadence}.log")
  endif()
  string(REGEX MATCHALL "SIMTRACE [0-9]+ -?[0-9]+ -?[0-9]+" trace "${output}")
  list(LENGTH trace count)
  if(count LESS 2)
    message(FATAL_ERROR "missing checksum publications at cadence ${cadence}")
  endif()
  string(REPLACE ";" "\n" trace_text "${trace}")
  file(WRITE "${PREF}/cadence_${cadence}.trace" "${trace_text}\n")
  if(cadence EQUAL 1)
    set(reference "${trace}")
  elseif(NOT "${trace}" STREQUAL "${reference}")
    message(FATAL_ERROR "checksum/RNG trace differs at cadence ${cadence}; see ${PREF}")
  endif()
  message(STATUS "cadence ${cadence}: ${count} checksum publications")
endforeach()
