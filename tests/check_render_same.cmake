# hml_runtime --check --render draws the same picture at every run (#800): the time is a clock of its own (it moves only
# as the check goes on), math.random is seeded, the logs and Lua's os.time / os.date are at --time, and what the widgets
# that read a log asked for is in before the clock moves. factory and microgrid: simulation scripts with millis(),
# math.random and os.date; demo's reports: log views and an alarm summary.
#   -DEXE=<hml_runtime> -DSRC=<projects> -DOUT=<a folder of the build>
foreach(r factory:line microgrid:grid microgrid:turbine demo:reports)
  string(REPLACE ":" ";" pr "${r}")
  list(GET pr 0 p)
  list(GET pr 1 s)
  foreach(run 1 2)
    execute_process(COMMAND "${EXE}" "${SRC}/${p}/project.json" --check --at 1500 --time "2026-01-01 08:00:00"
                            --render "${s},${OUT}/render_same_${p}_${s}_${run}.png"
                    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT EXISTS "${OUT}/render_same_${p}_${s}_${run}.png")
      message(FATAL_ERROR "hml_runtime --check --render wrote no picture of ${p} ${s} (${rc}): ${out} ${err}")
    endif()
    file(SHA256 "${OUT}/render_same_${p}_${s}_${run}.png" h${run})
  endforeach()
  if(NOT h1 STREQUAL h2)
    message(FATAL_ERROR "${p}, screen ${s}: two runs of --check --render drew two different pictures (${OUT}/render_same_${p}_${s}_1.png, _2.png)")
  endif()
endforeach()
