# The small tests once more, in an order that is drawn (ctest -L random): a test that passes only after another one -
# the language of the system screens, a font, a user left set (review 5 MD3) - fails here. And west of Greenwich
# (TZ=EST5EDT, which the C library of Windows and of Linux both read): a date computed from "0 seconds" is another
# day there (review 5 MD4).
#   cmake -DEXE=<hml_tests> -DMEDIUM=<*a.cpp,*b.cpp> -P run_random.cmake
# The seed is printed; HML_RAND_SEED in the environment gives one (to run a failed order again).
if(DEFINED ENV{HML_RAND_SEED})
  set(seed $ENV{HML_RAND_SEED})
else()
  string(TIMESTAMP now "%s" UTC)
  math(EXPR seed "${now} % 1000000 + 1")
endif()
set(ENV{TZ} "EST5EDT")
message("random order: --order-by=rand --rand-seed=${seed}  (TZ=EST5EDT)")
execute_process(COMMAND ${EXE} --source-file-exclude=${MEDIUM} --order-by=rand --rand-seed=${seed}
  OUTPUT_VARIABLE out ERROR_VARIABLE err RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
  message("${out}${err}")
  message(FATAL_ERROR "the small tests failed in a random order. The same order again:\n"
    "  TZ=EST5EDT hml_tests --source-file-exclude=${MEDIUM} --order-by=rand --rand-seed=${seed}\n"
    "(or HML_RAND_SEED=${seed} ctest -L random)")
endif()
string(REGEX MATCH "\\[doctest\\] test cases:[^\r\n]*" cases "${out}")
message("${cases}")
