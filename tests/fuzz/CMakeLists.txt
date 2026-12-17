# libFuzzer targets (#798): clang only, the whole build instrumented - see README.md beside this file.
foreach(target s7 enip fins slmp modbus modbus_tcp lua project)
  add_executable(fuzz_${target} fuzz_${target}.cpp)
  target_compile_definitions(fuzz_${target} PRIVATE HML_LIBFUZZER=1)
  target_link_libraries(fuzz_${target} PRIVATE hml_core)
  target_link_options(fuzz_${target} PRIVATE -fsanitize=fuzzer)
endforeach()
# What UndefinedBehaviorSanitizer is not to look for in LVGL - its own code, not ours to change, harmless where it is
# (each line of the file says why). Without it -fno-sanitize-recover stopped every run at the first seed with a roller.
target_compile_options(lvgl PRIVATE -fsanitize-ignorelist=${CMAKE_CURRENT_SOURCE_DIR}/lvgl_ubsan.ignore)
