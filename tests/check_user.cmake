# hml_runtime --check --render --user / --no-user: a button of a level is drawn dimmed for who lacks it; an unknown user is a problem.
#   -DEXE=<hml_runtime> -DOUT=<a folder of the build>
file(WRITE "${OUT}/check_user/project.json" [=[{ "display": { "width": 320, "height": 240 }, "start_screen": "main", "tags": [],
  "users": { "list": [ { "name": "op", "level": 1, "pin": "8391" }, { "name": "boss", "level": 3, "pin": "7264" } ] },
  "screens": [ { "name": "main", "children": [ { "type": "button", "text": "Go", "x": 10, "y": 10, "w": 90, "h": 60, "level": 2, "level_deny": "disable", "on_click": { "action": "language", "lang": "next" } } ] } ] }]=])
function(draw name expect)
  execute_process(COMMAND "${EXE}" "${OUT}/check_user/project.json" --check --render "main,${OUT}/check_user/${name}.png" ${ARGN}
                  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(NOT rc EQUAL expect)
    message(FATAL_ERROR "${name}: exit code ${rc}, not ${expect}: ${out} ${err}")
  endif()
  if(EXISTS "${OUT}/check_user/${name}.png")
    file(SHA256 "${OUT}/check_user/${name}.png" h)
    set(h_${name} "${h}" PARENT_SCOPE)
  endif()
  set(said "${out}" PARENT_SCOPE)
endfunction()
draw(plain 0)
draw(boss 0 --user boss)
draw(op 0 --user op)
draw(nobody 0 --no-user)
if(NOT h_boss STREQUAL h_plain OR h_op STREQUAL h_boss OR NOT h_nobody STREQUAL h_op)
  message(FATAL_ERROR "the button of level 2 is not drawn as each user sees it")
endif()
draw(unknown 1 --user nemo)
if(NOT said MATCHES "\"nemo\" is not a user of the project")
  message(FATAL_ERROR "an unknown user is not said: ${said}")
endif()
