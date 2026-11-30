# hml_runtime --check on a copy of the demo project in a folder whose name has Japanese letters and a space
# (the Windows runtime ended at start on such a path: the command line came in the ANSI code page).
#   -DEXE=<hml_runtime> -DSRC=<projects/demo> -DOUT=<a folder of the build>
set(dir "${OUT}/日本語 プロジェクト")
file(REMOVE_RECURSE "${dir}")
file(COPY "${SRC}/" DESTINATION "${dir}" PATTERN "logs" EXCLUDE PATTERN "project.local.json" EXCLUDE)
execute_process(COMMAND "${EXE}" "${dir}/project.json" --check RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
message("${out}")
if(NOT rc EQUAL 0 OR NOT out MATCHES "no problems")
  message(FATAL_ERROR "hml_runtime --check in '${dir}' failed (${rc}): ${err}")
endif()
file(REMOVE_RECURSE "${dir}")
