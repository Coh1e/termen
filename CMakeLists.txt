cmake_minimum_required(VERSION 3.20)
project(Termen VERSION 0.4.0 LANGUAGES C CXX)
set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MINGW)
  add_link_options(-static)
endif()
if(MSVC)
  add_compile_options(/utf-8)
endif()

add_library(termole_unicode STATIC src/core/unicode.c src/core/utf8_encode.c src/core/grapheme.c)
target_include_directories(termole_unicode PUBLIC include PRIVATE src)

add_library(termole_core STATIC
  src/common/diagnostic.c
  src/gui/software.c
  src/gui/draw_list.c
  src/gui/box.c
  src/gui/bitmap.c
  src/gui/surface.c
  src/gui/render_rows.c
  src/gui/find.c
  src/gui/keyboard.c
  src/gui/mouse.c
  src/gui/launch_command.c
  src/gui/link_path.c
  src/core/cell.c
  src/common/simd.cpp
  src/core/ascii.c
  src/gui/pixel_ops.cpp
  src/core/capabilities.c
  src/ipc/session_protocol.c
  src/core/vt_bridge.cpp
  src/core/links.cpp
  src/core/search.cpp
  src/core/sixel.c
  src/core/terminal.cpp
  src/core/clipboard.cpp
  src/core/clipboard_reply.c
  src/core/notification.cpp
  src/core/utf8.cpp)
target_include_directories(termole_core PUBLIC include PRIVATE src)
string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" termole_cpu)
if(APPLE AND CMAKE_OSX_ARCHITECTURES)
  set(termole_cpu "${CMAKE_OSX_ARCHITECTURES}")
elseif(MSVC AND CMAKE_C_COMPILER_ARCHITECTURE_ID)
  string(TOLOWER "${CMAKE_C_COMPILER_ARCHITECTURE_ID}" termole_cpu)
endif()
if(termole_cpu MATCHES "^(amd64|x86_64|x64|i[3-6]86|x86)$")
  set(termole_sse2 src/core/ascii_sse2.c src/gui/pixel_sse2.c)
  set(termole_avx2 src/core/ascii_avx2.c src/gui/pixel_avx2.c)
  target_sources(termole_core PRIVATE ${termole_sse2} ${termole_avx2})
  target_compile_definitions(termole_core PRIVATE TERMOLE_X86_SIMD)
  if(MSVC)
    set_source_files_properties(${termole_avx2} PROPERTIES COMPILE_OPTIONS "/arch:AVX2")
    if(CMAKE_SIZEOF_VOID_P EQUAL 4)
      set_source_files_properties(${termole_sse2} PROPERTIES COMPILE_OPTIONS "/arch:SSE2")
    endif()
  else()
    set_source_files_properties(${termole_sse2} PROPERTIES COMPILE_OPTIONS "-msse2")
    set_source_files_properties(${termole_avx2} PROPERTIES COMPILE_OPTIONS "-mavx2")
  endif()
elseif(termole_cpu MATCHES "^(aarch64|arm64)$" AND NOT MSVC)
  target_sources(termole_core PRIVATE src/core/ascii_neon.c src/gui/pixel_neon.c)
  target_compile_definitions(termole_core PRIVATE TERMOLE_ARM64_SIMD)
endif()
find_package(Threads REQUIRED)
target_link_libraries(termole_core PUBLIC termole_unicode PRIVATE Threads::Threads)
if(TERMOLE_RENDER_TRACE)
  target_sources(termole_core PRIVATE src/common/render_trace.cpp)
  target_compile_definitions(termole_core PUBLIC TERMOLE_RENDER_TRACE=1)
endif()
if(UNIX)
  target_link_libraries(termole_core PRIVATE m)
endif()
target_compile_definitions(termole_core PRIVATE TERMOLE_MAJOR=${PROJECT_VERSION_MAJOR}
  TERMOLE_MINOR=${PROJECT_VERSION_MINOR} TERMOLE_PATCH=${PROJECT_VERSION_PATCH})

if(WIN32)
  target_sources(termole_core PRIVATE src/common/win_pipe_writer.c)
  add_library(termole_gdi STATIC src/gui/gdi_render.c src/gui/win_surface.c src/gui/color_font.c src/gui/win_clipboard.c)
  if(TERMOLE_GPU_GLYPHS)
    target_compile_definitions(termole_gdi PUBLIC TERMOLE_GPU_GLYPHS=1)
    target_sources(termole_gdi PRIVATE src/gui/win_glyph.c)
    target_link_libraries(termole_gdi PRIVATE d3dcompiler)
  endif()
  target_include_directories(termole_gdi PUBLIC src include)
  target_compile_definitions(termole_gdi PRIVATE _WIN32_WINNT=0x0A00)
  target_link_libraries(termole_gdi PUBLIC termole_core gdi32 user32 dwrite d2d1 shcore d3d11 dxguid dwmapi)
endif()

include(CTest)

add_library(termole_pty STATIC src/platform/pty.cpp)
target_include_directories(termole_pty PUBLIC src include)
target_link_libraries(termole_pty PUBLIC Threads::Threads)
if(WIN32)
  target_compile_features(termole_pty PUBLIC cxx_std_23)
  target_compile_definitions(termole_pty PUBLIC TERMOLE_STATIC UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
  target_sources(termole_pty PRIVATE src/common/win.cpp src/platform/windows_pty.cpp src/platform/conpty_runtime.cpp)
  add_library(termole_session STATIC src/api/api.cpp src/session/session.cpp)
  target_link_libraries(termole_session PUBLIC termole_pty termole_core)
  add_library(termole_view STATIC src/gui/cview.c apps/cgui/win_confirmation.c)
  target_link_libraries(termole_view PUBLIC termole_session termole_gdi PRIVATE termole_paste imm32 shell32)
  enable_language(RC)
  if(CMAKE_SIZEOF_VOID_P EQUAL 8 AND NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(ARM64|arm64|aarch64)$")
    set(conpty_dir "${CMAKE_CURRENT_SOURCE_DIR}/third_party/conpty/1.25.261109001")
    set(conpty_rc "${CMAKE_CURRENT_BINARY_DIR}/conpty.rc")
    file(GENERATE OUTPUT "${conpty_rc}" CONTENT
      "401 RCDATA \"${conpty_dir}/conpty.dll\"\n402 RCDATA \"${conpty_dir}/OpenConsole.exe\"\n")
    set_source_files_properties("${conpty_rc}" PROPERTIES OBJECT_DEPENDS
      "${conpty_dir}/conpty.dll;${conpty_dir}/OpenConsole.exe")
    add_library(conpty_resources OBJECT "${conpty_rc}")
    target_sources(termole_pty INTERFACE
      "$<$<STREQUAL:$<TARGET_PROPERTY:TYPE>,EXECUTABLE>:$<TARGET_OBJECTS:conpty_resources>>")
  endif()
  add_executable(termen apps/cgui/windows_entry.c)
  if(MINGW AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    execute_process(COMMAND "${CMAKE_CXX_COMPILER}" -print-file-name=default-manifest.o
      OUTPUT_VARIABLE default_manifest OUTPUT_STRIP_TRAILING_WHITESPACE)
  endif()
  set(termen_rc "${CMAKE_CURRENT_BINARY_DIR}/termen.rc")
  configure_file(src/termen.rc.in "${termen_rc}" @ONLY)
  if(EXISTS "${default_manifest}")
    # GCC automatically links default-manifest.o. Supply our own resource
    # object in that slot so the PE contains exactly one process manifest.
    set(resource_dir "${CMAKE_CURRENT_BINARY_DIR}/termen-resources")
    set(resource "${resource_dir}/default-manifest.o")
    add_custom_command(OUTPUT "${resource}"
      COMMAND "${CMAKE_COMMAND}" -E make_directory "${resource_dir}"
      COMMAND "${CMAKE_RC_COMPILER}" -O coff -i "${termen_rc}" -o "${resource}"
      WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/src"
      DEPENDS "${termen_rc}" src/termen.ico src/termen.manifest VERBATIM)
    # GCC consumes this via -B. Do not pass the object to the linker twice.
    set_source_files_properties("${resource}" PROPERTIES HEADER_FILE_ONLY TRUE)
    target_sources(termen PRIVATE "${resource}")
    set_property(TARGET termen APPEND PROPERTY LINK_DEPENDS "${resource}")
    target_link_options(termen PRIVATE "-B${resource_dir}/")
  else()
    set_source_files_properties("${termen_rc}" PROPERTIES OBJECT_DEPENDS
      "${CMAKE_CURRENT_SOURCE_DIR}/src/termen.ico;${CMAKE_CURRENT_SOURCE_DIR}/src/termen.manifest")
    target_sources(termen PRIVATE "${termen_rc}")
  endif()
  if(MINGW)
    target_link_options(termen PRIVATE -municode)
  endif()
else()
  add_library(termole_posix_pty STATIC src/platform/posix_pty.c)
  target_include_directories(termole_posix_pty PUBLIC src)
  target_link_libraries(termole_pty PRIVATE termole_posix_pty)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(termole_posix_pty PUBLIC util)
  endif()
endif()

if(NOT WIN32)
  add_library(termole_session STATIC src/platform/posix_session.cpp)
  target_link_libraries(termole_session PUBLIC termole_pty termole_core)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  find_package(X11 REQUIRED)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(XKBCOMMON REQUIRED IMPORTED_TARGET xkbcommon)
  find_package(Freetype REQUIRED)
  find_path(HARFBUZZ_INCLUDE_DIR hb-ft.h PATH_SUFFIXES harfbuzz REQUIRED)
  find_library(HARFBUZZ_LIBRARY NAMES harfbuzz REQUIRED)
  add_library(HarfBuzz::HarfBuzz UNKNOWN IMPORTED)
  set_target_properties(HarfBuzz::HarfBuzz PROPERTIES IMPORTED_LOCATION "${HARFBUZZ_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${HARFBUZZ_INCLUDE_DIR}")
  find_package(Fontconfig REQUIRED)
  add_executable(termen apps/cgui/x11.c apps/cgui/x11_confirmation.c apps/cgui/ft_font.c apps/cgui/desktop.c)
  target_link_libraries(termen PRIVATE ${CMAKE_DL_LIBS})
  target_link_libraries(termen PRIVATE termole_session X11::X11 PkgConfig::XKBCOMMON Freetype::Freetype Fontconfig::Fontconfig HarfBuzz::HarfBuzz)
  if(TARGET X11::Xrender)
    target_link_libraries(termen PRIVATE X11::Xrender)
    target_compile_definitions(termen PRIVATE TERMOLE_XRENDER)
  endif()
  if(TARGET X11::Xrandr)
    target_link_libraries(termen PRIVATE X11::Xrandr)
    target_compile_definitions(termen PRIVATE TERMOLE_XRANDR)
  endif()
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND TERMOLE_GPU_GLYPHS)
  find_path(GL_HEADERS GL/glx.h REQUIRED)
  find_library(GL_LIBRARY NAMES GL libGL.so.1 REQUIRED)
  add_library(termole_gl STATIC src/gui/gl_glyph.c)
  target_include_directories(termole_gl PUBLIC src ${GL_HEADERS})
  target_compile_definitions(termole_gl PUBLIC TERMOLE_GPU_GLYPHS=1)
  target_link_libraries(termole_gl PUBLIC termole_core X11::X11 ${GL_LIBRARY})
  target_link_libraries(termen PRIVATE termole_gl)
  if(TERMOLE_GL_PROBE)
    target_compile_definitions(termole_gl PUBLIC TERMOLE_GL_PROBE=1)
  endif()
endif()

if(APPLE)
  find_library(APPKIT AppKit REQUIRED)
  find_library(CORE_TEXT CoreText REQUIRED)
  find_library(CORE_GRAPHICS CoreGraphics REQUIRED)
  find_library(CORE_FOUNDATION CoreFoundation REQUIRED)
  add_executable(termen apps/cgui/macos.c)
  target_link_libraries(termen PRIVATE termole_session objc
    ${APPKIT} ${CORE_TEXT} ${CORE_GRAPHICS} ${CORE_FOUNDATION})
endif()

add_library(termen_process STATIC apps/cgui/pipe_job.c apps/cgui/child_process.c
  apps/cgui/spawn_args.cpp)
target_include_directories(termen_process PUBLIC apps/cgui include src)
target_link_libraries(termen_process PRIVATE termole_core Threads::Threads)

add_library(termen_files STATIC apps/cgui/script_files.c apps/cgui/module_url.c)
target_include_directories(termen_files PRIVATE src)
target_link_libraries(termen_files PRIVATE termole_core)
if(WIN32)
  target_link_libraries(termen_files PRIVATE bcrypt)
endif()

add_library(termole_config STATIC apps/cgui/spawn.c apps/cgui/bell.c apps/cgui/notice_command.c
  src/gui/regex_rules.c apps/cgui/notice_file.c apps/cgui/launch.c apps/cgui/http_task.c apps/cgui/config.c apps/cgui/startup.c apps/cgui/script.c)
target_include_directories(termole_config PUBLIC apps/cgui include src)
add_library(termen_startup OBJECT apps/cgui/cli.c)
target_link_libraries(termen_startup PUBLIC termole_config termole_share)
if(WIN32)
  target_sources(termen_startup PRIVATE apps/cgui/main.c apps/cgui/tray.c)
  target_link_libraries(termen_startup PUBLIC termole_view uuid)
endif()
target_link_libraries(termen PRIVATE termen_startup)

# Use the pinned local archive, without a download step or a platform script.
include(third_party/luajit/luajit.cmake)
add_library(termole_lua STATIC src/script/runtime.c)
target_include_directories(termole_lua PUBLIC src)
target_link_libraries(termole_lua PUBLIC termole_luajit PRIVATE termole_unicode)
include(third_party/libregexp/libregexp.cmake)
set(lua_header "")
foreach(module IN ITEMS init json ui)
  set(lua_entry "${CMAKE_CURRENT_SOURCE_DIR}/lua/termen/${module}.lua")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${lua_entry}")
  file(READ "${lua_entry}" lua_bytes HEX)
  string(REGEX REPLACE "(..)" "0x\\1," lua_data "${lua_bytes}")
  string(APPEND lua_header "static const unsigned char termen_${module}[] = {${lua_data}};\n")
endforeach()
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/termen_lua.h" CONTENT "${lua_header}")
add_library(termen_lua_modules STATIC apps/cgui/lua_modules.c)
target_include_directories(termen_lua_modules PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(termen_lua_modules PUBLIC termole_lua PRIVATE termen_files)
target_link_libraries(termole_config PRIVATE termen_process termen_files termole_core Threads::Threads termen_lua_modules)
if(WIN32)
  target_sources(termole_config PRIVATE apps/cgui/plugins.c apps/cgui/plugin_menu.c)
  target_link_libraries(termole_config PRIVATE bcrypt termole_script winhttp)
else()
  find_package(CURL 7.62 REQUIRED)
  target_link_libraries(termole_config PRIVATE CURL::libcurl)
endif()

# Keep the single-file executable self-contained, including license texts.
set(license_header "static const unsigned char termole_licenses[] = {\n")
foreach(notice IN ITEMS LICENSE third_party/luajit/LICENSE third_party/conpty/1.25.261109001/LICENSE
    third_party/libregexp/LICENSE third_party/unicode/LICENSE THIRD_PARTY_NOTICES.md)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${notice}")
  file(READ "${CMAKE_CURRENT_SOURCE_DIR}/${notice}" bytes HEX)
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," data "${bytes}")
  string(APPEND license_header "${data}10,\n")
endforeach()
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/termole_licenses.h"
  CONTENT "${license_header}0};\n")
target_include_directories(termen_startup PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_definitions(termen_startup PRIVATE TERMOLE_VERSION="${PROJECT_VERSION}")

include(GNUInstallDirs)
set(manual_template "${CMAKE_CURRENT_SOURCE_DIR}/docs/termen.1.in")
add_executable(termen_documents src/cli/documents.cpp)
target_include_directories(termen_documents PRIVATE src)
add_custom_command(OUTPUT termen_help.h termen.1
  COMMAND termen_documents "${manual_template}" "${PROJECT_VERSION}" termen_help.h termen.1
  DEPENDS termen_documents "${manual_template}" VERBATIM)
add_custom_target(cli_documents DEPENDS termen_help.h termen.1)
add_dependencies(termen_startup cli_documents)
add_library(termen_cli STATIC src/cli/parser.cpp)
target_include_directories(termen_cli PUBLIC src)
install(TARGETS termen RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
if(UNIX)
  install(DIRECTORY lua types examples DESTINATION "${CMAKE_INSTALL_DATADIR}/termen")
  install(FILES docs/termen.texi DESTINATION "${CMAKE_INSTALL_DATADIR}/termen")
  install(FILES docs/termen.lua.5 DESTINATION "${CMAKE_INSTALL_MANDIR}/man5")
  install(FILES docs/termen-script.7 DESTINATION "${CMAKE_INSTALL_MANDIR}/man7")
  install(FILES "${CMAKE_CURRENT_BINARY_DIR}/termen.1" DESTINATION "${CMAKE_INSTALL_MANDIR}/man1")
endif()

if(WIN32 OR (CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$"))
  set(asset_dir "${CMAKE_CURRENT_BINARY_DIR}/dist")
  if(WIN32)
    set(asset_name "termen.exe")
  else()
    set(asset_name "termen-linux-x86_64.tar.gz")
  endif()
  add_custom_target(release_artifact
    COMMAND "${CMAKE_COMMAND}" "-Dconfig=$<CONFIG>" "-Ddest=${asset_dir}" "-Dname=${asset_name}"
      "-Dexe=$<TARGET_FILE_NAME:termen>" "-Dmanual=${CMAKE_CURRENT_BINARY_DIR}/termen.1" -P "${CMAKE_CURRENT_SOURCE_DIR}/release.cmake"
    WORKING_DIRECTORY "$<TARGET_FILE_DIR:termen>"
    BYPRODUCTS "${asset_dir}/${asset_name}" "${asset_dir}/${asset_name}.sha256"
    DEPENDS termen VERBATIM)
endif()

add_library(termole_paste STATIC src/gui/paste.c)
target_include_directories(termole_paste PRIVATE src)
target_link_libraries(termole_paste PUBLIC termole_core)
if(NOT WIN32)
  target_link_libraries(termen PRIVATE termole_paste)
endif()

add_library(termole_tui STATIC apps/cgui/tui.c apps/cgui/tui_ipc.c)
target_include_directories(termole_tui PRIVATE src)
target_link_libraries(termole_tui PUBLIC termole_core PRIVATE termen_files termen_lua_modules termen_process termole_config)
add_library(termole_script STATIC src/script/script.c src/api/free.c)
target_include_directories(termole_script PUBLIC include PRIVATE src)
target_compile_definitions(termole_script PUBLIC TERMOLE_STATIC)
target_link_libraries(termole_script PRIVATE termole_lua)
target_link_libraries(termole_session PUBLIC termole_tui termole_script)

add_library(termole_share STATIC src/cli/usage.cpp
  src/ipc/share.c src/ipc/metadata.cpp src/ipc/server.cpp src/ipc/hosted.cpp src/ipc/hosted_streams.cpp)
target_link_libraries(termole_share PUBLIC termole_pty PRIVATE termen_cli termole_core)
if(WIN32)
  target_sources(termole_share PRIVATE src/ipc/local_transport_windows.cpp)
  target_link_libraries(termole_share PRIVATE advapi32)
else()
  target_sources(termole_share PRIVATE src/ipc/local_transport_posix.cpp)
endif()

if(BUILD_TESTING)
  add_subdirectory(tests)
endif()
