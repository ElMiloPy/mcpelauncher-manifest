// Windows replacement for mcpelauncher-linker (Bionic's linker), backed
// by Win32ElfRegistry. Implements the `linker::` API the client uses
// (dlopen/dlsym/dlclose/load_library/...); host libraries such as
// libc.so / libGLESv2.so are not ELF-loaded -- their symbols come from
// the host_symbol table and the symbol maps passed to load_library.
#pragma once

#include <cstddef>
#include <string>
#include <unordered_map>

namespace linker {

void init();

// Load an ELF shared object (and its DT_NEEDED dependencies) via the
// registry. Returns a handle (Win32ElfHandle*) or nullptr.
struct Dl_info {
    const char* dli_fname = nullptr;
    void* dli_fbase = nullptr;
    const char* dli_sname = nullptr;
    void* dli_saddr = nullptr;
};

void* dlopen(const char* filename, int flags);
int dladdr(const void* addr, Dl_info* info);
// extinfo (android_dlextinfo) is ignored on Windows: host symbol maps
// are registered via load_library instead.
void* dlopen_ext(const char* filename, int flags, const void* extinfo);
void* dlsym(void* handle, const char* symbol);
int dlclose(void* handle);
int dlclose_unlocked(void* handle);
char* dlerror();

// Register a symbol map for a host library (libc.so, libandroid.so,
// libaaudio.so, ...) and return a sentinel handle. Host symbols take
// precedence over guest exports during resolution.
void* load_library(const char* name, const std::unordered_map<std::string, void*>& symbols);
int unload_library(void* handle);

// No-op: the registry relocates at load time.
void relocate(void* handle, const std::unordered_map<std::string, void*>& symbols);

std::size_t get_library_base(void* handle);
void get_library_code_region(void* handle, std::size_t& base, std::size_t& size);

// Walk the registry's loaded images (dl_phdr_info-compatible).
int dl_iterate_phdr(int (*cb)(void* info, std::size_t size, void* data), void* data);
void update_LD_LIBRARY_PATH(const char* ld_library_path);

} // namespace linker
