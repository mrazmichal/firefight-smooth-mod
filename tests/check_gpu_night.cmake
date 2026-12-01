# Actual mission screenshots for the native Night mask and Rain lightning.
# The demo files are recorded from the checked-in mission order on each CI run;
# CPU, native stock and native expanded replays must keep identical sim traces.
cmake_minimum_required(VERSION 3.16)
foreach(key IN ITEMS FIREFIGHT DATA PREF)
  if(NOT DEFINED ${key} OR "${${key}}" STREQUAL "")
    message(FATAL_ERROR "Missing ${key}")
  endif()
endforeach()
find_program(PYTHON NAMES python3 REQUIRED)
file(REMOVE_RECURSE "${PREF}")
file(MAKE_DIRECTORY "${PREF}/record")

# mission order index, name, and expected weather TDF area
set(scenarios "1|brown2|rain3" "2|green1|night")
foreach(spec IN LISTS scenarios)
  string(REPLACE "|" ";" fields "${spec}")
  list(GET fields 0 mission_index)
  list(GET fields 1 mission)
  list(GET fields 2 expected_weather)
  if(mission STREQUAL "brown2")
    set(mission_tdf "${DATA}/brown/brown2m.tdf")
  else()
    set(mission_tdf "${DATA}/green/green1m.tdf")
  endif()
  file(READ "${mission_tdf}" mission_text)
  if(NOT mission_text MATCHES "weather[ \t]*=[ \t]*${expected_weather}([\r\n]|$)")
    message(FATAL_ERROR "${mission} no longer uses expected ${expected_weather} weather")
  endif()

  set(script "${PREF}/record/${mission}.txt")
  set(demo "${PREF}/record/${mission}.rec")
  execute_process(COMMAND "${PYTHON}" "${CMAKE_CURRENT_LIST_DIR}/demos/flight.py"
      "${mission_index}" 73 1800
    OUTPUT_FILE "${script}" RESULT_VARIABLE script_result)
  if(NOT script_result STREQUAL "0")
    message(FATAL_ERROR "Could not generate ${mission} recording input")
  endif()
  execute_process(COMMAND "${CMAKE_COMMAND}"
      "-DFIREFIGHT=${FIREFIGHT}" "-DDATA=${DATA}"
      "-DPREF=${PREF}/record/${mission}-pref" "-DSCRIPT=${script}"
      "-DSKILL=normal" "-DFRAMES=1800" "-DOUT=${demo}"
      -P "${CMAKE_CURRENT_LIST_DIR}/record_demo.cmake"
    RESULT_VARIABLE record_result OUTPUT_VARIABLE record_out ERROR_VARIABLE record_err TIMEOUT 180)
  if(NOT record_result STREQUAL "0" OR NOT EXISTS "${demo}")
    message(FATAL_ERROR "Could not record ${mission} demo (${record_result}): ${record_out}${record_err}")
  endif()

  # Confirm the captured demo header points at the intended weather mission.
  file(READ "${demo}" header LIMIT 290 HEX)
  string(LENGTH "${header}" header_length)
  if(header_length LESS 580)
    message(FATAL_ERROR "Truncated ${mission} demo header")
  endif()
  string(SUBSTRING "${header}" 48 24 header_mission)
  if(mission STREQUAL "brown2")
    set(expected_header "08010100000062726f776e32")
  else()
    set(expected_header "080101000000677265656e31")
  endif()
  if(NOT header_mission STREQUAL expected_header)
    message(FATAL_ERROR "${mission} recording header points at another mission: ${header_mission}")
  endif()

  set(configs "cpu100|0|100|0" "gpu100|1|100|0" "gpu150|1|150|1")
  foreach(config IN LISTS configs)
    string(REPLACE "|" ";" config_fields "${config}")
    list(GET config_fields 0 label)
    list(GET config_fields 1 strict)
    list(GET config_fields 2 zoom)
    list(GET config_fields 3 zoom_guard)
    set(dir "${PREF}/${mission}/${label}")
    file(MAKE_DIRECTORY "${dir}")
    set(demo_arg "!${demo}")
    # The test-only zoom replay guard requires both deterministic fast mode and disabled SFX.
    execute_process(COMMAND "${FIREFIGHT}" --data "${DATA}" --pref "${dir}"
      --fast --demo "${demo_arg}" --shot-every 60
      fast=1 sos_none=1 gl=1 gpu_indexed=${strict} shot_indices=1 gpu_transfer_stats=1
      fullscreen=0 scale=1 smooth=2 widescreen=1 zoom=${zoom}
      replay_visual_clock=1 replay_sync_trace=1 simulation_state_trace=1
      mission_render_every=1 lifecycle_trace=1 gpu_zoom_replay_test=${zoom_guard}
      RESULT_VARIABLE result OUTPUT_VARIABLE stdout_log ERROR_VARIABLE stderr_log TIMEOUT 600)
    set(log "${stdout_log}\n${stderr_log}")
    file(WRITE "${dir}/stdout.log" "${stdout_log}")
    file(WRITE "${dir}/stderr.log" "${stderr_log}")
    if(NOT result STREQUAL "0" OR
       NOT log MATCHES "in sync to the end" OR
       NOT log MATCHES "video: OpenGL " OR
       log MATCHES "using the SDL renderer|video: SDL renderer|execution failed|without object_deleted")
      string(LENGTH "${log}" log_length)
      if(log_length GREATER 12000)
        math(EXPR log_start "${log_length}-12000")
        string(SUBSTRING "${log}" ${log_start} 12000 log_tail)
      else()
        set(log_tail "${log}")
      endif()
      message(FATAL_ERROR "${mission}/${label} replay failed (${result}); see ${dir}. Final process output:\n${log_tail}")
    endif()
    if(strict AND NOT log MATCHES "strict indexed GPU scene active")
      message(FATAL_ERROR "${mission}/${label}: strict GPU backend not active")
    endif()
    if(NOT log MATCHES "mods: widescreen ([0-9]+)x400 \\(([0-9]+) columns each side\\)")
      message(FATAL_ERROR "${mission}/${label}: widescreen viewport was not confirmed")
    endif()
    set(stock_pixels "${CMAKE_MATCH_1}")
    set(side_pixels "${CMAKE_MATCH_2}")
    math(EXPR expected_stock_pixels "640+2*${side_pixels}")
    math(EXPR stock_w "${stock_pixels}/2")
    if(NOT stock_pixels EQUAL expected_stock_pixels OR stock_pixels LESS_EQUAL 640 OR
       stock_pixels GREATER 1200)
      message(FATAL_ERROR "${mission}/${label}: invalid widescreen world viewport ${stock_pixels}px")
    endif()
    if(label STREQUAL "gpu150")
      math(EXPR expected_w "(${stock_w}*150+50)/100")
      if(NOT log MATCHES "GPU zoom replay active percent=150 extent=${expected_w}x300([\\r\\n]|$)" OR
         NOT log MATCHES "ZOOMTRACE expanded state guard passed")
        message(FATAL_ERROR "${mission}: actual expanded mission render/state guard missing")
      endif()
    elseif(log MATCHES "GPU zoom replay active|ZOOMTRACE expanded state guard passed")
      message(FATAL_ERROR "${mission}/${label}: unexpected expanded zoom guard")
    endif()

    foreach(kind IN ITEMS sync state)
      if(kind STREQUAL "sync")
        set(pattern "FF_SYNC tick=[0-9]+ rng=[0-9]+ checksum=-?[0-9]+")
        set(prefix "FF_SYNC tick=")
      else()
        set(pattern "STATETRACE [0-9]+ [0-9]+ [0-9]+")
        set(prefix "STATETRACE ")
      endif()
      string(REGEX MATCHALL "${pattern}" rows "${stdout_log}")
      list(LENGTH rows count)
      if(count LESS 2)
        message(FATAL_ERROR "${mission}/${label}: missing ${kind} trace")
      endif()
      set(tick 0)
      foreach(row IN LISTS rows)
        math(EXPR tick "${tick}+1")
        if(NOT row MATCHES "^${prefix}${tick} ")
          message(FATAL_ERROR "${mission}/${label}: discontinuous ${kind} tick ${tick}")
        endif()
      endforeach()
      string(REPLACE ";" "\n" trace "${rows}")
      file(WRITE "${dir}/${kind}.trace" "${trace}\n")
      if(label STREQUAL "cpu100")
        set(reference_${kind} "${trace}")
      elseif(NOT trace STREQUAL reference_${kind})
        message(FATAL_ERROR "${mission}/${label}: ${kind} changed across renderer/zoom")
      endif()
    endforeach()
    if(strict)
      string(REGEX MATCHALL "GPU frame transfers: legacy=[0-9]+ seed=[0-9]+ readback=[0-9]+ uploaded=[0-9]+ readpixels=[0-9]+" transfers "${log}")
      if(NOT transfers OR NOT log MATCHES "GPU frame transfers: legacy=0 seed=0 readback=[0-9]+ uploaded=0 readpixels=[0-9]+$")
        message(FATAL_ERROR "${mission}/${label}: invalid GPU transfer evidence")
      endif()
    endif()
  endforeach()

  execute_process(COMMAND "${PYTHON}" "${CMAKE_CURRENT_LIST_DIR}/check_night_capture.py"
      "${mission}" "${expected_weather}" "${PREF}/${mission}/cpu100"
      "${PREF}/${mission}/gpu100" "${PREF}/${mission}/gpu150"
    RESULT_VARIABLE visual_result OUTPUT_VARIABLE visual_report ERROR_VARIABLE visual_err)
  file(WRITE "${PREF}/${mission}/visual-report.json" "${visual_report}\n")
  if(NOT visual_result STREQUAL "0")
    message(FATAL_ERROR "${mission}: screenshot/coverage validation failed: ${visual_err}")
  endif()
  message(STATUS "${mission}/${expected_weather}: CPU/GPU/zoom traces and full-screen captures passed: ${visual_report}")
endforeach()
