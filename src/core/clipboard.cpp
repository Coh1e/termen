#include "core/terminal.h"
#include "core/unicode.h"
#include <utility>

namespace termole {

void Terminal::clipboard_policy(ClipboardPolicy policy)
{
    // Even a revoke followed immediately by a grant invalidates an open OSC.
    ++clipboard_epoch_;
    clipboard_started_ = false;
    clipboard_.clear();
    clipboard_policy_ = policy;
}

std::vector<Terminal::ClipboardRequest> Terminal::take_clipboard()
{
    return std::exchange(clipboard_, {});
}

static bool decode_text(std::u32string_view raw, size_t available, std::string &text)
{
    constexpr std::u32string_view alphabet =
        U"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    if (raw.ends_with(U'=')) {
        if (raw.size() % 4) return false;
        raw.remove_suffix(raw.ends_with(U"==") ? 2 : 1);
    }
    if (raw.size() % 4 == 1 || raw.size() * 6 / 8 > available) return false;
    text.reserve(raw.size() * 6 / 8);
    unsigned bits = 0, value = 0;
    for (char32_t c : raw) {
        const auto digit = alphabet.find(c);
        if (digit == alphabet.npos) return false;
        value = (value << 6) | static_cast<unsigned>(digit);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            text.push_back(static_cast<char>(value >> bits));
            value &= (1u << bits) - 1;
        }
    }
    if (value) return false;
    termole_utf8_decoder decoder{};
    uint32_t cp;
    const char *cursor = text.data();
    size_t remaining = text.size();
    while (termole_utf8_next(&decoder, &cursor, &remaining, &cp))
        if (decoder.malformed || !cp) return false;
    return !decoder.remaining;
}

void Terminal::queue_clipboard(bool bell)
{
    if (clipboard_.size() >= 16 || clipboard_policy_ == ClipboardPolicy::Disabled) return;
    const auto body = std::u32string_view(osc_payload_).substr(3);
    const auto end = body.find(U';');
    if (end == body.npos) return;
    ClipboardRequest request;
    request.bell = bell;
    if (!end) request.target = 'c';
    for (auto c : body.substr(0, end)) {
        if (c != 'c' && c != 's' && c != 'p') continue;
        if (!request.target) request.target = static_cast<char>(c);
        else if (!request.alternate && (c == 'c') != (request.target == 'c'))
            request.alternate = static_cast<char>(c);
    }
    if (!request.target) return;
    const auto raw = body.substr(end + 1);
    request.query = raw == U"?";
    if (request.query) {
        if (clipboard_policy_ == ClipboardPolicy::Copy) return;
    } else {
        if (clipboard_policy_ == ClipboardPolicy::Paste) return;
        size_t available = 1024 * 1024;
        for (const auto &item : clipboard_) available -= item.text.size();
        if (!decode_text(raw, available, request.text)) return;
    }
    clipboard_.push_back(std::move(request));
}

} // namespace termole
