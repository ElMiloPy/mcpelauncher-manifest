# Windows-port compatibility library.
#
# When included from the top-level build, `win32-compat` provides:
#   * elf_parse (all platforms; the parser is platform-independent)
#   * elf_loader_win32 + posix_shim_win32 (Windows only)
# This file is also a standalone project so the parser test can be built
# and run on the Linux build host without the rest of the launcher:
#   cmake -S win32 -B /tmp/win32-tests -DWIN32_PORT_TESTS=ON
#   cmake --build /tmp/win32-tests && /tmp/win32-tests/test_elf_parse
cmake_minimum_required(VERSION 3.13)
project(win32-compat LANGUAGES C CXX)

add_library(win32-compat STATIC elf_parse.cpp)
target_include_directories(win32-compat PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

if(WIN32)
    target_sources(win32-compat PRIVATE elf_loader_win32.cpp posix_shim_win32.cpp host_wrappers_win32.cpp linker_win32.cpp)
    # sysv_abi wrappers that call guest callbacks otherwise generate
    # SEH/LSDA info MinGW's assembler rejects, and at -O3 the
    # sysv_abi -> MS-ABI forwarding miscompiles (pairipcore's first
    # initializer faults); pin this file to -O1.
    set_source_files_properties(host_wrappers_win32.cpp elf_loader_win32.cpp linker_win32.cpp posix_shim_win32.cpp elf_parse.cpp PROPERTIES
        COMPILE_OPTIONS "-fno-exceptions;-O1")
    target_link_libraries(win32-compat PRIVATE kernel32 ws2_32)
    # zlib built for MinGW (scripts/build-zlib-mingw.sh); guest libraries
    # import inflate/deflate from libz.so.
    if(DEFINED MINGW_ZLIB_ROOT AND EXISTS "${MINGW_ZLIB_ROOT}/lib/libz.a")
        set(_zlib_root "${MINGW_ZLIB_ROOT}")
    elseif(DEFINED ENV{MINGW_ZLIB_ROOT} AND EXISTS "$ENV{MINGW_ZLIB_ROOT}/lib/libz.a")
        set(_zlib_root "$ENV{MINGW_ZLIB_ROOT}")
    endif()
    if(DEFINED _zlib_root)
        target_include_directories(win32-compat PRIVATE "${_zlib_root}/include")
        target_link_libraries(win32-compat PRIVATE "${_zlib_root}/lib/libz.a")
    endif()
endif()

option(WIN32_PORT_TESTS "Build the ELF parser host test" OFF)
if(WIN32_PORT_TESTS)
    add_executable(test_elf_parse tests/test_elf_parse.cpp)
    target_link_libraries(test_elf_parse PRIVATE win32-compat)
    if(WIN32)
        add_executable(test_win32_loader tests/test_win32_loader.cpp)
        # winpthread must come after the objects; link it as a library
        # item (not a link option) so CMake orders it correctly.
        target_link_libraries(test_win32_loader PRIVATE win32-compat
            -Wl,-Bstatic winpthread -Wl,-Bdynamic)
        add_executable(test_registry_real tests/test_registry_real.cpp)
        target_link_libraries(test_registry_real PRIVATE win32-compat
            -Wl,-Bstatic winpthread -Wl,-Bdynamic)
        # libminecraftpe's JNI_OnLoad uses a multi-MB stack frame.
        target_link_options(test_registry_real PRIVATE -Wl,--stack,67108864)
        add_executable(test_linker_win32 tests/test_linker_win32.cpp)
        target_link_libraries(test_linker_win32 PRIVATE win32-compat
            -Wl,-Bstatic winpthread -Wl,-Bdynamic)
        target_link_options(test_linker_win32 PRIVATE -Wl,--stack,67108864)
    endif()
endif()
