# A 1000-row grid is valid at the CLI, but a 36px face exceeds the Windows client limit.
string(RANDOM LENGTH 16 token)
set(marker "${CMAKE_CURRENT_BINARY_DIR}/oversize-child-${token}")
execute_process(COMMAND "${APP}" -c "${CONFIG}" -W 80x1000 -e "${CMAKE_COMMAND}" -E touch "${marker}"
  RESULT_VARIABLE result ERROR_VARIABLE diagnostic TIMEOUT 10)
if(EXISTS "${marker}" OR NOT result STREQUAL "1" OR NOT diagnostic MATCHES "invalid initial client size")
  message(FATAL_ERROR "Expected a client size rejection before launching the child, got ${result} ${diagnostic}")
endif()
