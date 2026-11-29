# A timed replay must exercise real native gameplay rendering, not silently
# fall back to CPU presentation. Run under a real GL context (e.g. Xvfb/Mesa).
file(MAKE_DIRECTORY "${PREF}")
execute_process(
  COMMAND "${FIREFIGHT}" --data "${DATA}" --pref "${PREF}"
    --demo level1 gl=1 smooth=2 scale=1 fill=1 widescreen=0 gpu_fractional_demo=1
  RESULT_VARIABLE result OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 570)
set(log "${out}\n${err}")
if(NOT "${result}" STREQUAL "0")
  message(FATAL_ERROR "Timed GPU demo failed (${result}):\n${log}")
endif()
if(NOT log MATCHES "R5 native sprites diagnostic [0-9]+x[0-9]+: active")
  message(FATAL_ERROR "Native gameplay scene was never active:\n${log}")
endif()
if(log MATCHES "GL failure, legacy fallback")
  message(FATAL_ERROR "Native gameplay scene fell back:\n${log}")
endif()
if(NOT log MATCHES "in sync to the end")
  message(FATAL_ERROR "Missing deterministic replay completion:\n${log}")
endif()
message(STATUS "Timed native sprite replay completed in sync")
