// Minimal mmap/mprotect/munmap shims on Win32, for host code that the
// Windows port still calls through POSIX names. These are NOT a libc
// replacement for libminecraftpe.so: that requires the libc-shim Win32
// backend (see WINDOWS.md). They exist so host-side code can be compiled
// and exercised against MinGW-w64 without pulling in the Bionic linker.
#pragma once

#include <cstddef>
#include <cstdint>

#ifdef __cplusplus
extern "C" {
#endif

// Returns a page-aligned mapping, or nullptr on failure.
void* win32_mmap(void* addr, std::size_t length, int prot, int flags);
int win32_munmap(void* addr, std::size_t length);
int win32_mprotect(void* addr, std::size_t length, int prot);
std::size_t win32_page_size();

#ifdef __cplusplus
}
#endif
