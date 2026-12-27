#pragma once

#include "core/unicode.h"
#include <cstdint>
#include <string>

namespace termole {

// Incremental UTF-8 decoder. Malformed sequences produce U+FFFD without
// throwing and without desynchronizing the remaining input.
class Utf8Decoder {
public:
    bool malformed() const { return state_.malformed; }
    bool pending() const { return state_.remaining != 0; }
    bool next(const char*& data, size_t& size, uint32_t& cp)
    {
        return termole_utf8_next(&state_, &data, &size, &cp);
    }

    template <class Emit>
    void feed(const char* data, size_t size, Emit&& emit)
    {
        uint32_t cp;
        while (next(data, size, cp))
            emit(static_cast<char32_t>(cp));
    }

private:
    termole_utf8_decoder state_{};
};

void append_utf8(std::string& output, char32_t codepoint);
std::string utf8_encode(char32_t codepoint);

} // namespace termole
