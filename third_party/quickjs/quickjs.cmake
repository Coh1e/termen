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
# Each edit must match exactly one site in the pinned upstream source.
function(quickjs_replace source old new)
  string(FIND "${${source}}" "${old}" first)
  string(FIND "${${source}}" "${old}" last REVERSE)
  if(first EQUAL -1 OR NOT first EQUAL last)
    message(FATAL_ERROR "Expected one QuickJS site for ${old}")
  endif()
  string(REPLACE "${old}" "${new}" result "${${source}}")
  set(${source} "${result}" PARENT_SCOPE)
endfunction()

file(READ "${quickjs_dir}/quickjs.c" engine)
# M4 packs four bytecodes into an int consumed by va_arg(ap, int).
# Shift the high byte as unsigned before converting the packed value back.
set(m4 "((op1) | ((op2) << 8) | ((op3) << 16) | ((op4) << 24))")
quickjs_replace(engine "${m4}"
  "((int)((op1) | ((op2) << 8) | ((op3) << 16) | ((unsigned)(op4) << 24)))")
# Both import paths must reject embedded NUL before length information is lost.
foreach(binding IN ITEMS cname filename)
  if(binding STREQUAL "cname")
    set(conversion JS_AtomToCString)
    set(argument module_name1)
  else()
    set(conversion JS_ToCString)
    set(argument specifier)
  endif()
  set(original "${binding} = ${conversion}(ctx, ${argument});")
  quickjs_replace(engine "${original}"
    "size_t specifier_len;
    ${binding} = ${conversion}Len(ctx, &specifier_len, ${argument});
    if (${binding} && memchr(${binding}, 0, specifier_len)) {
        JS_FreeCString(ctx, ${binding});
        JS_ThrowReferenceError(ctx, \"NUL in module specifier\");
        ${binding} = NULL;
    }")
endforeach()
# The C API otherwise reports the initial size of length-tracking views
# after ArrayBuffer.resize(). Use the live count of complete elements.
quickjs_replace(engine "*pbyte_length = ta->length;"
  "*pbyte_length = ta->track_rab
            ? (size_t)p->u.array.count << typed_array_size_log2(p->class_id)
            : ta->length;")
# Only drain or discard jobs from the context whose callback is running.
# Reuse QuickJS's own executor after moving that job to the head.
configure_file("${CMAKE_CURRENT_LIST_DIR}/context.c.in" "${quickjs_dir}/termen-quickjs.c" @ONLY)
unset(engine)
add_library(termole_quickjs STATIC
  "${quickjs_dir}/termen-quickjs.c"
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
quickjs_replace(matcher "if (cptr1_start && cptr1_end) {"
  "if ((!cptr1_start || !cptr1_end) && termole_re_ere_refs(s->opaque)) goto no_match;
                    if (cptr1_start && cptr1_end) {")
quickjs_replace(matcher "assert(val2 < s->capture_count);"
  "assert(val2 < s->capture_count);
                if (termole_re_ere_refs(s->opaque)) break;")
file(CONFIGURE OUTPUT "${quickjs_dir}/termen-regexp.c"
  CONTENT "extern int termole_re_ere_refs(void *);\n@matcher@" @ONLY)
unset(matcher)
add_library(termole_regex STATIC "${quickjs_dir}/termen-regexp.c"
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
