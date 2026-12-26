#!/bin/sh
# Verify the platform-independent ELF parser on the Linux build host
# against a real system library and a freshly compiled test .so.
set -eu
cd "$(dirname "$0")/.."
rm -rf /tmp/win32-host-tests
cmake -S win32 -B /tmp/win32-host-tests -DWIN32_PORT_TESTS=ON -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build /tmp/win32-host-tests >/dev/null
/tmp/win32-host-tests/test_elf_parse /lib/x86_64-linux-gnu/libc.so.6
printf 'int add(int a, int b) { return a + b; }\n' > /tmp/win32-host-tests/t.c
gcc -shared -fPIC -O2 -o /tmp/win32-host-tests/libt.so /tmp/win32-host-tests/t.c
/tmp/win32-host-tests/test_elf_parse /tmp/win32-host-tests/libt.so
if /tmp/win32-host-tests/test_elf_parse /etc/hostname; then
    echo "FAIL: non-ELF input was accepted" >&2
    exit 1
fi
echo "win32 ELF parser host tests passed"
