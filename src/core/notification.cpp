#include "core/terminal.h"
#include "core/utf8.h"

#include <algorithm>
#include <charconv>
#include <cstring>
#include <cstdio>
#include <cstdlib>

static bool valid_identifier(std::string_view id)
{
    return id.size() <= 128 && id.find_first_not_of(
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-+.") == id.npos;
}

int termole_notification_allowed(const termole_notification* message, int inhibit_focused,
                                 int focused, int visible)
{
    if (!message || (focused && (inhibit_focused || message->visibility))) return 0;
    return message->visibility != 2 || !visible;
}

size_t termole_notification_response(const termole_notification* message, int clicked,
                                     unsigned button, char buffer[320])
{
    if (!buffer) return 0;
    buffer[0] = 0;
    if (!message || message->id[128] || !valid_identifier(message->id) ||
        button > message->button_count) return 0;
    const auto id = *message->id ? message->id : "0";
    size_t used = 0;
    if (clicked && message->report_click) {
        if (button) used = std::snprintf(buffer, 320, "\033]99;i=%s;%u\033\\", id, button);
        else used = std::snprintf(buffer, 320, "\033]99;i=%s;\033\\", id);
    }
    if (message->report_close)
        used += std::snprintf(buffer + used, 320 - used, "\033]99;i=%s:p=close;\033\\", id);
    return used;
}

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

void Terminal::active_notification(const termole_notification* message)
{
    active_notice_id_.fill(0);
    active_report_close_ = false;
    if (!message || message->id[128] || !valid_identifier(message->id)) return;
    const char* id = *message->id ? message->id : "0";
    std::copy_n(id, std::strlen(id), active_notice_id_.begin());
    active_report_close_ = message->report_close;
}

notice_icon *Terminal::get_icon(unsigned index) const
{
    if (index >= delivered_icons_.size() || !delivered_icons_[index]) return nullptr;
    for (const auto& icon : icons_) {
        if (icon.serial != delivered_icons_[index]) continue;
        auto *copy = static_cast<notice_icon *>(std::malloc(sizeof(notice_icon) + icon.png.size()));
        if (!copy) return nullptr;
        *copy = {icon.serial, {}, icon.png.size(), reinterpret_cast<unsigned char *>(copy + 1)};
        std::copy(icon.symbol.begin(), icon.symbol.end(), copy->symbol);
        std::memcpy(copy + 1, icon.png.data(), icon.png.size());
        return copy;
    }
    return nullptr;
}

uint64_t Terminal::resolve_icon()
{
    auto& upload = notice_.icon;
    auto *slot = &icons_[next_icon_];
    if (!upload.key.empty()) {
        for (auto& icon : icons_) {
            if (icon.key != upload.key) continue;
            if (upload.png.empty() && upload.symbol.empty()) return icon.serial;
            slot = &icon;
            break;
        }
    }
    View png = upload.png;
    if (png.empty()) {
        if (upload.symbol.empty()) return 0;
    } else {
        if (png.size() < 45 || !png.starts_with(View("\x89PNG\r\n\x1a\n\0\0\0\rIHDR",16)) ||
            !png.ends_with(View("\0\0\0\0IEND\xae\x42\x60\x82",12))) return 0;
        for (size_t offset : {16,20}) {
            uint32_t dim = 0;
            for (unsigned char byte : png.substr(offset,4)) dim = (dim << 8) | byte;
            if (!dim || dim > 512) return 0;
        }
    }
    if (slot == &icons_[next_icon_]) next_icon_ = (next_icon_ + 1) % icons_.size();
    if (!++icon_serial_) ++icon_serial_;
    *slot = std::move(upload);
    return slot->serial = icon_serial_;
}

void Terminal::reset_notifications()
{
    active_notification(nullptr);
    icons_ = {};
    next_icon_ = 0;
    notice_ = {};
    if (tray_) tray_->add(TRAY_RESET);
    shell_.reset = shell_.reset_before[shell_.request_count] = 1;
}

void Terminal::push_notification(const termole_notification& message, uint64_t serial)
{
    if (shell_.notification_count == std::size(shell_.notifications)) return;
    if (tray_) tray_->add(TRAY_SHOW,shell_.notification_count);
    shell_.requests[shell_.request_count++] = {TERMOLE_NOTICE_SHOW, shell_.notification_count, 0};
    pending_icons_[shell_.notification_count] = serial;
    shell_.notifications[shell_.notification_count++] = message;
    if (!shell_enabled_) shell_.script_start = shell_.notification_count;
}

void Terminal::notification_control(View id, bool close)
{
    // The Windows tray must apply focus, rate limits and NIM_ADD before
    // answering a query in the same batch. Other hosts reply synchronously.
    if (tray_) {
        tray_->add(close ? TRAY_CLOSE : TRAY_ALIVE,0,id);
        return;
    }
    if (shell_.request_count - shell_.notification_count < 128 &&
        id.size() <= sizeof shell_.control_ids - shell_.ids_used) {
        shell_.requests[shell_.request_count++] = {
            close ? TERMOLE_NOTICE_CLOSE : TERMOLE_NOTICE_ALIVE,
            shell_.ids_used, static_cast<uint8_t>(id.size())};
        std::copy(id.begin(), id.end(), shell_.control_ids + shell_.ids_used);
        shell_.ids_used += static_cast<uint16_t>(id.size());
    }
    if (!close) {
        respond("\033]99;i=" + std::string(id.empty() ? "0" : id) +
                ":p=alive;" + active_notice_id_.data() + "\033\\");
    } else if (id == active_notice_id_.data()) {
        const bool report = active_report_close_;
        active_notification(nullptr);
        if (report) respond("\033]99;i=" + std::string(id) + ":p=close;\033\\");
    }
}

bool Terminal::notification_packet(std::u32string_view packet, bool bell)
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
    if (!valid_identifier(id)) return false;
    auto& msg = notice_.message;
    if (part == "?") {
        respond("\033]99;i=" + std::string(id.empty() ? "0" : id) +
                ":p=?;p=title,body,?,close,alive,icon,buttons:a=focus,report:c=1:o=unfocused,invisible" +
                (allow_focused_notifications_ ? ",always" : "") +
                ":u=0,1,2:w=1:s=system,silent,error,warn,warning,info,question" + (bell ? "\a" : "\033\\"));
        return true;
    }
    if (part == "close" || part == "alive") {
        const bool close = part == "close";
        if (!done || (close && id.empty())) return true;
        if (close && id == msg.id) notice_ = {};
        notification_control(id, close);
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
        case 'g':
            if (v.size() > 128 || v.find('\0') != View::npos) return false;
            notice_.icon.key = v;
            break;
        case 'n': {
            std::string name;
            if (!notice_.icon.symbol.empty() || v.size() > 24 || !decode64(v,name)) break;
            if (name == "dialog-information") name = "info";
            else if (name == "system-help") name = "help";
            else if (name.starts_with("dialog-")) name.erase(0,7);
            if (name == "error" || name == "warn" || name == "warning" ||
                name == "help" || name == "question" || name == "info") notice_.icon.symbol = name;
            break;
        }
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
    if (part == "icon") {
        if (payload.size() > 256 * 1024 - notice_.icon.png.size()) return false;
        notice_.icon.png += payload;
    } else if (part == "buttons") {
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
    const auto serial = resolve_icon();
    if (msg.title[0] || msg.body[0]) push_notification(msg, serial);
    notice_ = {};
    return true;
}
} // namespace termole
