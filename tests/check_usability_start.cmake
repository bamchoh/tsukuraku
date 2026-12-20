# hml_runtime --check --usability looks at the start screen too: a one-screen project with a button too small to press
# said "0 found" (the start screen was built before the pass began to remember widgets; round 6).
#   -DEXE=<hml_runtime> -DOUT=<a folder of the build>
set(dir "${OUT}/usability_start")
file(REMOVE_RECURSE "${dir}")
file(WRITE "${dir}/project.json" [=[{ "start_screen": "a", "screens": [ "screens/a.json" ] }]=])
file(WRITE "${dir}/screens/a.json" [=[{ "name": "a", "children": [ { "type": "button", "text": "x", "x": 10, "y": 10, "w": 20, "h": 20, "on_click": { "action": "back" } } ] }]=])
execute_process(COMMAND "${EXE}" "${dir}/project.json" --check --usability RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
message("${out}")
if(NOT out MATCHES "20 px \\([0-9.]+ mm\\) high")
  message(FATAL_ERROR "--check --usability did not look at the start screen (${rc}): ${err}")
endif()
file(REMOVE_RECURSE "${dir}")
