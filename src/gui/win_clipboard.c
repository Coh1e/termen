#include "gui/win_clipboard.h"

const win_clipboard_api win_clipboard = {
    OpenClipboard, GetClipboardData, EmptyClipboard, SetClipboardData, CloseClipboard, IsClipboardFormatAvailable, GetClipboardSequenceNumber
};
