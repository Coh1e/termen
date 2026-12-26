#include "core/terminal.h"
#include "core/utf8.h"

#include <algorithm>
#include <charconv>
#include <cstring>

namespace termole {
namespace {
using View = std::string_view;

View take(View& input, View separator)
{
    const auto pos = input.find(separator);
    const auto first = input.substr(0, pos);
    input = pos == View::npos ? View{} : input.substr(pos + separator.size());
    return first;
}

bool decode64(View raw, std::string& text)
{
    constexpr View alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const size_t original = raw.size();
    while (raw.ends_with('=')) raw.remove_suffix(1);
    if (raw.size() % 4 == 1 || original - raw.size() > 2 ||
        (original != raw.size() && original % 4)) return false;
    unsigned bits = 0, value = 0;
    for (char ch : raw) {
        const auto digit = alphabet.find(ch);
        if (digit == View::npos) return false;
        value = (value << 6) | static_cast<unsigned>(digit);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            text.push_back(static_cast<char>((value >> bits) & 255));
        }
    }
    return (value & ((1u << bits) - 1)) == 0;
}

// Validate the complete string, including any tail beyond the display limit.
bool copy_text(View text, char* output, size_t capacity, size_t& units, bool truncate)
{
    Utf8Decoder decoder;
    std::string encoded;
    size_t keep = 0;
    bool valid = true;
    decoder.feed(text.data(), text.size(), [&](char32_t cp) {
        if ((cp < 32 || cp == 127) && !(truncate && (cp == 9 || cp == 10 || cp == 13))) valid = false;
        append_utf8(encoded, cp);
        units += cp > 0xffff ? 2 : 1;
        if (units < capacity) keep = encoded.size();
    });
    if (!valid || encoded != text || (!truncate && units >= capacity)) return false;
    std::copy_n(text.begin(), keep, output);
    output[keep] = 0;
    return true;
}

void metadata(termole_notification& msg, char key, View raw)
{
    std::string value;
    if (raw.empty() || raw.size() > 340 || !decode64(raw, value) || value.empty() ||
        value.size() > 255 || value.find('\0') != value.npos) return;
    Utf8Decoder decoder;
    std::string check;
    decoder.feed(value.data(), value.size(), [&](char32_t cp) { append_utf8(check, cp); });
    if (check != value) return;
    char* dest = msg.app_name;
    if (key == 's') {
        for (unsigned char ch : value) if (ch < 32 || ch == 127) return;
        dest = msg.sound_name;
    } else if (key == 't') {
        dest = msg.category;
        const auto used = std::strlen(dest);
        if (used + (used != 0) + value.size() > 255) return;
        if (used) {
            dest[used] = ',';
            dest += used + 1;
        }
    }
    std::memcpy(dest, value.c_str(), value.size() + 1);
}
} // namespace

bool Terminal::notification_packet(std::u32string_view packet)
{
    std::string bytes;
    for (char32_t cp : packet) {
        append_utf8(bytes, cp);
        if (bytes.size() > 8192) return false;
    }
    View payload = bytes;
    if (payload.find(';') == View::npos) return false;
    View fields = take(payload, ";"), options = fields;
    View id, part = "title";
    bool done = true, encoded = false;
    while (!fields.empty()) {
        const auto field = take(fields, ":");
        if (field.size() < 2 || field[1] != '=') continue;
        const auto v = field.substr(2);
        switch (field.front()) {
        case 'i': id = v; break;
        case 'p': part = v; break;
        case 'd': case 'e':
            if (v != "0" && v != "1") return false;
            (field.front() == 'd' ? done : encoded) = v == "1";
            break;
        }
    }
    if (id.size() > 128 || id.find_first_not_of(
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-+.") != View::npos) return false;
    auto& msg = notice_.message;
    if (part == "?" || part == "alive") return true;
    if (part == "close") {
        if (done && !id.empty() && id == msg.id) notice_ = {};
        return true;
    }
    if (id != msg.id) {
        notice_ = {};
        std::copy(id.begin(), id.end(), msg.id);
    }
    while (!options.empty()) {
        const auto field = take(options, ":");
        if (field.size() < 2 || field[1] != '=') continue;
        auto v = field.substr(2);
        switch (field.front()) {
        case 's': case 't': case 'f': metadata(msg, field.front(), v); break;
        case 'c': msg.report_close = v == "1"; break;
        case 'a':
            msg.focus = 1;
            msg.report_click = 0;
            while (!v.empty()) {
                auto action = take(v, ",");
                const bool enabled = !action.starts_with('-');
                if (!enabled) action.remove_prefix(1);
                if (action == "focus") msg.focus = enabled;
                if (action == "report") msg.report_click = enabled;
            }
            break;
        case 'u':
            if (v.size() != 1 || v[0] < '0' || v[0] > '2') return false;
            msg.urgency = static_cast<uint8_t>(v[0] - '0');
            break;
        case 'o':
            if (v == "always") msg.visibility = 0;
            else if (v == "unfocused") msg.visibility = 1;
            else if (v == "invisible") msg.visibility = 2;
            else return false;
            break;
        case 'w': {
            if (v.empty() || (v != "-1" && v.starts_with('-'))) return false;
            auto end = v.data() + v.size();
            auto result = std::from_chars(v.data(), end, msg.timeout_ms);
            if (result.ec != std::errc{} || result.ptr != end) return false;
            break;
        }
        }
    }
    std::string decoded;
    if (encoded) {
        if (!decode64(payload, decoded)) return false;
        payload = decoded;
    }
    if (part == "buttons") {
        while (!payload.empty()) {
            const auto label = take(payload, "\xe2\x80\xa8");
            if (label.empty()) continue;
            if (msg.button_count == std::size(msg.label_offsets)) return false;
            size_t units = 0;
            if (!copy_text(label, msg.labels + notice_.label_bytes, 256 - notice_.label_units, units, false))
                return false;
            msg.label_offsets[msg.button_count++] = static_cast<uint16_t>(notice_.label_bytes);
            notice_.label_bytes += label.size() + 1;
            notice_.label_units += units + 1;
        }
    } else {
        if (part != "title" && part != "body") return false;
        auto& target = part == "title" ? notice_.title : notice_.body;
        if (payload.size() > 8192 - target.size()) return false;
        target += payload;
    }
    if (!done) return true;
    size_t title_units = 0, body_units = 0;
    if (!copy_text(notice_.title, msg.title, 64, title_units, true) ||
        !copy_text(notice_.body, msg.body, 256, body_units, true)) return false;
    if ((msg.title[0] || msg.body[0]) && shell_.notification_count < std::size(shell_.notifications)) {
        shell_.notifications[shell_.notification_count++] = msg;
        if (!shell_enabled_) shell_.script_start = shell_.notification_count;
    }
    notice_ = {};
    return true;
}
} // namespace termole
