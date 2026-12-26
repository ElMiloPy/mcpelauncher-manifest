// Exercise the linker:: API (the surface mcpelauncher-client uses)
// against a real Android library: dlopen libminecraftpe.so, resolve
// JNI_OnLoad with dlsym, check the reported base/code region, and
// walk the loaded images with dl_iterate_phdr.
#include "../linker_win32.h"

#include <cstdio>
#include <cstring>
#include <string>

static int phdr_count = 0;
static int count_phdrs(void* /*info*/, std::size_t /*size*/, void* /*data*/) {
    ++phdr_count;
    return 0;
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: test_linker_win32 <path-to-.so>\n");
        return 2;
    }
    linker::init();
    // Load PairIP first (its JNI_OnLoad unlocks libminecraftpe's
    // DT_INIT); the registry then skips it as a duplicate dependency.
    {
        std::string pairip = argv[1];
        auto slash = pairip.find_last_of("\\/");
        pairip = pairip.substr(0, slash + 1) + "libpairipcore.so";
        if (!linker::dlopen(pairip.c_str(), 0)) {
            std::printf("FAIL: dlopen(libpairipcore.so): %s\n",
                        linker::dlerror() ? linker::dlerror() : "?");
            return 1;
        }
    }
    void* handle = linker::dlopen(argv[1], 0);
    if (!handle) {
        std::printf("FAIL: dlopen: %s\n", linker::dlerror() ? linker::dlerror() : "?");
        return 1;
    }
    void* jni_on_load = linker::dlsym(handle, "JNI_OnLoad");
    if (!jni_on_load) {
        std::printf("FAIL: JNI_OnLoad not found\n");
        return 1;
    }
    std::size_t base = linker::get_library_base(handle);
    std::size_t code_base = 0, code_size = 0;
    linker::get_library_code_region(handle, code_base, code_size);
    linker::dl_iterate_phdr(&count_phdrs, nullptr);
    std::printf("OK: dlopen=%p JNI_OnLoad=%p base=0x%zx code=[0x%zx,0x%zx) images=%d\n",
                handle, jni_on_load, base, code_base, code_size, phdr_count);
    if (base != code_base || code_size == 0 || phdr_count == 0) {
        std::printf("FAIL: inconsistent base/size/image count\n");
        return 1;
    }
    std::printf("PASS\n");
    return 0;
}
