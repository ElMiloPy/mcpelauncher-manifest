#include "elf_parse.h"

#include <cstring>
#include <algorithm>

namespace win32port {
namespace {

constexpr std::uint32_t kPTLoad = 1;
constexpr std::uint32_t kPTDynamic = 2;
constexpr std::uint32_t kPTGnuRelro = 0x6474e550u;

// Bounds-checked little-endian readers. All offsets are file offsets.
struct Reader {
    const std::uint8_t* data;
    std::size_t size;

    bool u8(std::size_t off, std::uint8_t& v) const {
        if (off + 1 > size) return false;
        v = data[off];
        return true;
    }
    bool u16(std::size_t off, std::uint16_t& v) const {
        if (off + 2 > size) return false;
        v = static_cast<std::uint16_t>(data[off] | (data[off + 1] << 8));
        return true;
    }
    bool u32(std::size_t off, std::uint32_t& v) const {
        if (off + 4 > size) return false;
        v = static_cast<std::uint32_t>(data[off]) |
            (static_cast<std::uint32_t>(data[off + 1]) << 8) |
            (static_cast<std::uint32_t>(data[off + 2]) << 16) |
            (static_cast<std::uint32_t>(data[off + 3]) << 24);
        return true;
    }
    bool u64(std::size_t off, std::uint64_t& v) const {
        if (off + 8 > size) return false;
        v = 0;
        for (int i = 0; i < 8; ++i)
            v |= static_cast<std::uint64_t>(data[off + i]) << (8 * i);
        return true;
    }
    bool i64(std::size_t off, std::int64_t& v) const {
        std::uint64_t u = 0;
        if (!u64(off, u)) return false;
        v = static_cast<std::int64_t>(u);
        return true;
    }
    bool str(std::size_t off, std::string& out) const {
        if (off > size) return false;
        std::size_t end = off;
        while (end < size && data[end] != 0) ++end;
        if (end >= size) return false; // unterminated
        out.assign(reinterpret_cast<const char*>(data + off), end - off);
        return true;
    }
};

std::uint64_t align_down(std::uint64_t v, std::uint64_t a) {
    return a ? (v & ~(a - 1)) : v;
}

} // namespace

const ElfSymbol* ElfParseResult::find_symbol(const std::string& name) const {
    for (const auto& s : dynsyms) {
        if (s.is_defined() && s.name == name) return &s;
    }
    return nullptr;
}

ElfParseResult parse_elf64(const std::uint8_t* data, std::size_t size) {
    ElfParseResult r;
    auto fail = [&](const char* msg) { r.ok = false; r.error = msg; return r; };
    if (!data || size < 64) return fail("buffer too small for an ELF header");

    Reader rd{data, size};
    std::uint8_t cls = 0, enc = 0, ident[16] = {};
    if (!std::memcmp(data, "\x7f""ELF", 4)) {
    } else {
        return fail("not an ELF file (bad magic)");
    }
    (void)rd.u8(4, cls);
    (void)rd.u8(5, enc);
    (void)ident;
    if (cls != 2) return fail("not ELF64 (only 64-bit objects are supported)");
    if (enc != 1) return fail("not little-endian");

    std::uint16_t type = 0, machine = 0, phentsize = 0, shentsize = 0;
    std::uint16_t phnum = 0, shnum = 0, shstrndx = 0;
    std::uint64_t entry = 0, phoff = 0, shoff = 0;
    if (!rd.u16(16, type) || !rd.u16(18, machine) || !rd.u64(24, entry) ||
        !rd.u64(32, phoff) || !rd.u64(40, shoff) || !rd.u16(54, phentsize) ||
        !rd.u16(56, phnum) || !rd.u16(58, shentsize) || !rd.u16(60, shnum) ||
        !rd.u16(62, shstrndx)) {
        return fail("truncated ELF header");
    }
    if (machine != 62) return fail("not x86-64 (e_machine != EM_X86_64)");
    if (type != 3 && type != 2) return fail("not a shared object or executable");
    if (phentsize != 56) return fail("unexpected program header size");
    r.entry = entry;

    // Program headers.
    for (std::uint16_t i = 0; i < phnum; ++i) {
        std::size_t off = static_cast<std::size_t>(phoff) + i * 56;
        ElfSegment seg;
        if (!rd.u32(off, seg.type) || !rd.u32(off + 4, seg.flags) ||
            !rd.u64(off + 8, seg.offset) || !rd.u64(off + 16, seg.vaddr) ||
            !rd.u64(off + 32, seg.filesz) || !rd.u64(off + 40, seg.memsz) ||
            !rd.u64(off + 48, seg.align)) {
            return fail("truncated program header");
        }
        if (seg.filesz > seg.memsz) return fail("segment filesz > memsz");
        if (seg.offset + seg.filesz > size) return fail("segment extends past EOF");
        r.segments.push_back(seg);
        if (seg.type == kPTLoad) {
            if (i == 0 || seg.vaddr < r.min_vaddr) r.min_vaddr = seg.vaddr;
            r.max_vaddr = std::max(r.max_vaddr, seg.vaddr + seg.memsz);
        }
    }
    if (r.segments.empty()) return fail("no program headers");
    if (r.max_vaddr == 0) return fail("no PT_LOAD segments");
    r.base_vaddr = align_down(r.min_vaddr, 0x1000);

    // Dynamic segment: walk DT_* entries, then resolve the tables below.
    std::uint64_t dynstr_vaddr = 0, dynsym_vaddr = 0, syment = 24;
    std::uint64_t rel_vaddr = 0, rel_sz = 0, rela_vaddr = 0, rela_sz = 0;
    std::uint64_t jmprel_vaddr = 0, jmprel_sz = 0, plt_rel = 0;
    bool found_dynamic = false;

    auto vaddr_to_offset = [&](std::uint64_t vaddr, std::uint64_t& off) -> bool {
        for (const auto& seg : r.segments) {
            if (seg.type != kPTLoad) continue;
            if (vaddr >= seg.vaddr && vaddr - seg.vaddr < seg.filesz) {
                off = seg.offset + (vaddr - seg.vaddr);
                return true;
            }
        }
        return false;
    };

    for (const auto& seg : r.segments) {
        if (seg.type != kPTDynamic) continue;
        found_dynamic = true;
        for (std::uint64_t o = seg.offset; o + 16 <= seg.offset + seg.filesz; o += 16) {
            std::int64_t tag = 0;
            std::uint64_t val = 0;
            if (!rd.i64(o, tag) || !rd.u64(o + 8, val)) break;
            switch (tag) {
                case 1: break; // DT_NEEDED: resolved in the second pass below
                case 14: break; // DT_SONAME: resolved in the second pass below
                case 6: dynsym_vaddr = val; break; // DT_SYMTAB
                case 5: dynstr_vaddr = val; break;  // DT_STRTAB
                case 11: syment = val ? val : 24; break; // DT_SYMENT
                case 17: rel_vaddr = val; break;    // DT_REL
                case 18: rel_sz = val; break;       // DT_RELSZ
                case 7: rela_vaddr = val; break;    // DT_RELA
                case 8: rela_sz = val; break;       // DT_RELASZ
                case 23: jmprel_vaddr = val; break; // DT_JMPREL
                case 2: jmprel_sz = val; break;     // DT_PLTRELSZ
                case 20: plt_rel = val; break;      // DT_PLTREL (DT_RELA==7)
                case 12: r.init = val; break;       // DT_INIT
                case 13: r.fini = val; break;       // DT_FINI
                case 25: r.init_array = val; break; // DT_INIT_ARRAY
                case 27: r.init_array_count = val / sizeof(void*); break; // DT_INIT_ARRAYSZ
                case 26: r.fini_array = val; break; // DT_FINI_ARRAY
                case 28: r.fini_array_count = val / sizeof(void*); break; // DT_FINI_ARRAYSZ
                case 0: goto dynamic_done;          // DT_NULL
                default: break;
            }
        }
    dynamic_done:;
    }
    if (!found_dynamic) return fail("no PT_DYNAMIC segment");

    // Second pass over the dynamic segment: resolve string-valued tags now
    // that dynstr is known.
    std::vector<std::uint64_t> needed_offsets;
    std::uint64_t soname_offset = 0;
    bool have_soname = false;
    for (const auto& seg : r.segments) {
        if (seg.type != kPTDynamic) continue;
        for (std::uint64_t o = seg.offset; o + 16 <= seg.offset + seg.filesz; o += 16) {
            std::int64_t tag = 0;
            std::uint64_t val = 0;
            if (!rd.i64(o, tag) || !rd.u64(o + 8, val)) break;
            if (tag == 1) needed_offsets.push_back(val);
            if (tag == 14) { soname_offset = val; have_soname = true; }
            if (tag == 0) break;
        }
    }
    std::uint64_t dynstr_off = 0;
    if (!vaddr_to_offset(dynstr_vaddr, dynstr_off)) return fail("DT_STRTAB not in a load segment");
    auto dynstr_at = [&](std::uint64_t idx, std::string& out) -> bool {
        return rd.str(static_cast<std::size_t>(dynstr_off + idx), out);
    };
    for (auto idx : needed_offsets) {
        std::string s;
        if (dynstr_at(idx, s)) r.needed.push_back(s);
    }
    if (have_soname && dynstr_at(soname_offset, r.soname)) {
        // resolved
    }

    // Dynamic symbols: bound the table with its SHT_DYNSYM section header
    // when present (the table is followed by other sections, so scanning
    // until EOF would read garbage as symbols).
    if (dynsym_vaddr != 0 && syment >= 24) {
        std::uint64_t sym_off = 0, sym_count = 0;
        bool have_section = false;
        if (shoff != 0 && shentsize == 64 && shnum > 0) {
            for (std::uint16_t i = 0; i < shnum; ++i) {
                std::size_t so = static_cast<std::size_t>(shoff) + i * 64;
                std::uint32_t sh_type = 0;
                std::uint64_t sh_offset = 0, sh_size = 0;
                if (!rd.u32(so + 4, sh_type) || !rd.u64(so + 24, sh_offset) ||
                    !rd.u64(so + 32, sh_size)) break;
                if (sh_type == 11 /* SHT_DYNSYM */) {
                    sym_off = sh_offset;
                    sym_count = sh_size / syment;
                    have_section = true;
                    break;
                }
            }
        }
        if (!have_section && !vaddr_to_offset(dynsym_vaddr, sym_off)) {
            return fail("DT_SYMTAB not in a load segment");
        }
        if (!have_section) {
            // No section headers: accept at most 1M entries and stop at the
            // first entry whose name runs past the string table.
            sym_count = 1000000;
        }
        for (std::uint64_t idx = 0; idx < sym_count; ++idx) {
            std::size_t o = static_cast<std::size_t>(sym_off) + idx * syment;
            if (o + 24 > size) break;
            std::uint32_t name_idx = 0;
            std::uint64_t value = 0, sz = 0;
            std::uint8_t info = 0, other = 0;
            std::uint16_t shndx = 0;
            if (!rd.u32(o, name_idx) || !rd.u8(o + 4, info) || !rd.u8(o + 5, other) ||
                !rd.u16(o + 6, shndx) || !rd.u64(o + 8, value) || !rd.u64(o + 16, sz)) {
                break;
            }
            (void)other;
            ElfSymbol sym;
            sym.value = value;
            sym.size = sz;
            sym.info = info;
            sym.shndx = shndx;
            if (name_idx != 0 && !dynstr_at(name_idx, sym.name)) {
                if (have_section) sym.name.clear();
                else break;
            }
            r.dynsyms.push_back(sym);
        }
    }

    auto read_relas = [&](std::uint64_t vaddr, std::uint64_t sz, std::vector<ElfReloc>& out) -> bool {
        if (sz == 0) return true;
        std::uint64_t off = 0;
        if (!vaddr_to_offset(vaddr, off)) return false;
        for (std::uint64_t o = off; o + 24 <= off + sz && o + 24 <= size; o += 24) {
            ElfReloc rel;
            std::int64_t addend = 0;
            if (!rd.u64(o, rel.offset) || !rd.u64(o + 8, rel.info) || !rd.i64(o + 16, addend)) return false;
            rel.addend = addend;
            out.push_back(rel);
        }
        return true;
    };
    auto read_rels = [&](std::uint64_t vaddr, std::uint64_t sz, std::vector<ElfReloc>& out) -> bool {
        if (sz == 0) return true;
        std::uint64_t off = 0;
        if (!vaddr_to_offset(vaddr, off)) return false;
        for (std::uint64_t o = off; o + 16 <= off + sz && o + 16 <= size; o += 16) {
            ElfReloc rel;
            if (!rd.u64(o, rel.offset) || !rd.u64(o + 8, rel.info)) return false;
            rel.addend = 0;
            out.push_back(rel);
        }
        return true;
    };
    if (!read_relas(rela_vaddr, rela_sz, r.relas)) return fail("bad DT_RELA table");
    if (!read_rels(rel_vaddr, rel_sz, r.rels)) return fail("bad DT_REL table");
    if (jmprel_vaddr != 0 && jmprel_sz != 0) {
        if (plt_rel == 7) {
            if (!read_relas(jmprel_vaddr, jmprel_sz, r.relas)) return fail("bad DT_JMPREL table");
        } else {
            if (!read_rels(jmprel_vaddr, jmprel_sz, r.rels)) return fail("bad DT_JMPREL table");
        }
    }

    r.ok = true;
    return r;
}

} // namespace win32port
