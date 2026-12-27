cmake_minimum_required(VERSION 3.28)
set(prefix "${ROOT}/package")
set(example "${prefix}/share/termole/examples/sdk-host")
set(client "${ROOT}/consumer")
file(MAKE_DIRECTORY "${prefix}/lib/cmake/termole" "${prefix}/include/termole" "${example}" "${client}")
if("${TEST}" STREQUAL "t22_original_headers")
  file(COPY "${OLD}/include/termole" DESTINATION "${prefix}/include")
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

function(run label)
  set(log "${ROOT}/${label}.log")
  execute_process(COMMAND ${ARGN} WORKING_DIRECTORY "${ROOT}" OUTPUT_FILE "${log}"
    ERROR_FILE "${log}" RESULT_VARIABLE result)
  if(NOT result STREQUAL "0")
    file(READ "${log}" detail)
    message(FATAL_ERROR "${label} failed (${result}): ${detail}")
  endif()
endfunction()

# Install through the generated export, then consume it from a different prefix.
set(stage "${ROOT}/install")
run(install "${CMAKE_COMMAND}" --install "${BUILD_DIR}" --config "${CONFIG}"
  --component LegacySdk --prefix "${stage}")
file(COPY "${stage}/lib" DESTINATION "${prefix}")

# Exercise CMake's real version selection and check every exported archive.
file(WRITE "${ROOT}/probe/CMakeLists.txt" [=[
cmake_minimum_required(VERSION 3.28)
project(ImportProbe LANGUAGES CXX)
find_package(Termole 999.0.0 QUIET CONFIG PATHS "${prefix}" NO_DEFAULT_PATH)
if(Termole_FOUND OR TARGET Termole::termole)
  message(FATAL_ERROR "Package accepted an incompatible major")
endif()
find_package(Termole ${expected} EXACT REQUIRED CONFIG PATHS "${prefix}" NO_DEFAULT_PATH)
string(REPLACE "|" ";" libs "${archives}")
get_property(imports DIRECTORY PROPERTY IMPORTED_TARGETS)
set(locations "")
foreach(target IN LISTS imports)
  if(target MATCHES "^Termole::")
    get_target_property(path "${target}" "IMPORTED_LOCATION_${config}")
    cmake_path(IS_PREFIX prefix "${path}" NORMALIZE inside)
    if(NOT inside OR NOT EXISTS "${path}")
      message(FATAL_ERROR "${target} did not relocate: ${path}")
    endif()
    list(APPEND locations "${path}")
  endif()
endforeach()
foreach(lib IN LISTS libs)
  get_filename_component(name "${lib}" NAME)
  if(NOT "${prefix}/lib/${name}" IN_LIST locations)
    message(FATAL_ERROR "Missing import: ${name}")
  endif()
endforeach()
message(STATUS "Verified relocated Termole ${Termole_VERSION}: ${locations}")
]=])
string(TOUPPER "${CONFIG}" upper)
list(JOIN LIBS "|" archives)
run(probe-configure "${CMAKE_COMMAND}" -S probe -B probe-build -G "${GENERATOR}"
  "-DCMAKE_CXX_COMPILER=${CXX}" "-DCMAKE_MAKE_PROGRAM=${MAKE}" "-Dconfig=${upper}"
  "-Dprefix=${prefix}" "-Dexpected=${VERSION}" "-Darchives=${archives}")

# Recreate the documentation fixture only in the legacy test package.
# An old SDK manual must never be installed by the product build.
foreach(path IN ITEMS README.md GLOSSARY.md THIRD_PARTY_NOTICES.md LICENSE
    docs/README.md docs/cli.md docs/config.md docs/sdk.md docs/cross-platform-build.md
    docs/agents/testing.md)
  get_filename_component(dir "${path}" DIRECTORY)
  file(COPY "${OLD}/${path}" DESTINATION "${prefix}/${dir}")
endforeach()
file(COPY "${OLD}/docs/adr" DESTINATION "${prefix}/docs" FILES_MATCHING PATTERN "*.md")
foreach(path IN ITEMS include/termole/termole.h include/termole/core.h include/termole/termole.hpp
    include/termole/script.h include/termole/cview.h
    lib/cmake/termole/termoleConfig.cmake lib/cmake/termole/termoleConfigVersion.cmake
    lib/cmake/termole/termoleTargets.cmake share/termole/examples/sdk-host/CMakeLists.txt
    share/termole/examples/sdk-host/main.cpp share/termole/examples/sdk-host/README.md
    docs/README.md docs/cli.md docs/config.md docs/sdk.md docs/cross-platform-build.md
    docs/adr/README.md docs/adr/0007-console-launcher-wait.md)
  if(NOT EXISTS "${prefix}/${path}")
    message(FATAL_ERROR "Missing test package file: ${path}")
  endif()
endforeach()
foreach(lib IN LISTS LIBS)
  get_filename_component(name "${lib}" NAME)
  file(SHA256 "${lib}" source_hash)
  file(SHA256 "${prefix}/lib/${name}" package_hash)
  if(NOT source_hash STREQUAL package_hash)
    message(FATAL_ERROR "Stale test package library: ${name}")
  endif()
endforeach()
file(GLOB_RECURSE obsolete "${prefix}/lib/*ghostty*" "${prefix}/lib/*zig*")
if(obsolete)
  message(FATAL_ERROR "Unexpected legacy dependency: ${obsolete}")
endif()

find_program(powershell powershell.exe REQUIRED)
set(check_markdown "${CMAKE_COMMAND}" -E env --unset=PSModulePath --
  "${powershell}" -NoProfile -ExecutionPolicy Bypass -File "${OLD}/tests/check_package_markdown.ps1")
set(fixture "${ROOT}/markdown-anchor-fixture")
file(MAKE_DIRECTORY "${fixture}")
file(WRITE "${fixture}/README.md" "[valid](target.md#present)\n[invalid](target.md#missing)\n")
file(WRITE "${fixture}/target.md" "# Present\n")
execute_process(COMMAND ${check_markdown} -Root "${fixture}"
  RESULT_VARIABLE result OUTPUT_VARIABLE diagnostic ERROR_VARIABLE diagnostic)
string(STRIP "${diagnostic}" diagnostic)
if(NOT result STREQUAL "1" OR NOT diagnostic STREQUAL "README.md:2: target.md#missing: missing anchor #missing")
  message(FATAL_ERROR "Unexpected anchor check (${result}): ${diagnostic}")
endif()
run(markdown-links ${check_markdown} -Root "${prefix}")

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
