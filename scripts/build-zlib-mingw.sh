#!/bin/sh
# Build zlib 1.3.1 for MinGW-w64 (static libz.a + headers) without sudo.
# Sets MINGW_ZLIB_ROOT for the win32 build. Idempotent.
set -eu
ROOT="${MINGW_ROOT:-/tmp/opencode/mingw-root}"
ZROOT="${MINGW_ZLIB_ROOT:-/tmp/opencode/mingw-zlib}"
if [ -f "$ZROOT/lib/libz.a" ]; then
    echo "zlib already built at $ZROOT"
    exit 0
fi
cd /tmp/opencode
if [ ! -d zlib-1.3.1 ]; then
    curl -fsSL -o zlib-1.3.1.tar.gz https://github.com/madler/zlib/releases/download/v1.3.1/zlib-1.3.1.tar.gz
    tar -xzf zlib-1.3.1.tar.gz
fi
cd zlib-1.3.1
export PATH="$ROOT/usr/bin:$PATH"
CC=x86_64-w64-mingw32-gcc-posix AR=x86_64-w64-mingw32-ar RANLIB=x86_64-w64-mingw32-ranlib \
    ./configure --prefix="$ZROOT" --uname=x86_64-w64-mingw32
make -j"$(nproc 2>/dev/null || echo 4)"
make install
echo "Built zlib for MinGW at $ZROOT (export MINGW_ZLIB_ROOT=$ZROOT)"
