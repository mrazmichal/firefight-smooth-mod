# Run under a real GL context, e.g. xvfb-run -a cmake -DFIREFIGHT=... -DDATA=... -DPREF=... -P tests/check_subpixel_gl.cmake
# This is intentionally separate from headless deterministic tests.
file(REMOVE_RECURSE "${PREF}")
execute_process(COMMAND "${CMAKE_COMMAND}" -E env SDL_AUDIODRIVER=dummy LIBGL_ALWAYS_SOFTWARE=1
  "${FIREFIGHT}" --data "${DATA}" --pref "${PREF}" --demo level1 --quit-after 35
  smooth=2 gl=1 subpixel=1 scale=1 widescreen=0
  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 240)
set(log "${out}\n${err}")
file(WRITE "${PREF}-subpixel.log" "${log}")
if(NOT rc STREQUAL "0")
  message(FATAL_ERROR "mission exited with ${rc}; see ${PREF}-subpixel.log")
endif()
if(NOT log MATCHES "ordered GPU composition active")
  message(FATAL_ERROR "no GPU subpixel presentation; see ${PREF}-subpixel.log")
endif()
string(REGEX MATCHALL "frames attempted=[0-9]+ matched=[0-9]+ presented=[0-9]+ fallback=[0-9]+" summaries "${log}")
set(total 0)
set(shown 0)
foreach(summary IN LISTS summaries)
  string(REGEX MATCH "attempted=([0-9]+) matched=([0-9]+) presented=([0-9]+) fallback=([0-9]+)" unused "${summary}")
  math(EXPR total "${total}+${CMAKE_MATCH_1}")
  math(EXPR shown "${shown}+${CMAKE_MATCH_3}")
endforeach()
if(shown LESS 10 OR total LESS shown)
  message(FATAL_ERROR "insufficient verified GPU frames: ${shown}/${total}; see ${PREF}-subpixel.log")
endif()
message(STATUS "GPU frames: ${shown}/${total}; see ${PREF}-subpixel.log")
