#include "linker_win32.h"
#include "elf_loader_win32.h"
#include "host_wrappers_win32.h"

#include <cstdio>
#include <cstring>
#include <mutex>
#include <vector>

namespace {

win32port::Win32ElfRegistry g_registry;
std::string g_last_error;
std::mutex g_mutex;

// Symbol maps registered via load_library (host libraries). Checked
// before the host_symbol table so the client's libc-shim maps win.
std::unordered_map<std::string, void*> g_overrides;

int host_stub() { return 0; }

void* host_resolver(const std::string& name) {
    auto it = g_overrides.find(name);
    if (it != g_overrides.end()) return it->second;
    if (void* p = win32port::host_symbol(name)) return p;
    if (name == "__android_log_print" || name == "__android_log_write" ||
        name == "__android_log_vprint" || name == "__android_log_assert") {
        return reinterpret_cast<void*>(&host_stub);
    }
    return nullptr; // registry: guest exports, then a no-op stub
}

struct DlPhdrInfo {
    void* dlpi_addr;
    void* dlpi_phdr;
    unsigned long dlpi_phnum;
    const char* dlpi_name;
    void* dlpi_phdr_addr;
};

} // namespace

namespace linker {

void init() {}

void* dlopen(const char* filename, int flags) {
    (void)flags;
    std::lock_guard<std::mutex> lock(g_mutex);
    std::string error;
    auto* handle = g_registry.load(filename, &host_resolver, error);
    if (!handle) {
        g_last_error = error;
        return nullptr;
    }
    return handle;
}

void* dlopen_ext(const char* filename, int flags, const void* extinfo) {
    (void)extinfo;
    return dlopen(filename, flags);
}

int dladdr(const void* /*addr*/, Dl_info* /*info*/) {
    // Not implemented on Windows; callers fall back to the
    // symbol-name hook path.
    return 0;
}

void* dlsym(void* handle, const char* symbol) {
    return win32port::win32_elf_symbol(static_cast<win32port::Win32ElfHandle*>(handle), symbol);
}

int dlclose(void* handle) {
    win32port::win32_elf_unload(static_cast<win32port::Win32ElfHandle*>(handle));
    return 0;
}

int dlclose_unlocked(void* handle) { return dlclose(handle); }

char* dlerror() { return g_last_error.empty() ? nullptr : g_last_error.data(); }

void* load_library(const char* name, const std::unordered_map<std::string, void*>& symbols) {
    std::lock_guard<std::mutex> lock(g_mutex);
    for (const auto& [sym, addr] : symbols) g_overrides[sym] = addr;
    // Host libraries are not ELF-loaded; return a non-null sentinel.
    // (Names ending in .so that are real guest libraries, e.g.
    // libpairipcore.so, are loaded through dlopen by the caller.)
    return reinterpret_cast<void*>(static_cast<std::uintptr_t>(0x1));
}

int unload_library(void* handle) {
    (void)handle;
    return 0;
}

void relocate(void* handle, const std::unordered_map<std::string, void*>& symbols) {
    (void)handle;
    (void)symbols;
}

std::size_t get_library_base(void* handle) {
    return reinterpret_cast<std::size_t>(win32port::win32_elf_base(
        static_cast<win32port::Win32ElfHandle*>(handle)));
}

void get_library_code_region(void* handle, std::size_t& base, std::size_t& size) {
    auto* h = static_cast<win32port::Win32ElfHandle*>(handle);
    base = reinterpret_cast<std::size_t>(win32port::win32_elf_base(h));
    size = win32port::win32_elf_image_size(h);
}

int dl_iterate_phdr(int (*cb)(void* info, std::size_t size, void* data), void* data) {
    for (auto* h : win32port::active_registry_handles()) {
        DlPhdrInfo info;
        info.dlpi_addr = win32port::handle_base(h);
        info.dlpi_phdr = win32port::handle_phdr_array(h);
        info.dlpi_phnum = static_cast<unsigned long>(win32port::handle_phdr_count(h));
        info.dlpi_name = "";
        info.dlpi_phdr_addr = info.dlpi_phdr;
        if (cb(&info, sizeof(info), data) != 0) return 0;
    }
    return 0;
}

void update_LD_LIBRARY_PATH(const char* ld_library_path) {
    (void)ld_library_path;
}

} // namespace linker
