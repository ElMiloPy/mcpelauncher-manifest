// Host symbol resolution for guest (Android) ELF libraries on Windows.
//
// Guest code uses the System V x86-64 ABI (rdi, rsi, ...); MinGW host
// code uses the Microsoft ABI (rcx, rdx, ...). Raw MinGW function
// addresses therefore crash when called from guest code. Every host
// function handed to the guest must be a System V wrapper: a function
// marked __attribute__((sysv_abi)) that forwards to the real host
// function (GCC then calls it with the Microsoft ABI).
//
// host_symbol() returns a wrapper address for names in the libc /
// libm / pthread / C++-ABI set, a real data pointer for data symbols
// (__sF, environ, stderr, stdout, _ctype_), and nullptr for names the
// host does not provide (the caller decides how to fail).
#pragma once

#include <string>

namespace win32port {
void* host_symbol(const std::string& name);
} // namespace win32port
