# The small tests (ctest -L small): hml_tests without the medium files, and none of them may take long - a test that waits
# for a network or a timeout belongs in a medium file (tests/CMakeLists.txt), or the quick run stops being quick.
#   cmake -DEXE=<hml_tests> -DMEDIUM=<*a.cpp,*b.cpp> -DLIMIT=<seconds> -P run_small.cmake
execute_process(COMMAND ${EXE} --source-file-exclude=${MEDIUM} --duration=true
  OUTPUT_VARIABLE out ERROR_VARIABLE err RESULT_VARIABLE rc)
message("${out}${err}")
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "the small tests failed")
endif()
set(slow "")
string(REGEX MATCHALL "[0-9]+\\.[0-9]+ s: [^\r\n]*" lines "${out}")
foreach(line IN LISTS lines)
  string(REGEX MATCH "^[0-9]+\\.[0-9]+" secs "${line}")
  if(secs GREATER ${LIMIT})
    string(APPEND slow "\n  ${line}")
  endif()
endforeach()
if(slow)
  message(FATAL_ERROR "small tests that took more than ${LIMIT} s - move their file to the medium ones in tests/CMakeLists.txt:${slow}")
endif()
