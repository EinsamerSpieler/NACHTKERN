# SPDX-License-Identifier: MPL-2.0
execute_process(COMMAND "${PYTHON}" "${SOURCE}/examples/tech-demo/generate.py" "${OUTPUT}"
  RESULT_VARIABLE generated TIMEOUT 20)
if(NOT generated EQUAL 0)
  message(FATAL_ERROR "Could not generate the Play fixture")
endif()
file(SHA256 "${OUTPUT}/plant.json" before)
execute_process(COMMAND "${EDITOR}" "${OUTPUT}/plant.json" --play-smoke
  RESULT_VARIABLE status OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 65)
message("${out}\n${err}")
string(REGEX MATCHALL "Play isolation verified for cycle [12]" cycles "${err}")
list(LENGTH cycles cycle_count)
file(SHA256 "${OUTPUT}/plant.json" after)
if(NOT status EQUAL 0 OR NOT cycle_count EQUAL 2 OR NOT before STREQUAL after)
  message(FATAL_ERROR "Play isolation failed: ${status}")
endif()
