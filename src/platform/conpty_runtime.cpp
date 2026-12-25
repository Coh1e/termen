#include "platform/conpty_runtime.h"
#include "common/win.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>

namespace termole::win {
namespace {
using std::filesystem::path;

unique_handle open_file(const path& file, DWORD access, DWORD creation, DWORD flags)
{
    HANDLE h = CreateFileW(file.c_str(), access, FILE_SHARE_READ, nullptr, creation, flags, nullptr);
    return unique_handle(h == INVALID_HANDLE_VALUE ? nullptr : h);
}

unique_handle directory(const path& dir)
{
    if (!CreateDirectoryW(dir.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return {};
    auto handle = open_file(dir, FILE_READ_ATTRIBUTES, OPEN_EXISTING,
                            FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT);
    BY_HANDLE_FILE_INFORMATION info{};
    if (!handle || !GetFileInformationByHandle(handle.get(), &info) ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) !=
            FILE_ATTRIBUTE_DIRECTORY) return {};
    return handle;
}

unique_handle pin(const path& file, int resource)
{
    HRSRC entry = FindResourceW(nullptr, MAKEINTRESOURCEW(resource), RT_RCDATA);
    if (!entry) return {};
    const DWORD size = SizeofResource(nullptr, entry);
    auto bytes = static_cast<const unsigned char*>(LockResource(LoadResource(nullptr, entry)));
    if (!size || !bytes) return {};
    if (GetFileAttributesW(file.c_str()) == INVALID_FILE_ATTRIBUTES) {
        const path temp = file.wstring() + L"." + std::to_wstring(GetCurrentProcessId()) +
                          L"." + std::to_wstring(GetTickCount64()) + L".tmp";
        auto output = open_file(temp, GENERIC_WRITE, CREATE_NEW, FILE_ATTRIBUTE_NORMAL);
        if (!output) return {};
        DWORD written = 0;
        bool ok = WriteFile(output.get(), bytes, size, &written, nullptr) && written == size;
        output.reset();
        // A concurrent instance may have published first. Never replace its file.
        if (!ok || !MoveFileW(temp.c_str(), file.c_str())) DeleteFileW(temp.c_str());
    }
    auto handle = open_file(file, GENERIC_READ, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT);
    BY_HANDLE_FILE_INFORMATION info{};
    if (!handle || !GetFileInformationByHandle(handle.get(), &info) ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) ||
        info.nFileSizeHigh || info.nFileSizeLow != size) return {};
    std::array<unsigned char, 16384> buffer;
    for (DWORD offset = 0; offset < size;) {
        DWORD count = std::min<DWORD>(size - offset, buffer.size()), read = 0;
        if (!ReadFile(handle.get(), buffer.data(), count, &read, nullptr) || read != count ||
            std::memcmp(buffer.data(), bytes + offset, count)) return {};
        offset += count;
    }
    return handle;
}

struct Runtime {
    ConsoleApi api;
    unique_handle root, folder, dll, host;
    HMODULE module = nullptr;

    Runtime() noexcept
    {
        try {
            wchar_t base[MAX_PATH];
            DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
            if (n < 3 || n >= MAX_PATH || base[1] != L':' || base[2] != L'\\') return;
            path cache = path(base) / L"Termole";
            path dir = cache / L"conpty-1.25.261109001";
            auto parent = directory(cache);
            if (!parent) return;
            auto version = directory(dir);
            if (!version) return;
            path library = dir / L"conpty.dll";
            auto image = pin(library, 401);
            if (!image) return;
            auto server = pin(dir / L"OpenConsole.exe", 402);
            if (!server) return;
            HMODULE loaded = LoadLibraryExW(library.c_str(), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
            if (!loaded) return;
            auto create = reinterpret_cast<decltype(api.create)>(GetProcAddress(loaded,"ConptyCreatePseudoConsole"));
            auto resize = reinterpret_cast<decltype(api.resize)>(GetProcAddress(loaded,"ConptyResizePseudoConsole"));
            auto close = reinterpret_cast<decltype(api.close)>(GetProcAddress(loaded,"ConptyClosePseudoConsole"));
            if (!create || !resize || !close) { FreeLibrary(loaded); return; }
            root = std::move(parent);
            folder = std::move(version);
            dll = std::move(image);
            host = std::move(server);
            module = loaded;
            api = {create, resize, close};
        } catch (...) {
            // A missing or unusable cache leaves all three system functions intact.
        }
    }
    ~Runtime() { if (module) FreeLibrary(module); }
};
}

const ConsoleApi& console_api() noexcept
{
    static const Runtime runtime;
    return runtime.api;
}
}
