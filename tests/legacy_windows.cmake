add_executable(legacy_report "${TERMOLE_LEGACY_TEST_ROOT}/tests/cli_report_helper.cpp")
if(MINGW)
  target_link_options(legacy_report PRIVATE -municode)
endif()
add_test(NAME t13_cli_applet COMMAND "${CMAKE_COMMAND}" "-DAPP=$<TARGET_FILE:termole>"
  "-DHELPER=$<TARGET_FILE:legacy_report>" "-DROOT=${CMAKE_CURRENT_BINARY_DIR}/legacy-cli-applet"
  -P "${TERMOLE_LEGACY_TEST_ROOT}/tests/run_cli_applet.cmake")
add_test(NAME t14_cli_config COMMAND "${CMAKE_COMMAND}" "-DAPP=$<TARGET_FILE:termole>"
  "-DHELPER=$<TARGET_FILE:legacy_report>" "-DROOT=${CMAKE_CURRENT_BINARY_DIR}/legacy-cli-config"
  -P "${TERMOLE_LEGACY_TEST_ROOT}/tests/run_cli_config.cmake")
set_tests_properties(t13_cli_applet t14_cli_config PROPERTIES TIMEOUT 100 LABELS desktop)

# Compile the old callers against their own headers and link today's implementation.
set(old "${TERMOLE_LEGACY_TEST_ROOT}")
add_executable(legacy_pipe_helper "${old}/tests/pipe_helper.cpp")
add_executable(legacy_pipe_e2e "${old}/tests/pipe_e2e_test.cpp")
target_include_directories(legacy_pipe_e2e BEFORE PRIVATE "${old}/include")
target_link_libraries(legacy_pipe_e2e PRIVATE termole_session)
if(MINGW)
  target_link_options(legacy_pipe_helper PRIVATE -municode)
  target_link_options(legacy_pipe_e2e PRIVATE -municode)
endif()
add_test(NAME t25_pipe_e2e COMMAND legacy_pipe_e2e $<TARGET_FILE:termole>
  $<TARGET_FILE:legacy_pipe_helper> "${CMAKE_CURRENT_BINARY_DIR}/legacy-pipe-e2e")
set_tests_properties(t25_pipe_e2e PROPERTIES TIMEOUT 120 LABELS desktop)

add_executable(legacy_script "${old}/tests/script_stub_test.c")
target_include_directories(legacy_script BEFORE PRIVATE "${old}/include" "${old}/src")
target_compile_definitions(legacy_script PRIVATE TERMOLE_WITH_QUICKJS)
target_link_libraries(legacy_script PRIVATE termole_script)
add_test(NAME script_abi_stub COMMAND legacy_script "${old}/examples/markdown-quote.js")
set_tests_properties(script_abi_stub PROPERTIES TIMEOUT 10)
if(CMAKE_BUILD_TYPE STREQUAL "Release")
  add_test(NAME conventions_quickjs_size COMMAND "${CMAKE_COMMAND}"
    "-DEXE=$<TARGET_FILE:legacy_script>" -DMAX_BYTES=8388608 -P "${old}/cmake/CheckSize.cmake")
endif()

add_executable(legacy_cgui WIN32 "${old}/apps/cgui/main.c")
add_executable(legacy_host WIN32 "${old}/apps/host/main.cpp" "${old}/apps/common/smoke.cpp")
target_compile_definitions(legacy_host PRIVATE TERMOLE_ENABLE_SMOKE)
foreach(target IN ITEMS legacy_cgui legacy_host)
  target_include_directories(${target} BEFORE PRIVATE "${old}/include" "${old}/apps")
  target_link_libraries(${target} PRIVATE termole_session)
  if(MINGW)
    target_link_options(${target} PRIVATE -municode)
  endif()
endforeach()
add_test(NAME cgui_smoke COMMAND legacy_cgui --smoke)
add_test(NAME t01_host_smoke COMMAND "${CMAKE_COMMAND}" "-DAPP=$<TARGET_FILE:legacy_host>"
  "-DRESULT=${CMAKE_CURRENT_BINARY_DIR}/host-smoke.txt" -P "${old}/tests/run_smoke.cmake")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/smoke-empty.toml" "[main]\n")
add_test(NAME t01_standalone_smoke COMMAND "${CMAKE_COMMAND}" "-DAPP=$<TARGET_FILE:termole>"
  "-DAPP_ARGS=--gui -c smoke-empty.toml --script \"${CMAKE_CURRENT_SOURCE_DIR}/tests/standalone_smoke.js\""
  "-DRESULT=${CMAKE_CURRENT_BINARY_DIR}/standalone-smoke.txt" -P "${old}/tests/run_smoke.cmake")
set_tests_properties(cgui_smoke t01_host_smoke t01_standalone_smoke PROPERTIES TIMEOUT 55 LABELS desktop)
