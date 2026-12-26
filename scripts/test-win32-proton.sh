#!/bin/sh
# Run the Win32 ELF loader test under a Wine-compatible runtime.
# Usage: scripts/test-win32-proton.sh [path-to-wine]
#   Defaults to the Proton-GE extraction in /tmp/opencode if present,
#   then to a Flatpak Wine install. No sudo is required for either.
set -eu
cd "$(dirname "$0")/.."

WINE="${1:-}"
if [ -z "$WINE" ]; then
    if [ -x /tmp/opencode/GE-Proton11-20-x86_64/files/bin/wine ]; then
        WINE=/tmp/opencode/GE-Proton11-20-x86_64/files/bin/wine
    elif command -v wine >/dev/null 2>&1; then
        WINE=$(command -v wine)
    else
        echo "No Wine binary found; pass one as an argument" >&2
        exit 1
    fi
fi

# Build a dependency-free test shared object on the Linux host.
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT INT TERM
cat > "$WORK/libwin32test.c" <<'EOF'
int add(int a, int b) { return a + b; }
int square(int x) { return add(x, x); }
EOF
gcc -shared -fPIC -nostdlib -fno-plt -O2 -o "$WORK/libwin32test.so" "$WORK/libwin32test.c"
if ! readelf -r "$WORK/libwin32test.so" | grep -q .; then
    echo "test .so built (no relocations expected for -nostdlib -fno-plt)"
fi

# Cross-build the loader test for Windows.
export MINGW_ROOT="${MINGW_ROOT:-/tmp/opencode/mingw-root}"
rm -rf build-win32-test
cmake -S win32 -B build-win32-test -G Ninja \
    -DCMAKE_MAKE_PROGRAM=/usr/bin/ninja \
    -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/windows-toolchain.cmake" \
    -DWIN32_PORT_TESTS=ON -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build build-win32-test >/dev/null
# MinGW-w64's POSIX variant needs this DLL beside the executable.
cp -n /tmp/opencode/mingw-root/usr/x86_64-w64-mingw32/lib/libwinpthread-1.dll build-win32-test/ 2>/dev/null || true
file build-win32-test/test_win32_loader.exe

# Wine sees Linux paths as Z:\...
win_path() { printf 'Z:%s' "$(printf '%s' "$1" | sed 's#/#\\#g')"; }
export WINEPREFIX="${WINEPREFIX:-/tmp/opencode/proton-prefix/pfx}"
export WINEDEBUG="${WINEDEBUG:--all}"
echo "Running under: $WINE"
"$WINE" build-win32-test/test_win32_loader.exe "$(win_path "$WORK/libwin32test.so")"
echo "loader test exit: $?"
