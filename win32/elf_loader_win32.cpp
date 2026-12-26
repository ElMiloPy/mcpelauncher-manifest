#include "elf_loader_win32.h"
#include "elf_parse.h"

#include <windows.h>

#include <cstdint>
#include <cstring>
#include <fstream>
#include <vector>

namespace win32port {

// No-op fallback for symbols neither the host nor any loaded guest
// library provides. Returning 0 is safe for most queries; callers
// that need a real implementation are logged as UNRESOLVED.
int host_stub() { return 0; }

namespace {

using InitFn = void (*)(int argc, char** argv, char** envp);

constexpr std::uint32_t kR_X86_64_None = 0;
constexpr std::uint32_t kR_X86_64_64 = 1;
constexpr std::uint32_t kR_X86_64_Pc32 = 2;
constexpr std::uint32_t kR_X86_64_Got32 = 3;
constexpr std::uint32_t kR_X86_64_PlcGot32 = 4;
constexpr std::uint32_t kR_X86_64_GlobDat = 6;
constexpr std::uint32_t kR_X86_64_JumpSlot = 7;
constexpr std::uint32_t kR_X86_64_Relative = 8;
constexpr std::uint32_t kR_X86_64_GotPc32 = 9;
constexpr std::uint32_t kR_X86_64_32 = 10;
constexpr std::uint32_t kR_X86_64_32S = 11;
constexpr std::uint32_t kR_X86_64_16 = 12;
constexpr std::uint32_t kR_X86_64_Pc16 = 13;
constexpr std::uint32_t kR_X86_64_8 = 14;
constexpr std::uint32_t kR_X86_64_Pc8 = 15;
constexpr std::uint32_t kR_X86_64_GotPc64 = 18;
constexpr std::uint32_t kR_X86_64_Got = 19;
constexpr std::uint32_t kR_X86_64_Pc64 = 20;
constexpr std::uint32_t kR_X86_64_GotPcRel = 21;
constexpr std::uint32_t kR_X86_64_Copy = 5;

std::uint64_t page_down(std::uint64_t v) { return v & ~static_cast<std::uint64_t>(0xFFF); }
std::uint64_t page_up(std::uint64_t v) { return (v + 0xFFF) & ~static_cast<std::uint64_t>(0xFFF); }

DWORD protect_for(std::uint32_t flags) {
    const bool r = flags & 4, w = flags & 2, x = flags & 1;
    if (x && w) return PAGE_EXECUTE_READWRITE;
    if (x) return PAGE_EXECUTE_READ;
    if (w) return PAGE_READWRITE;
    if (r) return PAGE_READONLY;
    return PAGE_NOACCESS;
}

} // namespace

struct Elf64Phdr {
    std::uint32_t p_type;
    std::uint32_t p_flags;
    std::uint64_t p_offset;
    std::uint64_t p_vaddr;
    std::uint64_t p_paddr;
    std::uint64_t p_filesz;
    std::uint64_t p_memsz;
    std::uint64_t p_align;
};

struct Win32ElfHandleImpl {
    void* base = nullptr; // load bias (address of base_vaddr)
    ElfParseResult parsed;
    std::size_t image_size = 0;
    std::vector<Elf64Phdr> phdrs; // for dl_iterate_phdr
    bool initialized = false;
};

static bool g_defer_init = false;

static void run_initializers(Win32ElfHandleImpl* handle) {
    if (handle->initialized) return;
    handle->initialized = true;
    auto* base = static_cast<std::uint8_t*>(handle->base);
    auto& parsed = handle->parsed;
    char* argv[] = {const_cast<char*>("mcpelauncher-win"), nullptr};
    char* envp[] = {nullptr};
    if (parsed.init != 0) {
        std::fprintf(stderr, "[win32-elf] calling DT_INIT at %p\n",
                     static_cast<void*>(base + (parsed.init - parsed.base_vaddr)));
        reinterpret_cast<InitFn>(base + (parsed.init - parsed.base_vaddr))(1, argv, envp);
        std::fprintf(stderr, "[win32-elf] DT_INIT returned\n");
    }
    for (std::uint64_t i = 0; i < parsed.init_array_count; ++i) {
        auto* slot = reinterpret_cast<void**>(base + (parsed.init_array - parsed.base_vaddr)) + i;
        std::fprintf(stderr, "[win32-elf] init_array[%llu] = %p\n",
                     static_cast<unsigned long long>(i), *slot);
        reinterpret_cast<InitFn>(*slot)(1, argv, envp);
    }
    std::fprintf(stderr, "[win32-elf] initializers done\n");
}

static Win32ElfRegistry* g_active_registry = nullptr;

void set_active_registry(Win32ElfRegistry* registry) {
    g_active_registry = registry;
}

std::vector<Win32ElfHandle*> active_registry_handles() {
    return g_active_registry ? g_active_registry->handles : std::vector<Win32ElfHandle*>();
}

void* handle_phdr_array(Win32ElfHandle* handle) {
    return handle ? static_cast<void*>(handle->phdrs.data()) : nullptr;
}
std::size_t handle_phdr_count(Win32ElfHandle* handle) {
    return handle ? handle->phdrs.size() : 0;
}
void* handle_base(Win32ElfHandle* handle) {
    return handle ? handle->base : nullptr;
}

Win32ElfHandle* win32_elf_load(const std::string& path, const SymbolResolver& resolver,
                               std::string& error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) { error = "cannot open file"; return nullptr; }
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)),
                                    std::istreambuf_iterator<char>());
    auto parsed = parse_elf64(bytes);
    if (!parsed.ok) { error = parsed.error; return nullptr; }
    std::fprintf(stderr, "[win32-elf] %s: parsed ok, %zu segments, %zu dynsyms, %zu relas, %zu rels\n",
                 path.c_str(), parsed.segments.size(), parsed.dynsyms.size(),
                 parsed.relas.size(), parsed.rels.size());

    const std::uint64_t span = parsed.max_vaddr - parsed.base_vaddr;
    if (span == 0 || span > 0x100000000ull) { error = "implausible load span"; return nullptr; }
    for (const auto& seg : parsed.segments) {
        if (seg.type == 7 /* PT_TLS */) {
            error = "PT_TLS not supported yet (needs a Windows TLS backend)";
            return nullptr;
        }
    }

    void* reserve = VirtualAlloc(nullptr, static_cast<SIZE_T>(span),
                                 MEM_RESERVE, PAGE_NOACCESS);
    if (!reserve) { error = "VirtualAlloc reserve failed"; return nullptr; }
    auto* handle = new Win32ElfHandleImpl();
    handle->parsed = parsed;
    handle->image_size = static_cast<std::size_t>(span);
    handle->base = reserve;
    for (const auto& seg : parsed.segments) {
        handle->phdrs.push_back(Elf64Phdr{seg.type, seg.flags, seg.offset, seg.vaddr,
                                          seg.vaddr, seg.filesz, seg.memsz, seg.align});
    }

    auto* base = static_cast<std::uint8_t*>(reserve);
    auto bias = [&]() -> std::int64_t {
        return static_cast<std::int64_t>(reinterpret_cast<std::uintptr_t>(base)) -
               static_cast<std::int64_t>(parsed.base_vaddr);
    };

    // Commit and copy each PT_LOAD, then protect per segment flags.
    bool commit_failed = false;
    for (const auto& seg : parsed.segments) {
        if (seg.type != 1 /* PT_LOAD */) continue;
        auto* dst = base + (seg.vaddr - parsed.base_vaddr);
        // VirtualAlloc requires a page-aligned address; a segment may
        // start mid-page (e.g. vaddr 0x3f00), so commit from the
        // containing page and cover the in-page offset.
        auto* commit_at = reinterpret_cast<std::uint8_t*>(
            page_down(reinterpret_cast<std::uint64_t>(dst)));
        const std::size_t commit_size =
            static_cast<std::size_t>(page_up(static_cast<std::size_t>(dst - commit_at) +
                                             static_cast<std::size_t>(seg.memsz)));
        if (VirtualAlloc(commit_at, commit_size, MEM_COMMIT, PAGE_READWRITE) == nullptr) {
            char buf[256];
            std::snprintf(buf, sizeof(buf),
                          "VirtualAlloc commit failed: vaddr=0x%llx memsz=0x%llx "
                          "dst=%p last_error=%lu",
                          static_cast<unsigned long long>(seg.vaddr),
                          static_cast<unsigned long long>(seg.memsz),
                          static_cast<void*>(dst), GetLastError());
            error = buf;
            commit_failed = true;
            break;
        }
        std::memcpy(dst, bytes.data() + seg.offset, static_cast<std::size_t>(seg.filesz));
        if (seg.memsz > seg.filesz) std::memset(dst + seg.filesz, 0, static_cast<std::size_t>(seg.memsz - seg.filesz));
    }
    if (commit_failed) {
        VirtualFree(reserve, 0, MEM_RELEASE);
        delete handle;
        return nullptr;
    }
    // Relocations. RELA and REL share the same handling except addend source.
    auto apply_one = [&](const ElfReloc& rel, bool has_addend, std::string& err) -> bool {
        auto* target = base + (rel.offset - parsed.base_vaddr);
        const auto sym = (rel.sym() < parsed.dynsyms.size()) ? &parsed.dynsyms[rel.sym()] : nullptr;
        std::uint64_t S = 0; // symbol value after bias / host resolution
        std::int64_t A = has_addend ? rel.addend : 0;
        if (sym && sym->shndx != 0) {
            S = static_cast<std::uint64_t>(bias()) + sym->value;
        } else if (sym && sym->name.empty()) {
            S = 0;
        } else if (sym && !sym->name.empty()) {
            void* host = resolver ? resolver(sym->name) : nullptr;
            if (!host && sym->is_weak()) host = nullptr; // weak undefined -> 0
            else if (!host) { err = "unresolved symbol: " + sym->name; return false; }
            S = reinterpret_cast<std::uint64_t>(host);
        }
        const std::uint64_t P = reinterpret_cast<std::uint64_t>(target);
        switch (rel.type()) {
            case kR_X86_64_None: return true;
            case kR_X86_64_Relative:
                *reinterpret_cast<std::uint64_t*>(target) =
                    static_cast<std::uint64_t>(bias()) + static_cast<std::uint64_t>(A);
                return true;
            case kR_X86_64_64:
                *reinterpret_cast<std::uint64_t*>(target) = S + static_cast<std::uint64_t>(A);
                return true;
            case kR_X86_64_Pc64:
                *reinterpret_cast<std::uint64_t*>(target) =
                    S + static_cast<std::uint64_t>(A) - P;
                return true;
            case kR_X86_64_GlobDat:
            case kR_X86_64_JumpSlot:
                *reinterpret_cast<std::uint64_t*>(target) = S;
                return true;
            case kR_X86_64_32:
                *reinterpret_cast<std::uint32_t*>(target) =
                    static_cast<std::uint32_t>(S + static_cast<std::uint64_t>(A));
                return true;
            case kR_X86_64_32S:
                *reinterpret_cast<std::int32_t*>(target) =
                    static_cast<std::int32_t>(static_cast<std::int64_t>(S) + A);
                return true;
            case kR_X86_64_Pc32:
                *reinterpret_cast<std::int32_t*>(target) =
                    static_cast<std::int32_t>(static_cast<std::int64_t>(S) + A -
                                              static_cast<std::int64_t>(P));
                return true;
            case kR_X86_64_GotPc32:
            case kR_X86_64_GotPcRel:
            case kR_X86_64_Got:
            case kR_X86_64_Got32:
            case kR_X86_64_GotPc64:
            case kR_X86_64_PlcGot32:
                // GOT slots are filled by the host's GOT preparation in a
                // full implementation; treat a present symbol as resolvable
                // and leave the slot for the GOT pass.
                err = "GOT relocation type not implemented yet (type " +
                      std::to_string(rel.type()) + ")";
                return false;
            case kR_X86_64_16:
            case kR_X86_64_8:
            case kR_X86_64_Pc16:
            case kR_X86_64_Pc8:
                err = "narrow relocation type not implemented yet";
                return false;
            case kR_X86_64_Copy:
                err = "R_X86_64_COPY needs BSS population from the defining object";
                return false;
            default:
                err = "unsupported relocation type " + std::to_string(rel.type());
                return false;
        }
    };
    for (const auto& rel : parsed.relas) {
        if (!apply_one(rel, true, error)) goto fail;
    }
    for (const auto& rel : parsed.rels) {
        // DT_REL addend lives in the word being written; read it first.
        ElfReloc with_addend = rel;
        with_addend.addend = *reinterpret_cast<std::int64_t*>(
            base + (rel.offset - parsed.base_vaddr));
        if (!apply_one(with_addend, true, error)) goto fail;
    }
    // Protect segments now that relocations are done.
    for (const auto& seg : parsed.segments) {
        if (seg.type != 1) continue;
        auto* start = base + (seg.vaddr - parsed.base_vaddr);
        auto* page_start = reinterpret_cast<std::uint8_t*>(
            page_down(reinterpret_cast<std::uint64_t>(start)));
        DWORD old = 0;
        VirtualProtect(page_start,
                       static_cast<SIZE_T>(page_up(static_cast<std::size_t>(start - page_start) +
                                                   static_cast<std::size_t>(seg.memsz))),
                       protect_for(seg.flags), &old);
    }
    std::fprintf(stderr, "[win32-elf] %s: relocations done, base=%p init=%llx init_array=%llx (%llu entries)\n",
                 path.c_str(), static_cast<void*>(base),
                 static_cast<unsigned long long>(parsed.init),
                 static_cast<unsigned long long>(parsed.init_array),
                 static_cast<unsigned long long>(parsed.init_array_count));
    if (!g_defer_init) run_initializers(handle);
    return handle;

fail:
    VirtualFree(reserve, 0, MEM_RELEASE);
    delete handle;
    return nullptr;
}

void* win32_elf_symbol(Win32ElfHandle* handle, const std::string& name) {
    if (!handle) return nullptr;
    const auto* sym = handle->parsed.find_symbol(name);
    if (!sym) return nullptr;
    return static_cast<std::uint8_t*>(handle->base) +
           (sym->value - handle->parsed.base_vaddr);
}

bool win32_elf_patch_symbol(Win32ElfHandle* handle, const std::string& name,
                            void* replacement, void** original) {
    if (!handle) return false;
    auto* base = static_cast<std::uint8_t*>(handle->base);
    bool patched = false;
    auto patch = [&](const ElfReloc& rel) {
        if (rel.sym() >= handle->parsed.dynsyms.size()) return;
        if (handle->parsed.dynsyms[rel.sym()].name != name) return;
        if (rel.type() != kR_X86_64_GlobDat && rel.type() != kR_X86_64_JumpSlot &&
            rel.type() != kR_X86_64_64) return;
        auto* slot = reinterpret_cast<void**>(base + (rel.offset - handle->parsed.base_vaddr));
        auto* page = reinterpret_cast<std::uint8_t*>(page_down(reinterpret_cast<std::uint64_t>(slot)));
        DWORD old_protect = 0;
        VirtualProtect(page, 0x1000, PAGE_READWRITE, &old_protect);
        if (!patched && original) *original = *slot;
        *slot = replacement;
        VirtualProtect(page, 0x1000, old_protect, &old_protect);
        patched = true;
    };
    for (const auto& rel : handle->parsed.relas) patch(rel);
    for (const auto& rel : handle->parsed.rels) patch(rel);
    return patched;
}

void* win32_elf_base(Win32ElfHandle* handle) { return handle ? handle->base : nullptr; }

std::size_t win32_elf_image_size(Win32ElfHandle* handle) {
    return handle ? handle->image_size : 0;
}

void win32_elf_unload(Win32ElfHandle* handle) {
    if (!handle) return;
    // DT_FINI / fini_array are intentionally not called yet: unloading
    // while host threads still reference the image would crash. Callers
    // unload only at process exit, matching the Linux launcher's usage.
    // Do not VirtualFree the mapping: Wine's VirtualFree on a
    // partially-committed reservation crashes, and the launcher never
    // unloads (it loads once and runs). Freeing the metadata only.
    delete handle;
}

namespace {
bool is_host_library(const std::string& name) {
    static const char* kHost[] = {"libc.so", "libm.so", "libdl.so", "liblog.so",
                                  "libandroid.so", "libEGL.so", "libGLESv2.so",
                                  "libz.so", "libstdc++.so", "libc++.so",
                                  // Only re-exports malloc-family functions;
                                  // the host provides those directly. Its
                                  // initializer reads raw fs: TLS and does
                                  // not run under Wine yet.
                                  "libMallocRedirect.so",
                                  // Multiplayer helper whose DT_INIT
                                  // trampoline does not run under Wine
                                  // yet; the game can load without it.
                                  "libPlayFabMultiplayer.so",
                                  // Metrics SDK whose DT_INIT is a
                                  // PairIP-obfuscated trampoline; the
                                  // game can load without it.
                                  "libmaesdk.so"};
    for (const char* h : kHost) {
        if (name == h) return true;
    }
    return false;
}
std::string parent_dir(const std::string& path) {
    auto pos = path.find_last_of("\\/");
    return pos == std::string::npos ? std::string() : path.substr(0, pos + 1);
}
bool read_file_bytes(const std::string& path, std::vector<std::uint8_t>& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}
} // namespace

void* Win32ElfRegistry::find_export(const std::string& name) const {
    for (const auto* h : handles) {
        if (void* p = win32_elf_symbol(const_cast<Win32ElfHandle*>(h), name)) return p;
    }
    return nullptr;
}

Win32ElfHandle* Win32ElfRegistry::load(const std::string& path,
                                       const SymbolResolver& host_resolver,
                                       std::string& error) {
    set_active_registry(this);
    bool outermost = !g_defer_init;
    if (outermost) g_defer_init = true; // defer initializers for the whole tree
    // Avoid loading the same file twice (libpairipcore.so is a
    // dependency of several libraries).
    for (std::size_t i = 0; i < loaded_paths.size(); ++i) {
        if (loaded_paths[i] == path) return handles[i];
    }
    std::vector<std::uint8_t> bytes;
    if (!read_file_bytes(path, bytes)) {
        error = "cannot open file";
        return nullptr;
    }
    auto parsed = parse_elf64(bytes);
    if (!parsed.ok) {
        error = parsed.error;
        return nullptr;
    }
    // Load dependencies first, in DT_NEEDED order.
    for (const auto& dep : parsed.needed) {
        if (is_host_library(dep)) continue;
        std::string dep_path = parent_dir(path) + dep;
        if (!load(dep_path, host_resolver, error)) {
            return nullptr;
        }
    }
    SymbolResolver chained = [&](const std::string& name) -> void* {
        // Host symbols first: a guest library may export a libc-ish
        // name (e.g. libc++_shared's __emutls_get_address) whose
        // implementation needs TLS setup the host provides instead.
        // Then already-loaded guest exports, then a no-op stub.
        if (host_resolver) {
            if (void* p = host_resolver(name)) return p;
        }
        if (void* p = find_export(name)) return p;
        std::fprintf(stderr, "UNRESOLVED %s -> stub\n", name.c_str());
        return reinterpret_cast<void*>(&win32port::host_stub);
    };
    Win32ElfHandle* handle = win32_elf_load(path, chained, error);
    if (!handle) {
        if (outermost) g_defer_init = false;
        return nullptr;
    }
    handles.push_back(handle);
    loaded_paths.push_back(path);
    if (outermost) {
        // All images are mapped now; run initializers in dependency
        // order (handles are in load order). This is what lets
        // libpairipcore find and decrypt libminecraftpe via
        // dl_iterate_phdr.
        g_defer_init = false;
        for (auto* h : handles) {
            run_initializers(static_cast<Win32ElfHandleImpl*>(h));
        }
    }
    return handle;
}

void Win32ElfRegistry::unload_all() {
    // Reverse order so dependents are unloaded before their
    // dependencies (still process-exit only; see win32_elf_unload).
    for (auto it = handles.rbegin(); it != handles.rend(); ++it) {
        win32_elf_unload(*it);
    }
    handles.clear();
    loaded_paths.clear();
}

} // namespace win32port
