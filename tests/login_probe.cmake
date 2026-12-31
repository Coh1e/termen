# Keep the empty argument literal. CMake list expansion can discard it.
function(check_child expected explicit_child)
  file(WRITE login.result "did not run")
  if(explicit_child)
    execute_process(COMMAND "${exe}" ${ARGN} "${probe}" "中文 a" "" "a\"b" "tail\\"
      RESULT_VARIABLE status TIMEOUT 10)
  else()
    execute_process(COMMAND "${exe}" ${ARGN} RESULT_VARIABLE status TIMEOUT 10)
  endif()
  file(READ login.result actual)
  if(NOT status STREQUAL "0" OR NOT actual STREQUAL expected)
    message(FATAL_ERROR "${ARGN}: child status ${status}, argv[0] ${actual}, expected ${expected}")
  endif()
endfunction()
