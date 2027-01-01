# Termen

Termen is a terminal emulator with native windows, shell sessions and
LuaJIT applications. See the [Lua guide](docs/termen.texi) for this source version.

## Run

Download [Termen for Windows x64](https://github.com/Coh1e/termen/releases/tag/v0.4.0)
and run `termen.exe` to open your shell. Run `termen --help` for options.

## Build

Use CMake 3.20+, Ninja, GNU Make and a toolchain with C17 and C++23 support.
The LuaJIT build uses mingw32-make on Windows and gmake or make on Linux.
On Windows x64 use MinGW-w64. On Linux install pkg-config, Xvfb, xauth
and development packages for X11, xkbcommon, FreeType, Fontconfig,
HarfBuzz, OpenGL and libcurl.

~~~sh
cmake -S . -B build/native -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/native --target termen_check --parallel 1
build/native/termen_check --build
~~~

Run `build/native/termen` to start or `build/native/termen_check` to test.
On Linux, install with `cmake --install build/native --prefix "$HOME/.local"`.
Run `man termen`, `man 5 termen.lua` or `man 7 termen-script`.

[Documentation](docs/README.md) ·
[License](LICENSE) · [Third-party notices](THIRD_PARTY_NOTICES.md)
