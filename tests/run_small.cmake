# The small tests (ctest -L small): hml_tests without the medium files, and none of them may take long - a test that waits
# for a network or a timeout belongs in a medium file (tests/CMakeLists.txt), or the quick run stops being quick.
#   cmake -DEXE=<hml_tests> -DMEDIUM=<*a.cpp,*b.cpp> -DLIMIT=<seconds> -P run_small.cmake
execute_process(COMMAND ${EXE} --source-file-exclude=${MEDIUM} --duration=true
  OUTPUT_VARIABLE out ERROR_VARIABLE err RESULT_VARIABLE rc)
message("${out}${err}")
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "the small tests failed")
endif()
# (HML_SMALL_LIMIT in the environment takes the place of LIMIT: the CI sets it for its Windows machines, where a test
# that opens a SQLite file now and then takes seconds - 0.03 s here, 2.3 s there - and failed runs that had no fault)
if(DEFINED ENV{HML_SMALL_LIMIT})
  set(LIMIT $ENV{HML_SMALL_LIMIT})
endif()
# A test over the limit is run once more by itself, and only one slow both times fails: a CI machine stops now and then for
# seconds (#787: a different test each time - 2.4 to 3 s on Linux, 6 to 9.5 s on Windows - that takes 0.03 s here and in
# the run again); a test that waits for real is slow both times.
# (";" in a test's name would cut it in two in a CMake list: "?", which the filter takes for any character)
set(slow "")
string(REPLACE ";" "?" out "${out}")
string(REGEX MATCHALL "[0-9]+\\.[0-9]+ s: [^\r\n]*" lines "${out}")
foreach(line IN LISTS lines)
  string(REGEX MATCH "^[0-9]+\\.[0-9]+" secs "${line}")
  if(secs GREATER ${LIMIT})
    string(REGEX REPLACE "^[0-9]+\\.[0-9]+ s: " "" name "${line}")
    # (the name as a doctest filter: "?" for the characters a filter reads - "," separates filters, "*" "?" "[" "]" "\\")
    string(REGEX REPLACE "[],*?[\\]" "?" filter "${name}")
    execute_process(COMMAND ${EXE} --source-file-exclude=${MEDIUM} "--test-case=${filter}" --duration=true
      OUTPUT_VARIABLE again ERROR_VARIABLE again_err RESULT_VARIABLE again_rc)
    string(REPLACE ";" "?" again "${again}")
    string(REGEX MATCHALL "[0-9]+\\.[0-9]+ s: [^\r\n]*" again_lines "${again}")
    set(again_secs "")
    foreach(a IN LISTS again_lines)
      string(REGEX REPLACE "^[0-9]+\\.[0-9]+ s: " "" again_name "${a}")
      if(again_name STREQUAL name)
        string(REGEX MATCH "^[0-9]+\\.[0-9]+" again_secs "${a}")
      endif()
    endforeach()
    if(again_secs STREQUAL "" OR NOT again_rc EQUAL 0 OR again_secs GREATER ${LIMIT})
      string(APPEND slow "\n  ${line} (again: ${again_secs} s)")
    else()
      message("slow once, not again (the machine, not the test): ${line} - again ${again_secs} s")
    endif()
  endif()
endforeach()
if(slow)
  message(FATAL_ERROR "small tests that took more than ${LIMIT} s - move their file to the medium ones in tests/CMakeLists.txt:${slow}")
endif()
