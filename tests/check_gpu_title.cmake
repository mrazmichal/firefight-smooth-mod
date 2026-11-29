# Compare explicit raw indexed captures and palette-resolved BMPs at the
# same title frame numbers. Both runs use a real window and GL presentation;
# only the GPU run rasterizes into the persistent indexed scene.
file(REMOVE_RECURSE "${PREF}")
foreach(backend IN ITEMS cpu gpu)
  if(backend STREQUAL "gpu")
    set(strict 1)
  else()
    set(strict 0)
  endif()
  execute_process(
    COMMAND "${FIREFIGHT}" --data "${DATA}" --pref "${PREF}/${backend}"
      --fast --shot-every 20 --quit-frames 200
      gl=1 gpu_indexed=${strict} shot_indices=1 fullscreen=0
      scale=1 smooth=0 widescreen=0 sos_none=1
    RESULT_VARIABLE result OUTPUT_VARIABLE log ERROR_VARIABLE log TIMEOUT 130)
  file(MAKE_DIRECTORY "${PREF}/${backend}")
  file(WRITE "${PREF}/${backend}/run.log" "${log}")
  if(NOT "${result}" STREQUAL "0" OR NOT log MATCHES "video: OpenGL " OR
     log MATCHES "using the SDL renderer|video: SDL renderer|execution failed")
    message(FATAL_ERROR "${backend} title run failed (${result}); see ${PREF}/${backend}/run.log")
  endif()
  if(backend STREQUAL "gpu" AND NOT log MATCHES "strict indexed GPU scene active")
    message(FATAL_ERROR "GPU scene was not activated")
  endif()
endforeach()
foreach(frame IN ITEMS 000020 000040 000060 000080 000100 000120 000140 000160 000180 000200)
  foreach(ext IN ITEMS idx bmp)
    set(cpu "${PREF}/cpu/frame_${frame}.${ext}")
    set(gpu "${PREF}/gpu/frame_${frame}.${ext}")
    if(NOT EXISTS "${cpu}" OR NOT EXISTS "${gpu}")
      message(FATAL_ERROR "missing ${frame}.${ext}; captures kept in ${PREF}")
    endif()
    if(ext STREQUAL "idx")
      foreach(path IN ITEMS "${cpu}" "${gpu}")
        file(SIZE "${path}" size)
        if(NOT size EQUAL 256000)
          message(FATAL_ERROR "unexpected indexed capture size: ${path}: ${size}")
        endif()
      endforeach()
    endif()
    file(SHA256 "${cpu}" cpu_hash)
    file(SHA256 "${gpu}" gpu_hash)
    if(NOT cpu_hash STREQUAL gpu_hash)
      message(FATAL_ERROR "${frame}.${ext} differs; captures kept in ${PREF}")
    endif()
  endforeach()
endforeach()
message(STATUS "strict GPU title indexed and BMP parity passed")
