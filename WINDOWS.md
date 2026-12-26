# Windows port

This branch (`windows-port`) is a work in progress to run the Android
version of Minecraft: Bedrock Edition on Windows, in the same way the
upstream launcher does on Linux and macOS.

## Licence / what this is and is not

Like the upstream launcher, this is **unofficial**. It runs the Android
`libminecraftpe.so` from an APK that the user supplies (downloaded with
their own Microsoft / Xbox account and their own purchase), authenticates
with that account, and does not include any game files, APKs, or
downloaders. It is not a way to play without owning the game; on Windows
it reuses the Android build of the game instead of requiring a separate
Windows Bedrock purchase.

## What works (verified)

Cross-compiled from Linux with MinGW-w64 (POSIX threads) — no sudo
required, see `scripts/setup-mingw.sh`:

```sh
scripts/setup-mingw.sh
scripts/build-windows-x64.sh
```

That builds the `WINDOWS_PORT_STAGE=host-libs` stage:

- `win32-compat` — the new Windows ELF loader (below), plus
  `win32_mmap`/`win32_mprotect` shims.
- SDL3 built for Windows, and `game-window` with the SDL3 backend
  (`GAMEWINDOW_SYSTEM=SDL3` by default on Windows).
- `logger`, `base64`, `file-util`, `properties-parser`, `arg-parser`,
  `axml-parser`, `mcpelauncher-apkinfo` (with `_WIN32` fixes for
  `localtime_s`, `GetModuleFileName`, `%USERPROFILE%`/`%LOCALAPPDATA%`,
  `mkdir`, and `;`-separated PATH).

The ELF parser in `win32/elf_parse.cpp` is platform-independent and is
host-tested on Linux (`scripts/test-win32-host.sh`): it correctly parses
`/lib/x86_64-linux-gnu/libc.so.6` (3162 dynamic symbols), a freshly
compiled test `.so`, and rejects non-ELF input.

## Architecture

- **Graphics**: SDL3 window + ANGLE (`libEGL.dll`/`libGLESv2.dll` from
  `mcpelauncher-win-bin/lib/`). The client's fake EGL layer already
  forwards to the `GameWindow` abstraction, so no EGLUT/GLFW port is
  needed.
- **Audio**: SDL3 audio (`USE_SDL3_AUDIO`, the default).
- **Login**: CLI/browser Xbox Live flow (`XAL_WEBVIEW_USE_CLI`), no Qt
  WebEngine on Windows.
- **ELF loading**: `win32/elf_loader_win32.cpp` maps an ELF64 x86-64
  shared object with `VirtualAlloc`/`VirtualProtect`, applies RELA/REL
  relocations (RELATIVE, GLOB_DAT, JUMP_SLOT, 64, 32, 32S, PC32, PC64)
  against a host-supplied symbol resolver, and runs `DT_INIT` /
  `DT_INIT_ARRAY`. This replaces `mcpelauncher-linker`, which is
  Android's Bionic linker and is Linux-only.

## Verified under Wine (Proton-GE 11-20)

The Win32 ELF loader is not just cross-compiled: it loads the real
1.26.71.1 libraries from the Flatpak install and runs them.

- `test_registry_real` loads `libminecraftpe.so` (all 5 handles:
  `libpairipcore`, `libfmod`, `libc++_shared`, `libHttpClient.Android`,
  `libminecraftpe`) and runs every initializer. `libpairipcore`'s
  `JNI_OnLoad` (called first, with the fake `JavaVM`/`JNIEnv` tables in
  the test) initializes PairIP, which unlocks `libminecraftpe`'s
  `DT_INIT` (`ExecuteProgram`); the game's own `JNI_OnLoad` then
  returns `0x10004` (`JNI_VERSION_1_4`). `test_linker_win32` exercises
  the same load through the `linker::` API (`win32/linker_win32.cpp`).
- Host symbols are `sysv_abi` wrappers over MinGW functions
  (`win32/host_wrappers_win32.cpp`); raw MinGW addresses crash guest
  code. Resolver order matters: real host symbols first, then guest
  exports, then a no-op stub (guest libraries export e.g.
  `__emutls_get_address` / `__cxa_thread_atexit` whose implementations
  need TLS setup the host provides).
- Debug builds are fully verified. Release builds fault in
  `libfmod`'s first initializer (an optimization-sensitive bug in the
  host code, still open); `win32-compat` sources are pinned to `-O1`
  as a partial workaround. Use `-DCMAKE_BUILD_TYPE=Debug` for the
  win32 tests until that is fixed.

## What does not work yet (blockers)

The full client does **not** build or run on Windows. Configuring
without `-DWINDOWS_PORT_STAGE=host-libs` warns about this instead of
silently succeeding. Remaining work, in order:

1. **libc-shim Win32 backend.** `libminecraftpe.so` is linked against
   Android bionic libc. `libc-shim` currently forwards to Linux/glibc
   syscalls; a Win32 backend (file I/O, threads/futexes, sockets,
   `epoll` → IOCP or polling, signals, `mmap` semantics) is required
   before the game can run. `win32/posix_shim_win32.cpp` only covers
   `mmap`/`mprotect`/`munmap` for host code.
2. **Loader integration.** The Win32 loader needs DT_NEEDED dependency
   loading in order, GOT (`GOTPCREL`/`GOT`) and `COPY` relocations,
   `DT_TLS`, and the host symbol table (the `libc-shim` / fake-JNI
   symbols the client currently injects via the Bionic linker).
3. **Daemon / IPC.** `msa-daemon-client` and `simple-ipc` use Unix
   sockets; Windows needs named pipes (or a loopback TCP transport).
4. **Client `main.cpp` / patches.** Several patches and the crash
   handler assume Linux paths (`/proc/self/exe`, `/proc/<pid>/cmdline`),
   `dlopen` of host libraries, and Linux-specific syscalls. These need
   `_WIN32` branches and Windows testing.
5. **Windows testing.** This work was cross-compiled only; there is no
   Windows machine or Wine in the build environment, so no runtime
   verification of the game, audio, or login has been possible yet.

## Building on Windows (native, once the full port lands)

Configure with the normal MinGW-w64 or MSVC toolchain and the same
options as above (`-DWINDOWS_PORT_STAGE=host-libs` until the blockers
are resolved). The Qt UI lives in the separate `mcpelauncher-ui-manifest`
repository and is not part of this one.
