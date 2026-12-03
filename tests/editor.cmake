# SPDX-License-Identifier: MPL-2.0
execute_process(COMMAND "${PYTHON}" "${SOURCE}/examples/tech-demo/generate.py" "${OUTPUT}"
  RESULT_VARIABLE generated TIMEOUT 20)
if(NOT generated EQUAL 0)
  message(FATAL_ERROR "Could not generate the editor tech demo")
endif()
file(SHA256 "${OUTPUT}/plant.json" before)
execute_process(COMMAND "${EDITOR}" "${OUTPUT}/plant.json" --smoke
  RESULT_VARIABLE status OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 55)
message("${out}\n${err}")
string(REGEX MATCHALL "SDL 3004020 video=wayland ImGui 1\\.92\\.5" native "${out}")
string(REGEX MATCHALL "presented_frames=[1-9][0-9]+" frames "${out}")
string(REGEX MATCHALL "Native pick, transform and undo verified" interaction "${err}")
list(LENGTH native native_count)
list(LENGTH frames frame_count)
list(LENGTH interaction interaction_count)
file(SHA256 "${OUTPUT}/plant.json" after)
if(NOT status EQUAL 0 OR NOT native_count EQUAL 3 OR NOT frame_count EQUAL 3 OR
   NOT interaction_count EQUAL 3 OR NOT before STREQUAL after)
  message(FATAL_ERROR "Editor smoke failed: ${status}")
endif()
