# MinGW-w64 (POSIX threads) cross toolchain for building mcpelauncher for
# Windows x86_64 from Linux. No sudo is required: scripts/setup-mingw.sh
# downloads the Debian mingw packages and extracts them into ./mingw-root.
#
# Usage:
#   cmake -S . -B build-win64 -DCMAKE_TOOLCHAIN_FILE=cmake/windows-toolchain.cmake \
#         -DWINDOWS_PORT_STAGE=host-libs
#
# On a Windows host with MSVC, do not use this file; configure normally and
# pass -DWINDOWS_PORT_STAGE=... (see WINDOWS.md).
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

if(DEFINED ENV{MINGW_ROOT} AND EXISTS "$ENV{MINGW_ROOT}/usr/bin/x86_64-w64-mingw32-g++-posix")
    set(MINGW_ROOT "$ENV{MINGW_ROOT}")
    set(MINGW_BIN "${MINGW_ROOT}/usr/bin")
elseif(EXISTS "${CMAKE_SOURCE_DIR}/mingw-root/usr/bin/x86_64-w64-mingw32-g++-posix")
    set(MINGW_ROOT "${CMAKE_SOURCE_DIR}/mingw-root")
    set(MINGW_BIN "${MINGW_ROOT}/usr/bin")
else()
    set(MINGW_BIN "/usr/bin")
endif()

set(CMAKE_C_COMPILER   "${MINGW_BIN}/x86_64-w64-mingw32-gcc-posix")
set(CMAKE_CXX_COMPILER "${MINGW_BIN}/x86_64-w64-mingw32-g++-posix")
set(CMAKE_RC_COMPILER  "${MINGW_BIN}/x86_64-w64-mingw32-windres")
set(CMAKE_AR           "${MINGW_BIN}/x86_64-w64-mingw32-ar")
set(CMAKE_RANLIB       "${MINGW_BIN}/x86_64-w64-mingw32-ranlib")
set(CMAKE_STRIP        "${MINGW_BIN}/x86_64-w64-mingw32-strip")

# The POSIX variant provides pthread, which the host code already uses.
set(CMAKE_EXE_LINKER_FLAGS_INIT "-static-libgcc -static-libstdc++")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "-static-libgcc -static-libstdc++")

# Only look for libraries/headers in the Windows sysroot.
set(CMAKE_FIND_ROOT_PATH "${MINGW_ROOT}/usr/x86_64-w64-mingw32")
if(DEFINED ENV{OPENSSL_ROOT_DIR})
    list(APPEND CMAKE_FIND_ROOT_PATH "$ENV{OPENSSL_ROOT_DIR}")
endif()
if(DEFINED OPENSSL_ROOT_DIR)
    list(APPEND CMAKE_FIND_ROOT_PATH "${OPENSSL_ROOT_DIR}")
endif()
if(DEFINED ENV{MINGW_ZLIB_ROOT})
    list(APPEND CMAKE_FIND_ROOT_PATH "$ENV{MINGW_ZLIB_ROOT}")
endif()
if(DEFINED ZLIB_ROOT)
    list(APPEND CMAKE_FIND_ROOT_PATH "${ZLIB_ROOT}")
endif()
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
