# Zword inventory: Flatpak 1.26.71.1 (x86_64)

Source: `~/.var/app/io.mrarm.mcpelauncher/data/mcpelauncher/versions/1.26.71.1/lib/x86_64/`
(versions already downloaded by the Flatpak launcher; `trialMode=false`).
Analysed with Zword (MCP, store `~/.zword-store`). No licence or key
files were read — only the `.so` files themselves.

## Libraries (binary_id = Zword store ID)

| Library | Size | Zword binary_id |
|---|---|---|
| libminecraftpe.so | 414,404,392 | `0923d561f40349a32ee35538f1170231d039b8da6543ff68f6e31c0062554e8c` |
| libc++_shared.so | 1,229,808 | `2e855857f80819737d25a663109fedf816a5e996a85423166806014a06593256` |
| libfmod.so | 1,616,200 | `ea7da8e1f17e786383df5752bfbc545b3bf55bfab91230c49f3553c7bc2d625e` |
| libHttpClient.Android.so | 313,216 | `4102d88ca19dc5b8d74a62305e3b91ae4d10ee44671821234684b7c798eb40ab` |
| libmaesdk.so | 6,817,984 | `88b85f18ccda10368f292d892a575650798ba70ba7b31e34d03f3270516eee06` |
| libMallocRedirect.so | 125,824 | `550e4adfa3e8c98dc21feee8a5c1e1f88309aa67096f62b21c21a11e664ca2d3` |
| libMediaDecoders_Android.so | 2,492,488 | `29da6f80a726eeb9191422c85e0aef7be2c306aeed3c5d4a455b0bf17b86bdf9` |
| libpairipcore.so | 607,808 | `37f01d9c7862e63eb526512417c7933b657656b3ae73478ae42323b9851cfa3d` |
| libPlayFabMultiplayer.so | 4,590,464 | `37f60ddfdbabfb4d0ac02a59be849c7db8e390d7829c41034333e63c8279c5be` |
| libconscrypt_jni.so | 2,501,432 | `4fd4f097abd0e896ca6286008bb2bb6610d54261960c535166099cb89029ade1` |

## libminecraftpe.so layout

- ELF64 x86-64, 7 segments, entry `null` (shared object).
- `JNI_OnLoad` at `0x811ba60` (symbol table). Decompiled by Zword:
  logs via `__android_log_print`, calls `pthread_self()`, installs a
  `sigaction(15)` handler, uses `__cxa_guard_acquire/release`, then
  loads `com/mojang/minecraftpe/MainActivity` through the JNIEnv and
  returns `0x10004` (JNI_VERSION_1_4). Nothing here is Windows-specific:
  the host must provide `__android_log_print`, `pthread_*`,
  `sigaction`, `__cxa_guard_*`, and the fake-JNI class loader.
- Function index is `partial`/`bounded` (the file is 414 MB; Zword's
  default index bounds were hit). Use `budget_ms` up to 600000 for
  decompiles of individual functions.

## DT_NEEDED (load order)

`libminecraftpe.so` needs, in order: `libpairipcore.so`,
`libMallocRedirect.so`, `libGLESv2.so`, `libPlayFabMultiplayer.so`,
`libEGL.so`, `libfmod.so`, `liblog.so`, `libHttpClient.Android.so`,
`libmaesdk.so`, `libdl.so`, `libandroid.so`, `libc++_shared.so`,
`libm.so`, `libc.so`.

Host-provided (not ELF-loaded on Windows): `libc.so`, `libm.so`,
`libdl.so`, `liblog.so`, `libandroid.so`, `libEGL.so`, `libGLESv2.so`
(ANGLE). Everything else is a file in the version directory and must be
ELF-loaded first, in DT_NEEDED order.

## Relocations and TLS — good news for the Win32 loader

Across **all ten** libraries (checked with `readelf -r`/`-l`):

- **No `PT_TLS`** in any library (thread-locals use `__emutls_*`).
- **No `R_X86_64_GOTPCREL`, `R_X86_64_PC32`, or `R_X86_64_COPY`** anywhere.
- Only `R_X86_64_RELATIVE`, `R_X86_64_64`, `R_X86_64_JUMP_SLOT`,
  `R_X86_64_GLOB_DAT` (libminecraftpe: 717,804 / 83,911 / 47,766 /
  9,096). The Win32 loader in `win32/elf_loader_win32.cpp` already
  implements exactly these four.

## Imports (Zword `read_symbols`, view=imports)

1,152 unique undefined symbols across all ten libraries
(libminecraftpe alone: 1,024). Categories (libminecraftpe):

- `pthread_*` (48): create/join, mutex, rwlock, cond, key/specific,
  once, sigmask — MinGW-w64's POSIX variant provides these natively.
- `__cxa_*` (16) and `_ZNSt6__ndk1…` (hundreds): C++ ABI + Android
  libc++ — must come from the ELF-loaded `libc++_shared.so`, **not**
  from MinGW's libstdc++ (different `__ndk1` ABI).
- Socket/network (26): `socket`, `bind`, `connect`, `epoll_*`, `poll`,
  `select`, `getaddrinfo`, … — Winsock / IOCP-or-polling backend.
- File I/O (33): `open`/`read`/`write`/`mmap`/`mprotect`/`munmap`,
  `opendir`/`readdir`, `stat`, `mkdir`/`rmdir`, … — Win32 via
  `CreateFile`/`VirtualAlloc` (see `win32/posix_shim_win32.cpp`).
- `__android_log_*` (4), `ALooper_pollOnce`, `ANativeWindow_*` —
  provided by the client's fake-JNI layer, as on Linux.
- `gl*` (98): OpenGL ES — ANGLE `libGLESv2.dll`.

## Consequence for the port

The Win32 ELF loader needs, in order: (1) recursive DT_NEEDED loading
with a host-symbol table built from already-loaded ELF exports, and
(2) a resolver that falls back to MinGW libc/pthread for the
`libc.so`/`libm.so` set. No GOT, TLS, or COPY handling is required for
1.26.71.1. Those are the next two commits.
