# hml_runtime --check --set of a tag of the runtime (sys.recipe.<book>.written) is drawn: two values, two pictures.
# The recipes started after the --set and put the tag back to what they keep, so both pictures said "none" (#644).
#   -DEXE=<hml_runtime> -DSRC=<projects/showcase35> -DOUT=<a folder of the build>
foreach(v A B)
  execute_process(COMMAND "${EXE}" "${SRC}/project.json" --check --at 1000 --time "2026-01-01 08:00:00" --render "setup,${OUT}/check_set_sys_${v}.png"
                          --set "sys.recipe.plant.written=${v}${v}${v}" --set demo_on=false
                  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "hml_runtime --check failed (${rc}): ${out} ${err}")
  endif()
  file(SHA256 "${OUT}/check_set_sys_${v}.png" h_${v})
endforeach()
if(h_A STREQUAL h_B)
  message(FATAL_ERROR "--set sys.recipe.plant.written is not drawn: the pictures of two values are the same")
endif()
