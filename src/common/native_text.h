#pragma once
#include <stddef.h>

#ifdef _WIN32
typedef wchar_t native_char;
#else
typedef char native_char;
#endif

#ifdef __cplusplus
#include <string>
#include <string_view>

namespace termole {
// Views borrow native argv. Copy into NativeText before retaining or queuing.
// POSIX argument bytes need not be valid UTF-8.
using NativeText = std::basic_string<native_char>;
using NativeView = std::basic_string_view<native_char>;
}
#endif
