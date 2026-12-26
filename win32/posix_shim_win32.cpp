#include "posix_shim_win32.h"

#include <windows.h>

namespace {
DWORD to_protect(int prot) {
    const bool r = prot & 1, w = prot & 2, x = prot & 4; // PROT_READ/WRITE/EXEC
    if (x && w) return PAGE_EXECUTE_READWRITE;
    if (x) return PAGE_EXECUTE_READ;
    if (w) return PAGE_READWRITE;
    if (r) return PAGE_READONLY;
    return PAGE_NOACCESS;
}
std::size_t round_up(std::size_t n, std::size_t a) { return (n + a - 1) & ~(a - 1); }
} // namespace

extern "C" void* win32_mmap(void* addr, std::size_t length, int prot, int flags) {
    (void)flags;
    if (length == 0) return nullptr;
    std::size_t rounded = round_up(length, static_cast<std::size_t>(win32_page_size()));
    void* p = VirtualAlloc(addr, rounded, MEM_COMMIT | MEM_RESERVE, to_protect(prot));
    return p;
}

extern "C" int win32_munmap(void* addr, std::size_t length) {
    (void)length;
    return VirtualFree(addr, 0, MEM_RELEASE) ? 0 : -1;
}

extern "C" int win32_mprotect(void* addr, std::size_t length, int prot) {
    DWORD old = 0;
    return VirtualProtect(addr, round_up(length, static_cast<std::size_t>(win32_page_size())),
                          to_protect(prot), &old) ? 0 : -1;
}

extern "C" std::size_t win32_page_size() {
    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    return static_cast<std::size_t>(info.dwPageSize);
}
