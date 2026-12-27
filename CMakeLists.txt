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
  src/gui/paste.c
  src/gui/launch_command.c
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
if(BUILD_TESTING)
  add_executable(grapheme_test tests/grapheme_test.c)
  target_include_directories(grapheme_test PRIVATE src)
  target_link_libraries(grapheme_test PRIVATE termole_core)
  add_test(NAME grapheme COMMAND grapheme_test)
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
  target_link_libraries(software_test PRIVATE termole_core termole_config)
  add_test(NAME software COMMAND software_test)
  add_executable(draw_list_test tests/draw_list.c)
  target_include_directories(draw_list_test PRIVATE src)
  target_link_libraries(draw_list_test PRIVATE termole_core)
  add_test(NAME draw_list COMMAND draw_list_test)
  add_executable(bitmap_test tests/bitmap_test.cpp)
  target_include_directories(bitmap_test PRIVATE src)
  target_link_libraries(bitmap_test PRIVATE termole_core Threads::Threads)
  add_test(NAME bitmap COMMAND bitmap_test)
  add_executable(sized_text_test tests/sized_text.c)
  target_include_directories(sized_text_test PRIVATE src)
  target_link_libraries(sized_text_test PRIVATE termole_core)
  add_test(NAME sized_text COMMAND sized_text_test)
  add_executable(osc_storage_test tests/osc_storage.cpp)
  target_include_directories(osc_storage_test PRIVATE src)
  target_link_libraries(osc_storage_test PRIVATE termole_core)
  add_test(NAME osc_storage COMMAND osc_storage_test)
  add_executable(search_test tests/search_test.cpp)
  target_include_directories(search_test PRIVATE src)
  target_link_libraries(search_test PRIVATE termole_core)
  add_test(NAME search COMMAND search_test)
  add_executable(links_test tests/links_test.c)
  target_include_directories(links_test PRIVATE src)
  target_link_libraries(links_test PRIVATE termole_core)
  add_test(NAME links COMMAND links_test)
  add_executable(vt_adapter_test tests/vt_adapter_test.c)
  target_include_directories(vt_adapter_test PRIVATE src)
  target_link_libraries(vt_adapter_test PRIVATE termole_core)
  add_test(NAME vt_adapter COMMAND vt_adapter_test)
  add_executable(vt_chunks tests/vt_chunks.c)
  target_link_libraries(vt_chunks PRIVATE termole_core)
  add_test(NAME vt_chunks COMMAND vt_chunks)
  add_executable(ascii_scan_test tests/ascii_scan.c)
  target_include_directories(ascii_scan_test PRIVATE src)
  target_link_libraries(ascii_scan_test PRIVATE termole_core)
  add_test(NAME ascii_scan COMMAND ascii_scan_test)
  add_test(NAME pixel_ops COMMAND ascii_scan_test pixels)
  add_executable(command_output_test tests/command_output.c)
  target_link_libraries(command_output_test PRIVATE termole_core)
  add_test(NAME command_output COMMAND command_output_test)
  add_executable(reflow_test tests/reflow_test.cpp)
  target_include_directories(reflow_test PRIVATE src)
  target_link_libraries(reflow_test PRIVATE termole_core)
  add_test(NAME reflow COMMAND reflow_test)
  add_executable(sixel_test tests/sixel_test.c)
  target_include_directories(sixel_test PRIVATE src)
  target_link_libraries(sixel_test PRIVATE termole_core)
  add_test(NAME sixel COMMAND sixel_test)
  add_executable(sixel_frame_test tests/sixel_frame_test.cpp)
  target_include_directories(sixel_frame_test PRIVATE src)
  target_link_libraries(sixel_frame_test PRIVATE termole_core)
  add_test(NAME sixel_frame COMMAND sixel_frame_test)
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
    target_link_libraries(gdi_render_test PRIVATE termole_gdi termole_config)
    add_test(NAME gdi_render COMMAND gdi_render_test)
    if(TERMOLE_GPU_GLYPHS)
      add_executable(win_glyph_test tests/win_glyph.c)
      target_link_libraries(win_glyph_test PRIVATE termole_gdi)
      add_test(NAME win_glyph_warp COMMAND win_glyph_test warp)
      add_test(NAME win_glyph_hardware COMMAND win_glyph_test hardware)
    endif()
    add_test(NAME windows_font_desktop COMMAND gdi_render_test desktop-fonts)
    set_tests_properties(windows_font_desktop PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 30 RUN_SERIAL TRUE LABELS desktop)
    add_executable(presentation_test tests/presentation.c)
    target_link_libraries(presentation_test PRIVATE termole_gdi wtsapi32)
    add_test(NAME windows_recovery_offscreen COMMAND presentation_test offscreen)
    foreach(driver IN ITEMS warp hardware)
      add_test(NAME windows_recovery_${driver} COMMAND presentation_test ${driver})
      set_tests_properties(windows_recovery_${driver} PROPERTIES SKIP_RETURN_CODE 77
        TIMEOUT 30 RUN_SERIAL TRUE LABELS desktop)
    endforeach()
  endif()
endif()

add_library(termole_pty STATIC src/platform/pty.cpp)
if(WIN32)
  target_compile_features(termole_pty PUBLIC cxx_std_23)
endif()
target_include_directories(termole_pty PUBLIC src include)
target_link_libraries(termole_pty PUBLIC Threads::Threads)
if(WIN32)
  target_compile_definitions(termole_pty PUBLIC TERMOLE_STATIC UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
  target_sources(termole_pty PRIVATE src/common/win.cpp src/platform/windows_pty.cpp)
  add_library(termole_session STATIC src/api/api.cpp src/session/session.cpp src/gui/cview.c apps/cgui/win_confirmation.c)
  target_link_libraries(termole_session PUBLIC termole_pty termole_core termole_gdi imm32 shell32)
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
  add_executable(termole apps/cgui/main.c apps/cgui/tray.c)
  target_link_libraries(termole PRIVATE termole_session termole_gdi imm32 shell32 uuid)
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
  add_executable(terminal_environment_test tests/terminal_environment.cpp)
  target_link_libraries(terminal_environment_test PRIVATE termole_pty)
  add_test(NAME terminal_environment COMMAND terminal_environment_test)
  set_tests_properties(terminal_environment PROPERTIES TIMEOUT 15 ENVIRONMENT
    "TERM=outer;COLORTERM=outer;TERM_PROGRAM=outer;WT_SESSION=outer;KITTY_WINDOW_ID=outer;WEZTERM_PANE=outer;PWD=outer")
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
  if(WIN32 OR CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_program(TERMOLE_EDITOR_nvim nvim)
    find_program(TERMOLE_EDITOR_helix hx)
    find_program(TERMOLE_EDITOR_lazygit lazygit)
    foreach(editor IN ITEMS nvim helix lazygit)
      if(TERMOLE_EDITOR_${editor})
        if(NOT TARGET editor_contract)
          add_executable(editor_contract tests/editor_contract.cpp)
          target_link_libraries(editor_contract PRIVATE termole_session)
          if(MINGW)
            target_link_options(editor_contract PRIVATE -municode)
          endif()
        endif()
        foreach(mode IN ITEMS direct shell)
          add_test(NAME editor_${editor}_${mode} COMMAND editor_contract "${TERMOLE_EDITOR_${editor}}" ${editor} ${mode})
          set_tests_properties(editor_${editor}_${mode} PROPERTIES TIMEOUT 65 LABELS application)
        endforeach()
      endif()
    endforeach()
  endif()
  add_executable(session_contract_test tests/session_contract_test.cpp)
  target_link_libraries(session_contract_test PRIVATE termole_session)
  add_test(NAME session_contract COMMAND session_contract_test)
  set_tests_properties(session_contract PROPERTIES TIMEOUT 20)
  if(WIN32)
    add_executable(windows_tray_pressure tests/windows_tray_pressure.cpp)
    target_link_libraries(windows_tray_pressure PRIVATE termole_session)
    add_test(NAME windows_tray_pressure COMMAND windows_tray_pressure)
    set_tests_properties(windows_tray_pressure PROPERTIES TIMEOUT 20)
    add_executable(windows_host_args tests/windows_host_args.c)
    target_link_libraries(windows_host_args PRIVATE termole_session)
    if(MINGW)
      target_link_options(windows_host_args PRIVATE -municode)
    endif()
    add_test(NAME t02_host_args COMMAND windows_host_args)
    set_tests_properties(t02_host_args PROPERTIES TIMEOUT 30)
    add_executable(windows_log_pipe tests/windows_log_pipe.c)
    target_link_libraries(windows_log_pipe PRIVATE termole_core)
    target_include_directories(windows_log_pipe PRIVATE src)
    add_test(NAME windows_log_pipe COMMAND windows_log_pipe)
    set_tests_properties(windows_log_pipe PROPERTIES TIMEOUT 10)
    add_executable(windows_shell tests/windows_shell.c)
    target_link_libraries(windows_shell PRIVATE termole_session)
    if(MINGW)
      target_link_options(windows_shell PRIVATE -municode)
    endif()
    add_test(NAME t17_cmd_target COMMAND windows_shell cmd)
    add_test(NAME windows_interactive_conpty COMMAND windows_shell interactive)
    add_test(NAME windows_queued_input COMMAND windows_shell window-input)
    set_tests_properties(windows_queued_input PROPERTIES TIMEOUT 15 LABELS application)
    add_test(NAME windows_launch_retry COMMAND windows_shell retry)
    add_test(NAME windows_log_color COMMAND windows_shell log $<TARGET_FILE:termole>
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.toml")
    set_tests_properties(windows_log_color PROPERTIES TIMEOUT 20 LABELS application)
    set_tests_properties(windows_interactive_conpty windows_launch_retry PROPERTIES TIMEOUT 15 LABELS application)
    add_test(NAME t17_wrap COMMAND windows_shell wrap)
    find_program(TERMOLE_WSL wsl.exe)
    if(TERMOLE_WSL)
      add_test(NAME t17_wsl COMMAND windows_shell wsl "${TERMOLE_WSL}")
      set_tests_properties(t17_wsl PROPERTIES TIMEOUT 90 LABELS application SKIP_RETURN_CODE 77)
    endif()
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
  find_path(HARFBUZZ_INCLUDE_DIR hb-ft.h PATH_SUFFIXES harfbuzz REQUIRED)
  find_library(HARFBUZZ_LIBRARY NAMES harfbuzz REQUIRED)
  add_library(HarfBuzz::HarfBuzz UNKNOWN IMPORTED)
  set_target_properties(HarfBuzz::HarfBuzz PROPERTIES IMPORTED_LOCATION "${HARFBUZZ_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${HARFBUZZ_INCLUDE_DIR}")
  find_package(Fontconfig REQUIRED)
  add_executable(termole apps/cgui/x11.c apps/cgui/x11_confirmation.c apps/cgui/ft_font.c apps/cgui/desktop.c)
  target_link_libraries(termole PRIVATE ${CMAKE_DL_LIBS})
  if(BUILD_TESTING)
    add_executable(ft_font_test tests/ft_font_test.c apps/cgui/ft_font.c)
    target_include_directories(ft_font_test PRIVATE apps/cgui src)
    target_link_libraries(ft_font_test PRIVATE termole_core termole_config Freetype::Freetype Fontconfig::Fontconfig HarfBuzz::HarfBuzz)
    add_test(NAME ft_font COMMAND ft_font_test)
  endif()
  target_link_libraries(termole PRIVATE termole_session X11::X11 PkgConfig::XKBCOMMON Freetype::Freetype Fontconfig::Fontconfig HarfBuzz::HarfBuzz)
  if(TARGET X11::Xrender)
    target_link_libraries(termole PRIVATE X11::Xrender)
    target_compile_definitions(termole PRIVATE TERMOLE_XRENDER)
  endif()
  if(TARGET X11::Xrandr)
    target_link_libraries(termole PRIVATE X11::Xrandr)
    target_compile_definitions(termole PRIVATE TERMOLE_XRANDR)
  endif()
endif()
if(BUILD_TESTING AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
  if(TERMOLE_GPU_GLYPHS)
    find_path(GL_HEADERS GL/glx.h REQUIRED)
    find_library(GL_LIBRARY NAMES GL libGL.so.1 REQUIRED)
    add_library(termole_gl STATIC src/gui/gl_glyph.c)
    target_include_directories(termole_gl PUBLIC src ${GL_HEADERS})
    target_compile_definitions(termole_gl PUBLIC TERMOLE_GPU_GLYPHS=1)
    target_link_libraries(termole_gl PUBLIC termole_core X11::X11 ${GL_LIBRARY})
    target_link_libraries(termole PRIVATE termole_gl)
    if(BUILD_TESTING)
      add_executable(gl_glyph_test tests/gl_glyph.c)
      target_link_libraries(gl_glyph_test PRIVATE termole_gl)
    endif()
  endif()
  find_program(XVFB_RUN xvfb-run)
  if(XVFB_RUN)
    if(TARGET gl_glyph_test)
      add_test(NAME gl_glyph_software COMMAND ${XVFB_RUN} -a $<TARGET_FILE:gl_glyph_test> llvmpipe)
      set_tests_properties(gl_glyph_software PROPERTIES ENVIRONMENT "LIBGL_ALWAYS_SOFTWARE=1")
    endif()
    find_program(TERMOLE_FLUXBOX fluxbox)
    if(TERMOLE_FLUXBOX)
      add_executable(x11_wm tests/x11_wm.c)
      target_link_libraries(x11_wm PRIVATE X11::X11)
      add_test(NAME x11_window_manager COMMAND ${XVFB_RUN} -a sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/x11_wm.sh"
        "${TERMOLE_FLUXBOX}" $<TARGET_FILE:termole> $<TARGET_FILE:x11_wm> "${CMAKE_CURRENT_SOURCE_DIR}/tests/window-mode.toml")
      set_tests_properties(x11_window_manager PROPERTIES TIMEOUT 30 LABELS desktop)
    endif()
    add_executable(x11_child tests/x11_child.c)
    target_link_libraries(x11_child PRIVATE X11::X11)
    add_test(NAME x11_fetch_replay COMMAND ${XVFB_RUN} -a $<TARGET_FILE:termole>
      -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/fastfetch.toml" -e $<TARGET_FILE:x11_child> fetch-replay)
    set_tests_properties(x11_fetch_replay PROPERTIES TIMEOUT 10 LABELS desktop)
    add_test(NAME x11_sixel COMMAND ${XVFB_RUN} -a $<TARGET_FILE:termole>
      -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/padding.toml" -e $<TARGET_FILE:x11_child> sixel)
    set_tests_properties(x11_sixel PROPERTIES TIMEOUT 10 LABELS desktop)
    add_test(NAME x11_padding COMMAND ${XVFB_RUN} -a $<TARGET_FILE:termole>
      -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/padding.toml" -e $<TARGET_FILE:x11_child> padding)
    add_test(NAME x11_border COMMAND ${XVFB_RUN} -a $<TARGET_FILE:termole>
      -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/padding.toml" -o csd.border-width=3 -o csd.border-color=112233 -e $<TARGET_FILE:x11_child> border)
    add_test(NAME x11_client_size COMMAND ${XVFB_RUN} -a $<TARGET_FILE:termole>
      -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/padding.toml" --script "${CMAKE_CURRENT_SOURCE_DIR}/tests/window-pixels.js"
      -e $<TARGET_FILE:x11_child> client)
    add_test(NAME x11_fullscreen COMMAND ${XVFB_RUN} -a $<TARGET_FILE:termole>
      -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/window-mode.toml" -e $<TARGET_FILE:x11_child> fullscreen)
    add_test(NAME x11_maximized COMMAND ${XVFB_RUN} -a $<TARGET_FILE:termole>
      -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/window-mode.toml" --maximized -e $<TARGET_FILE:x11_child> maximized)
    add_test(NAME x11_hidden COMMAND ${XVFB_RUN} -a $<TARGET_FILE:termole>
      -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/window-mode.toml" --maximized -o csd.hide-when-maximized=true -e $<TARGET_FILE:x11_child> hidden)
    add_test(NAME x11_undecorated COMMAND ${XVFB_RUN} -a $<TARGET_FILE:termole>
      -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/window-mode.toml" --maximized -o csd.preferred=none -e $<TARGET_FILE:x11_child> undecorated)
    set_tests_properties(x11_padding x11_border x11_client_size x11_fullscreen x11_maximized x11_hidden x11_undecorated PROPERTIES TIMEOUT 10 LABELS desktop)
    add_test(NAME x11_pixels_30 COMMAND ${XVFB_RUN} -a -s "-screen 0 1280x720x30" $<TARGET_FILE:termole>
      -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.toml" -o tweak.surface-bit-depth=10-bit -e $<TARGET_FILE:x11_child> rgb30)
    set_tests_properties(x11_pixels_30 PROPERTIES TIMEOUT 10)
    find_program(XCOMPMGR xcompmgr)
    if(TARGET X11::Xrender AND XCOMPMGR)
      add_test(NAME x11_opacity COMMAND ${XVFB_RUN} -a sh -ec
        [=["$1" -n & manager=$!; trap 'kill "$manager" 2>/dev/null || true' EXIT; shift; sleep 0.2; "$@"]=]
        sh "${XCOMPMGR}" $<TARGET_FILE:termole> -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.toml"
        -o colors.alpha=0.5 -o colors.alpha-mode=matching -o colors.blur=yes -e $<TARGET_FILE:x11_child> opacity)
      set_tests_properties(x11_opacity PROPERTIES TIMEOUT 12 LABELS desktop)
    endif()
    add_test(NAME x11_pixels COMMAND ${XVFB_RUN} -a $<TARGET_FILE:termole>
      -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.toml" -e $<TARGET_FILE:x11_child>)
    add_test(NAME x11_legacy_render COMMAND ${XVFB_RUN} -a $<TARGET_FILE:termole>
      -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.toml" -e $<TARGET_FILE:x11_child> legacy-render)
    set_tests_properties(x11_legacy_render PROPERTIES TIMEOUT 15 LABELS visual)
    add_test(NAME x11_damage COMMAND ${XVFB_RUN} -a $<TARGET_FILE:termole>
      -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.toml" -e $<TARGET_FILE:x11_child> damage)
    set_tests_properties(x11_damage PROPERTIES TIMEOUT 15 LABELS visual)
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
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/dialog-error.js" "tty.onKey(()=>{exit(0);throw Error('cancel')})")
    foreach(mode IN ITEMS dialog dialog_error dialog_missing)
      set(dialog_script "${CMAKE_CURRENT_SOURCE_DIR}/examples/tui/paste.js")
      if(mode STREQUAL "dialog_error")
        set(dialog_script "dialog-error.js")
      elseif(mode STREQUAL "dialog_missing")
        set(dialog_script "missing-dialog.js")
      endif()
      file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/${mode}.toml"
        "[main]\npad='0x0'\ninitial-window-size-chars='93x27'\nselection-target='primary'\n[colors]\nscrollback-indicator='ffffff 0a821e'\nbackground='123456'\n[tui]\npaste='${dialog_script}'\n")
      add_test(NAME x11_${mode} COMMAND ${XVFB_RUN} -a $<TARGET_FILE:termole>
        -c "${CMAKE_CURRENT_BINARY_DIR}/${mode}.toml" -e $<TARGET_FILE:x11_selection> ${mode})
      set_tests_properties(x11_${mode} PROPERTIES TIMEOUT 15 ENVIRONMENT "TERMOLE_TEST_PRIVATE_XVFB=1")
    endforeach()
    add_test(NAME x11_dialog_close COMMAND ${XVFB_RUN} -a $<TARGET_FILE:x11_selection>
      close-owner $<TARGET_FILE:termole> "${CMAKE_CURRENT_BINARY_DIR}/dialog.toml")
    set_tests_properties(x11_dialog_close PROPERTIES TIMEOUT 10 ENVIRONMENT "TERMOLE_TEST_PRIVATE_XVFB=1")
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/osc-dialog.toml"
      "[main]\npad='0x0'\ninitial-window-size-chars='93x27'\n[tui]\nclipboard='${CMAKE_CURRENT_SOURCE_DIR}/examples/tui/paste.js'\nprimary='${CMAKE_CURRENT_SOURCE_DIR}/examples/tui/paste.js'\n")
    file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/regex-window.toml" CONTENT [=[
[url]
label-letters='12'
[key-bindings]
regex-copy=['[issue] F6 F7','[hash] F8']
regex-launch='[issue] F9'
['regex:issue']
regex='id:([A-Z]+-[0-9]+)'
launch='"$<TARGET_FILE:x11_selection>" --match-probe ${match}'
['regex:hash']
regex='rev:([0-9a-f]+)'
[tui]
command='regex-command.js'
]=])
    add_test(NAME x11_regex COMMAND ${XVFB_RUN} -a $<TARGET_FILE:termole>
      -c "${CMAKE_CURRENT_BINARY_DIR}/regex-window.toml" -e $<TARGET_FILE:x11_selection> regex)
    set_tests_properties(x11_regex PROPERTIES TIMEOUT 15 ENVIRONMENT "TERMOLE_TEST_PRIVATE_XVFB=1")
    add_test(NAME x11_osc52_dialog COMMAND ${XVFB_RUN} -a $<TARGET_FILE:termole>
      -c "${CMAKE_CURRENT_BINARY_DIR}/osc-dialog.toml" -o security.osc52=enabled
      -e $<TARGET_FILE:x11_selection> osc52_dialog)
    set_tests_properties(x11_osc52_dialog PROPERTIES TIMEOUT 20 ENVIRONMENT "TERMOLE_TEST_PRIVATE_XVFB=1")
    add_test(NAME x11_osc52 COMMAND ${XVFB_RUN} -a $<TARGET_FILE:termole>
      -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.toml" -o security.osc52=enabled
      -o "colors.scrollback-indicator=ffffff 0a821e" -e $<TARGET_FILE:x11_selection> osc52)
    set_tests_properties(x11_osc52 PROPERTIES TIMEOUT 20 ENVIRONMENT "TERMOLE_TEST_PRIVATE_XVFB=1")
    add_test(NAME x11_selection COMMAND ${XVFB_RUN} -a $<TARGET_FILE:termole>
      -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.toml" -e $<TARGET_FILE:x11_selection>)
    set_tests_properties(x11_selection PROPERTIES TIMEOUT 15 ENVIRONMENT "TERMOLE_TEST_PRIVATE_XVFB=1")
    string(REPEAT "中" 60 long_commit)
    string(REPEAT "中" 42 boundary_commit)
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/search.compose"
      "<q> <x> : \"中\"\n<q> <y> : \"${long_commit}尾\"\n"
      "<q> <a> : \"${boundary_commit}ö\"\n<q> <b> : \"${boundary_commit}尾\"\n")
    add_test(NAME x11_search_ime COMMAND ${XVFB_RUN} -a $<TARGET_FILE:termole>
      -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.toml" -e $<TARGET_FILE:x11_selection> search-ime)
    set_tests_properties(x11_search_ime PROPERTIES TIMEOUT 15 ENVIRONMENT
      "TERMOLE_TEST_PRIVATE_XVFB=1;LC_ALL=C.UTF-8;XMODIFIERS=@im=none;XCOMPOSEFILE=${CMAKE_CURRENT_BINARY_DIR}/search.compose")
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
        "[main]\npad='0x0'\ninitial-window-size-chars='93x27'\nselection-target='${target}'\n${paste_keys}")
      add_test(NAME x11_target_${target} COMMAND ${XVFB_RUN} -a $<TARGET_FILE:termole>
        -c "${selection_config}" -e $<TARGET_FILE:x11_selection> ${target})
      set_tests_properties(x11_target_${target} PROPERTIES TIMEOUT 10 ENVIRONMENT "TERMOLE_TEST_PRIVATE_XVFB=1")
    endforeach()
    add_executable(x11_latency tests/x11_latency.c)
    if(TERMOLE_RENDER_TRACE)
      target_compile_definitions(x11_latency PRIVATE TERMOLE_RENDER_TRACE=1)
    endif()
    target_link_libraries(x11_latency PRIVATE X11::X11)
    add_test(NAME x11_latency COMMAND ${XVFB_RUN} -a $<TARGET_FILE:x11_latency>
      $<TARGET_FILE:termole> "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.toml")
    set_tests_properties(x11_latency PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE ENVIRONMENT "TERMOLE_TEST_PRIVATE_XVFB=1")
    add_executable(x11_readline tests/x11_readline.c)
    target_link_libraries(x11_readline PRIVATE X11::X11)
    add_test(NAME x11_keys COMMAND ${XVFB_RUN} -a $<TARGET_FILE:x11_readline>
      $<TARGET_FILE:termole> "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.toml" --raw)
    set_tests_properties(x11_keys PROPERTIES TIMEOUT 10 ENVIRONMENT "TERMOLE_TEST_PRIVATE_XVFB=1")
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/keys.compose"
      "<grave> <A> : \"aa\" A\n<grave> <B> : \"🙂\" B\n<grave> <C> : \"Z\" C\n")
    add_test(NAME x11_modified_compose COMMAND ${XVFB_RUN} -a $<TARGET_FILE:x11_readline>
      $<TARGET_FILE:termole> "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.toml" --compose)
    set_tests_properties(x11_modified_compose PROPERTIES TIMEOUT 10 ENVIRONMENT
      "TERMOLE_TEST_PRIVATE_XVFB=1;LC_ALL=C.UTF-8;XMODIFIERS=@im=none;XCOMPOSEFILE=${CMAKE_CURRENT_BINARY_DIR}/keys.compose")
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
    find_program(ZSH_PROGRAM zsh)
    if(ZSH_PROGRAM)
      add_test(NAME x11_zsh_history COMMAND ${XVFB_RUN} -a $<TARGET_FILE:x11_readline>
        $<TARGET_FILE:termole> "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.toml" "${ZSH_PROGRAM}" --zsh)
      set_tests_properties(x11_zsh_history PROPERTIES TIMEOUT 10)
    endif()
    add_executable(x11_reload tests/x11_reload.c)
    target_link_libraries(x11_reload PRIVATE X11::X11)
    if(TARGET X11::Xfixes)
      target_link_libraries(x11_reload PRIVATE X11::Xfixes)
      target_compile_definitions(x11_reload PRIVATE TEST_CURSOR_IMAGE=1)
    endif()
    add_test(NAME x11_physical_reload COMMAND ${XVFB_RUN} -a -s "-screen 0 1280x1024x24 -dpi 192"
      $<TARGET_FILE:x11_reload> $<TARGET_FILE:termole> dpi)
    set_tests_properties(x11_physical_reload PROPERTIES TIMEOUT 10 LABELS desktop)
    add_test(NAME x11_reload_window COMMAND ${XVFB_RUN} -a $<TARGET_FILE:x11_reload>
      $<TARGET_FILE:termole> "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.toml")
    add_test(NAME x11_wheel_reload COMMAND ${XVFB_RUN} -a $<TARGET_FILE:x11_reload>
      $<TARGET_FILE:termole> wheel)
    add_test(NAME x11_overlay_palette COMMAND ${XVFB_RUN} -a $<TARGET_FILE:x11_reload>
      $<TARGET_FILE:termole> wheel)
    set_tests_properties(x11_overlay_palette PROPERTIES TIMEOUT 15 ENVIRONMENT "DBUS_SESSION_BUS_ADDRESS=;TERMOLE_TEST_OSC_OVERLAYS=1")
    set_tests_properties(x11_wheel_reload PROPERTIES ENVIRONMENT "DBUS_SESSION_BUS_ADDRESS=")
    find_program(DBUS_RUN_SESSION dbus-run-session)
    if(DBUS_RUN_SESSION AND EXISTS "/usr/bin/python3")
      find_program(FCITX5_PROGRAM fcitx5)
      find_program(FCITX5_REMOTE fcitx5-remote)
      find_program(XDOTOOL_PROGRAM xdotool)
      find_file(FCITX5_PINYIN pinyin.conf PATH_SUFFIXES share/fcitx5/addon)
      if(FCITX5_PROGRAM AND FCITX5_REMOTE AND XDOTOOL_PROGRAM AND FCITX5_PINYIN)
        add_test(NAME x11_pinyin COMMAND ${XVFB_RUN} -a ${DBUS_RUN_SESSION} --
          /usr/bin/python3 "${CMAKE_CURRENT_SOURCE_DIR}/tests/x11_pinyin.py" --isolated
          $<TARGET_FILE:termole> "${FCITX5_PROGRAM}" "${FCITX5_REMOTE}" "${XDOTOOL_PROGRAM}")
        set_tests_properties(x11_pinyin PROPERTIES TIMEOUT 40 LABELS desktop)
      endif()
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


add_library(termole_config STATIC src/gui/regex_rules.c apps/cgui/notice_file.c apps/cgui/notice_command.c apps/cgui/launch.c apps/cgui/pipe_job.c apps/cgui/http_task.c apps/cgui/spawn.c apps/cgui/bell.c apps/cgui/config.c apps/cgui/script.c apps/cgui/script_files.c apps/cgui/modules.c apps/cgui/module_url.c third_party/tomlc17/src/tomlc17.c)
target_include_directories(termole_config PUBLIC apps/cgui include src PRIVATE third_party/tomlc17/src)
target_link_libraries(termole PRIVATE termole_config)
if(BUILD_TESTING)
  if(WIN32 OR XVFB_RUN)
    add_executable(pipe_stream_test tests/pipe_stream.c)
    set(pipe_display)
    if(MINGW)
      target_link_options(pipe_stream_test PRIVATE -municode)
    elseif(NOT WIN32)
      target_link_libraries(pipe_stream_test PRIVATE X11::X11)
      set(pipe_display ${XVFB_RUN} -a)
    endif()
    add_test(NAME pipe_stream COMMAND ${pipe_display} $<TARGET_FILE:pipe_stream_test> $<TARGET_FILE:termole>
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/locked.toml" "${CMAKE_CURRENT_SOURCE_DIR}/tests/pipe_stream.js")
    set_tests_properties(pipe_stream PROPERTIES TIMEOUT 20 LABELS desktop)
  endif()
  set(include_test_dir "${CMAKE_CURRENT_BINARY_DIR}/config-imports")
  file(MAKE_DIRECTORY "${include_test_dir}/src" "${include_test_dir}/tests" "${include_test_dir}/工作 目录")
  file(WRITE "${include_test_dir}/工作 目录/cwd.marker" "child")
  file(WRITE "${include_test_dir}/基本.toml" "[environment]\nFROM='base'\n[scrollback]\nmultiplier=3")
  file(WRITE "${include_test_dir}/directory.toml" "[main]\nworking-directory='src'\nterm='xterm-256color'\n[environment]\nTERMOLE_ENV_TEST='toml'\nCONFIG_VAR='中文=1'\nCONFIG_EMPTY=''\nSCRIPT_VAR='before'\n")
  file(WRITE "${include_test_dir}/directory.js" "termole.set('main.working-directory','tests');\ntermole.set('environment.SCRIPT_VAR','after');\n")
  if(WIN32)
    add_test(NAME child_directory COMMAND windows_title $<TARGET_FILE:termole> directory.toml directory)
    set_tests_properties(child_directory PROPERTIES LABELS desktop)
  elseif(XVFB_RUN)
    add_test(NAME child_directory COMMAND ${XVFB_RUN} -a $<TARGET_FILE:termole>
      -c directory.toml --script directory.js "--working-directory=工作 目录" --env TERMOLE_ENV_TEST=old --env "TERMOLE_ENV_TEST=中文 a=b"
      -e /bin/sh -c "test -f cwd.marker && test \"$TERMOLE_ENV_TEST\" = '中文 a=b' && test \"$CONFIG_VAR\" = '中文=1' && test \"\${CONFIG_EMPTY-unset}\" = '' && test \"$TERM\" = 'xterm-256color' && test \"$SCRIPT_VAR\" = 'after'")
  endif()
  if(TEST child_directory)
    set_tests_properties(child_directory PROPERTIES WORKING_DIRECTORY "${include_test_dir}" TIMEOUT 10)
  endif()
  add_test(NAME invalid_directory COMMAND termole -C -c directory.toml --working-directory directory.toml)
  set_tests_properties(invalid_directory PROPERTIES WORKING_DIRECTORY "${include_test_dir}" WILL_FAIL TRUE TIMEOUT 5)
  if(WIN32 OR XVFB_RUN)
    add_executable(login_probe tests/login_probe.c)
    set_target_properties(login_probe PROPERTIES OUTPUT_NAME "login probe")
    if(MINGW)
      target_link_options(login_probe PRIVATE -municode)
    endif()
    set(login_runner "")
    if(NOT WIN32)
      set(login_runner ${XVFB_RUN} -a)
    endif()
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/discovery-test")
    add_test(NAME config_discovery COMMAND ${login_runner} "${CMAKE_COMMAND}"
      "-Dexe=$<TARGET_FILE:termole>" "-Dprobe=$<TARGET_FILE:login_probe>"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/config_discovery.cmake")
    set_tests_properties(config_discovery PROPERTIES TIMEOUT 100 LABELS desktop
      WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/discovery-test")
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/login-test")
    add_test(NAME login_shell COMMAND ${login_runner} "${CMAKE_COMMAND}"
      "-Dexe=$<TARGET_FILE:termole>" "-Dprobe=$<TARGET_FILE:login_probe>"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/login_shell.cmake")
    set_tests_properties(login_shell PROPERTIES TIMEOUT 60 LABELS desktop
      WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/login-test")
  endif()
  add_executable(config_include tests/config_include.c)
  target_link_libraries(config_include PRIVATE termole_config)
  add_test(NAME config_include COMMAND config_include)
  set_tests_properties(config_include PROPERTIES WORKING_DIRECTORY "${include_test_dir}"
    ENVIRONMENT "HOME=${include_test_dir}" TIMEOUT 15)
  add_test(NAME config_cli COMMAND termole --check-config -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.toml")
  add_test(NAME config_cli_app_id COMMAND termole -C -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.toml"
    -a Termole.One --class Termole.Two --app-id=Termole.Three --class=Termole.Four)
  add_test(NAME config_cli_invalid_id COMMAND termole -C -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.toml" --app-id "two words")
  set_tests_properties(config_cli_invalid_id PROPERTIES WILL_FAIL TRUE)
  add_test(NAME config_cli_inactive COMMAND termole -C -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/inactive.toml")
  set_tests_properties(config_cli_inactive PROPERTIES TIMEOUT 5
    FAIL_REGULAR_EXPRESSION "inactive option|invalid or unsupported")
  add_test(NAME config_cli_invalid COMMAND termole -C -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.js")
  add_test(NAME config_cli_pixels COMMAND termole -C -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.toml" --window-size-pixels=1280x720)
  add_test(NAME config_cli_chars COMMAND termole -C -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.toml" --window-size-chars=80x24)
  add_test(NAME config_cli_size_conflict COMMAND termole -C -c "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.toml" -w 720x400 -W 80x24)
  set_tests_properties(config_cli_invalid config_cli_size_conflict PROPERTIES WILL_FAIL TRUE)
  set_tests_properties(config_cli config_cli_invalid PROPERTIES TIMEOUT 5)
  add_executable(pipe_job_test tests/pipe_job_test.c)
  target_link_libraries(pipe_job_test PRIVATE termole_config)
  add_test(NAME pipe_job COMMAND pipe_job_test)
  set_tests_properties(pipe_job PROPERTIES TIMEOUT 15 FAIL_REGULAR_EXPRESSION "RECEIVER-NOISE"
    ENVIRONMENT "TERM_PROGRAM=pipe-parent")
  add_executable(notice_command_test tests/notice_command_test.c)
  target_link_libraries(notice_command_test PRIVATE termole_config termole_core)
  add_test(NAME notice_command COMMAND notice_command_test)
  if(WIN32 OR (CMAKE_SYSTEM_NAME STREQUAL "Linux" AND XVFB_RUN))
    set(notice_runner "")
    if(NOT WIN32)
      set(notice_runner ${XVFB_RUN} -a)
    endif()
    file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/notice-helper.toml" CONTENT [=[
[environment]
TERMOLE_HELPER_ENV='test'
[desktop-notifications]
inhibit-when-focused=false
command='"$<TARGET_FILE:notice_command_test>" --show ${title} ${body} ${replace-id} ${action-argument} ${icon}'
command-action-argument='${action-name}:${action-label}'
close='"$<TARGET_FILE:notice_command_test>" --close ${id}'
]=])
    add_test(NAME notice_helper COMMAND ${notice_runner} $<TARGET_FILE:termole>
      -c "${CMAKE_CURRENT_BINARY_DIR}/notice-helper.toml" -e $<TARGET_FILE:notice_command_test> --client)
    set_tests_properties(notice_helper PROPERTIES TIMEOUT 12 LABELS desktop)
  endif()
  configure_file(tests/regex-command.js regex-command.js COPYONLY)
  configure_file(tests/regex-list.js regex-list.js COPYONLY)
  configure_file(tests/regex-update.js regex-update.js COPYONLY)
  add_executable(regex_config tests/regex_config.c)
  target_link_libraries(regex_config PRIVATE termole_config termole_core)
  add_test(NAME regex_config COMMAND regex_config)
  add_executable(config_test tests/config_test.c)
  target_link_libraries(config_test PRIVATE termole_config termole_core)
  add_test(NAME config COMMAND config_test)
  set(module_fixture "${CMAKE_CURRENT_BINARY_DIR}/module-test/entry")
  file(MAKE_DIRECTORY "${module_fixture}/lib")
  configure_file(tests/module_entry.js "${module_fixture}/init.js" COPYONLY)
  file(WRITE "${module_fixture}/lib/配色.txt" "blue")
  file(WRITE "${module_fixture}/lib/first load.js" "export {n as value} from '../value.js';")
  file(WRITE "${module_fixture}/lib/theme.js"
    "if(import.meta.main!==false||!import.meta.url.endsWith('/lib/theme.js'))throw Error('nested');export {n} from '../value.js';")
  file(WRITE "${module_fixture}/lib/色 #%.js"
    "if(termole.readTextFile(import.meta.dirname+'/配色.txt')!=='blue')throw Error('resource');export const location=import.meta;")
  file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/script-files/entry")
  configure_file(tests/script_files.js "${CMAKE_CURRENT_BINARY_DIR}/script-files/entry/init.js" COPYONLY)
  add_executable(script_files_test tests/script_files_test.c)
  target_link_libraries(script_files_test PRIVATE termole_config)
  add_test(NAME script_files COMMAND script_files_test)
  set_tests_properties(script_files PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/script-files" TIMEOUT 12)
  add_executable(module_test tests/module_test.c)
  target_link_libraries(module_test PRIVATE termole_config)
  add_test(NAME module_imports COMMAND module_test)
  set_tests_properties(module_imports PROPERTIES TIMEOUT 12
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/module-test")
  file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/script-diagnostics")
  add_test(NAME script_diagnostics COMMAND "${CMAKE_COMMAND}" "-Dexe=$<TARGET_FILE:termole>"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/script_diagnostics.cmake")
  set_tests_properties(script_diagnostics PROPERTIES TIMEOUT 30
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/script-diagnostics")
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
  configure_file(tests/process-script.js.in process-script.js @ONLY)
  # Retain duplicates of the child's pipe ends in a separate test host.
  add_library(observed_pipe OBJECT apps/cgui/pipe_job.c)
  target_link_libraries(observed_pipe PRIVATE termole_config termole_core)
  target_compile_definitions(observed_pipe PRIVATE gui_spawn_streams=observe_streams)
  if(WIN32 OR (UNIX AND NOT APPLE AND XVFB_RUN))
    configure_file(tests/stream.js.in stream.js @ONLY)
    file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/stream.toml" CONTENT "[main]\ninitial-window-size-chars='80x24'\n")
    add_executable(process_reload_test tests/process_reload.c)
    add_dependencies(process_reload_test termole)
    add_executable(transfer_test tests/transfer_test.c)
    target_link_libraries(transfer_test PRIVATE termole_config termole_core)
    add_dependencies(transfer_test process_reload_test)
    add_test(NAME failed_transfer COMMAND transfer_test)
    add_test(NAME pending_alerts COMMAND transfer_test alerts)
    set_tests_properties(failed_transfer pending_alerts PROPERTIES TIMEOUT 12)
    if(WIN32)
      add_test(NAME process_reload COMMAND process_reload_test driver $<TARGET_FILE:termole>)
      add_test(NAME process_reload_shell COMMAND process_reload_test shell $<TARGET_FILE:termole>)
    else()
      add_test(NAME process_reload COMMAND ${XVFB_RUN} -a $<TARGET_FILE:process_reload_test> driver $<TARGET_FILE:termole>)
      add_test(NAME process_reload_shell COMMAND ${XVFB_RUN} -a $<TARGET_FILE:process_reload_test> shell $<TARGET_FILE:termole>)
    endif()
    set_tests_properties(process_reload process_reload_shell PROPERTIES TIMEOUT 25 LABELS desktop
      ENVIRONMENT "XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/empty-config;APPDATA=${CMAKE_CURRENT_BINARY_DIR}/empty-config")
  endif()
  add_executable(process_stream_test tests/process_stream.c)
  target_link_libraries(process_stream_test PRIVATE termole_config termole_core)
  add_test(NAME process_stream COMMAND process_stream_test)
  set_tests_properties(process_stream PROPERTIES TIMEOUT 12)
  add_executable(process_drain_test tests/process_drain.c $<TARGET_OBJECTS:observed_pipe>)
  target_link_libraries(process_drain_test PRIVATE termole_config termole_core)
  add_test(NAME process_drain COMMAND process_drain_test)
  set_tests_properties(process_drain PROPERTIES TIMEOUT 5)
  add_executable(http_script_test tests/http_script.c)
  target_link_libraries(http_script_test PRIVATE termole_config termole_core)
  if(WIN32)
    target_link_libraries(http_script_test PRIVATE ws2_32)
  endif()
  add_test(NAME http_script COMMAND http_script_test)
  set_tests_properties(http_script PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/tests"
    TIMEOUT 30 ENVIRONMENT "NO_PROXY=127.0.0.1;no_proxy=127.0.0.1")
  add_executable(process_script_test tests/process_script.c)
  target_link_libraries(process_script_test PRIVATE termole_config termole_core)
  add_test(NAME process_script COMMAND process_script_test)
  set_tests_properties(process_script PROPERTIES TIMEOUT 20)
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
# M4 packs four bytecodes into an int consumed by va_arg(ap, int).
# Shift the high byte as unsigned before converting the packed value back.
set(m4 "((op1) | ((op2) << 8) | ((op3) << 16) | ((op4) << 24))")
string(FIND "${engine}" "${m4}" m4_position)
if(m4_position EQUAL -1)
  message(FATAL_ERROR "Review the QuickJS M4 shift fix for this version")
endif()
string(REPLACE "${m4}"
  "((int)((op1) | ((op2) << 8) | ((op3) << 16) | ((unsigned)(op4) << 24)))"
  engine "${engine}")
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
  "${quickjs_dir}/libregexp.c")
add_library(termole_unicode_tables STATIC
  "${quickjs_dir}/cutils.c"
  "${quickjs_dir}/libunicode.c")
target_include_directories(termole_unicode_tables SYSTEM PUBLIC "${quickjs_dir}")
target_compile_definitions(termole_unicode_tables PRIVATE _GNU_SOURCE)
target_link_libraries(termole_quickjs PRIVATE termole_unicode_tables)
set_target_properties(termole_quickjs termole_unicode_tables PROPERTIES C_STANDARD 11 C_EXTENSIONS ON)
target_compile_definitions(termole_quickjs PRIVATE _GNU_SOURCE CONFIG_VERSION="2026-06-04")
target_include_directories(termole_quickjs PUBLIC "${quickjs_dir}")
if(MINGW)
  target_compile_definitions(termole_unicode_tables PRIVATE __USE_MINGW_ANSI_STDIO=1)
  target_compile_definitions(termole_quickjs PRIVATE __USE_MINGW_ANSI_STDIO=1)
elseif(UNIX)
  target_link_libraries(termole_quickjs PUBLIC m Threads::Threads)
endif()
target_link_libraries(termole_core PRIVATE termole_unicode_tables)

# Terminal EREs have their own limits and capture rules. Leave JS RegExp untouched.
file(READ "${quickjs_dir}/libregexp.c" matcher)
foreach(anchor IN ITEMS "if (cptr1_start && cptr1_end) {" "assert(val2 < s->capture_count);")
  string(FIND "${matcher}" "${anchor}" first)
  string(FIND "${matcher}" "${anchor}" last REVERSE)
  if(first EQUAL -1 OR NOT first EQUAL last)
    message(FATAL_ERROR "Unexpected QuickJS matcher source at ${anchor}")
  endif()
endforeach()
string(REPLACE "if (cptr1_start && cptr1_end) {"
  "if ((!cptr1_start || !cptr1_end) && termole_re_ere_refs(s->opaque)) goto no_match;
                    if (cptr1_start && cptr1_end) {" matcher "${matcher}")
string(REPLACE "assert(val2 < s->capture_count);"
  "assert(val2 < s->capture_count);
                if (termole_re_ere_refs(s->opaque)) break;" matcher "${matcher}")
file(CONFIGURE OUTPUT "${quickjs_dir}/termole-regexp.c"
  CONTENT "extern int termole_re_ere_refs(void *);\n@matcher@" @ONLY)
add_library(termole_regex STATIC "${quickjs_dir}/termole-regexp.c"
  src/core/regex.cpp src/core/regex_pattern.cpp)
set_target_properties(termole_regex PROPERTIES C_EXTENSIONS ON)
target_include_directories(termole_regex PRIVATE src)
target_link_libraries(termole_regex PRIVATE termole_unicode_tables termole_unicode)
target_compile_definitions(termole_regex PRIVATE _GNU_SOURCE)
if(WIN32)
  target_compile_definitions(termole_regex PRIVATE _WIN32_WINNT=0x0A00 NOMINMAX)
else()
  target_link_libraries(termole_regex PRIVATE Threads::Threads)
endif()
foreach(symbol IN ITEMS compile exec get_capture_count get_alloc_count get_groupnames get_flags
                        parse_escape realloc check_timeout check_stack_overflow)
  target_compile_definitions(termole_regex PRIVATE lre_${symbol}=termole_re_${symbol})
endforeach()
target_link_libraries(termole_core PRIVATE termole_regex)
if(BUILD_TESTING)
  add_executable(regex_test tests/regex_test.cpp)
  target_include_directories(regex_test PRIVATE src)
  target_link_libraries(regex_test PRIVATE termole_regex)
  add_test(NAME regex COMMAND regex_test)
endif()
target_link_libraries(termole_config PRIVATE termole_quickjs termole_core Threads::Threads)
if(WIN32)
  target_sources(termole_config PRIVATE apps/cgui/legacy_window.c apps/cgui/plugins.c apps/cgui/plugin_menu.c)
  target_link_libraries(termole_config PRIVATE bcrypt termole_script winhttp)
else()
  find_package(CURL 7.62 REQUIRED)
  target_link_libraries(termole_config PRIVATE CURL::libcurl)
endif()

# Keep the single-file executable self-contained, including license texts.
set(license_header "static const unsigned char termole_licenses[] = {\n")
foreach(notice IN ITEMS LICENSE third_party/tomlc17/LICENSE third_party/conpty/1.25.261109001/LICENSE
    third_party/quickjs/2026-06-04/LICENSE third_party/unicode/LICENSE THIRD_PARTY_NOTICES.md)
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

# Release assets contain just the native executable. Notices are embedded above.
if(WIN32 OR (CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$"))
  set(asset_dir "${CMAKE_CURRENT_BINARY_DIR}/dist")
  if(WIN32)
    set(asset_name "termole.exe")
  else()
    set(asset_name "termole-linux-x86_64.tar.gz")
  endif()
  file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/make-asset.cmake" CONTENT [=[
cmake_minimum_required(VERSION 3.20)
if(NOT config STREQUAL "Release")
  message(FATAL_ERROR "Build the Release configuration before packaging")
endif()
file(MAKE_DIRECTORY "${dest}")
set(asset "${dest}/${name}")
if(name STREQUAL exe)
  configure_file("${exe}" "${asset}" COPYONLY)
else()
  file(ARCHIVE_CREATE OUTPUT "${asset}" PATHS "${exe}" FORMAT gnutar COMPRESSION GZip)
endif()
file(SHA256 "${asset}" digest)
file(WRITE "${asset}.sha256" "${digest}  ${name}\n")
message(STATUS "${asset}  SHA256 ${digest}")
]=])
  add_custom_target(release_artifact
    COMMAND "${CMAKE_COMMAND}" "-Dconfig=$<CONFIG>" "-Ddest=${asset_dir}" "-Dname=${asset_name}"
      "-Dexe=$<TARGET_FILE_NAME:termole>" -P "${CMAKE_CURRENT_BINARY_DIR}/make-asset.cmake"
    WORKING_DIRECTORY "$<TARGET_FILE_DIR:termole>"
    BYPRODUCTS "${asset_dir}/${asset_name}" "${asset_dir}/${asset_name}.sha256"
    DEPENDS termole VERBATIM)
endif()

add_library(termole_tui STATIC apps/cgui/tui.c)
target_include_directories(termole_tui PRIVATE src)
target_link_libraries(termole_tui PUBLIC termole_core PRIVATE termole_config termole_quickjs)
add_library(termole_script STATIC src/script/script.c src/api/free.c)
target_include_directories(termole_script PUBLIC include PRIVATE src)
target_compile_definitions(termole_script PUBLIC TERMOLE_STATIC)
target_link_libraries(termole_script PRIVATE termole_quickjs)
target_link_libraries(termole_session PUBLIC termole_tui termole_script)
if(BUILD_TESTING)
  add_executable(script_abi_test tests/script_abi_test.c)
  target_include_directories(script_abi_test PRIVATE src)
  target_compile_definitions(script_abi_test PRIVATE TERMOLE_WITH_QUICKJS)
  target_link_libraries(script_abi_test PRIVATE termole_script)
  add_test(NAME script_abi COMMAND script_abi_test "${CMAKE_CURRENT_SOURCE_DIR}/examples/markdown-quote.js")
  set_tests_properties(script_abi PROPERTIES TIMEOUT 10)
endif()
if(BUILD_TESTING)
  add_executable(confirmation_test tests/confirmation_test.c)
  target_link_libraries(confirmation_test PRIVATE termole_tui termole_config)
  add_test(NAME confirmation COMMAND confirmation_test)
  set_tests_properties(confirmation PROPERTIES TIMEOUT 10)
  add_executable(tui_test tests/tui_test.c)
  target_include_directories(tui_test PRIVATE apps/cgui src)
  target_link_libraries(tui_test PRIVATE termole_tui)
  add_test(NAME tui COMMAND tui_test)
  set_tests_properties(tui PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" TIMEOUT 10)
endif()

add_library(termole_share STATIC src/ipc/share.c src/ipc/metadata.cpp src/ipc/server.cpp src/ipc/hosted.cpp src/ipc/hosted_streams.cpp)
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
  if(WIN32)
    find_program(TERMOLE_PWSH pwsh)
    if(TERMOLE_PWSH)
      add_test(NAME hosted_geometry COMMAND "${TERMOLE_PWSH}" -NoProfile -File
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/hosted_io.ps1" -GeometryOnly
        -Exe $<TARGET_FILE:termole> -WindowProbe $<TARGET_FILE:hosted_window>)
      set_tests_properties(hosted_geometry PROPERTIES TIMEOUT 110 LABELS desktop)
      add_test(NAME hosted_io COMMAND "${TERMOLE_PWSH}" -NoProfile -File
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/hosted_io.ps1" -ConsoleProbe $<TARGET_FILE:windows_pty_contract> -Exe $<TARGET_FILE:termole>
        -WindowProbe $<TARGET_FILE:hosted_window> -LoginProbe $<TARGET_FILE:login_probe> -StreamProbe $<TARGET_FILE:process_reload_test>
        -StreamScript "${CMAKE_CURRENT_BINARY_DIR}/stream.js")
      add_test(NAME server_ready COMMAND "${TERMOLE_PWSH}" -NoProfile -File
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/server_ready.ps1" -Exe $<TARGET_FILE:termole>)
    endif()
  else()
    if(TARGET process_reload_test AND XVFB_RUN AND EXISTS "/usr/bin/python3")
      add_test(NAME hosted_io COMMAND ${XVFB_RUN} -a /usr/bin/python3
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/hosted_io.py" $<TARGET_FILE:termole> $<TARGET_FILE:hosted_window>
        $<TARGET_FILE:process_reload_test> "${CMAKE_CURRENT_BINARY_DIR}/stream.js" $<TARGET_FILE:login_probe>)
    endif()
    add_test(NAME server_ready COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/server_ready.sh"
      $<TARGET_FILE:termole>)
  endif()
  if(TEST hosted_io)
    add_executable(hosted_window tests/hosted_window.cpp)
    target_link_libraries(hosted_window PRIVATE termole_share)
    if(WIN32)
      target_link_libraries(hosted_window PRIVATE gdi32 user32 shell32 uuid ole32)
    else()
      target_link_libraries(hosted_window PRIVATE X11::X11)
      set_tests_properties(hosted_io PROPERTIES ENVIRONMENT "TERMOLE_TEST_PRIVATE_XVFB=1")
    endif()
    set_tests_properties(hosted_io PROPERTIES TIMEOUT 35 LABELS desktop)
  endif()
  if(TEST server_ready)
    set_tests_properties(server_ready PROPERTIES TIMEOUT 20)
  endif()
  set_tests_properties(share_metadata PROPERTIES TIMEOUT 10)
endif()

if(BUILD_TESTING AND WIN32)
  set(TERMOLE_LEGACY_TEST_ROOT "" CACHE PATH "Optional v0.1.1 source tree for Windows ABI smoke tests")
  if(TERMOLE_LEGACY_TEST_ROOT)
    include(tests/legacy_windows.cmake)
  endif()
  add_executable(windows_reload tests/windows_reload.c apps/cgui/main.c apps/cgui/tray.c src/gui/cview.c)
  target_compile_definitions(windows_reload PRIVATE TERMOLE_TEST_POINTER wmain=termole_cli_entry TERMOLE_VERSION="${PROJECT_VERSION}")
  target_include_directories(windows_reload PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
  target_link_libraries(windows_reload PRIVATE termole_session termole_gdi termole_config termole_share imm32 shell32 uuid ole32)
  add_test(NAME windows_reload COMMAND windows_reload)
  add_test(NAME windows_overlay_palette COMMAND windows_reload)
  set_tests_properties(windows_overlay_palette PROPERTIES TIMEOUT 15 LABELS desktop ENVIRONMENT "TERMOLE_TEST_OSC_OVERLAYS=1")
  add_test(NAME windows_font_reload COMMAND windows_reload font-reload)
  add_test(NAME windows_physical_reload COMMAND windows_reload physical-reload)
  set_tests_properties(windows_reload windows_font_reload windows_physical_reload PROPERTIES TIMEOUT 12 LABELS desktop)
  set(legacy_dir "${CMAKE_CURRENT_BINARY_DIR}/legacy-window")
  file(MAKE_DIRECTORY "${legacy_dir}")
  file(WRITE "${legacy_dir}/window.toml"
    "[window]\nwidth=1200\nheight=800\ncolumns=100\nrows=30\ntitle='Window Probe'\ncenter=true\ndecorations=false\nopacity=70\n")
  configure_file(examples/markdown-quote.js "${legacy_dir}/markdown-quote.js" COPYONLY)
  file(WRITE "${legacy_dir}/fail.js" [=[
termole.registerCommand("Reject & preserve", () => {
    termole.writeClipboard("partial");
    throw Error("rollback");
});
]=])
  file(WRITE "${legacy_dir}/plugins.toml" "plugins=['markdown-quote.js','fail.js']\n[window]\ncolumns=90\n")
  file(WRITE "${legacy_dir}/plugin-profile.toml" "columns=31\n[profiles.demo]\nplugins=['markdown-quote.js']\n")
  file(WRITE "${legacy_dir}/plugin-exe.toml" "columns=31\nplugins=['markdown-quote.js','x.exe']\n")
  file(WRITE "${legacy_dir}/plugin-network.toml" "columns=31\nplugins=['//server/share/x.js']\n")
  add_test(NAME windows_plugins COMMAND control_keys --plugins)
  set_tests_properties(windows_plugins PROPERTIES TIMEOUT 15 WORKING_DIRECTORY "${legacy_dir}")
  file(WRITE "${legacy_dir}/invalid.toml" "[window]\nwidth=10\n")
  file(WRITE "${legacy_dir}/profiles.toml" [=[
columns=90
[pipe.visible]
command="echo probe"
key="ctrl+shift+j"
[profiles.work]
program="a b.exe"
args=["", "two words", "中文"]
env=["TEST=1"]
[profiles.bad]
program="must-not-run.exe"
args=[4]
]=])
  file(WRITE "${legacy_dir}/visual.toml"
    "[window]\nwidth=700\nheight=420\ntitle='C-GUI-Visual'\nfont='Consolas'\nfont_size=20\ntheme='light'\n")
  add_executable(legacy_window_test tests/legacy_window_test.c)
  target_link_libraries(legacy_window_test PRIVATE termole_config user32 gdi32)
  if(MINGW)
    target_link_options(legacy_window_test PRIVATE -municode)
  endif()
  add_test(NAME windows_plugin_popup COMMAND legacy_window_test $<TARGET_FILE:termole> --popup)
  set_tests_properties(windows_plugin_popup PROPERTIES TIMEOUT 15 WORKING_DIRECTORY "${legacy_dir}" LABELS desktop)
  add_test(NAME legacy_window COMMAND legacy_window_test $<TARGET_FILE:termole>)
  add_test(NAME cgui_product_smoke COMMAND termole --c-gui --smoke)
  add_test(NAME cgui_product_options COMMAND termole --c-gui --smoke --title=C-GUI-Probe --width=900 --height=600 --font-size=24 --theme=light)
  add_test(NAME cgui_product_program COMMAND termole --c-gui --smoke --program=cmd.exe -- /c echo C-GUI-PROBE)
  set_tests_properties(legacy_window cgui_product_smoke cgui_product_options cgui_product_program
    PROPERTIES TIMEOUT 20 LABELS desktop WORKING_DIRECTORY "${legacy_dir}")
  add_executable(windows_opacity tests/windows_opacity.c)
  target_link_libraries(windows_opacity PRIVATE gdi32 user32 dwmapi)
  if(MINGW)
    target_link_options(windows_opacity PRIVATE -municode)
  endif()
  add_test(NAME windows_opacity COMMAND windows_opacity $<TARGET_FILE:termole>
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.toml")
  add_test(NAME windows_composition COMMAND windows_opacity $<TARGET_FILE:termole>
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.toml" desktop)
  set_tests_properties(windows_composition PROPERTIES SKIP_RETURN_CODE 77)
  set_tests_properties(windows_opacity windows_composition PROPERTIES TIMEOUT 25 RUN_SERIAL TRUE LABELS desktop)
  add_executable(windows_title tests/windows_title.c)
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/default-grid.toml" "[main]\nfont='Consolas:pixelsize=16'\npad='1x3x16x18 center'\n")
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/mouse-wire.toml" "[main]\nfont='Consolas:pixelsize=16'\npad='0x0'\nselection-target='none'\n")
  add_test(NAME windows_mouse_wire COMMAND windows_title $<TARGET_FILE:termole>
    "${CMAKE_CURRENT_BINARY_DIR}/mouse-wire.toml" mouse)
  set_tests_properties(windows_mouse_wire PROPERTIES TIMEOUT 12 LABELS desktop)
  add_test(NAME windows_default_grid COMMAND windows_title $<TARGET_FILE:termole>
    "${CMAKE_CURRENT_BINARY_DIR}/default-grid.toml" grid)
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/large-grid.toml" "[main]\nfont='Consolas:pixelsize=36'\n")
  add_test(NAME windows_large_grid COMMAND windows_title $<TARGET_FILE:termole>
    "${CMAKE_CURRENT_BINARY_DIR}/large-grid.toml" large)
  add_test(NAME windows_oversize_grid COMMAND ${CMAKE_COMMAND}
    "-DAPP=$<TARGET_FILE:termole>" "-DCONFIG=${CMAKE_CURRENT_BINARY_DIR}/large-grid.toml"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/oversize_grid.cmake")
  target_link_libraries(windows_title PRIVATE termole_gdi termole_session)
  add_test(NAME windows_host_mouse_wire COMMAND windows_title host-mouse)
  set_tests_properties(windows_host_mouse_wire PROPERTIES TIMEOUT 12 LABELS desktop)
  add_test(NAME windows_client_size COMMAND windows_title $<TARGET_FILE:termole>
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/windows_edges.toml" client)
  file(READ "${CMAKE_CURRENT_SOURCE_DIR}/tests/windows_edges.toml" edge_settings)
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/depth-grid.toml" "${edge_settings}\n[tweak]\nsurface-bit-depth='10-bit'\n")
  add_test(NAME windows_depth_grid COMMAND windows_title $<TARGET_FILE:termole>
    "${CMAKE_CURRENT_BINARY_DIR}/depth-grid.toml" edges)
  set_tests_properties(windows_depth_grid PROPERTIES TIMEOUT 15 LABELS desktop)
  add_test(NAME windows_sixel COMMAND windows_title $<TARGET_FILE:termole>
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/windows_edges.toml" sixel "${CMAKE_CURRENT_SOURCE_DIR}/tests/sixel-window.js")
  add_test(NAME windows_console_sixel COMMAND windows_title $<TARGET_FILE:termole>
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/windows_edges.toml" console-sixel)
  set_tests_properties(windows_sixel windows_console_sixel PROPERTIES TIMEOUT 10 LABELS desktop)
  find_program(TERMOLE_FASTFETCH fastfetch)
  if(TERMOLE_FASTFETCH)
    foreach(mode fetch fetch-mono)
      add_test(NAME windows_${mode} COMMAND windows_title $<TARGET_FILE:termole>
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/fastfetch.toml" ${mode})
      set_tests_properties(windows_${mode} PROPERTIES TIMEOUT 12 LABELS desktop
        ENVIRONMENT "FETCH_EXE=${TERMOLE_FASTFETCH};FETCH_CONFIG=${CMAKE_CURRENT_SOURCE_DIR}/tests/fastfetch.jsonc")
    endforeach()
  endif()
  add_test(NAME windows_grid_edges COMMAND windows_title $<TARGET_FILE:termole>
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/windows_edges.toml" edges)
  add_test(NAME windows_custom_caption COMMAND windows_title $<TARGET_FILE:termole>
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/custom-caption.toml" custom)
  set_tests_properties(windows_custom_caption PROPERTIES TIMEOUT 10 LABELS desktop)
  foreach(mode fullscreen maximized caption hidden undecorated)
    add_test(NAME windows_${mode} COMMAND windows_title $<TARGET_FILE:termole>
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/window-mode.toml" ${mode})
  endforeach()
  set_tests_properties(windows_default_grid windows_large_grid windows_grid_edges windows_client_size windows_fullscreen windows_maximized windows_caption windows_hidden windows_undecorated PROPERTIES TIMEOUT 10 LABELS desktop)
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
  add_executable(windows_input_batch tests/windows_input_batch.c)
  target_compile_definitions(windows_input_batch PRIVATE TERMOLE_CTEST_PATH=L"${CMAKE_CTEST_COMMAND}")
  target_link_libraries(windows_input_batch PRIVATE user32)
  add_test(NAME windows_regex COMMAND control_keys --regex)
  add_test(NAME windows_hint COMMAND control_keys --hint)
  add_test(NAME windows_touch COMMAND control_keys --touch)
  add_test(NAME windows_wheel_axes COMMAND control_keys --wheel)
  set_tests_properties(windows_wheel_axes PROPERTIES TIMEOUT 12 LABELS desktop)
  set_tests_properties(windows_touch windows_regex windows_hint PROPERTIES TIMEOUT 15 LABELS desktop)
  add_test(NAME windows_osc52 COMMAND control_keys --osc52)
  add_executable(private_clipboard_test tests/private_clipboard.c)
  target_link_libraries(private_clipboard_test PRIVATE termole_session termole_gdi imm32 termole_config)
  option(TERMOLE_TEST_WINDOWS_SANDBOX "Run clipboard and keyboard layout probes inside Windows Sandbox" OFF)
  if(TERMOLE_TEST_WINDOWS_SANDBOX)
    find_program(TERMOLE_PWSH pwsh REQUIRED)
    add_test(NAME windows_private_clipboard COMMAND "${TERMOLE_PWSH}" -NoProfile -File
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/sandbox_clipboard.ps1" -Probe $<TARGET_FILE:private_clipboard_test>)
    add_test(NAME windows_layout COMMAND "${TERMOLE_PWSH}" -NoProfile -File
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/sandbox_clipboard.ps1" -Probe $<TARGET_FILE:control_keys> -Layout)
    set_tests_properties(windows_private_clipboard windows_layout PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE)
  else()
    add_test(NAME windows_private_clipboard COMMAND private_clipboard_test)
    set_tests_properties(windows_private_clipboard PROPERTIES TIMEOUT 15 SKIP_RETURN_CODE 77)
  endif()
  configure_file(examples/tui/paste.js osc-decision.js COPYONLY)
  configure_file(examples/tui/paste.js "${legacy_dir}/osc-decision.js" COPYONLY)
  add_test(NAME windows_osc52_dialog COMMAND control_keys --osc52-dialog)
  set_tests_properties(windows_osc52 windows_osc52_dialog PROPERTIES TIMEOUT 15 LABELS desktop)
  add_test(NAME windows_ime COMMAND control_keys --ime)
  add_test(NAME windows_system_keys COMMAND control_keys --system-keys)
  set_tests_properties(windows_ime PROPERTIES TIMEOUT 12 LABELS desktop)
  find_program(TERMOLE_CLINK NAMES clink clink.cmd)
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/dialog-test.toml" "[main]\ninitial-window-size-chars='40x10'\npad='0x0'\nselection-target='primary'\n[tui]\npaste='${CMAKE_CURRENT_SOURCE_DIR}/examples/tui/paste.js'\n")
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/dialog-error.js" "tty.onKey(()=>{exit(0);throw Error('cancel')})")
  add_executable(windows_dialog tests/windows_dialog.c)
  target_link_libraries(windows_dialog PRIVATE termole_session termole_config)
  add_test(NAME windows_dialog COMMAND windows_dialog)
  add_test(NAME windows_dialog_app COMMAND windows_dialog standalone $<TARGET_FILE:termole>)
  set_tests_properties(windows_dialog windows_dialog_app PROPERTIES TIMEOUT 15 LABELS desktop)
  add_executable(windows_words tests/windows_words.c)
  target_link_libraries(windows_words PRIVATE termole_session termole_config)
  add_test(NAME windows_words COMMAND windows_words)
  set_tests_properties(windows_words PROPERTIES TIMEOUT 15 LABELS desktop)
  add_executable(windows_clink tests/windows_clink.c)
  target_link_libraries(windows_clink PRIVATE termole_session termole_gdi imm32)
  foreach(shell IN ITEMS powershell pwsh)
    find_program(TERMOLE_HISTORY_${shell} ${shell})
    if(TERMOLE_HISTORY_${shell})
      add_test(NAME windows_history_${shell} COMMAND windows_clink ${shell}.exe)
      add_test(NAME windows_history_${shell}_exe COMMAND windows_clink --package ${shell}.exe)
      add_test(NAME windows_history_${shell}_exe_bound COMMAND windows_clink --package ${shell}.exe bound)
      set_tests_properties(windows_history_${shell}_exe windows_history_${shell}_exe_bound PROPERTIES
        ENVIRONMENT "TERMOLE_HISTORY_EXE=$<TARGET_FILE:termole>" TIMEOUT 45 LABELS desktop)
      add_test(NAME windows_history_${shell}_bound COMMAND windows_clink ${shell}.exe bound)
      add_test(NAME windows_history_${shell}_queued COMMAND windows_clink --queued ${shell}.exe)
      add_test(NAME windows_history_${shell}_queued_bound COMMAND windows_clink --queued ${shell}.exe bound)
      set_tests_properties(windows_history_${shell} windows_history_${shell}_bound
        windows_history_${shell}_queued windows_history_${shell}_queued_bound PROPERTIES TIMEOUT 45 LABELS desktop)
    endif()
  endforeach()
  if(TERMOLE_CLINK)
    add_test(NAME windows_clink COMMAND windows_clink)
    add_test(NAME windows_clink_exe COMMAND windows_clink --package)
    set_tests_properties(windows_clink_exe PROPERTIES ENVIRONMENT "TERMOLE_HISTORY_EXE=$<TARGET_FILE:termole>"
      TIMEOUT 35 LABELS desktop)
    add_test(NAME windows_clink_queued COMMAND windows_clink --queued)
    set_tests_properties(windows_clink windows_clink_queued PROPERTIES TIMEOUT 35 LABELS desktop)
  endif()
  find_program(TERMOLE_FZF fzf)
  if(TERMOLE_FZF)
    add_executable(windows_fzf tests/windows_fzf.c)
    target_link_libraries(windows_fzf PRIVATE termole_session termole_gdi imm32)
    if(MINGW)
      target_link_options(windows_fzf PRIVATE -municode)
    endif()
    add_test(NAME t06_fzf COMMAND windows_fzf "${TERMOLE_FZF}" session)
    add_test(NAME visual_fzf_interaction COMMAND windows_fzf "${TERMOLE_FZF}" view)
    add_test(NAME visual_fzf_standalone COMMAND windows_fzf "${TERMOLE_FZF}" standalone $<TARGET_FILE:termole>)
    set_tests_properties(t06_fzf visual_fzf_interaction visual_fzf_standalone PROPERTIES TIMEOUT 60)
    set_tests_properties(visual_fzf_interaction visual_fzf_standalone PROPERTIES LABELS desktop)
  endif()
  add_executable(windows_latency tests/windows_latency.c)
  target_link_libraries(windows_latency PRIVATE termole_session termole_gdi imm32 psapi)
  if(MINGW)
    target_link_options(windows_latency PRIVATE -municode)
  endif()
  add_test(NAME visual_t21_latency COMMAND windows_latency embedded)
  add_test(NAME visual_t21_latency-standalone COMMAND windows_latency $<TARGET_FILE:termole>)
  set_tests_properties(visual_t21_latency visual_t21_latency-standalone
    PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE LABELS desktop)
  foreach(probe IN ITEMS cview_test control_keys)
    add_executable(${probe} tests/${probe}.c)
    target_link_libraries(${probe} PRIVATE termole_session termole_gdi imm32 termole_config)
    add_test(NAME ${probe} COMMAND ${probe})
    set_tests_properties(${probe} PROPERTIES TIMEOUT 12)
    if(probe STREQUAL "cview_test")
      add_test(NAME windows_grid_resize COMMAND cview_test resize)
      set_tests_properties(windows_grid_resize PROPERTIES TIMEOUT 12 LABELS desktop)
      add_test(NAME visual_preview_redraw COMMAND cview_test preview)
      set_tests_properties(visual_preview_redraw PROPERTIES TIMEOUT 20 RUN_SERIAL TRUE LABELS desktop)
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
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
      foreach(app IN ITEMS tmux fzf htop btop)
        find_program(TERMOLE_APP_${app} ${app})
        if(TERMOLE_APP_${app})
          if(NOT TARGET posix_apps)
            add_executable(posix_apps tests/posix_apps.cpp)
            target_link_libraries(posix_apps PRIVATE termole_session)
          endif()
          add_test(NAME posix_${app} COMMAND posix_apps ${app} "${TERMOLE_APP_${app}}")
          set_tests_properties(posix_${app} PROPERTIES TIMEOUT 45 LABELS application)
        endif()
      endforeach()
    endif()
  endif()
  foreach(probe IN LISTS platform_tests)
    add_executable(${probe}_contract tests/${probe}_test.cpp)
    target_link_libraries(${probe}_contract PRIVATE termole_session)
    add_test(NAME ${probe}_contract COMMAND ${probe}_contract)
    set_tests_properties(${probe}_contract PROPERTIES TIMEOUT 15)
  endforeach()
endif()
