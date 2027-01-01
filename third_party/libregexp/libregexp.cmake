set(regexp_archive "${CMAKE_CURRENT_SOURCE_DIR}/third_party/libregexp/libregexp.tar.xz")
file(SHA256 "${regexp_archive}" regexp_hash)
if(NOT regexp_hash STREQUAL "33086477a8d79dad4fb57c4bbf1f5e3c3edf6c8f2fbcf358ecb658b3bd0e6457")
  message(FATAL_ERROR "Unexpected libregexp source archive")
endif()
set(regexp_dir "${CMAKE_CURRENT_BINARY_DIR}/vendor/libregexp")
if(NOT EXISTS "${regexp_dir}/libregexp.c" OR "${regexp_archive}" IS_NEWER_THAN "${regexp_dir}/.extracted")
  file(ARCHIVE_EXTRACT INPUT "${regexp_archive}" DESTINATION "${CMAKE_CURRENT_BINARY_DIR}/vendor")
  file(TOUCH "${regexp_dir}/.extracted")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${regexp_archive}")
# Each edit must match exactly one site in the pinned upstream source.
function(regexp_replace source old new)
  string(FIND "${${source}}" "${old}" first)
  string(FIND "${${source}}" "${old}" last REVERSE)
  if(first EQUAL -1 OR NOT first EQUAL last)
    message(FATAL_ERROR "Expected one libregexp site for ${old}")
  endif()
  string(REPLACE "${old}" "${new}" result "${${source}}")
  set(${source} "${result}" PARENT_SCOPE)
endfunction()
add_library(termole_unicode_tables STATIC
  "${regexp_dir}/cutils.c"
  "${regexp_dir}/libunicode.c")
target_include_directories(termole_unicode_tables SYSTEM PUBLIC "${regexp_dir}")
target_compile_definitions(termole_unicode_tables PRIVATE _GNU_SOURCE)
set_target_properties(termole_unicode_tables PROPERTIES C_STANDARD 11 C_EXTENSIONS ON)
if(MINGW)
  target_compile_definitions(termole_unicode_tables PRIVATE __USE_MINGW_ANSI_STDIO=1)
endif()
target_link_libraries(termole_core PRIVATE termole_unicode_tables)

file(READ "${regexp_dir}/libregexp.c" matcher)
regexp_replace(matcher "if (cptr1_start && cptr1_end) {"
  "if ((!cptr1_start || !cptr1_end) && termole_re_ere_refs(s->opaque)) goto no_match;
                    if (cptr1_start && cptr1_end) {")
regexp_replace(matcher "assert(val2 < s->capture_count);"
  "assert(val2 < s->capture_count);
                if (termole_re_ere_refs(s->opaque)) break;")
file(CONFIGURE OUTPUT "${regexp_dir}/termen-regexp.c"
  CONTENT "extern int termole_re_ere_refs(void *);\n@matcher@" @ONLY)
unset(matcher)
add_library(termole_regex STATIC "${regexp_dir}/termen-regexp.c"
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
target_link_libraries(termole_core PRIVATE termole_regex)
