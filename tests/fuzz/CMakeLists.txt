# libFuzzer targets (#798): clang only, the whole build instrumented - see README.md beside this file.
foreach(target s7 enip fins slmp modbus lua)
  add_executable(fuzz_${target} fuzz_${target}.cpp)
  target_compile_definitions(fuzz_${target} PRIVATE HML_LIBFUZZER=1)
  target_link_libraries(fuzz_${target} PRIVATE hml_core)
  target_link_options(fuzz_${target} PRIVATE -fsanitize=fuzzer)
endforeach()
