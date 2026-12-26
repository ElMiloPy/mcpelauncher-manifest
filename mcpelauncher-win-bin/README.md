# mcpelauncher-win-bin

Windows natives for the port (the Windows equivalent of
`mcpelauncher-linux-bin` / `mcpelauncher-mac-bin`).

No prebuilt binaries are shipped here yet. The expected layout is:

```
lib/
  libEGL.dll        # ANGLE
  libGLESv2.dll     # ANGLE
  Vulkan-1.dll      # ANGLE (when using the Vulkan backend)
```

Fetch ANGLE's prebuilt `libEGL.dll` / `libGLESv2.dll` from Chromium's
ANGLE releases and place them in `lib/`. SDL3 is built from the vendored
`sdl3` submodule; the game window uses the SDL3 backend
(`GAMEWINDOW_SYSTEM=SDL3`) and the client's fake EGL layer forwards to
the SDL3 OpenGL-ES context, exactly as on the Linux SDL3 path.

The Android `libminecraftpe.so`, `libfmod.so`, etc. are *not* part of
this repository: they come from the Minecraft: Bedrock Edition APK the
user supplies (see `WINDOWS.md`).
