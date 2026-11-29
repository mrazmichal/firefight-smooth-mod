# Compare existing checksum publications, not rendered frames or wall-clock time.
file(REMOVE_RECURSE "${PREF}")
if(NOT DEFINED DEMO)
  set(DEMO level1)
endif()
if(NOT DEFINED CADENCES)
  set(CADENCES 1 2 3 10 0 -1)
endif()
foreach(cadence IN LISTS CADENCES)
  execute_process(
    COMMAND ${EMULATOR} "${FIREFIGHT}" --data "${DATA}" --pref "${PREF}/${cadence}"
      --headless --fast --demo "${DEMO}" smooth=2 simulation_trace=1 mission_render_every=${cadence}
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE output
    TIMEOUT 180)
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
