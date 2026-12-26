#!/bin/sh
# Cross-build the Windows host-libs stage (portable libraries, SDL3 game
# window, win32 ELF loader) for x86_64 Windows from Linux.
# The full client is not yet buildable on Windows; see WINDOWS.md.
set -eu
cd "$(dirname "$0")/.."

if [ -n "${MINGW_ROOT:-}" ] && [ -x "$MINGW_ROOT/usr/bin/x86_64-w64-mingw32-g++-posix" ]; then
    : # honour the caller's MINGW_ROOT
elif [ -x ./mingw-root/usr/bin/x86_64-w64-mingw32-g++-posix ]; then
    export MINGW_ROOT="$PWD/mingw-root"
elif command -v x86_64-w64-mingw32-g++-posix >/dev/null 2>&1; then
    : # system toolchain; the toolchain file falls back to /usr/bin
else
    echo "No MinGW-w64 toolchain found; run scripts/setup-mingw.sh first" >&2
    exit 1
fi

rm -rf build-win64
cmake -S . -B build-win64 -G Ninja \
    -DCMAKE_MAKE_PROGRAM=/usr/bin/ninja \
    -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/windows-toolchain.cmake" \
    -DWINDOWS_PORT_STAGE=host-libs \
    -DWIN32_PORT_TESTS=ON \
    -DCMAKE_BUILD_TYPE=Release
cmake --build build-win64 -j"$(nproc 2>/dev/null || echo 4)"
file build-win64/win32/test_elf_parse.exe 2>/dev/null || true
echo "Built Windows host-libs stage in build-win64/"
echo "Runtime testing requires Windows or Wine (not available in this environment)."
