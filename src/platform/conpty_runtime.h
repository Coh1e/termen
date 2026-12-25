#pragma once
#include <windows.h>

namespace termole::win {
struct ConsoleApi {
    decltype(&::CreatePseudoConsole) create = ::CreatePseudoConsole;
    decltype(&::ResizePseudoConsole) resize = ::ResizePseudoConsole;
    decltype(&::ClosePseudoConsole) close = ::ClosePseudoConsole;
};

const ConsoleApi& console_api() noexcept;
}
