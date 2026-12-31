#pragma once
#include <windows.h>
#include <memory>

namespace termole::win {
struct handle_closer {
    void operator()(void* handle) const noexcept
    {
        if (handle && handle != INVALID_HANDLE_VALUE) ::CloseHandle(handle);
    }
};

using unique_handle = std::unique_ptr<void, handle_closer>;
}
