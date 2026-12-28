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
        // Whole ASCII and ordinary three-byte BMP sequences are common in
        // terminal output. Keep split input and validation edges in the decoder.
        if (size && !pending()) {
            const auto *s = reinterpret_cast<const unsigned char*>(data);
            if (s[0] < 0x80) {
                cp = s[0];
                ++data;
                --size;
                state_.malformed = false;
                return true;
            }
            if (size >= 3 && s[0] >= 0xe1 && s[0] <= 0xec &&
                (s[1] & 0xc0) == 0x80 && (s[2] & 0xc0) == 0x80) {
                cp = ((s[0] & 15) << 12) | ((s[1] & 63) << 6) | (s[2] & 63);
                data += 3;
                size -= 3;
                state_.malformed = false;
                return true;
            }
        }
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
