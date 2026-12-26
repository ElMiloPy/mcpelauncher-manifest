// Load a real Android library (from the Flatpak version directory)
// through Win32ElfRegistry, resolving undefined symbols against a
// host-function table and logging what is missing.
// Usage: test_registry_real <path-to-.so> [--call-jni-on-load]
#include "../elf_loader_win32.h"
#include "../host_wrappers_win32.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

// Host functions are taken by address from headers. MinGW-w64 has no
// dlfcn.h, so this table is how the real launcher will resolve the
// libc.so / libm.so set; see win32/host_symbols_win32.h (next step).
#include <cmath>
#include <ctime>
#include <io.h>
#include <pthread.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <windows.h>

extern "C" {
int __cxa_guard_acquire(void* guard);
void __cxa_guard_release(void* guard);
void __cxa_guard_abort(void* guard);
int __cxa_atexit(void (*)(void*), void*, void* obj);
void __cxa_finalize(void* dtor);
}

static std::set<std::string> unresolved;
static int stub_call_count = 0;

static int host_stub() {
    ++stub_call_count;
    return 0;
}

// Emulated TLS: __emutls_get_address(control) must return a real,
// writable block for the caller's __thread storage. Allocate one
// 64 KiB block per control pointer (leaked; this is a load test).
static void* emutls_get_address(void* control) {
    static std::map<void*, void*> blocks;
    auto it = blocks.find(control);
    if (it != blocks.end()) return it->second;
    void* block = std::calloc(1, 65536);
    blocks[control] = block;
    return block;
}

static void* host_resolver(const std::string& name) {
    if (void* p = win32port::host_symbol(name)) return p;
    if (name == "__android_log_print" || name == "__android_log_write" ||
        name == "__android_log_vprint" || name == "__android_log_assert") {
        return reinterpret_cast<void*>(&host_stub);
    }
    if (unresolved.insert(name).second) {
        std::printf("UNRESOLVED %s -> stub\n", name.c_str());
    }
    return reinterpret_cast<void*>(&host_stub);
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: test_registry_real <path-to-.so> [--call-jni-on-load]\n");
        return 2;
    }
    bool call_jni = argc > 2 && std::string(argv[2]) == "--call-jni-on-load";
    win32port::Win32ElfRegistry registry;
    std::string error;
    auto* handle = registry.load(argv[1], &host_resolver, error);
    if (!handle) {
        std::printf("LOAD FAILED: %s\n", error.c_str());
        std::printf("unresolved: %zu, stub calls: %d\n", unresolved.size(), stub_call_count);
        return 1;
    }
    std::printf("LOADED %s (%zu handles, %zu unresolved symbols)\n", argv[1],
                registry.handles.size(), unresolved.size());
    for (const auto& n : unresolved) std::printf("  missing: %s\n", n.c_str());
    if (call_jni) {
        typedef uintptr_t (*JniOnLoadFn)(void*) __attribute__((sysv_abi));
        auto fn = reinterpret_cast<JniOnLoadFn>(
            win32port::win32_elf_symbol(handle, "JNI_OnLoad"));
        if (!fn) {
            std::printf("JNI_OnLoad not found\n");
            return 1;
        }
        std::printf("calling JNI_OnLoad with null JNIEnv (expected to fail "
                    "until fake-JNI is wired up)...\n");
        uintptr_t version = fn(nullptr);
        std::printf("JNI_OnLoad returned 0x%llx (stub calls: %d)\n",
                    static_cast<unsigned long long>(version), stub_call_count);
    }
    registry.unload_all();
    std::printf("UNLOADED cleanly\n");
    return 0;
}
