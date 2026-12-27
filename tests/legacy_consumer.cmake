cmake_minimum_required(VERSION 3.28)
set(prefix "${ROOT}/package")
set(example "${prefix}/share/termole/examples/sdk-host")
set(client "${ROOT}/consumer")
file(MAKE_DIRECTORY "${prefix}/lib/cmake/termole" "${prefix}/include/termole" "${example}" "${client}")
if("${TEST}" STREQUAL "t22_original_headers")
  file(COPY "${OLD}/include/termole/termole.h" "${OLD}/include/termole/core.h"
    DESTINATION "${prefix}/include/termole")
else()
  file(COPY "${SRC}/include/termole" DESTINATION "${prefix}/include")
endif()
file(COPY "${OLD}/include/termole/termole.hpp" DESTINATION "${prefix}/include/termole")
file(COPY "${OLD}/examples/sdk-host/" DESTINATION "${example}")
file(COPY "${OLD}/tests/sdk-consumer/" DESTINATION "${client}")
file(COPY "${SRC}/src/gui/win_clipboard.h" "${SRC}/tests/legacy_clipboard.hpp" DESTINATION "${client}")

# Preserve all consumer assertions. Redirect only its clipboard calls.
file(READ "${client}/main.cpp" source)
# cmd opens the redirected file before echo writes its payload. Keep the
# original deadline and both assertions, but wait for the write as well.
set(paste_ready "wait_for([&] { return std::filesystem::exists(paste_file); }, 5000)")
string(FIND "${source}" "${paste_ready}" paste_offset)
if(paste_offset EQUAL -1)
  message(FATAL_ERROR "Unexpected legacy paste probe")
endif()
string(REPLACE "${paste_ready}"
  [=[wait_for([&] { return std::filesystem::exists(paste_file) &&
      file_contents(paste_file).find("SDK-PASTE-OK") != std::string::npos; }, 5000)]=]
  source "${source}")
string(REPLACE "#include <objbase.h>" "#include <objbase.h>\n#include \"legacy_clipboard.hpp\"" source "${source}")
foreach(pair IN ITEMS OpenClipboard:open EmptyClipboard:empty GetClipboardData:get SetClipboardData:set CloseClipboard:close)
  string(REPLACE ":" ";" names "${pair}")
  list(GET names 0 original)
  list(GET names 1 local)
  string(REPLACE "::${original}(" "::isolated::${local}(" source "${source}")
endforeach()
file(WRITE "${client}/main.cpp" "${source}")

# PW_RENDERFULLCONTENT can return a stale or all-black compositor image
# for a visible child. Capture its client DC directly, retaining the original
# pixel thresholds and the full-window capture for the top-level host.
file(READ "${client}/capture.cpp" capture)
string(REPLACE "::PrintWindow(hwnd, memory, PW_RENDERFULLCONTENT)"
  "::PrintWindow(hwnd, memory, (GetWindowLongPtrW(hwnd,GWL_STYLE) & WS_CHILD) ? PW_CLIENTONLY : PW_RENDERFULLCONTENT)"
  capture "${capture}")
file(WRITE "${client}/capture.cpp" "${capture}")

set(deps "")
foreach(lib IN LISTS LIBS)
  get_filename_component(name "${lib}" NAME)
  file(COPY_FILE "${lib}" "${prefix}/lib/${name}" ONLY_IF_DIFFERENT)
  if(NOT primary)
    set(primary "${name}")
  else()
    list(APPEND deps "\${base}/lib/${name}")
  endif()
endforeach()
set(package_config [=[
get_filename_component(base "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
add_library(Termole::termole STATIC IMPORTED)
set_target_properties(Termole::termole PROPERTIES
  IMPORTED_CONFIGURATIONS "@UPPER@"
  IMPORTED_LOCATION_@UPPER@ "${base}/lib/@primary@"
  INTERFACE_COMPILE_DEFINITIONS TERMOLE_STATIC
  INTERFACE_INCLUDE_DIRECTORIES "${base}/include"
  INTERFACE_LINK_LIBRARIES "@deps@;gdi32;user32;dwrite;d2d1;shcore;d3d11;dxguid;dwmapi;imm32;shell32;bcrypt")
]=])
string(TOUPPER "${CONFIG}" UPPER)
string(CONFIGURE "${package_config}" package_config @ONLY)
file(WRITE "${prefix}/lib/cmake/termole/TermoleConfig.cmake" "${package_config}")

function(run label)
  set(log "${ROOT}/${label}.log")
  execute_process(COMMAND ${ARGN} WORKING_DIRECTORY "${ROOT}" OUTPUT_FILE "${log}"
    ERROR_FILE "${log}" RESULT_VARIABLE result)
  if(NOT result STREQUAL "0")
    file(READ "${log}" detail)
    message(FATAL_ERROR "${label} failed (${result}): ${detail}")
  endif()
endfunction()

foreach(name IN ITEMS client example)
  run(${name}-configure "${CMAKE_COMMAND}" -S "${${name}}" -B "${name}-build" -G "${GENERATOR}"
    "-DCMAKE_CXX_COMPILER=${CXX}" "-DCMAKE_MAKE_PROGRAM=${MAKE}" "-DCMAKE_BUILD_TYPE=${CONFIG}"
    "-DTERMOLE_PACKAGE_ROOT=${prefix}" "-DCMAKE_PREFIX_PATH=${prefix}"
    "-DTermole_DIR=${prefix}/lib/cmake/termole"
    -DCMAKE_EXE_LINKER_FLAGS=-static -DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF
    -DCMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY=OFF)
  run(${name}-build "${CMAKE_COMMAND}" --build "${name}-build")
endforeach()
if(NOT EXISTS "${ROOT}/example-build/termole-sdk-host.exe")
  message(FATAL_ERROR "Missing example host")
endif()
set(exe "${ROOT}/client-build/termole-sdk-consumer.exe")
run(imports "${OBJDUMP}" -p "${exe}")
file(READ "${ROOT}/imports.log" imports)
if(NOT imports MATCHES "DLL Name:" OR imports MATCHES "Clipboard")
  message(FATAL_ERROR "Cannot establish clipboard isolation")
endif()
string(RANDOM LENGTH 10 run_id)
set(artifacts "${ROOT}/artifacts-${run_id}")
run(consumer "${exe}" --helper "${HELPER}" --artifacts "${artifacts}")
file(READ "${ROOT}/consumer.log" log)
message(STATUS "Process-local clipboard. Artifacts: ${artifacts}")
if(log MATCHES "SKIP:")
  message(FATAL_ERROR "Consumer skipped checks: ${log}")
endif()
foreach(view IN ITEMS view host)
  file(SIZE "${artifacts}/t22-sdk-${view}.png" bytes)
  file(READ "${artifacts}/t22-sdk-${view}.stats.txt" stats)
  if(NOT bytes OR NOT stats MATCHES "inkPixels=[1-9]" OR NOT stats MATCHES "printWindow=true")
    message(FATAL_ERROR "No ${view} pixels")
  endif()
  message(STATUS "${view}: ${stats}")
endforeach()
