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
void* win32_elf_base(Win32ElfHandle* handle);
void win32_elf_unload(Win32ElfHandle* handle);

} // namespace win32port
