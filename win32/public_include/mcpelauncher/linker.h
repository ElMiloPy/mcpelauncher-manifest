// Windows replacement for mcpelauncher-linker's public header.
// The Bionic linker is Linux-only; on Windows the `linker::` API is
// backed by win32/linker_win32.cpp (Win32ElfRegistry).
#pragma once

#include "linker_win32.h"

struct android_dlextinfo {
    unsigned long flags;
    void* mcpelauncher_hooks;
};

struct mcpelauncher_hook_t {
    const char* name;
    void* value;
};

#define ANDROID_DLEXT_MCPELAUNCHER_HOOKS 0x40000000
