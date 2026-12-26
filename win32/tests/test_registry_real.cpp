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
    return nullptr; // registry falls back to guest exports, then a stub
}

// Fake JNI handlers (sysv_abi: guest code calls through the tables).
static char fake_dummy_obj[64] = {1};
static void* fake_jni_table[236];
static void* fake_vm_table[8];
static void* fake_env_holder[1];
static void* fake_vm_holder[1];
__attribute__((sysv_abi)) static void* fake_ptr() { return fake_dummy_obj; }
__attribute__((sysv_abi)) static int fake_zero() { return 0; }
__attribute__((sysv_abi)) static int fake_one() { return 1; }
__attribute__((sysv_abi)) static int fake_version() { return 0x10004; }
__attribute__((sysv_abi)) static int fake_getenv(void* /*vm*/, void** penv, int /*version*/) {
    *penv = fake_env_holder;
    return 0;
}
__attribute__((sysv_abi)) static void* fake_get_javavm() { return fake_vm_holder; }

// Call JNI_OnLoad on a handle with the fake JavaVM/JNIEnv; returns
// the JNI version it reported (0 if not found).
static uintptr_t call_jni_on_load(win32port::Win32ElfHandle* handle) {
    typedef uintptr_t (*JniOnLoadFn)(void*) __attribute__((sysv_abi));
    auto fn = reinterpret_cast<JniOnLoadFn>(
        win32port::win32_elf_symbol(handle, "JNI_OnLoad"));
    if (!fn) {
        std::printf("JNI_OnLoad not found\n");
        return 0;
    }
    for (auto& e : fake_jni_table) e = reinterpret_cast<void*>(&fake_ptr);
    fake_jni_table[4] = reinterpret_cast<void*>(&fake_version);   // GetVersion
    fake_jni_table[15] = reinterpret_cast<void*>(&fake_zero);     // ExceptionOccurred
    fake_jni_table[16] = reinterpret_cast<void*>(&fake_zero);     // ExceptionDescribe
    fake_jni_table[17] = reinterpret_cast<void*>(&fake_zero);     // ExceptionClear
    fake_jni_table[18] = reinterpret_cast<void*>(&fake_zero);     // FatalError
    fake_jni_table[19] = reinterpret_cast<void*>(&fake_zero);     // PushLocalFrame
    fake_jni_table[22] = reinterpret_cast<void*>(&fake_zero);     // DeleteGlobalRef
    fake_jni_table[23] = reinterpret_cast<void*>(&fake_zero);     // DeleteLocalRef
    fake_jni_table[24] = reinterpret_cast<void*>(&fake_one);      // IsSameObject
    fake_jni_table[26] = reinterpret_cast<void*>(&fake_zero);     // EnsureLocalCapacity
    fake_jni_table[37] = reinterpret_cast<void*>(&fake_one);      // CallBooleanMethod
    fake_jni_table[38] = reinterpret_cast<void*>(&fake_one);      // CallBooleanMethodV
    fake_jni_table[39] = reinterpret_cast<void*>(&fake_one);      // CallBooleanMethodA
    fake_jni_table[215] = reinterpret_cast<void*>(&fake_zero);    // RegisterNatives
    fake_jni_table[216] = reinterpret_cast<void*>(&fake_zero);    // UnregisterNatives
    fake_jni_table[217] = reinterpret_cast<void*>(&fake_zero);    // MonitorEnter
    fake_jni_table[218] = reinterpret_cast<void*>(&fake_zero);    // MonitorExit
    fake_jni_table[219] = reinterpret_cast<void*>(&fake_get_javavm); // GetJavaVM
    fake_jni_table[164] = reinterpret_cast<void*>(&fake_zero);    // GetStringLength
    fake_jni_table[168] = reinterpret_cast<void*>(&fake_zero);    // GetStringUTFLength
    fake_jni_table[171] = reinterpret_cast<void*>(&fake_zero);    // GetArrayLength
    fake_jni_table[228] = reinterpret_cast<void*>(&fake_zero);    // ExceptionCheck
    fake_jni_table[230] = reinterpret_cast<void*>(&fake_zero);    // GetDirectBufferCapacity
    fake_jni_table[232] = reinterpret_cast<void*>(&fake_one);     // GetObjectRefType
    fake_jni_table[234] = reinterpret_cast<void*>(&fake_zero);    // IsVirtualThread
    fake_jni_table[235] = reinterpret_cast<void*>(&fake_zero);    // GetStringUTFLengthAsLong
    for (auto& e : fake_vm_table) e = reinterpret_cast<void*>(&fake_zero);
    fake_vm_table[4] = reinterpret_cast<void*>(&fake_getenv);     // AttachCurrentThread
    fake_vm_table[6] = reinterpret_cast<void*>(&fake_getenv);     // GetEnv
    fake_vm_table[7] = reinterpret_cast<void*>(&fake_getenv);     // AttachCurrentThreadAsDaemon
    fake_env_holder[0] = fake_jni_table;
    fake_vm_holder[0] = fake_vm_table;
    std::printf("calling JNI_OnLoad with fake JavaVM/JNIEnv...\n");
    uintptr_t version = fn(fake_vm_holder);
    std::printf("JNI_OnLoad returned 0x%llx (stub calls: %d)\n",
                static_cast<unsigned long long>(version), stub_call_count);
    return version;
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: test_registry_real <path-to-.so> [--call-jni-on-load] [--pairip-jni]\n");
        return 2;
    }
    bool call_jni = false, pairip_jni = false;
    for (int i = 2; i < argc; ++i) {
        if (std::string(argv[i]) == "--call-jni-on-load") call_jni = true;
        if (std::string(argv[i]) == "--pairip-jni") pairip_jni = true;
    }
    win32port::Win32ElfRegistry registry;
    std::string error;
    if (pairip_jni) {
        auto slash = std::string(argv[1]).find_last_of("\\/");
        std::string pairip_path = std::string(argv[1]).substr(0, slash + 1) + "libpairipcore.so";
        auto* pairip = registry.load(pairip_path, &host_resolver, error);
        if (!pairip) {
            std::printf("PAIRIP LOAD FAILED: %s\n", error.c_str());
            return 1;
        }
        std::printf("pairipcore JNI_OnLoad -> 0x%llx\n",
                    static_cast<unsigned long long>(call_jni_on_load(pairip)));
    }
    auto* handle = registry.load(argv[1], &host_resolver, error);
    if (!handle) {
        std::printf("LOAD FAILED: %s\n", error.c_str());
        std::printf("stub calls: %d\n", stub_call_count);
        return 1;
    }
    std::printf("LOADED %s (%zu handles)\n", argv[1], registry.handles.size());
    if (call_jni) call_jni_on_load(handle);
    registry.unload_all();
    std::printf("UNLOADED cleanly\n");
    return 0;
}
