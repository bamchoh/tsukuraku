# Unit tests (doctest, header only).
#
# hml_tests links the whole runtime except main.cpp and the platform backends; LVGL runs
# headless on an in-memory display (see lvgl_fixture.hpp), so the tests need no window,
# framebuffer or network and run in a few seconds.
FetchContent_Declare(doctest
  URL https://github.com/doctest/doctest/releases/download/v2.4.11/doctest.h
  URL_HASH SHA256=44faa038e9c3f9728efbda143748d01124ea0a27f4bf78f35a15d8fab2e039fb
  DOWNLOAD_NO_EXTRACT TRUE
)
FetchContent_MakeAvailable(doctest)

# (the runtime's code comes from hml_core: compiled once for the runtime and the tests - see the CMakeLists.txt of the root)

add_executable(hml_tests
  test_main.cpp
  test_fuzz_inputs.cpp
  test_fuzz_project_inputs.cpp
  fuzz/fuzz_s7.cpp
  fuzz/fuzz_enip.cpp
  fuzz/fuzz_fins.cpp
  fuzz/fuzz_slmp.cpp
  fuzz/fuzz_modbus.cpp
  fuzz/fuzz_modbus_tcp.cpp
  fuzz/fuzz_lua.cpp
  fuzz/fuzz_project.cpp
  lvgl_fixture.cpp
  test_util.cpp
  test_jsonutil.cpp
  test_tag.cpp
  test_driver_registry.cpp
  test_driver_sim.cpp
  test_driver_modbus.cpp
  test_check.cpp
  test_usability.cpp
  test_check_connect.cpp
  test_scenario.cpp
  test_images.cpp
  test_image_paths.cpp
  test_animate.cpp
  test_driver_fins.cpp
  test_driver_s7.cpp
  test_driver_enip.cpp
  test_karakuri.cpp
  test_log_view.cpp
  test_log_large.cpp
  test_meter.cpp
  test_shape.cpp
  test_bind_position.cpp
  test_datetime.cpp
  test_table.cpp
  test_xy_chart.cpp
  test_touch_filter.cpp
  test_alarm_stats.cpp
  test_schedule.cpp
  test_sound.cpp
  test_data_transfer.cpp
  test_template.cpp
  test_smtp.cpp
  test_smtp_socket.cpp
  test_mail.cpp
  test_net_upload.cpp
  test_upload.cpp
  test_driver_slmp.cpp
  test_driver_mqtt.cpp
  test_driver_modbus_serial.cpp
  test_driver_opcua.cpp
  test_driver_opcua_client.cpp
  test_screenshot.cpp
  test_sdl_touch.cpp
  test_runtime_config.cpp
  test_health.cpp
  test_render_stats.cpp
  test_frame_pacer.cpp
  test_alarm_shelve.cpp
  test_line_break.cpp
  test_system_logs.cpp
  test_scanner.cpp
  test_card_login.cpp
  test_demo_projects.cpp
  test_project.cpp
  test_ui.cpp
  test_ui_data_display.cpp
  test_keypad_outside.cpp
  test_keypad_band.cpp
  test_ui_conditions.cpp
  test_system_settings.cpp
  test_splash.cpp
  test_script.cpp
  test_system_log.cpp
  test_logs.cpp
  test_log_jobs.cpp
  test_trend.cpp
  test_recipe.cpp
  test_alarm_view.cpp
  test_alarm_procedure.cpp
  test_comm_watch.cpp
  test_badge.cpp
  test_values_display.cpp
  test_write_pipeline.cpp
  test_show_read_values.cpp
  test_slider_write_release.cpp
  test_tag_from.cpp
  test_alarm_text_value.cpp
  test_held_buttons.cpp
  test_held_feedback_alarm.cpp
  test_heartbeat.cpp
  test_safety_leftovers.cpp
  test_numbers.cpp
  test_key_service.cpp
  test_users.cpp
  test_access_hardening.cpp
  test_access.cpp
  test_texts.cpp
  test_screen_saver.cpp
  test_clock_tags.cpp
  test_value_map.cpp
  test_screen_tag.cpp
  test_bar_chart.cpp
  test_press_release.cpp
  test_panel_overflow.cpp
  test_script_pointer.cpp
  test_popup.cpp
  test_project_archive.cpp
  test_transfer.cpp
  test_vnc.cpp
  test_deploy.cpp
  test_system_access.cpp
  test_capabilities.cpp
  test_system_i18n.cpp
  test_log_cache.cpp
  test_retain.cpp
  test_security_input.cpp
  test_security_actions.cpp
  test_screen_build.cpp
  test_lvgl_patches.cpp
  test_review5_mediums.cpp
  test_review5_mediums_b.cpp
  test_review5_regressions.cpp
  test_driver_names.cpp
  test_driver_flow.cpp
  test_rmw.cpp
  test_os_net.cpp
  test_os_time.cpp
  test_os_fs.cpp
  test_os_proc.cpp
  test_os_device.cpp
)
target_include_directories(hml_tests PRIVATE ${doctest_SOURCE_DIR})
# (for the test sources only: on the runtime's code they kept the compiler cache from sharing what it compiled)
target_compile_definitions(hml_tests PRIVATE HML_TEST_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(hml_tests PRIVATE hml_core)
if(MSVC)
  # C5285: doctest 2.4.11 specializes std::tuple (fixed upstream after the 2.4.11 release)
  target_compile_options(hml_tests PRIVATE /W4 /EHsc /wd5285)
else()
  target_compile_options(hml_tests PRIVATE -Wall -Wextra)
endif()

# Test sizes (as Google's): small - one process, no network, no waiting, run at every build (seconds); medium - mock
# servers on localhost, connections dropped and timeouts waited for, files locked (minutes). The medium ones are the files
# below; a new file is small. CI runs the small ones on every pull request, the medium ones on Linux there and on both
# systems after the merge. Large tests (Karakuri, a real PLC, the Raspberry Pi) are run by hand before a release.
set(HML_MEDIUM_TEST_FILES
  test_driver_enip.cpp test_driver_s7.cpp test_driver_fins.cpp test_driver_slmp.cpp test_driver_modbus.cpp
  test_driver_modbus_serial.cpp test_driver_mqtt.cpp test_driver_opcua.cpp test_driver_opcua_client.cpp
  test_deploy.cpp test_vnc.cpp test_key_service.cpp test_net_upload.cpp test_smtp.cpp test_smtp_socket.cpp
  test_logs.cpp test_log_large.cpp test_trend.cpp test_demo_projects.cpp test_screen_build.cpp
  test_security_actions.cpp test_fuzz_project_inputs.cpp)
list(TRANSFORM HML_MEDIUM_TEST_FILES PREPEND "*")
list(JOIN HML_MEDIUM_TEST_FILES "," HML_MEDIUM_FILTER)
add_test(NAME hml_tests_small COMMAND ${CMAKE_COMMAND} -DEXE=$<TARGET_FILE:hml_tests> -DMEDIUM=${HML_MEDIUM_FILTER} -DLIMIT=2
  -P ${CMAKE_CURRENT_SOURCE_DIR}/run_small.cmake)
set_tests_properties(hml_tests_small PROPERTIES LABELS small TIMEOUT 300)
add_test(NAME hml_tests_medium COMMAND hml_tests --source-file=${HML_MEDIUM_FILTER})
set_tests_properties(hml_tests_medium PROPERTIES LABELS medium TIMEOUT 900)
# The small tests in an order that is drawn, west of Greenwich (run_random.cmake): what a test leaves set for the next
# one, and what depends on the time zone of the machine. The CI runs it; the seed is printed.
add_test(NAME hml_tests_random COMMAND ${CMAKE_COMMAND} -DEXE=$<TARGET_FILE:hml_tests> -DMEDIUM=${HML_MEDIUM_FILTER}
  -P ${CMAKE_CURRENT_SOURCE_DIR}/run_random.cmake)
set_tests_properties(hml_tests_random PROPERTIES LABELS random TIMEOUT 300)

# The designer host's checks that need no window (tools/designer/test/host_test.cpp), where the designer is built
if(TARGET hml_designer_host_tests)
  # (built with hml_tests: CI builds that target alone before it runs the small tests)
  add_dependencies(hml_tests hml_designer_host_tests)
  add_test(NAME hml_designer_host COMMAND hml_designer_host_tests)
  set_tests_properties(hml_designer_host PROPERTIES LABELS small TIMEOUT 60)
endif()

# What root does for the runtime on a Raspberry Pi (tools/rpi: the units, sudoers, the install script), read as text
add_test(NAME rpi_units_check COMMAND ${CMAKE_COMMAND} -DRPI=${CMAKE_SOURCE_DIR}/tools/rpi -P ${CMAKE_CURRENT_SOURCE_DIR}/rpi_units_check.cmake)
set_tests_properties(rpi_units_check PROPERTIES LABELS small TIMEOUT 60)

# The scripts the README runs as ./<script> are executable in git (build.sh was not: "Permission denied" after a clone)
add_test(NAME scripts_executable COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_SOURCE_DIR} -P ${CMAKE_CURRENT_SOURCE_DIR}/scripts_executable.cmake)
set_tests_properties(scripts_executable PROPERTIES LABELS small TIMEOUT 60)

# Smoke test of the real runtime binary with the demo project. SDL's dummy video driver makes
# it headless, so it runs on CI too (the fbdev/drm backends need a real device and are skipped).
if(HML_BACKEND STREQUAL "sdl")
  add_test(NAME hml_runtime_smoke
    COMMAND ${CMAKE_COMMAND}
      -DEXE=$<TARGET_FILE:hml_runtime>
      -DPROJECT=${CMAKE_SOURCE_DIR}/projects/demo/project.json
      -DOUT=${CMAKE_BINARY_DIR}/smoke
      -P ${CMAKE_CURRENT_SOURCE_DIR}/smoke_runtime.cmake)
  set_tests_properties(hml_runtime_smoke PROPERTIES TIMEOUT 120)
endif()

# Every JSON example of README.md, README.ja.md and the skill passes `hml_runtime --check` as it is written (review 5,
# MD7: five examples of the README and one of the skill did not, and nothing had run them): tools/doc_examples.py
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
  add_test(NAME doc_examples COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tools/doc_examples.py $<TARGET_FILE:hml_runtime> ${CMAKE_BINARY_DIR}/doc_examples)
  set_tests_properties(doc_examples PROPERTIES TIMEOUT 600)
endif()

# hml_designer --help says what the command line takes and ends (it opened the designer); an option it does not know too
if(TARGET hml_designer)
  add_test(NAME hml_designer_usage COMMAND hml_designer --help)
  set_tests_properties(hml_designer_usage PROPERTIES TIMEOUT 30 PASS_REGULAR_EXPRESSION "usage: hml_designer")
  add_test(NAME hml_designer_unknown_option COMMAND hml_designer --no-such-option)
  set_tests_properties(hml_designer_unknown_option PROPERTIES TIMEOUT 30 PASS_REGULAR_EXPRESSION "unknown option, or an option without its value: --no-such-option")
endif()

# hml_runtime --check on the demo project: no window and no device on any backend; exit code 0 = no problems.
add_test(NAME hml_runtime_check COMMAND hml_runtime ${CMAKE_SOURCE_DIR}/projects/demo/project.json --check
  --render main,${CMAKE_BINARY_DIR}/check_main.png)
set_tests_properties(hml_runtime_check PROPERTIES TIMEOUT 120 PASS_REGULAR_EXPRESSION "no problems")

# the same in a folder with Japanese letters and a space in its name
add_test(NAME hml_runtime_check_nonascii COMMAND ${CMAKE_COMMAND} -DEXE=$<TARGET_FILE:hml_runtime>
  -DSRC=${CMAKE_SOURCE_DIR}/projects/demo -DOUT=${CMAKE_BINARY_DIR} -P ${CMAKE_CURRENT_SOURCE_DIR}/check_nonascii.cmake)
set_tests_properties(hml_runtime_check_nonascii PROPERTIES TIMEOUT 120)
add_test(NAME hml_runtime_check_usability_start COMMAND ${CMAKE_COMMAND} -DEXE=$<TARGET_FILE:hml_runtime>
  -DOUT=${CMAKE_BINARY_DIR} -P ${CMAKE_CURRENT_SOURCE_DIR}/check_usability_start.cmake)
set_tests_properties(hml_runtime_check_usability_start PROPERTIES TIMEOUT 120)

# --check --json: the findings as JSON (#635)
add_test(NAME hml_runtime_check_json COMMAND ${CMAKE_COMMAND} -DEXE=$<TARGET_FILE:hml_runtime> -DOUT=${CMAKE_BINARY_DIR}
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_json.cmake)
set_tests_properties(hml_runtime_check_json PROPERTIES TIMEOUT 120)

# --check --set of a tag of the runtime is drawn (#644)
add_test(NAME hml_runtime_check_set_sys COMMAND ${CMAKE_COMMAND} -DEXE=$<TARGET_FILE:hml_runtime>
  -DSRC=${CMAKE_SOURCE_DIR}/projects/showcase35 -DOUT=${CMAKE_BINARY_DIR} -P ${CMAKE_CURRENT_SOURCE_DIR}/check_set_sys.cmake)
set_tests_properties(hml_runtime_check_set_sys PROPERTIES TIMEOUT 120)
add_test(NAME hml_runtime_check_user COMMAND ${CMAKE_COMMAND} -DEXE=$<TARGET_FILE:hml_runtime> -DOUT=${CMAKE_BINARY_DIR}
  -P ${CMAKE_CURRENT_SOURCE_DIR}/check_user.cmake)
set_tests_properties(hml_runtime_check_user PROPERTIES TIMEOUT 120)
add_test(NAME hml_runtime_check_render_same COMMAND ${CMAKE_COMMAND} -DEXE=$<TARGET_FILE:hml_runtime>
  -DSRC=${CMAKE_SOURCE_DIR}/projects -DOUT=${CMAKE_BINARY_DIR} -P ${CMAKE_CURRENT_SOURCE_DIR}/check_render_same.cmake)
set_tests_properties(hml_runtime_check_render_same PROPERTIES TIMEOUT 120)

# Every screen of projects/ drawn as tests/golden has it, pixel for pixel (#800): tests/golden_render.cmake;
# tools/update_goldens.sh draws them again. hml_golden_diff writes the picture of what differs.
add_executable(hml_golden_diff golden_diff.cpp)
target_link_libraries(hml_golden_diff PRIVATE hml_miniz)
add_test(NAME hml_runtime_golden COMMAND ${CMAKE_COMMAND} -DEXE=$<TARGET_FILE:hml_runtime> -DDIFF=$<TARGET_FILE:hml_golden_diff>
  -DSRC=${CMAKE_SOURCE_DIR}/projects -DGOLD=${CMAKE_SOURCE_DIR}/tests/golden -DOUT=${CMAKE_BINARY_DIR}
  -P ${CMAKE_CURRENT_SOURCE_DIR}/golden_render.cmake)
set_tests_properties(hml_runtime_golden PROPERTIES TIMEOUT 300)

# hml_runtime --test <scenario>: the steps, the exit code (#491)
add_test(NAME hml_runtime_scenario COMMAND ${CMAKE_COMMAND} -DEXE=$<TARGET_FILE:hml_runtime>
  -DSRC=${CMAKE_CURRENT_SOURCE_DIR}/assets/scenario -DOUT=${CMAKE_BINARY_DIR} -P ${CMAKE_CURRENT_SOURCE_DIR}/scenario_cli.cmake)
set_tests_properties(hml_runtime_scenario PROPERTIES TIMEOUT 120)   # (needs hml_runtime: not "small", which CI runs after building hml_tests alone)

# hml_runtime --capabilities / --capabilities-json read the project and start nothing (review 4 SEC21)
set(_hml_caps_run 0)
if(HML_BACKEND STREQUAL "sdl")
  set(_hml_caps_run 1)
endif()
add_test(NAME hml_runtime_capabilities_static COMMAND ${CMAKE_COMMAND} -DEXE=$<TARGET_FILE:hml_runtime> -DOUT=${CMAKE_BINARY_DIR}
  -DRUN=${_hml_caps_run} -P ${CMAKE_CURRENT_SOURCE_DIR}/capabilities_static.cmake)
set_tests_properties(hml_runtime_capabilities_static PROPERTIES TIMEOUT 120)

# The runtime trial of the Raspberry Pi service (tools/rpi/hml.service): its shell, as systemd runs it
if(NOT WIN32)
  add_test(NAME rpi_service_trial COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/rpi_service_trial.sh ${CMAKE_SOURCE_DIR}/tools/rpi/hml.service)
  # What root runs for System > Network > Apply (tools/rpi/hml-net): the values it lets through to nmcli (a stub)
  add_test(NAME rpi_hml_net COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/rpi_hml_net.sh ${CMAKE_SOURCE_DIR}/tools/rpi/hml-net)
  set_tests_properties(rpi_hml_net PROPERTIES LABELS small TIMEOUT 60)
  # A runtime sent over SSH by the designer (tools/designer/host/runtime_swap.sh): checked, kept as .prev, on trial
  add_test(NAME ssh_runtime_swap COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/ssh_runtime_swap.sh ${CMAKE_SOURCE_DIR}/tools/designer/host/runtime_swap.sh
    ${CMAKE_SOURCE_DIR}/tools/rpi/hml.service)
  set_tests_properties(ssh_runtime_swap PROPERTIES LABELS small TIMEOUT 60)
endif()

# Designer renderer (HTML/JS) unit tests: plain Node, no packages (node --test, Node 18+).
find_program(HML_NODE node)
if(HML_NODE)
  add_test(NAME designer_js COMMAND ${HML_NODE} --test ${CMAKE_SOURCE_DIR}/tools/designer/test/model.test.js)
  # (random sequences of editing operations: one undo step each, a selection that exists, no unknown key)
  add_test(NAME designer_random COMMAND ${HML_NODE} --test ${CMAKE_SOURCE_DIR}/tools/designer/test/model_random.test.js)
  set_tests_properties(designer_random PROPERTIES LABELS small TIMEOUT 60)
  # The keys the runtime reads against the table of keys (schema.js), the designer's hints and the README (issue #452 U0)
  add_test(NAME spec_drift COMMAND ${HML_NODE} --test ${CMAKE_SOURCE_DIR}/tools/spec_drift.test.js)
  set_tests_properties(spec_drift PROPERTIES LABELS small TIMEOUT 60)
else()
  message(STATUS "node not found: the designer JS tests are not registered with CTest")
endif()
