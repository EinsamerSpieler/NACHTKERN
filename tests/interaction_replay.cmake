# SPDX-License-Identifier: MPL-2.0
execute_process(COMMAND "${NK_INTERACTION}" replay "${SCENE}" "${INPUT}" 2.5
  RESULT_VARIABLE first_status OUTPUT_FILE "${OUTPUT}-a.csv" ERROR_VARIABLE first_error)
execute_process(COMMAND "${NK_INTERACTION}" replay "${SCENE}" "${INPUT}" 2.5
  RESULT_VARIABLE second_status OUTPUT_FILE "${OUTPUT}-b.csv" ERROR_VARIABLE second_error)
if(NOT first_status EQUAL 0 OR NOT second_status EQUAL 0)
  message(FATAL_ERROR "Replay failed: ${first_error}; ${second_error}")
endif()
file(READ "${OUTPUT}-a.csv" first)
file(READ "${OUTPUT}-b.csv" second)
if(NOT first STREQUAL second OR NOT first MATCHES "door_opened|activated")
  message(FATAL_ERROR "Replay outputs were not repeatable or contain no interaction event")
endif()
