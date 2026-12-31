#pragma once
#include <string>
#include <string_view>

namespace termole::win {
inline std::wstring quote_argument(std::wstring_view argument)
{
    std::wstring result = L"\"";
    size_t backslashes = 0;
    for (const wchar_t character : argument) {
        if (character == L'\\') {
            ++backslashes;
            continue;
        }
        result.append(backslashes * (character == L'"' ? 2 : 1), L'\\');
        backslashes = 0;
        if (character == L'"') result.push_back(L'\\');
        result.push_back(character);
    }
    result.append(backslashes * 2, L'\\');
    result.push_back(L'"');
    return result;
}

// cmd.exe re-parses its own command line instead of using argv, so adding
// quotes that are not required silently changes what programs such as
// `cmd /c ...` execute. Quote only tokens that would otherwise be split or
// lose characters, and leave plain tokens untouched like a shell would.
inline bool needs_quoting(std::wstring_view argument)
{
    return argument.empty() || argument.find_first_of(L" \t\"") != std::wstring::npos;
}

inline void append_argument(std::wstring& line,std::wstring_view value)
{
    line.push_back(L' ');
    if (needs_quoting(value)) line+=quote_argument(value);
    else line+=value;
}
}
