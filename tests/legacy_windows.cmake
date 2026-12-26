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
# Validate the historical residue detector against its recorded frames.
# Live redraw coverage is provided separately by visual_preview_redraw.
find_program(TERMOLE_LEGACY_POWERSHELL powershell.exe)
if(TERMOLE_LEGACY_POWERSHELL)
  add_test(NAME release_preview_residue_control
    COMMAND "${CMAKE_COMMAND}" -E env --unset=PSModulePath --
      "${TERMOLE_LEGACY_POWERSHELL}" -NoProfile -ExecutionPolicy Bypass
      -File "${old}/tests/release/test-desktop-preview.ps1")
  set_tests_properties(release_preview_residue_control PROPERTIES TIMEOUT 120)
endif()

# Test-only static package. No public SDK or historical VT library is shipped.
if(MINGW AND CMAKE_OBJDUMP)
  set(sdk_libs termole_session termole_pty termole_gdi termole_tui termole_config
      termole_core termole_regex termole_unicode termole_script termole_quickjs termole_unicode_tables)
  set(sdk_files "")
  foreach(lib IN LISTS sdk_libs)
    list(APPEND sdk_files "$<TARGET_FILE:${lib}>")
  endforeach()
  foreach(test IN ITEMS t22_sdk_consumer t22_original_headers)
    add_test(NAME ${test} COMMAND "${CMAKE_COMMAND}"
      "-DROOT=${CMAKE_CURRENT_BINARY_DIR}/${test}" "-DTEST=${test}" "-DOLD=${old}"
      "-DSRC=${CMAKE_CURRENT_SOURCE_DIR}" "-DLIBS=${sdk_files}"
      "-DHELPER=$<TARGET_FILE:legacy_report>" "-DOBJDUMP=${CMAKE_OBJDUMP}"
      "-DGENERATOR=${CMAKE_GENERATOR}" "-DCXX=${CMAKE_CXX_COMPILER}"
      "-DMAKE=${CMAKE_MAKE_PROGRAM}" "-DCONFIG=$<CONFIG>"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/legacy_consumer.cmake")
    set_tests_properties(${test} PROPERTIES TIMEOUT 180 LABELS desktop RUN_SERIAL TRUE)
  endforeach()
endif()

# Reuse T26 stream checks with the current CLI spelling. Change only the
# command literals. Keep the original calls, diagnostics and assertions.
set(launcher_source "${old}/tests/launcher_test.cpp")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${launcher_source}")
file(READ "${launcher_source}" launcher)
string(REPLACE [=[L"--stdio "]=] [=[L"--pipe -e "]=] launcher "${launcher}")
string(REPLACE [=[L" --stdio "]=] [=[L" --pipe -e "]=] launcher "${launcher}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/launcher_streams.inc" CONTENT "@launcher@" @ONLY)
add_executable(legacy_launcher_streams tests/legacy_launcher_streams.cpp)
target_include_directories(legacy_launcher_streams PRIVATE "${CMAKE_CURRENT_BINARY_DIR}" "${old}/tests")
target_compile_definitions(legacy_launcher_streams PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
target_link_libraries(legacy_launcher_streams PRIVATE gdi32 user32)
if(MINGW)
  target_link_options(legacy_launcher_streams PRIVATE -municode)
endif()
add_test(NAME t26_launcher_streams COMMAND legacy_launcher_streams $<TARGET_FILE:termole>
  $<TARGET_FILE:legacy_report> "${CMAKE_CURRENT_BINARY_DIR}/legacy-launcher")
set_tests_properties(t26_launcher_streams PROPERTIES TIMEOUT 120 LABELS desktop RUN_SERIAL TRUE)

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
