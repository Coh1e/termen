#pragma once
#include "core/regex.h"
#include <string>
#include <string_view>

namespace termole::regex {
struct Pattern {
    std::string bytes;
    bool longest=false, end_anchor=false, extended=false, references=false;
};
Pattern prepare(std::string_view raw,bool prefix=false);
}
