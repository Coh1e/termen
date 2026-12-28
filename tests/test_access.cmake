# CTest loads this before registering the first test, including for -R and -j.
if(NOT DEFINED ENV{TERMOLE_CHECK_LEASE})
  message(FATAL_ERROR "Run termole_check from the build directory instead of direct ctest")
endif()
execute_process(COMMAND "${runner}" --verify RESULT_VARIABLE verified)
if(NOT verified STREQUAL "0")
  message(FATAL_ERROR "No active isolated Termole test lease")
endif()
