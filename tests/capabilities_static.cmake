# hml_runtime --capabilities / --capabilities-json only read the project (review 4 SEC21): the designer asks it
# about a project somebody else made when the project is opened, before anybody has agreed to run it. A project
# whose start leaves marks - a startup script that exports a log, a data log that makes its database, a driver, a
# port for remote viewing - is asked about, and nothing is there afterwards that was not there before.
#
#   cmake -DEXE=<hml_runtime> -DOUT=<a folder of the build> [-DRUN=1] -P capabilities_static.cmake
#   RUN=1 (a backend that runs headless): the project is also run for a moment, to see that it does leave marks
if(NOT EXE OR NOT OUT)
  message(FATAL_ERROR "usage: cmake -DEXE=... -DOUT=... [-DRUN=1] -P capabilities_static.cmake")
endif()
set(dir "${OUT}/capabilities_static")
file(REMOVE_RECURSE "${dir}")
file(MAKE_DIRECTORY "${dir}/screens" "${dir}/scripts")
file(WRITE "${dir}/project.json" [=[{
  "display": { "width": 480, "height": 320 }, "start_screen": "main",
  "tags": [ { "name": "a", "type": "int" }, { "name": "online", "type": "bool" } ],
  "screens": [ "screens/main.json" ],
  "data_log": { "groups": [ { "name": "g", "interval_ms": 100, "tags": [ "a" ] } ] },
  "operation_log": {},
  "remote": { "enabled": true, "port": 46031 },
  "drivers": [ { "type": "modbus_tcp", "host": "127.0.0.1", "port": 46032, "status_tag": "online", "map": [ { "tag": "a", "area": "holding", "addr": 0 } ] } ],
  "scripts": [
    { "name": "mark", "trigger": "startup", "code": [ "tag.a = 7", "call('data_log.sample', 'g')", "call('data_log.export', 'g,mark.csv')", "call('operation_log.export', 'mark_ops.csv')" ] },
    { "name": "from_file", "trigger": "startup", "file": "scripts/s.lua" } ]
}]=])
file(WRITE "${dir}/screens/main.json" [=[{ "name": "main", "children": [ { "type": "button", "text": "x", "on_click": { "action": "script", "code": "call('data_log.export', 'g,mark2.csv')" } } ] }]=])
file(WRITE "${dir}/scripts/s.lua" "tag.a = tag.a + 1\ncall('data_log.sample', 'g')\n")

# every file and folder below the project, with its size and time
function(tree out)
  file(GLOB_RECURSE all LIST_DIRECTORIES true RELATIVE "${dir}" "${dir}/*")
  list(SORT all)
  set(text "")
  foreach(f ${all})
    if(IS_DIRECTORY "${dir}/${f}")
      string(APPEND text "${f}/\n")
    else()
      file(SIZE "${dir}/${f}" size)
      file(TIMESTAMP "${dir}/${f}" stamp "%Y-%m-%d %H:%M:%S" UTC)
      string(APPEND text "${f} ${size} ${stamp}\n")
    endif()
  endforeach()
  set(${out} "${text}" PARENT_SCOPE)
endfunction()

tree(before)
foreach(option --capabilities --capabilities-json)
  execute_process(COMMAND "${EXE}" "${dir}/project.json" ${option} RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 30)
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "hml_runtime ${option} failed (${rc})\n${out}\n${err}")
  endif()
  # it is the list: the driver, the port, the scripts - and no line of a runtime that started
  if(NOT out MATCHES "modbus_tcp 127.0.0.1:46032" OR NOT out MATCHES "VNC on port 46031" OR NOT out MATCHES "2 script\\(s\\) run by themselves" OR NOT out MATCHES "fingerprint")
    message(FATAL_ERROR "hml_runtime ${option}: not the list of what the project can do:\n${out}")
  endif()
  if("${out}${err}" MATCHES "scripts loaded|driver '|listening|\\[script\\]")
    message(FATAL_ERROR "hml_runtime ${option} started something:\n${out}\n${err}")
  endif()
  tree(after)
  if(NOT after STREQUAL before)
    message(FATAL_ERROR "hml_runtime ${option} changed the project folder.\n--- before ---\n${before}--- after ---\n${after}")
  endif()
endforeach()

# the same for a project file: the same list, read from a copy
execute_process(COMMAND "${EXE}" "${dir}/project.json" --capabilities-json OUTPUT_VARIABLE folder_json)
execute_process(COMMAND ${CMAKE_COMMAND} -E tar cf "${OUT}/capabilities_static.hmlproj" --format=zip -- project.json screens scripts WORKING_DIRECTORY "${dir}" RESULT_VARIABLE rc)
if(rc EQUAL 0)
  execute_process(COMMAND "${EXE}" "${OUT}/capabilities_static.hmlproj" --capabilities-json RESULT_VARIABLE rc OUTPUT_VARIABLE file_json ERROR_VARIABLE err TIMEOUT 30)
  if(NOT rc EQUAL 0 OR NOT file_json STREQUAL folder_json)
    message(FATAL_ERROR "hml_runtime --capabilities-json on the project file (${rc}): not what the folder gives\n${file_json}\n${err}")
  endif()
  file(REMOVE "${OUT}/capabilities_static.hmlproj")
endif()

# ... and the project does leave marks when it is run (or the test above would prove nothing)
if(RUN)
  execute_process(COMMAND ${CMAKE_COMMAND} -E env SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy "${EXE}" "${dir}/project.json" --exit-after 700 --ignore-active
                  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 60)
  tree(after)
  if(after STREQUAL before)
    message(FATAL_ERROR "the project left no mark when it was run (${rc}): the test proves nothing\n${out}\n${err}")
  endif()
  message("run for a moment, the project folder holds:\n${after}")
endif()
file(REMOVE_RECURSE "${dir}")
