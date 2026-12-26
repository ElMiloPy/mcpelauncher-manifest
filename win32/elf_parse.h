// Platform-independent ELF64 (x86-64) parser used by the Windows ELF loader.
//
// The upstream mcpelauncher-linker is Android's Bionic linker, which is
// Linux-only (mmap, /proc, pthread internals). On Windows the Android
// libminecraftpe.so is loaded by this parser + win32/elf_loader_win32.cpp
// instead. This file only *parses* a byte buffer; it never maps, executes
// or resolves anything, so it is unit-testable on the Linux build host.
#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <unordered_map>

namespace win32port {

struct ElfSymbol {
    std::string name;
    std::uint64_t value = 0;      // st_value (virtual address, pre-bias)
    std::uint64_t size = 0;
    std::uint8_t info = 0;        // bind (high nibble) / type (low nibble)
    std::uint8_t shndx = 0;       // SHN_UNDEF == 0
    bool is_defined() const { return shndx != 0; }
    bool is_global() const { return (info >> 4) == 1; } // STB_GLOBAL
    bool is_weak() const { return (info >> 4) == 2; }   // STB_WEAK
    std::uint8_t type() const { return info & 0xF; }
};

struct ElfReloc {
    std::uint64_t offset = 0;
    std::uint64_t info = 0;       // sym (high 32) / type (low 32)
    std::int64_t addend = 0;
    std::uint32_t sym() const { return static_cast<std::uint32_t>(info >> 32); }
    std::uint32_t type() const { return static_cast<std::uint32_t>(info & 0xFFFFFFFFu); }
};

struct ElfSegment {
    std::uint32_t type = 0;       // p_type: PT_LOAD == 1, PT_DYNAMIC == 2, PT_TLS == 7
    std::uint32_t flags = 0;      // PF_R=4, PF_W=2, PF_X=1
    std::uint64_t offset = 0;
    std::uint64_t vaddr = 0;
    std::uint64_t filesz = 0;
    std::uint64_t memsz = 0;
    std::uint64_t align = 0;
};

struct ElfParseResult {
    bool ok = false;
    std::string error;
    std::uint64_t entry = 0;
    std::string soname;
    std::vector<std::string> needed;              // DT_NEEDED, in order
    std::vector<ElfSegment> segments;             // all program headers
    std::vector<ElfSymbol> dynsyms;               // dynamic symbol table
    std::vector<ElfReloc> rels;                   // DT_REL (no addend in table)
    std::vector<ElfReloc> relas;                  // DT_RELA + DT_JMPREL
    std::uint64_t init = 0;                       // DT_INIT (vaddr, may be 0)
    std::uint64_t fini = 0;                       // DT_FINI
    std::uint64_t init_array = 0;                 // DT_INIT_ARRAY (vaddr, may be 0)
    std::uint64_t init_array_count = 0;           // DT_INIT_ARRAYSZ / sizeof(void*)
    std::uint64_t fini_array = 0;
    std::uint64_t fini_array_count = 0;
    std::uint64_t min_vaddr = 0;                  // lowest PT_LOAD vaddr
    std::uint64_t max_vaddr = 0;                  // highest PT_LOAD vaddr + memsz
    std::uint64_t base_vaddr = 0;                 // min_vaddr page-aligned down

    // Lookup a defined dynamic symbol by exact name; nullptr when absent.
    const ElfSymbol* find_symbol(const std::string& name) const;
};

// Parse an ELF64 little-endian x86-64 object held in memory.
// Returns ok=false with a human-readable `error` on any malformed input.
ElfParseResult parse_elf64(const std::uint8_t* data, std::size_t size);

inline ElfParseResult parse_elf64(const std::vector<std::uint8_t>& bytes) {
    return parse_elf64(bytes.data(), bytes.size());
}

} // namespace win32port
