cmake_minimum_required(VERSION 3.20)
project(Termole VERSION 0.3.0 LANGUAGES C CXX)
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

add_library(termole_unicode STATIC src/core/unicode.c src/core/utf8_encode.c)
target_include_directories(termole_unicode PUBLIC include PRIVATE src)

add_library(termole_core STATIC
  src/gui/software.c
  src/gui/keyboard.c
  src/gui/mouse.c
  src/gui/paste.c
  src/core/cell.c
  src/ipc/session_protocol.c
  src/core/vt_bridge.cpp
  src/core/links.cpp
  src/core/terminal.cpp
  src/core/notification.cpp
  src/core/utf8.cpp)
target_include_directories(termole_core PUBLIC include PRIVATE src)
target_link_libraries(termole_core PUBLIC termole_unicode)
target_compile_definitions(termole_core PRIVATE TERMOLE_MAJOR=${PROJECT_VERSION_MAJOR}
  TERMOLE_MINOR=${PROJECT_VERSION_MINOR} TERMOLE_PATCH=${PROJECT_VERSION_PATCH})

if(WIN32)
  add_library(termole_gdi STATIC src/gui/gdi_render.c src/gui/color_font.c src/gui/win_clipboard.c)
  target_include_directories(termole_gdi PUBLIC src include)
  target_link_libraries(termole_gdi PUBLIC termole_core gdi32 user32 dwrite)
endif()

include(CTest)
if(BUILD_TESTING)
  add_executable(unicode_test tests/unicode_test.c)
  target_include_directories(unicode_test PRIVATE src)
  target_link_libraries(unicode_test PRIVATE termole_unicode)
  add_test(NAME unicode_c COMMAND unicode_test)
  add_executable(paste_test tests/paste_test.c)
  target_include_directories(paste_test PRIVATE src)
  target_link_libraries(paste_test PRIVATE termole_core)
  add_test(NAME paste COMMAND paste_test)
  add_executable(mouse_test tests/mouse_test.c)
  target_include_directories(mouse_test PRIVATE src)
  target_link_libraries(mouse_test PRIVATE termole_core)
  add_test(NAME mouse COMMAND mouse_test)
  add_executable(keyboard_test tests/keyboard_test.c)
  target_include_directories(keyboard_test PRIVATE src)
  target_link_libraries(keyboard_test PRIVATE termole_core)
  add_test(NAME keyboard COMMAND keyboard_test)
  add_executable(software_test tests/software_test.c)
  target_include_directories(software_test PRIVATE src)
  target_link_libraries(software_test PRIVATE termole_core)
  add_test(NAME software COMMAND software_test)
  add_executable(links_test tests/links_test.c)
  target_include_directories(links_test PRIVATE src)
  target_link_libraries(links_test PRIVATE termole_core)
  add_test(NAME links COMMAND links_test)
  add_executable(vt_adapter_test tests/vt_adapter_test.c)
  target_link_libraries(vt_adapter_test PRIVATE termole_core)
  add_test(NAME vt_adapter COMMAND vt_adapter_test)
  add_executable(command_output_test tests/command_output.c)
  target_link_libraries(command_output_test PRIVATE termole_core)
  add_test(NAME command_output COMMAND command_output_test)
  add_executable(reflow_test tests/reflow_test.cpp)
  target_include_directories(reflow_test PRIVATE src)
  target_link_libraries(reflow_test PRIVATE termole_core)
  add_test(NAME reflow COMMAND reflow_test)
  add_executable(rectangle_test tests/rectangle_test.cpp)
  target_include_directories(rectangle_test PRIVATE src)
  target_link_libraries(rectangle_test PRIVATE termole_core)
  add_test(NAME rectangle COMMAND rectangle_test)
  add_executable(terminal_modes_test tests/terminal_modes_test.cpp)
  target_include_directories(terminal_modes_test PRIVATE src)
  target_link_libraries(terminal_modes_test PRIVATE termole_core)
  target_compile_definitions(terminal_modes_test PRIVATE TERMOLE_VERSION_STRING="${PROJECT_VERSION}")
  add_test(NAME terminal_modes COMMAND terminal_modes_test)
  add_executable(terminal_unicode_test tests/terminal_unicode_test.cpp)
  target_include_directories(terminal_unicode_test PRIVATE src)
  target_link_libraries(terminal_unicode_test PRIVATE termole_core)
  add_test(NAME terminal_unicode COMMAND terminal_unicode_test)
  if(WIN32)
    add_executable(gdi_render_test tests/gdi_render_test.c)
    target_link_libraries(gdi_render_test PRIVATE termole_gdi)
    add_test(NAME gdi_render COMMAND gdi_render_test)
  endif()
endif()

find_package(Threads REQUIRED)
add_library(termole_pty STATIC src/platform/pty.cpp)
if(WIN32)
  target_compile_features(termole_pty PUBLIC cxx_std_23)
endif()
target_include_directories(termole_pty PUBLIC src include)
target_link_libraries(termole_pty PUBLIC Threads::Threads)
if(WIN32)
  target_compile_definitions(termole_pty PUBLIC TERMOLE_STATIC UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
  target_sources(termole_pty PRIVATE src/common/win.cpp src/platform/windows_pty.cpp)
  add_library(termole_session STATIC src/api/api.cpp src/session/session.cpp)
  target_link_libraries(termole_session PUBLIC termole_pty termole_core)
  enable_language(RC)
  if(CMAKE_SIZEOF_VOID_P EQUAL 8 AND NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(ARM64|arm64|aarch64)$")
    set(conpty_dir "${CMAKE_CURRENT_SOURCE_DIR}/third_party/conpty/1.25.261109001")
    set(conpty_rc "${CMAKE_CURRENT_BINARY_DIR}/conpty.rc")
    file(GENERATE OUTPUT "${conpty_rc}" CONTENT
      "401 RCDATA \"${conpty_dir}/conpty.dll\"\n402 RCDATA \"${conpty_dir}/OpenConsole.exe\"\n")
    set_source_files_properties("${conpty_rc}" PROPERTIES OBJECT_DEPENDS
      "${conpty_dir}/conpty.dll;${conpty_dir}/OpenConsole.exe")
    target_sources(termole_pty INTERFACE "${conpty_rc}")
  endif()
  target_sources(termole_pty PRIVATE src/platform/conpty_runtime.cpp)
  add_executable(termole apps/cgui/main.c apps/cgui/tray.c src/gui/cview.c)
  target_link_libraries(termole PRIVATE termole_session termole_gdi imm32 shell32)
  if(MINGW AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    execute_process(COMMAND "${CMAKE_CXX_COMPILER}" -print-file-name=default-manifest.o
      OUTPUT_VARIABLE default_manifest OUTPUT_STRIP_TRAILING_WHITESPACE)
  endif()
  if(EXISTS "${default_manifest}")
    # GCC automatically links default-manifest.o. Supply our own resource
    # object in that slot so the PE contains exactly one process manifest.
    set(resource_dir "${CMAKE_CURRENT_BINARY_DIR}/termole-resources")
    set(resource "${resource_dir}/default-manifest.o")
    add_custom_command(OUTPUT "${resource}"
      COMMAND "${CMAKE_COMMAND}" -E make_directory "${resource_dir}"
      COMMAND "${CMAKE_RC_COMPILER}" -O coff -i termole.rc -o "${resource}"
      WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/src"
      DEPENDS src/termole.rc src/termole.ico src/termole.manifest VERBATIM)
    add_custom_target(termole_resources DEPENDS "${resource}")
    add_dependencies(termole termole_resources)
    set_property(TARGET termole APPEND PROPERTY LINK_DEPENDS "${resource}")
    target_link_options(termole PRIVATE "-B${resource_dir}/")
  else()
    target_sources(termole PRIVATE src/termole.rc)
  endif()
  if(MINGW)
    target_link_options(termole PRIVATE -municode)
  endif()
else()
  add_library(termole_posix_pty STATIC src/platform/posix_pty.c)
  target_include_directories(termole_posix_pty PUBLIC src)
  target_link_libraries(termole_pty PRIVATE termole_posix_pty)
  if(BUILD_TESTING)
    add_executable(posix_pty_test tests/posix_pty_test.c)
    target_link_libraries(posix_pty_test PRIVATE termole_posix_pty)
    add_test(NAME posix_pty_c COMMAND posix_pty_test)
    set_tests_properties(posix_pty_c PROPERTIES TIMEOUT 10)
  endif()
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(termole_posix_pty PUBLIC util)
  endif()
endif()

if(BUILD_TESTING)
  add_executable(pty_contract_test tests/pty_contract_test.cpp)
  target_link_libraries(pty_contract_test PRIVATE termole_pty)
  add_test(NAME pty_contract COMMAND pty_contract_test)
  set_tests_properties(pty_contract PROPERTIES TIMEOUT 15)
endif()

if(NOT WIN32)
  add_library(termole_session STATIC src/platform/posix_session.cpp)
  target_link_libraries(termole_session PUBLIC termole_pty termole_core)
endif()
if(BUILD_TESTING)
  add_executable(session_contract_test tests/session_contract_test.cpp)
  target_link_libraries(session_contract_test PRIVATE termole_session)
  add_test(NAME session_contract COMMAND session_contract_test)
  set_tests_properties(session_contract PROPERTIES TIMEOUT 20)
  if(WIN32)
    add_executable(c_session_test tests/c_abi_characterization_test.c)
    target_link_libraries(c_session_test PRIVATE termole_session)
    add_test(NAME c_session COMMAND c_session_test)
    set_tests_properties(c_session PROPERTIES TIMEOUT 20)
  endif()
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  find_package(X11 REQUIRED)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(XKBCOMMON REQUIRED IMPORTED_TARGET xkbcommon)
  find_package(Freetype REQUIRED)
  find_package(Fontconfig REQUIRED)
  add_executable(termole apps/cgui/x11.c apps/cgui/ft_font.c apps/cgui/desktop.c)
  target_link_libraries(termole PRIVATE ${CMAKE_DL_LIBS})
  if(BUILD_TESTING)
    add_executable(ft_font_test tests/ft_font_test.c apps/cgui/ft_font.c)
    target_include_directories(ft_font_test PRIVATE apps/cgui src)
    target_link_libraries(ft_font_test PRIVATE termole_core Freetype::Freetype Fontconfig::Fontconfig)
    add_test(NAME ft_font COMMAND ft_font_test)
  endif()
  target_link_libraries(termole PRIVATE termole_session X11::X11 PkgConfig::XKBCOMMON Freetype::Freetype Fontconfig::Fontconfig)
endif()
if(BUILD_TESTING AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
  find_program(XVFB_RUN xvfb-run)
  if(XVFB_RUN)
    add_executable(x11_child tests/x11_child.c)
    target_link_libraries(x11_child PRIVATE X11::X11)
    add_test(NAME x11_pixels COMMAND ${XVFB_RUN} -a $<TARGET_FILE:termole>
      -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.toml" -e $<TARGET_FILE:x11_child>)
    add_test(NAME x11_locked_title COMMAND ${XVFB_RUN} -a $<TARGET_FILE:termole>
      -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/locked.toml" -e $<TARGET_FILE:x11_child> locked)
    add_test(NAME x11_script_timer COMMAND ${XVFB_RUN} -a $<TARGET_FILE:termole>
      -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/locked.toml"
      --script "${CMAKE_CURRENT_SOURCE_DIR}/tests/window-timer.js" -e $<TARGET_FILE:x11_child> timer)
    add_test(NAME x11_script COMMAND ${XVFB_RUN} -a $<TARGET_FILE:termole>
      -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/before-script.toml"
      --script "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.js" -e $<TARGET_FILE:x11_child>)
    add_executable(x11_selection tests/x11_selection.c)
    target_link_libraries(x11_selection PRIVATE X11::X11)
    add_test(NAME x11_selection COMMAND ${XVFB_RUN} -a $<TARGET_FILE:termole>
      -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.toml" -e $<TARGET_FILE:x11_selection>)
    set_tests_properties(x11_selection PROPERTIES TIMEOUT 15 ENVIRONMENT "TERMOLE_TEST_PRIVATE_XVFB=1")
    foreach(target IN ITEMS none primary clipboard both)
      set(selection_config "${CMAKE_CURRENT_BINARY_DIR}/selection-${target}.toml")
      set(paste_keys "")
      if(target STREQUAL "clipboard")
        set(paste_keys "[key-bindings]\nclipboard-paste='Control+Shift+v Shift+Insert KP_Enter question'\n")
      elseif(target STREQUAL "primary")
        set(paste_keys "[text-bindings]\n'中文\\x00\\x1b[A\\xFF'='F7 Alt+K'\n")
      elseif(target STREQUAL "none")
        set(paste_keys "[key-bindings]\nprimary-paste='none'\n")
      endif()
      file(GENERATE OUTPUT "${selection_config}" CONTENT
        "[main]\ninitial-window-size-chars='93x27'\nselection-target='${target}'\n${paste_keys}")
      add_test(NAME x11_target_${target} COMMAND ${XVFB_RUN} -a $<TARGET_FILE:termole>
        -c "${selection_config}" -e $<TARGET_FILE:x11_selection> ${target})
      set_tests_properties(x11_target_${target} PROPERTIES TIMEOUT 10 ENVIRONMENT "TERMOLE_TEST_PRIVATE_XVFB=1")
    endforeach()
    add_executable(x11_latency tests/x11_latency.c)
    target_link_libraries(x11_latency PRIVATE X11::X11)
    add_test(NAME x11_latency COMMAND ${XVFB_RUN} -a $<TARGET_FILE:x11_latency>
      $<TARGET_FILE:termole> "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.toml")
    set_tests_properties(x11_latency PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE ENVIRONMENT "TERMOLE_TEST_PRIVATE_XVFB=1")
    add_executable(x11_readline tests/x11_readline.c)
    target_link_libraries(x11_readline PRIVATE X11::X11)
    add_test(NAME x11_keys COMMAND ${XVFB_RUN} -a $<TARGET_FILE:x11_readline>
      $<TARGET_FILE:termole> "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.toml" --raw)
    set_tests_properties(x11_keys PROPERTIES TIMEOUT 10 ENVIRONMENT "TERMOLE_TEST_PRIVATE_XVFB=1")
    find_program(SETXKBMAP setxkbmap)
    if(SETXKBMAP)
      add_test(NAME x11_layout COMMAND ${XVFB_RUN} -a -s "-screen 0 1280x1024x24 -noreset"
        sh -ec [=["$1" -layout us,ru && shift && exec "$@"]=] sh "${SETXKBMAP}"
        $<TARGET_FILE:x11_readline> $<TARGET_FILE:termole> "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.toml" --layout)
      set_tests_properties(x11_layout PROPERTIES TIMEOUT 10)
    endif()
    find_program(BASH_PROGRAM bash)
    if(BASH_PROGRAM)
      add_test(NAME x11_readline COMMAND ${XVFB_RUN} -a $<TARGET_FILE:x11_readline>
        $<TARGET_FILE:termole> "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.toml" "${BASH_PROGRAM}")
      set_tests_properties(x11_readline PROPERTIES TIMEOUT 10)
    endif()
    add_executable(x11_reload tests/x11_reload.c)
    target_link_libraries(x11_reload PRIVATE X11::X11)
    if(TARGET X11::Xfixes)
      target_link_libraries(x11_reload PRIVATE X11::Xfixes)
      target_compile_definitions(x11_reload PRIVATE TEST_CURSOR_IMAGE=1)
    endif()
    add_test(NAME x11_reload_window COMMAND ${XVFB_RUN} -a $<TARGET_FILE:x11_reload>
      $<TARGET_FILE:termole> "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.toml")
    add_test(NAME x11_wheel_reload COMMAND ${XVFB_RUN} -a $<TARGET_FILE:x11_reload>
      $<TARGET_FILE:termole> wheel)
    set_tests_properties(x11_wheel_reload PROPERTIES ENVIRONMENT "DBUS_SESSION_BUS_ADDRESS=")
    find_program(DBUS_RUN_SESSION dbus-run-session)
    if(DBUS_RUN_SESSION AND EXISTS "/usr/bin/python3")
      execute_process(COMMAND /usr/bin/python3 -c "import dbus,gi;from gi.repository import GLib;import ctypes;ctypes.CDLL('libsystemd.so.0')"
                      RESULT_VARIABLE notice_dependencies ERROR_QUIET)
      if(notice_dependencies EQUAL 0)
        add_test(NAME x11_notification COMMAND ${DBUS_RUN_SESSION} -- ${XVFB_RUN} -a
          /usr/bin/python3 "${CMAKE_CURRENT_SOURCE_DIR}/tests/x11_notification.py" $<TARGET_FILE:termole>)
        set_tests_properties(x11_notification PROPERTIES TIMEOUT 15)
      endif()
    endif()
    set_tests_properties(x11_pixels x11_locked_title x11_script x11_script_timer x11_reload_window x11_wheel_reload PROPERTIES TIMEOUT 10)
  endif()
endif()

if(APPLE)
  find_library(APPKIT AppKit REQUIRED)
  find_library(CORE_TEXT CoreText REQUIRED)
  find_library(CORE_GRAPHICS CoreGraphics REQUIRED)
  find_library(CORE_FOUNDATION CoreFoundation REQUIRED)
  add_executable(termole apps/cgui/macos.c)
  target_link_libraries(termole PRIVATE termole_session objc
    ${APPKIT} ${CORE_TEXT} ${CORE_GRAPHICS} ${CORE_FOUNDATION})
endif()


add_library(termole_config STATIC apps/cgui/spawn.c apps/cgui/bell.c apps/cgui/config.c apps/cgui/script.c apps/cgui/modules.c third_party/tomlc17/src/tomlc17.c)
target_include_directories(termole_config PUBLIC apps/cgui include PRIVATE src third_party/tomlc17/src)
target_link_libraries(termole PRIVATE termole_config)
if(BUILD_TESTING)
  set(include_test_dir "${CMAKE_CURRENT_BINARY_DIR}/config-imports")
  file(MAKE_DIRECTORY "${include_test_dir}/src" "${include_test_dir}/tests" "${include_test_dir}/工作 目录")
  file(WRITE "${include_test_dir}/工作 目录/cwd.marker" "child")
  file(WRITE "${include_test_dir}/directory.toml" "[main]\nworking-directory='src'\n")
  file(WRITE "${include_test_dir}/directory.js" "termole.set('main.working-directory','tests');\n")
  if(WIN32)
    add_test(NAME child_directory COMMAND windows_title $<TARGET_FILE:termole> directory.toml directory)
    set_tests_properties(child_directory PROPERTIES LABELS desktop)
  elseif(XVFB_RUN)
    add_test(NAME child_directory COMMAND ${XVFB_RUN} -a $<TARGET_FILE:termole>
      -c directory.toml --script directory.js "--working-directory=工作 目录" -e /bin/sh -c "test -f cwd.marker")
  endif()
  if(TEST child_directory)
    set_tests_properties(child_directory PROPERTIES WORKING_DIRECTORY "${include_test_dir}" TIMEOUT 10)
  endif()
  add_test(NAME invalid_directory COMMAND termole -C -c directory.toml --working-directory directory.toml)
  set_tests_properties(invalid_directory PROPERTIES WORKING_DIRECTORY "${include_test_dir}" WILL_FAIL TRUE TIMEOUT 5)
  add_executable(config_include tests/config_include.c)
  target_link_libraries(config_include PRIVATE termole_config)
  add_test(NAME config_include COMMAND config_include)
  set_tests_properties(config_include PROPERTIES WORKING_DIRECTORY "${include_test_dir}"
    ENVIRONMENT "HOME=${include_test_dir}" TIMEOUT 15)
  add_test(NAME config_cli COMMAND termole --check-config -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.toml")
  add_test(NAME config_cli_inactive COMMAND termole -C -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/inactive.toml")
  set_tests_properties(config_cli_inactive PROPERTIES TIMEOUT 5
    PASS_REGULAR_EXPRESSION "inactive option colors-dark.jump-labels"
    FAIL_REGULAR_EXPRESSION "inactive option main|inactive option mouse|inactive option colors-light.search-box|invalid or unsupported")
  add_test(NAME config_cli_invalid COMMAND termole -C -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.js")
  set_tests_properties(config_cli_invalid PROPERTIES WILL_FAIL TRUE)
  set_tests_properties(config_cli config_cli_invalid PROPERTIES TIMEOUT 5)
  add_executable(config_test tests/config_test.c)
  target_link_libraries(config_test PRIVATE termole_config termole_core)
  add_test(NAME config COMMAND config_test)
  add_executable(session_script_test tests/session_script.c)
  target_link_libraries(session_script_test PRIVATE termole_config termole_core)
  add_test(NAME session_script COMMAND session_script_test)
  add_executable(command_script_test tests/command_script.c)
  target_link_libraries(command_script_test PRIVATE termole_config termole_core)
  add_test(NAME command_script COMMAND command_script_test)
  set_tests_properties(command_script PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/tests" TIMEOUT 10)
  add_executable(shared_script_test tests/shared_script.c)
  target_link_libraries(shared_script_test PRIVATE termole_config termole_core termole_quickjs)
  add_test(NAME shared_script COMMAND shared_script_test)
  set_tests_properties(shared_script PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/tests" TIMEOUT 10)
  add_executable(timer_script_test tests/timer_script.c)
  target_link_libraries(timer_script_test PRIVATE termole_config termole_core)
  add_test(NAME timer_script COMMAND timer_script_test)
  set_tests_properties(timer_script PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/tests" TIMEOUT 10)
  set_tests_properties(session_script PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/tests" TIMEOUT 10)
  set_tests_properties(config PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/tests" TIMEOUT 10)
endif()

# Use the pinned local archive, without a download step or a platform script.
set(qjs_archive "${CMAKE_CURRENT_SOURCE_DIR}/third_party/quickjs/2026-06-04/quickjs-2026-06-04.tar.xz")
file(SHA256 "${qjs_archive}" qjs_hash)
if(NOT qjs_hash STREQUAL "b376e839b322978313d929fd20663b11ba58b75df5a46c126dd19ea2fa70ad2a")
  message(FATAL_ERROR "Unexpected QuickJS source archive")
endif()
set(quickjs_dir "${CMAKE_CURRENT_BINARY_DIR}/vendor/quickjs-2026-06-04")
if(NOT EXISTS "${quickjs_dir}/quickjs.c" OR "${qjs_archive}" IS_NEWER_THAN "${quickjs_dir}/.extracted")
  file(ARCHIVE_EXTRACT INPUT "${qjs_archive}" DESTINATION "${CMAKE_CURRENT_BINARY_DIR}/vendor")
  file(TOUCH "${quickjs_dir}/.extracted")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${qjs_archive}")
# QuickJS passes NUL-terminated strings to the loader. Check the full JS
# string before either import path discards the length.
file(READ "${quickjs_dir}/quickjs.c" engine)
foreach(binding IN ITEMS cname filename)
  if(binding STREQUAL "cname")
    set(conversion JS_AtomToCString)
    set(argument module_name1)
  else()
    set(conversion JS_ToCString)
    set(argument specifier)
  endif()
  set(original "${binding} = ${conversion}(ctx, ${argument});")
  string(FIND "${engine}" "${original}" location)
  if(location EQUAL -1)
    message(FATAL_ERROR "QuickJS import conversion changed")
  endif()
  string(REPLACE "${original}"
    "size_t specifier_len;
    ${binding} = ${conversion}Len(ctx, &specifier_len, ${argument});
    if (${binding} && memchr(${binding}, 0, specifier_len)) {
        JS_FreeCString(ctx, ${binding});
        JS_ThrowReferenceError(ctx, \"NUL in module specifier\");
        ${binding} = NULL;
    }" engine "${engine}")
endforeach()
# The C API otherwise reports the initial size of length-tracking views
# after ArrayBuffer.resize(). Use the live count of complete elements.
string(FIND "${engine}" "*pbyte_length = ta->length;" view_length)
if(view_length EQUAL -1)
  message(FATAL_ERROR "Review the QuickJS typed array length fix for this version")
endif()
string(REPLACE "*pbyte_length = ta->length;"
  "*pbyte_length = ta->track_rab
            ? (size_t)p->u.array.count << typed_array_size_log2(p->class_id)
            : ta->length;" engine "${engine}")
# Only drain or discard jobs from the context whose callback is running.
# Reuse QuickJS's own executor after moving that job to the head.
string(APPEND engine [=[
int termole_context_job(JSContext *ctx, int discard)
{
    JSRuntime *rt=JS_GetRuntime(ctx);
    struct list_head *link;
    list_for_each(link,&rt->job_list) {
        JSJobEntry *entry=list_entry(link,JSJobEntry,link);
        if (entry->realm!=ctx) continue;
        list_del(link);
        if (!discard) {
            list_add(link,&rt->job_list);
            return JS_ExecutePendingJob(rt,NULL);
        }
        for (int i=0;i<entry->argc;++i) JS_FreeValueRT(rt,entry->argv[i]);
        JS_FreeContext(entry->realm);
        js_free_rt(rt,entry);
        return 1;
    }
    return 0;
}
]=])
file(CONFIGURE OUTPUT "${quickjs_dir}/termole-quickjs.c" CONTENT "@engine@" @ONLY)
add_library(termole_quickjs STATIC
  "${quickjs_dir}/termole-quickjs.c"
  "${quickjs_dir}/dtoa.c"
  "${quickjs_dir}/cutils.c"
  "${quickjs_dir}/libregexp.c"
  "${quickjs_dir}/libunicode.c")
set_target_properties(termole_quickjs PROPERTIES C_STANDARD 11 C_EXTENSIONS ON)
target_compile_definitions(termole_quickjs PRIVATE _GNU_SOURCE CONFIG_VERSION="2026-06-04")
target_include_directories(termole_quickjs PUBLIC "${quickjs_dir}")
if(MINGW)
  target_compile_definitions(termole_quickjs PRIVATE __USE_MINGW_ANSI_STDIO=1)
elseif(UNIX)
  target_link_libraries(termole_quickjs PUBLIC m Threads::Threads)
endif()
target_link_libraries(termole_config PRIVATE termole_quickjs termole_unicode)

# Keep the single-file executable self-contained, including license texts.
set(license_header "static const unsigned char termole_licenses[] = {\n")
foreach(notice IN ITEMS LICENSE third_party/tomlc17/LICENSE third_party/conpty/1.25.261109001/LICENSE
    third_party/quickjs/2026-06-04/LICENSE THIRD_PARTY_NOTICES.md)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${notice}")
  file(READ "${CMAKE_CURRENT_SOURCE_DIR}/${notice}" bytes HEX)
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," data "${bytes}")
  string(APPEND license_header "${data}10,\n")
endforeach()
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/termole_licenses.h"
  CONTENT "${license_header}0};\n")
target_include_directories(termole PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_definitions(termole PRIVATE TERMOLE_VERSION="${PROJECT_VERSION}")
if(BUILD_TESTING)
  add_test(NAME version COMMAND termole --version)
  set_tests_properties(version PROPERTIES PASS_REGULAR_EXPRESSION "Termole ${PROJECT_VERSION}")
  add_test(NAME licenses COMMAND termole --licenses)
  set_tests_properties(licenses PROPERTIES PASS_REGULAR_EXPRESSION "Fabrice Bellard")
endif()

add_library(termole_tui STATIC apps/cgui/tui.c)
target_link_libraries(termole_tui PUBLIC termole_core PRIVATE termole_config termole_quickjs)
target_link_libraries(termole_session PUBLIC termole_tui)
if(BUILD_TESTING)
  add_executable(tui_test tests/tui_test.c)
  target_link_libraries(tui_test PRIVATE termole_tui)
  add_test(NAME tui COMMAND tui_test)
  set_tests_properties(tui PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" TIMEOUT 10)
endif()

add_library(termole_share STATIC src/ipc/share.c src/ipc/metadata.cpp)
target_link_libraries(termole_share PUBLIC termole_pty termole_core)
if(WIN32)
  target_sources(termole_share PRIVATE src/ipc/local_transport_windows.cpp)
  target_link_libraries(termole_share PRIVATE advapi32)
else()
  target_sources(termole_share PRIVATE src/ipc/local_transport_posix.cpp)
endif()
target_link_libraries(termole PRIVATE termole_share)
if(BUILD_TESTING)
  add_executable(share_test tests/share_test.c)
  target_link_libraries(share_test PRIVATE termole_share)
  if(UNIX)
    target_compile_definitions(share_test PRIVATE _POSIX_C_SOURCE=200809L)
  endif()
  add_test(NAME share_metadata COMMAND share_test)
  set_tests_properties(share_metadata PROPERTIES TIMEOUT 10)
endif()

if(BUILD_TESTING AND WIN32)
  add_executable(windows_reload tests/windows_reload.c apps/cgui/main.c apps/cgui/tray.c src/gui/cview.c)
  target_compile_definitions(windows_reload PRIVATE TERMOLE_TEST_POINTER wmain=termole_cli_entry TERMOLE_VERSION="${PROJECT_VERSION}")
  target_include_directories(windows_reload PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
  target_link_libraries(windows_reload PRIVATE termole_session termole_gdi termole_config termole_share imm32 shell32)
  add_test(NAME windows_reload COMMAND windows_reload)
  set_tests_properties(windows_reload PROPERTIES TIMEOUT 12 LABELS desktop)
  add_executable(windows_title tests/windows_title.c)
  add_test(NAME windows_script_timer COMMAND windows_title $<TARGET_FILE:termole>
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/locked.toml" timer "${CMAKE_CURRENT_SOURCE_DIR}/tests/window-timer.js")
  add_test(NAME windows_dynamic_title COMMAND windows_title $<TARGET_FILE:termole>
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.toml" dynamic)
  add_test(NAME windows_locked_title COMMAND windows_title $<TARGET_FILE:termole>
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/locked.toml" locked)
  add_test(NAME windows_cmd_quotes COMMAND windows_title $<TARGET_FILE:termole>
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/cmd_quotes.toml" quotes)
  set_tests_properties(windows_cmd_quotes PROPERTIES TIMEOUT 10 ENVIRONMENT "NO_COLOR=1")
  set_tests_properties(windows_script_timer windows_dynamic_title windows_locked_title PROPERTIES TIMEOUT 10 LABELS desktop)
  add_test(NAME windows_ime COMMAND control_keys --ime)
  set_tests_properties(windows_ime PROPERTIES TIMEOUT 12 LABELS desktop)
  add_executable(windows_latency tests/windows_latency.c src/gui/cview.c)
  target_link_libraries(windows_latency PRIVATE termole_session termole_gdi imm32 psapi)
  if(MINGW)
    target_link_options(windows_latency PRIVATE -municode)
  endif()
  add_test(NAME visual_t21_latency COMMAND windows_latency embedded)
  add_test(NAME visual_t21_latency-standalone COMMAND windows_latency $<TARGET_FILE:termole>)
  set_tests_properties(visual_t21_latency visual_t21_latency-standalone
    PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE LABELS desktop)
  foreach(probe IN ITEMS cview_test control_keys)
    add_executable(${probe} tests/${probe}.c src/gui/cview.c)
    target_link_libraries(${probe} PRIVATE termole_session termole_gdi imm32)
    add_test(NAME ${probe} COMMAND ${probe})
    set_tests_properties(${probe} PROPERTIES TIMEOUT 12)
    if(probe STREQUAL "cview_test")
      add_test(NAME t21_idle_paint COMMAND cview_test idle)
      set_tests_properties(t21_idle_paint PROPERTIES TIMEOUT 30 RUN_SERIAL TRUE LABELS desktop)
    endif()
  endforeach()
endif()

if(BUILD_TESTING)
  if(WIN32)
    set(platform_tests windows_pty)
    add_test(NAME windows_system_console COMMAND windows_pty_contract --system)
    set_tests_properties(windows_system_console PROPERTIES TIMEOUT 15)
    if(DEFINED conpty_rc)
      add_test(NAME windows_invalid_console_cache COMMAND windows_pty_contract --bad-cache)
      set_tests_properties(windows_invalid_console_cache PROPERTIES TIMEOUT 15)
    endif()
  else()
    set(platform_tests posix_interactive posix_session posix_pty)
  endif()
  foreach(probe IN LISTS platform_tests)
    add_executable(${probe}_contract tests/${probe}_test.cpp)
    target_link_libraries(${probe}_contract PRIVATE termole_session)
    add_test(NAME ${probe}_contract COMMAND ${probe}_contract)
    set_tests_properties(${probe}_contract PROPERTIES TIMEOUT 15)
  endforeach()
endif()
