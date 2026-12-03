# SPDX-License-Identifier: MPL-2.0
execute_process(COMMAND "${PYTHON}" "${SOURCE}/examples/tech-demo/generate.py" "${OUTPUT}"
  RESULT_VARIABLE generated TIMEOUT 20)
if(NOT generated EQUAL 0)
  message(FATAL_ERROR "Could not generate the editor tech demo")
endif()
file(SHA256 "${OUTPUT}/plant.json" before)
execute_process(COMMAND "${CMAKE_COMMAND}" -E env "NK_EDITOR_SMOKE_OUTPUT=${OUTPUT}/editor-edited.json"
  "${EDITOR}" "${OUTPUT}/plant.json" --smoke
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

string(REGEX MATCH "Native pick, transform and undo verified for ([0-9a-f-]+)" selection "${err}")
set(id "${CMAKE_MATCH_1}")
execute_process(COMMAND "${PYTHON}" -c [=[
import json
from pathlib import Path
import sys
fixture, entity_id = Path(sys.argv[1]), sys.argv[2]
scene = json.loads((fixture / "plant.json").read_text())
entity = next(entity for entity in scene["entities"] if entity["id"] == entity_id)
transform = entity["transform"]
transform["position"][0] += 0.25
commands = [{"op": "set", "id": entity_id, "field": "transform", "value": transform}]
(fixture / "editor-parity-commands.json").write_text(json.dumps(commands))
]=] "${OUTPUT}" "${id}" RESULT_VARIABLE commands TIMEOUT 5)
if(NOT commands EQUAL 0)
  message(FATAL_ERROR "Could not compute the independently reproduced CLI transform")
endif()
execute_process(COMMAND "${NK}" scene commands "${OUTPUT}/plant.json" "${OUTPUT}/editor-parity-commands.json"
  "${OUTPUT}/cli-edited.json" RESULT_VARIABLE cli TIMEOUT 10)
if(NOT cli EQUAL 0)
  message(FATAL_ERROR "Could not reproduce editor output with CLI")
endif()
file(SHA256 "${OUTPUT}/editor-edited.json" editor_bytes)
file(SHA256 "${OUTPUT}/cli-edited.json" cli_bytes)
if(NOT editor_bytes STREQUAL cli_bytes)
  message(FATAL_ERROR "The saved editor and CLI documents differ")
endif()
