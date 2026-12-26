// Windows-only runtime test for the Win32 ELF loader and POSIX shims.
// Usage: test_win32_loader <path-to-test-.so>   (Windows path, e.g. Z:\...)
// The test .so is built by scripts/test-win32-proton.sh with
//   gcc -shared -fPIC -nostdlib -fno-plt
// so it has no undefined symbols and only RELATIVE relocations.
#include "../elf_loader_win32.h"
#include "../posix_shim_win32.h"

#include <cstdio>
#include <cstring>

int main(int argc, char** argv) {
    int failures = 0;
    auto check = [&](bool ok, const char* what) {
        std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
        if (!ok) ++failures;
    };

    // 1. mmap / mprotect / munmap round trip.
    {
        std::size_t page = win32_page_size();
        void* p = win32_mmap(nullptr, page, 1 | 2, 0); // PROT_READ|PROT_WRITE
        check(p != nullptr, "win32_mmap");
        if (p) {
            std::memset(p, 0xAB, page);
            check(static_cast<unsigned char*>(p)[page - 1] == 0xAB, "mmap write/read");
            check(win32_mprotect(p, page, 1) == 0, "win32_mprotect PROT_READ");
            check(win32_munmap(p, page) == 0, "win32_munmap");
        }
    }

    if (argc < 2) {
        std::printf("usage: test_win32_loader <test.so>\n");
        return 2;
    }
    // 2. Load an ELF shared object and call its exports.
    // Guest code uses the System V x86-64 ABI (rdi/rsi); MinGW host
    // code uses the Microsoft ABI (rcx/rdx). Call through sysv_abi
    // function-pointer types, as the real launcher must for JNI_OnLoad
    // and every host callback handed to the guest.
    std::string error;
    auto* handle = win32port::win32_elf_load(argv[1], nullptr, error);
    check(handle != nullptr, error.empty() ? "win32_elf_load" : error.c_str());
    if (handle) {
        typedef int (*AddFn)(int, int) __attribute__((sysv_abi));
        typedef int (*SquareFn)(int) __attribute__((sysv_abi));
        auto add = reinterpret_cast<AddFn>(win32port::win32_elf_symbol(handle, "add"));
        auto square = reinterpret_cast<SquareFn>(win32port::win32_elf_symbol(handle, "square"));
        std::printf("add=%p square=%p base=%p\n", (void*)add, (void*)square,
                    win32port::win32_elf_base(handle));
        std::printf("add(19,23)=%d square(6)=%d\n", add ? add(19, 23) : -999,
                    square ? square(6) : -999);
        check(add != nullptr && add(19, 23) == 42, "export add(19,23)==42");
        check(square != nullptr && square(6) == 12, "export square(6)==12 via add");
        check(win32port::win32_elf_symbol(handle, "no_such_symbol") == nullptr,
              "missing symbol resolves to nullptr");
        win32port::win32_elf_unload(handle);
        check(true, "win32_elf_unload");
    }
    std::printf(failures == 0 ? "ALL PASS\n" : "%d FAILURES\n", failures);
    return failures ? 1 : 0;
}
