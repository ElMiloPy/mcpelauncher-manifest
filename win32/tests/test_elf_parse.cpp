// Host test for the platform-independent ELF parser.
// Usage: test_elf_parse [path]  (default: a system libc.so.6, if present)
// Exits 0 only if the file parses as ELF64 x86-64 with program headers,
// dynamic symbols and relocations. Run on Linux or Windows.
#include "../elf_parse.h"

#include <cstdio>
#include <fstream>
#include <vector>

int main(int argc, char** argv) {
    const char* path = argc > 1 ? argv[1] : "/lib/x86_64-linux-gnu/libc.so.6";
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        std::fprintf(stderr, "SKIP: cannot open %s\n", path);
        return 2;
    }
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)),
                                    std::istreambuf_iterator<char>());
    auto r = win32port::parse_elf64(bytes);
    if (!r.ok) {
        std::fprintf(stderr, "FAIL: %s: %s\n", path, r.error.c_str());
        return 1;
    }
    std::printf("OK %s: segments=%zu dynsyms=%zu relas=%zu rels=%zu needed=%zu entry=0x%llx\n",
                path, r.segments.size(), r.dynsyms.size(), r.relas.size(),
                r.rels.size(), r.needed.size(),
                static_cast<unsigned long long>(r.entry));
    if (r.segments.empty() || r.dynsyms.empty() || (r.relas.empty() && r.rels.empty())) {
        std::fprintf(stderr, "FAIL: expected segments, dynsyms and relocations\n");
        return 1;
    }
    return 0;
}
