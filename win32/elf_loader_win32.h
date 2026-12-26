// Windows ELF loader for Android x86-64 shared objects.
//
// Replaces the Bionic linker on Windows (see elf_parse.h). Loads a file
// into reserved process memory with VirtualAlloc/VirtualProtect, applies
// x86-64 relocations against a host-supplied symbol resolver, and runs
// DT_INIT / DT_INIT_ARRAY. This is the first Windows-native replacement
// for mcpelauncher-linker; libc-shim's Win32 backend and DT_TLS handling
// are still required before libminecraftpe.so can actually run (see
// WINDOWS.md).
#pragma once

#include <functional>
#include <string>
#include <vector>

namespace win32port {

// Host symbol lookup: return the address of `name`, or nullptr when the
// host does not provide it. Weak undefined symbols resolve to 0 instead
// of failing; other unresolved symbols make the load fail.
using SymbolResolver = std::function<void*(const std::string& name)>;

struct Win32ElfHandleImpl;
using Win32ElfHandle = Win32ElfHandleImpl;

// Load `path` (ELF64 x86-64 shared object). `error` receives a message on
// failure. DT_NEEDED dependencies are *not* loaded here: the caller loads
// them first (libc.so, libm.so, ...) and the resolver must know them.
// On success, `handle` owns the mapped image; unload with win32_elf_unload.
Win32ElfHandle* win32_elf_load(const std::string& path, const SymbolResolver& resolver,
                               std::string& error);
void* win32_elf_symbol(Win32ElfHandle* handle, const std::string& name);
// Patch every GOT/JUMP_SLOT/64 relocation slot for `name` to point at
// `replacement`, saving the first original value in *original.
// Returns true if at least one slot was patched.
bool win32_elf_patch_symbol(Win32ElfHandle* handle, const std::string& name,
                            void* replacement, void** original);
void* win32_elf_base(Win32ElfHandle* handle);
std::size_t win32_elf_image_size(Win32ElfHandle* handle);
void win32_elf_unload(Win32ElfHandle* handle);

// Registry that loads a library and its DT_NEEDED dependencies in
// order. Dependencies that are host libraries (libc.so, libm.so,
// libdl.so, liblog.so, libandroid.so, libEGL.so, libGLESv2.so,
// libz.so) are not ELF-loaded; their symbols come from the host
// resolver. All other dependencies are loaded from the same directory
// as the requesting file, once, and their exports are searched before
// the host resolver. This is the load order libminecraftpe.so needs
// (see win32/zword-1.26.71.1-inventory.md).
struct Win32ElfRegistry {
    std::vector<Win32ElfHandle*> handles; // in load order
    std::vector<std::string> loaded_paths; // parallel to handles
    Win32ElfHandle* load(const std::string& path, const SymbolResolver& host_resolver,
                         std::string& error);
    void* find_export(const std::string& name) const;
    void unload_all();
};

// Set by Win32ElfRegistry::load so host functions that need to walk
// loaded images (dl_iterate_phdr) can find them.
void set_active_registry(Win32ElfRegistry* registry);
std::vector<Win32ElfHandle*> active_registry_handles();
void* handle_phdr_array(Win32ElfHandle* handle);
std::size_t handle_phdr_count(Win32ElfHandle* handle);
void* handle_base(Win32ElfHandle* handle);

} // namespace win32port
