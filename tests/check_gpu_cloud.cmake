# Record a fresh replay in isolated Cloud data; never use a golden from
# the unmodified mission. Reuse the strict weather replay acceptance driver.
cmake_minimum_required(VERSION 3.21)
foreach(key IN ITEMS FIREFIGHT DATA PREF)
  if(NOT DEFINED ${key} OR "${${key}}" STREQUAL "")
    message(FATAL_ERROR "Missing ${key}")
  endif()
endforeach()
find_program(PYTHON NAMES python3 REQUIRED)
file(MAKE_DIRECTORY "${PREF}")
set(cloud_data "${PREF}/cloud-data")
set(cloud_demo "${PREF}/cloud.rec")
execute_process(COMMAND "${PYTHON}" "${CMAKE_CURRENT_LIST_DIR}/prepare_cloud_fixture.py"
  "${DATA}" "${cloud_data}" RESULT_VARIABLE prepared)
if(NOT "${prepared}" STREQUAL "0")
  message(FATAL_ERROR "Cloud data preparation failed: ${prepared}")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}"
  "-DFIREFIGHT=${FIREFIGHT}" "-DDATA=${cloud_data}"
  "-DPREF=${PREF}/record" "-DSCRIPT=${CMAKE_CURRENT_LIST_DIR}/demos/gray1.txt"
  -DSKILL=normal -DFRAMES=2400 "-DOUT=${cloud_demo}"
  -P "${CMAKE_CURRENT_LIST_DIR}/record_demo.cmake"
  RESULT_VARIABLE recorded TIMEOUT 180)
if(NOT "${recorded}" STREQUAL "0" OR NOT EXISTS "${cloud_demo}")
  message(FATAL_ERROR "Cloud reference recording failed: ${recorded}")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}"
  "-DFIREFIGHT=${FIREFIGHT}" "-DDATA=${cloud_data}"
  "-DPREF=${PREF}/replay" "-DDEMO_FILE=${cloud_demo}"
  -DWEATHER_LAYER=cloud -P "${CMAKE_CURRENT_LIST_DIR}/check_gpu_weather.cmake"
  RESULT_VARIABLE replayed)
if(NOT "${replayed}" STREQUAL "0")
  message(FATAL_ERROR "Cloud replay acceptance failed: ${replayed}")
endif()
