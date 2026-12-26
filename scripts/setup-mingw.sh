#!/bin/sh
# Download a MinGW-w64 x86_64 (POSIX threads) toolchain without sudo by
# fetching the Debian packages and extracting them into ./mingw-root.
# On a Windows host with MSVC, or a Linux host with mingw-w64 already
# installed, this script is unnecessary.
set -eu
cd "$(dirname "$0")/.."

if [ -x mingw-root/usr/bin/x86_64-w64-mingw32-g++-posix ]; then
    echo "mingw-root already present"
    exit 0
fi
if command -v x86_64-w64-mingw32-g++-posix >/dev/null 2>&1; then
    echo "system mingw-w64 already installed; skipping download"
    exit 0
fi

mkdir -p /tmp/mcpelauncher-win-mingw-debs
cd /tmp/mcpelauncher-win-mingw-debs
for pkg in \
    g++-mingw-w64-x86-64-posix \
    gcc-mingw-w64-x86-64-posix \
    gcc-mingw-w64-x86-64-posix-runtime \
    binutils-mingw-w64-x86-64 \
    mingw-w64-x86-64-dev \
    mingw-w64-common \
    gcc-mingw-w64-base; do
    apt-get download "$pkg"
done
mkdir -p "$OLDPWD/mingw-root"
for deb in *.deb; do
    dpkg-deb -x "$deb" "$OLDPWD/mingw-root"
done
"$OLDPWD/mingw-root/usr/bin/x86_64-w64-mingw32-g++-posix" --version | head -1
