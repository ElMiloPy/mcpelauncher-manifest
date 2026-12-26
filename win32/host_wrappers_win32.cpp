#include "host_wrappers_win32.h"
#include "elf_loader_win32.h"
#include "posix_shim_win32.h"

#include <cstdint>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <io.h>
#include <map>
#include <pthread.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <clocale>
#include <cwctype>
#include <dirent.h>
#include <semaphore.h>
#include <wctype.h>
#include <windows.h>
#include <winsock2.h>
#include <zlib.h>

extern char** environ;

namespace win32port {
namespace {

// ---- SysV wrappers over MinGW (Microsoft ABI) host functions ----
// Each wrapper is callable from guest (System V) code and forwards to
// the real host function. Signatures follow the C library.

__attribute__((sysv_abi)) void* w_malloc(std::size_t n) { return std::malloc(n); }
__attribute__((sysv_abi)) void w_free(void* p) { std::free(p); }
__attribute__((sysv_abi)) void* w_calloc(std::size_t n, std::size_t sz) { return std::calloc(n, sz); }
__attribute__((sysv_abi)) void* w_realloc(void* p, std::size_t n) { return std::realloc(p, n); }
__attribute__((sysv_abi)) void* w_memcpy(void* d, const void* s, std::size_t n) { return std::memcpy(d, s, n); }
__attribute__((sysv_abi)) void* w_memset(void* d, int c, std::size_t n) { return std::memset(d, c, n); }
__attribute__((sysv_abi)) void* w_memmove(void* d, const void* s, std::size_t n) { return std::memmove(d, s, n); }
__attribute__((sysv_abi)) int w_memcmp(const void* a, const void* b, std::size_t n) { return std::memcmp(a, b, n); }
__attribute__((sysv_abi)) void* w_memchr(const void* s, int c, std::size_t n) { return std::memchr(s, c, n); }
__attribute__((sysv_abi)) std::size_t w_strlen(const char* s) { return std::strlen(s); }
__attribute__((sysv_abi)) int w_strcmp(const char* a, const char* b) { return std::strcmp(a, b); }
__attribute__((sysv_abi)) int w_strncmp(const char* a, const char* b, std::size_t n) { return std::strncmp(a, b, n); }
__attribute__((sysv_abi)) char* w_strcpy(char* d, const char* s) { return std::strcpy(d, s); }
__attribute__((sysv_abi)) char* w_strncpy(char* d, const char* s, std::size_t n) { return std::strncpy(d, s, n); }
__attribute__((sysv_abi)) char* w_strcat(char* d, const char* s) { return std::strcat(d, s); }
__attribute__((sysv_abi)) char* w_strncat(char* d, const char* s, std::size_t n) { return std::strncat(d, s, n); }
__attribute__((sysv_abi)) char* w_strchr(const char* s, int c) { return std::strchr(s, c); }
__attribute__((sysv_abi)) char* w_strrchr(const char* s, int c) { return std::strrchr(s, c); }
__attribute__((sysv_abi)) char* w_strstr(const char* h, const char* n) { return std::strstr(h, n); }
__attribute__((sysv_abi)) char* w_strdup(const char* s) { return ::strdup(s); }
__attribute__((sysv_abi)) long w_strtol(const char* s, char** end, int base) { return std::strtol(s, end, base); }
__attribute__((sysv_abi)) unsigned long w_strtoul(const char* s, char** end, int base) { return std::strtoul(s, end, base); }
__attribute__((sysv_abi)) double w_strtod(const char* s, char** end) { return std::strtod(s, end); }
__attribute__((sysv_abi)) int w_printf(const char* fmt, ...) {
    va_list ap; va_start(ap, fmt);
    int r = std::vfprintf(stdout, fmt, ap);
    va_end(ap);
    return r;
}
__attribute__((sysv_abi)) int w_fprintf(void* f, const char* fmt, ...) {
    va_list ap; va_start(ap, fmt);
    int r = std::vfprintf(static_cast<std::FILE*>(f), fmt, ap);
    va_end(ap);
    return r;
}
__attribute__((sysv_abi)) int w_sprintf(char* buf, const char* fmt, ...) {
    va_list ap; va_start(ap, fmt);
    int r = std::vsprintf(buf, fmt, ap);
    va_end(ap);
    return r;
}
__attribute__((sysv_abi)) int w_snprintf(char* buf, std::size_t n, const char* fmt, ...) {
    va_list ap; va_start(ap, fmt);
    int r = std::vsnprintf(buf, n, fmt, ap);
    va_end(ap);
    return r;
}
__attribute__((sysv_abi)) int w_vsnprintf(char* buf, std::size_t n, const char* fmt, va_list ap) {
    return std::vsnprintf(buf, n, fmt, ap);
}
__attribute__((sysv_abi)) int w_vfprintf(void* f, const char* fmt, va_list ap) {
    return std::vfprintf(static_cast<std::FILE*>(f), fmt, ap);
}
__attribute__((sysv_abi)) void* w_fopen(const char* path, const char* mode) { return std::fopen(path, mode); }
__attribute__((sysv_abi)) int w_fclose(void* f) { return std::fclose(static_cast<std::FILE*>(f)); }
__attribute__((sysv_abi)) std::size_t w_fread(void* p, std::size_t sz, std::size_t n, void* f) {
    return std::fread(p, sz, n, static_cast<std::FILE*>(f));
}
__attribute__((sysv_abi)) std::size_t w_fwrite(const void* p, std::size_t sz, std::size_t n, void* f) {
    return std::fwrite(p, sz, n, static_cast<std::FILE*>(f));
}
__attribute__((sysv_abi)) int w_fseek(void* f, long off, int whence) { return std::fseek(static_cast<std::FILE*>(f), off, whence); }
__attribute__((sysv_abi)) long w_ftell(void* f) { return std::ftell(static_cast<std::FILE*>(f)); }
__attribute__((sysv_abi)) int w_feof(void* f) { return std::feof(static_cast<std::FILE*>(f)); }
__attribute__((sysv_abi)) int w_ferror(void* f) { return std::ferror(static_cast<std::FILE*>(f)); }
__attribute__((sysv_abi)) int w_fflush(void* f) { return std::fflush(static_cast<std::FILE*>(f)); }
__attribute__((sysv_abi)) int w_remove(const char* p) { return std::remove(p); }
__attribute__((sysv_abi)) int w_rename(const char* o, const char* n) { return std::rename(o, n); }
__attribute__((sysv_abi)) void w_abort() { std::abort(); }
__attribute__((sysv_abi)) void w_exit(int code) { std::exit(code); }
__attribute__((sysv_abi)) void w__exit(int code) { _exit(code); }
__attribute__((sysv_abi)) char* w_getenv(const char* name) { return std::getenv(name); }
__attribute__((sysv_abi)) std::time_t w_time(std::time_t* t) { return std::time(t); }
__attribute__((sysv_abi)) std::clock_t w_clock() { return std::clock(); }
__attribute__((sysv_abi)) std::tm* w_localtime(const std::time_t* t) { return std::localtime(t); }
__attribute__((sysv_abi)) std::tm* w_gmtime(const std::time_t* t) { return std::gmtime(t); }
__attribute__((sysv_abi)) std::size_t w_strftime(char* buf, std::size_t n, const char* fmt, const std::tm* tm) {
    return std::strftime(buf, n, fmt, tm);
}
__attribute__((sysv_abi)) std::time_t w_mktime(std::tm* tm) { return std::mktime(tm); }
__attribute__((sysv_abi)) int w_getpid() { return getpid(); }
__attribute__((sysv_abi)) unsigned int w_sleep(unsigned int s) { return sleep(s); }
__attribute__((sysv_abi)) int w_usleep(unsigned int usec) { return usleep(usec); }
__attribute__((sysv_abi)) int w_nanosleep(const struct timespec* req, struct timespec* rem) {
    return nanosleep(req, rem);
}
__attribute__((sysv_abi)) int w_clock_gettime(int clk, struct timespec* ts) { return clock_gettime(clk, ts); }
__attribute__((sysv_abi)) double w_sin(double x) { return std::sin(x); }
__attribute__((sysv_abi)) double w_cos(double x) { return std::cos(x); }
__attribute__((sysv_abi)) double w_tan(double x) { return std::tan(x); }
__attribute__((sysv_abi)) double w_exp(double x) { return std::exp(x); }
__attribute__((sysv_abi)) double w_log(double x) { return std::log(x); }
__attribute__((sysv_abi)) double w_pow(double a, double b) { return std::pow(a, b); }
__attribute__((sysv_abi)) double w_sqrt(double x) { return std::sqrt(x); }
__attribute__((sysv_abi)) double w_floor(double x) { return std::floor(x); }
__attribute__((sysv_abi)) double w_ceil(double x) { return std::ceil(x); }
__attribute__((sysv_abi)) double w_fabs(double x) { return std::fabs(x); }
__attribute__((sysv_abi)) int w_open(const char* p, int flags, ...) { return open(p, flags); }
__attribute__((sysv_abi)) int w_close(int fd) { return close(fd); }
__attribute__((sysv_abi)) int w_read(int fd, void* buf, unsigned int n) { return read(fd, buf, n); }
__attribute__((sysv_abi)) int w_write(int fd, const void* buf, unsigned int n) { return write(fd, buf, n); }
__attribute__((sysv_abi)) long w_lseek(int fd, long off, int whence) { return lseek(fd, off, whence); }
__attribute__((sysv_abi)) int w_access(const char* p, int mode) { return access(p, mode); }
__attribute__((sysv_abi)) int w_mkdir(const char* p) { return mkdir(p); }
__attribute__((sysv_abi)) int w_rmdir(const char* p) { return rmdir(p); }
__attribute__((sysv_abi)) int w_unlink(const char* p) { return unlink(p); }
__attribute__((sysv_abi)) int w_chmod(const char* p, int mode) { return chmod(p, mode); }
__attribute__((sysv_abi)) int w_stat(const char* p, void* buf) { return stat(p, static_cast<struct stat*>(buf)); }
__attribute__((sysv_abi)) int w_fstat(int fd, void* buf) { return fstat(fd, static_cast<struct stat*>(buf)); }
__attribute__((sysv_abi)) void* w_mmap(void* addr, std::size_t len, int prot, int flags, int fd, long off) {
    (void)fd; (void)off;
    return win32_mmap(addr, len, prot, flags);
}
__attribute__((sysv_abi)) int w_munmap(void* addr, std::size_t len) { return win32_munmap(addr, len); }
__attribute__((sysv_abi)) int w_mprotect(void* addr, std::size_t len, int prot) {
    return win32_mprotect(addr, len, prot);
}

__attribute__((sysv_abi)) int w_pthread_create(void** thread, const void* attr,
                                               void* (*start)(void*), void* arg) {
    return pthread_create(reinterpret_cast<pthread_t*>(reinterpret_cast<std::uintptr_t>(thread)), static_cast<const pthread_attr_t*>(attr),
                          static_cast<void* (*)(void*)>(start), arg);
}
__attribute__((sysv_abi)) int w_pthread_join(void* thread, void** ret) {
    return pthread_join(static_cast<pthread_t>(reinterpret_cast<std::uintptr_t>(thread)), ret);
}
__attribute__((sysv_abi)) void* w_pthread_self() { return reinterpret_cast<void*>(static_cast<std::uintptr_t>(pthread_self())); }
__attribute__((sysv_abi)) int w_sigaction(int signum, const void* act, void* oact) {
    (void)signum; (void)act; (void)oact;
    return 0;
}
__attribute__((sysv_abi)) int w_pthread_equal(void* a, void* b) {
    return pthread_equal(static_cast<pthread_t>(reinterpret_cast<std::uintptr_t>(a)), static_cast<pthread_t>(reinterpret_cast<std::uintptr_t>(b)));
}
__attribute__((sysv_abi)) int w_pthread_detach(void* t) { return pthread_detach(static_cast<pthread_t>(reinterpret_cast<std::uintptr_t>(t))); }
__attribute__((sysv_abi)) void w_pthread_exit(void* ret) { pthread_exit(ret); }
__attribute__((sysv_abi)) int w_pthread_once(void* once, void (*fn)()) {
    return pthread_once(static_cast<pthread_once_t*>(once), fn);
}
__attribute__((sysv_abi)) int w_pthread_setspecific(void* key, const void* value) {
    return pthread_setspecific(static_cast<pthread_key_t>(reinterpret_cast<std::uintptr_t>(key)), value);
}
__attribute__((sysv_abi)) void* w_pthread_getspecific(void* key) {
    return pthread_getspecific(static_cast<pthread_key_t>(reinterpret_cast<std::uintptr_t>(key)));
}
__attribute__((sysv_abi)) int w_pthread_key_create(void** key, void (*dtor)(void*)) {
    return pthread_key_create(reinterpret_cast<pthread_key_t*>(key), dtor);
}
__attribute__((sysv_abi)) int w_pthread_key_delete(void* key) {
    return pthread_key_delete(static_cast<pthread_key_t>(reinterpret_cast<std::uintptr_t>(key)));
}
__attribute__((sysv_abi)) int w_pthread_mutex_init(void* m, const void* attr) {
    return pthread_mutex_init(static_cast<pthread_mutex_t*>(m), static_cast<const pthread_mutexattr_t*>(attr));
}
__attribute__((sysv_abi)) int w_pthread_mutex_destroy(void* m) {
    return pthread_mutex_destroy(static_cast<pthread_mutex_t*>(m));
}
__attribute__((sysv_abi)) int w_pthread_mutex_lock(void* m) {
    return pthread_mutex_lock(static_cast<pthread_mutex_t*>(m));
}
__attribute__((sysv_abi)) int w_pthread_mutex_unlock(void* m) {
    return pthread_mutex_unlock(static_cast<pthread_mutex_t*>(m));
}
__attribute__((sysv_abi)) int w_pthread_mutex_trylock(void* m) {
    return pthread_mutex_trylock(static_cast<pthread_mutex_t*>(m));
}
__attribute__((sysv_abi)) int w_pthread_cond_init(void* c, const void* attr) {
    return pthread_cond_init(static_cast<pthread_cond_t*>(c), static_cast<const pthread_condattr_t*>(attr));
}
__attribute__((sysv_abi)) int w_pthread_cond_destroy(void* c) {
    return pthread_cond_destroy(static_cast<pthread_cond_t*>(c));
}
__attribute__((sysv_abi)) int w_pthread_cond_signal(void* c) {
    return pthread_cond_signal(static_cast<pthread_cond_t*>(c));
}
__attribute__((sysv_abi)) int w_pthread_cond_broadcast(void* c) {
    return pthread_cond_broadcast(static_cast<pthread_cond_t*>(c));
}
__attribute__((sysv_abi)) int w_pthread_cond_wait(void* c, void* m) {
    return pthread_cond_wait(static_cast<pthread_cond_t*>(c), static_cast<pthread_mutex_t*>(m));
}
__attribute__((sysv_abi)) int w_pthread_cond_timedwait(void* c, void* m, const struct timespec* abstime) {
    return pthread_cond_timedwait(static_cast<pthread_cond_t*>(c), static_cast<pthread_mutex_t*>(m), abstime);
}
__attribute__((sysv_abi)) int w_pthread_rwlock_init(void* l, const void* attr) {
    return pthread_rwlock_init(static_cast<pthread_rwlock_t*>(l), static_cast<const pthread_rwlockattr_t*>(attr));
}
__attribute__((sysv_abi)) int w_pthread_rwlock_destroy(void* l) {
    return pthread_rwlock_destroy(static_cast<pthread_rwlock_t*>(l));
}
__attribute__((sysv_abi)) int w_pthread_rwlock_rdlock(void* l) {
    return pthread_rwlock_rdlock(static_cast<pthread_rwlock_t*>(l));
}
__attribute__((sysv_abi)) int w_pthread_rwlock_wrlock(void* l) {
    return pthread_rwlock_wrlock(static_cast<pthread_rwlock_t*>(l));
}
__attribute__((sysv_abi)) int w_pthread_rwlock_unlock(void* l) {
    return pthread_rwlock_unlock(static_cast<pthread_rwlock_t*>(l));
}

extern "C" {
int __cxa_guard_acquire(void* guard);
void __cxa_guard_release(void* guard);
void __cxa_guard_abort(void* guard);
}
__attribute__((sysv_abi)) int w_cxa_guard_acquire(void* g) { return __cxa_guard_acquire(g); }
__attribute__((sysv_abi)) void w_cxa_guard_release(void* g) { __cxa_guard_release(g); }
__attribute__((sysv_abi)) void w_cxa_guard_abort(void* g) { __cxa_guard_abort(g); }

// zlib (built for MinGW; see scripts/build-windows-x64.sh).
__attribute__((sysv_abi)) int w_inflateInit2_(void** strm, int window_bits, const void* version, int stream_size) {
    return inflateInit2_(*reinterpret_cast<z_stream**>(strm), window_bits,
                         static_cast<const char*>(version), stream_size);
}
__attribute__((sysv_abi)) int w_inflate(void* strm, int flush) {
    return inflate(static_cast<z_stream*>(strm), flush);
}
__attribute__((sysv_abi)) int w_inflateEnd(void* strm) {
    return inflateEnd(static_cast<z_stream*>(strm));
}
__attribute__((sysv_abi)) int w_deflateInit2_(void** strm, int level, int method, int bits,
                                              int memlevel, int strategy, const void* version, int stream_size) {
    return deflateInit2_(*reinterpret_cast<z_stream**>(strm), level, method, bits, memlevel,
                         strategy, static_cast<const char*>(version), stream_size);
}
__attribute__((sysv_abi)) int w_deflate(void* strm, int flush) {
    return deflate(static_cast<z_stream*>(strm), flush);
}
__attribute__((sysv_abi)) int w_deflateEnd(void* strm) {
    return deflateEnd(static_cast<z_stream*>(strm));
}
__attribute__((sysv_abi)) unsigned long w_compressBound(unsigned long len) { return compressBound(len); }

// Second batch: math (float), stdio extras, pthread attrs, sockets,
// semaphores, fortified libc, and the C++ exception-registration
// entry points the guest calls directly.
__attribute__((sysv_abi)) float w_sinf(float x) { return std::sinf(x); }
__attribute__((sysv_abi)) float w_cosf(float x) { return std::cosf(x); }
__attribute__((sysv_abi)) float w_tanf(float x) { return std::tanf(x); }
__attribute__((sysv_abi)) float w_expf(float x) { return std::expf(x); }
__attribute__((sysv_abi)) float w_logf(float x) { return std::logf(x); }
__attribute__((sysv_abi)) float w_powf(float a, float b) { return std::powf(a, b); }
__attribute__((sysv_abi)) float w_sqrtf(float x) { return std::sqrtf(x); }
__attribute__((sysv_abi)) float w_floorf(float x) { return std::floorf(x); }
__attribute__((sysv_abi)) float w_ceilf(float x) { return std::ceilf(x); }
__attribute__((sysv_abi)) float w_fabsf(float x) { return std::fabsf(x); }
__attribute__((sysv_abi)) float w_acosf(float x) { return std::acosf(x); }
__attribute__((sysv_abi)) float w_asinf(float x) { return std::asinf(x); }
__attribute__((sysv_abi)) float w_atan2f(float y, float x) { return std::atan2f(y, x); }
__attribute__((sysv_abi)) float w_exp2f(float x) { return std::exp2f(x); }
__attribute__((sysv_abi)) float w_log10f(float x) { return std::log10f(x); }
__attribute__((sysv_abi)) float w_ldexpf(float x, int exp) { return std::ldexpf(x, exp); }
__attribute__((sysv_abi)) double w_ldexp(double x, int exp) { return std::ldexp(x, exp); }
__attribute__((sysv_abi)) double w_fmod(double x, double y) { return std::fmod(x, y); }
__attribute__((sysv_abi)) float w_fmodf(float x, float y) { return std::fmodf(x, y); }
__attribute__((sysv_abi)) int w_atoi(const char* s) { return std::atoi(s); }
__attribute__((sysv_abi)) void w_qsort(void* base, std::size_t n, std::size_t sz, int (*cmp)(const void*, const void*)) {
    std::qsort(base, n, sz, cmp);
}
__attribute__((sysv_abi)) int w_fputc(int c, void* f) { return std::fputc(c, static_cast<std::FILE*>(f)); }
__attribute__((sysv_abi)) void* w_fdopen(int fd, const char* mode) { return ::fdopen(fd, mode); }
__attribute__((sysv_abi)) int w_fileno(void* f) { return ::fileno(static_cast<std::FILE*>(f)); }
__attribute__((sysv_abi)) int w_isatty(int fd) { return _isatty(fd); }
__attribute__((sysv_abi)) int w_posix_memalign(void** memptr, std::size_t align, std::size_t size) {
    if (align < sizeof(void*)) align = sizeof(void*);
    if (align & (align - 1)) return 22; // EINVAL
    void* raw = std::malloc(size + align + sizeof(void*));
    if (!raw) return 12; // ENOMEM
    std::uintptr_t aligned = (reinterpret_cast<std::uintptr_t>(raw) + align - 1 + sizeof(void*)) &
                             ~(static_cast<std::uintptr_t>(align) - 1);
    *reinterpret_cast<void**>(aligned - sizeof(void*)) = raw;
    *memptr = reinterpret_cast<void*>(aligned);
    return 0;
}
__attribute__((sysv_abi)) long w_getpagesize() { return 4096; }
__attribute__((sysv_abi)) long w_sysconf(int name) {
    if (name == 30) return 4096; // _SC_PAGESIZE
    if (name == 48) return 1024; // _SC_NPROCESSORS_ONLN (approx)
    return 1;
}
__attribute__((sysv_abi)) unsigned long w_gettid() { return GetCurrentThreadId(); }
__attribute__((sysv_abi)) int w_pthread_attr_init(void* attr) {
    return pthread_attr_init(static_cast<pthread_attr_t*>(attr));
}
__attribute__((sysv_abi)) int w_pthread_attr_destroy(void* attr) {
    return pthread_attr_destroy(static_cast<pthread_attr_t*>(attr));
}
__attribute__((sysv_abi)) int w_pthread_attr_setstacksize(void* attr, std::size_t sz) {
    return pthread_attr_setstacksize(static_cast<pthread_attr_t*>(attr), sz);
}
__attribute__((sysv_abi)) int w_pthread_attr_setdetachstate(void* attr, int state) {
    return pthread_attr_setdetachstate(static_cast<pthread_attr_t*>(attr), state);
}
__attribute__((sysv_abi)) int w_pthread_mutexattr_init(void* attr) {
    return pthread_mutexattr_init(static_cast<pthread_mutexattr_t*>(attr));
}
__attribute__((sysv_abi)) int w_pthread_mutexattr_destroy(void* attr) {
    return pthread_mutexattr_destroy(static_cast<pthread_mutexattr_t*>(attr));
}
__attribute__((sysv_abi)) int w_pthread_mutexattr_settype(void* attr, int type) {
    return pthread_mutexattr_settype(static_cast<pthread_mutexattr_t*>(attr), type);
}
__attribute__((sysv_abi)) void* w_memcpy_chk(void* d, const void* s, std::size_t n, std::size_t dsize) {
    (void)dsize; return std::memcpy(d, s, n);
}
__attribute__((sysv_abi)) void* w_memset_chk(void* d, int c, std::size_t n, std::size_t dsize) {
    (void)dsize; return std::memset(d, c, n);
}
__attribute__((sysv_abi)) int w___assert2(const char* file, int line, const char* func, const char* expr) {
    std::fprintf(stderr, "assertion failed: %s (%s:%d)\n", expr ? expr : "?", file ? file : "?", line);
    std::abort();
    return 0;
}
__attribute__((sysv_abi)) int w___cxa_atexit(void (*fn)(void*), void* arg, void* dso) {
    (void)fn; (void)arg; (void)dso; return 0; // load-test: callbacks are not run
}
__attribute__((sysv_abi)) void w___cxa_finalize(void* dso) { (void)dso; }
__attribute__((sysv_abi)) void* w_opendir(const char* name) { return ::opendir(name); }
__attribute__((sysv_abi)) void w_closedir(void* dir) { ::closedir(static_cast<DIR*>(dir)); }
__attribute__((sysv_abi)) void* w_readdir(void* dir) { return ::readdir(static_cast<DIR*>(dir)); }
__attribute__((sysv_abi)) int w_socket(int domain, int type, int protocol) {
    static bool once = false;
    if (!once) { WSADATA wsa; WSAStartup(MAKEWORD(2, 2), &wsa); once = true; }
    return ::socket(domain, type, protocol);
}
__attribute__((sysv_abi)) int w_bind(int s, const void* addr, int len) { return ::bind(s, static_cast<const sockaddr*>(addr), len); }
__attribute__((sysv_abi)) int w_listen(int s, int backlog) { return ::listen(s, backlog); }
__attribute__((sysv_abi)) int w_accept(int s, void* addr, int* len) {
    return ::accept(s, static_cast<sockaddr*>(addr), len);
}
__attribute__((sysv_abi)) int w_connect(int s, const void* addr, int len) {
    return ::connect(s, static_cast<const sockaddr*>(addr), len);
}
__attribute__((sysv_abi)) int w_fcntl(int fd, int cmd, ...) {
    va_list ap; va_start(ap, cmd);
    int arg = va_arg(ap, int);
    va_end(ap);
    // MinGW headers have no fcntl; cover the common cases.
    if (cmd == 3) { // F_GETFL
        DWORD flags = 0;
        GetHandleInformation(reinterpret_cast<HANDLE>(_get_osfhandle(fd)), &flags);
        return (flags & FILE_FLAG_OVERLAPPED) ? 2048 : 0; // O_NONBLOCK approx
    }
    if (cmd == 6) { // F_SETFL
        SetHandleInformation(reinterpret_cast<HANDLE>(_get_osfhandle(fd)),
                             FILE_FLAG_OVERLAPPED, (arg & 2048) ? FILE_FLAG_OVERLAPPED : 0);
        return 0;
    }
    if (cmd == 0) { // F_DUPFD
        return _dup(fd);
    }
    return -1;
}

__attribute__((sysv_abi)) int w_sem_init(void* sem, int pshared, unsigned int value) {
    return sem_init(static_cast<sem_t*>(sem), pshared, value);
}
__attribute__((sysv_abi)) int w_sem_destroy(void* sem) { return sem_destroy(static_cast<sem_t*>(sem)); }
__attribute__((sysv_abi)) int w_sem_post(void* sem) { return sem_post(static_cast<sem_t*>(sem)); }
__attribute__((sysv_abi)) int w_sem_wait(void* sem) { return sem_wait(static_cast<sem_t*>(sem)); }

// C++ exception runtime (libstdc++ / libgcc). Declared weak so the
// wrappers link even if a symbol is absent from the static archive;
// the host resolves them at runtime from libstdc++-6.
extern "C" {
void* __cxa_allocate_exception(std::size_t) __attribute__((weak));
void __cxa_free_exception(void*) __attribute__((weak));
void __cxa_throw(void*, void*, void*) __attribute__((weak));
void* __cxa_begin_catch(void*) __attribute__((weak));
void __cxa_end_catch() __attribute__((weak));
void __cxa_rethrow() __attribute__((weak));
void* __cxa_get_exception_ptr(void*) __attribute__((weak));
void __cxa_thread_atexit_impl(void (*)(void*), void*, void*) __attribute__((weak));
int __gxx_personality_v0(int, unsigned long, void*, void*, void*) __attribute__((weak));
}
__attribute__((sysv_abi)) void* w_cxa_allocate_exception(std::size_t n) { return __cxa_allocate_exception(n); }
__attribute__((sysv_abi)) void w_cxa_free_exception(void* e) { __cxa_free_exception(e); }
__attribute__((sysv_abi)) void w_cxa_throw(void* ex, void* type, void* ctor) { __cxa_throw(ex, type, ctor); }
__attribute__((sysv_abi)) void* w_cxa_begin_catch(void* e) { return __cxa_begin_catch(e); }
__attribute__((sysv_abi)) void w_cxa_end_catch() { __cxa_end_catch(); }
__attribute__((sysv_abi)) void w_cxa_rethrow() { __cxa_rethrow(); }
__attribute__((sysv_abi)) void* w_cxa_get_exception_ptr(void* e) { return __cxa_get_exception_ptr(e); }
// MinGW's libstdc++ does not provide __cxa_thread_atexit_impl
// (the weak symbol is null), so implement it with a pthread_key
// destructor holding a per-thread list of callbacks.
struct ThreadAtexitEntry {
    void (*fn)(void*);
    void* arg;
    ThreadAtexitEntry* next;
};
static pthread_key_t g_thread_atexit_key;
static pthread_once_t g_thread_atexit_once = PTHREAD_ONCE_INIT;
static void thread_atexit_dtor(void* p) {
    auto* list = static_cast<ThreadAtexitEntry*>(p);
    while (list) {
        auto* next = list->next;
        list->fn(list->arg);
        delete list;
        list = next;
    }
}
static void make_thread_atexit_key() {
    pthread_key_create(&g_thread_atexit_key, thread_atexit_dtor);
}
__attribute__((sysv_abi)) void w_cxa_thread_atexit_impl(void (*fn)(void*), void* arg, void* dso) {
    (void)dso;
    pthread_once(&g_thread_atexit_once, make_thread_atexit_key);
    auto* entry = new ThreadAtexitEntry{fn, arg, static_cast<ThreadAtexitEntry*>(pthread_getspecific(g_thread_atexit_key))};
    pthread_setspecific(g_thread_atexit_key, entry);
}
__attribute__((sysv_abi)) void w_cxa_thread_atexit(void (*fn)(void*), void* arg, void* dso) {
    w_cxa_thread_atexit_impl(fn, arg, dso);
}
__attribute__((sysv_abi)) int w_gxx_personality_v0(int version, unsigned long actions, void* state,
                                                    void* context, void* this_ex) {
    return __gxx_personality_v0(version, actions, state, context, this_ex);
}

// Locale / wide-char functions: MinGW has no *_l variants; forward to
// the C-locale versions (the guest only uses the default locale).
__attribute__((sysv_abi)) int w_iswalpha_l(wint_t c, void* loc) { (void)loc; return std::iswalpha(c); }
__attribute__((sysv_abi)) int w_iswblank_l(wint_t c, void* loc) { (void)loc; return std::iswblank(c); }
__attribute__((sysv_abi)) int w_iswcntrl_l(wint_t c, void* loc) { (void)loc; return std::iswcntrl(c); }
__attribute__((sysv_abi)) int w_iswdigit_l(wint_t c, void* loc) { (void)loc; return std::iswdigit(c); }
__attribute__((sysv_abi)) int w_iswlower_l(wint_t c, void* loc) { (void)loc; return std::iswlower(c); }
__attribute__((sysv_abi)) int w_iswprint_l(wint_t c, void* loc) { (void)loc; return std::iswprint(c); }
__attribute__((sysv_abi)) int w_iswpunct_l(wint_t c, void* loc) { (void)loc; return std::iswpunct(c); }
__attribute__((sysv_abi)) int w_iswspace_l(wint_t c, void* loc) { (void)loc; return std::iswspace(c); }
__attribute__((sysv_abi)) int w_iswupper_l(wint_t c, void* loc) { (void)loc; return std::iswupper(c); }
__attribute__((sysv_abi)) int w_iswxdigit_l(wint_t c, void* loc) { (void)loc; return std::iswxdigit(c); }
__attribute__((sysv_abi)) wint_t w_btowc(int c) { return std::btowc(c); }
__attribute__((sysv_abi)) int w_wctob(wint_t c) { return std::wctob(c); }
__attribute__((sysv_abi)) int w_mbrlen(const char* s, std::size_t n, void* ps) {
    return std::mbrlen(s, n, static_cast<std::mbstate_t*>(ps));
}
__attribute__((sysv_abi)) int w_mbrtowc(wchar_t* wc, const char* s, std::size_t n, void* ps) {
    return std::mbrtowc(wc, s, n, static_cast<std::mbstate_t*>(ps));
}
__attribute__((sysv_abi)) int w_mbtowc(wchar_t* wc, const char* s, std::size_t n) {
    return std::mbtowc(wc, s, n);
}
__attribute__((sysv_abi)) int w_fputwc(wint_t c, void* f) { return std::fputwc(c, static_cast<std::FILE*>(f)); }
__attribute__((sysv_abi)) wint_t w_getwc(void* f) { return std::getwc(static_cast<std::FILE*>(f)); }
__attribute__((sysv_abi)) int w_ungetwc(wint_t c, void* f) { return std::ungetwc(c, static_cast<std::FILE*>(f)); }
__attribute__((sysv_abi)) int w_getc(void* f) { return std::getc(static_cast<std::FILE*>(f)); }
__attribute__((sysv_abi)) int w_ungetc(int c, void* f) { return std::ungetc(c, static_cast<std::FILE*>(f)); }
__attribute__((sysv_abi)) long w_fseeko(void* f, long off, int whence) {
    return ::fseeko(static_cast<std::FILE*>(f), off, whence);
}
__attribute__((sysv_abi)) long w_ftello(void* f) { return ::ftello(static_cast<std::FILE*>(f)); }
__attribute__((sysv_abi)) int w_chdir(const char* path) { return ::chdir(path); }
__attribute__((sysv_abi)) char* w_getcwd(char* buf, std::size_t size) { return ::getcwd(buf, size); }
__attribute__((sysv_abi)) int w_ftruncate(int fd, long length) { return _chsize(fd, static_cast<long>(length)); }
__attribute__((sysv_abi)) int w_truncate(const char* path, long length) { (void)path; (void)length; return 0; }
__attribute__((sysv_abi)) int w_fchmod(int fd, int mode) { (void)fd; (void)mode; return 0; }
__attribute__((sysv_abi)) int w_fchmodat(int dirfd, const char* path, int mode, int flags) {
    (void)dirfd; (void)flags; return w_chmod(path, mode);
}
__attribute__((sysv_abi)) int w_link(const char* oldp, const char* newp) { return 0; }
__attribute__((sysv_abi)) int w_symlink(const char* target, const char* linkpath) { (void)target; (void)linkpath; return -1; }
__attribute__((sysv_abi)) int w_readlink(const char* path, char* buf, std::size_t len) {
    (void)path; (void)buf; (void)len; return -1;
}
__attribute__((sysv_abi)) int w_openat(int dirfd, const char* path, int flags, ...) {
    (void)dirfd; (void)flags; return open(path, flags);
}
__attribute__((sysv_abi)) int w_unlinkat(int dirfd, const char* path, int flags) {
    (void)dirfd; (void)flags; return unlink(path);
}
__attribute__((sysv_abi)) void* w_fdopendir(int fd) { (void)fd; return nullptr; }
__attribute__((sysv_abi)) int w_ioctl(int fd, unsigned long request, ...) {
    (void)fd; (void)request; return 0;
}
__attribute__((sysv_abi)) int w_pathconf(const char* path, int name) { (void)path; (void)name; return 4096; }
__attribute__((sysv_abi)) void* w_newlocale(int mask, const char* loc, void* base) { (void)mask; (void)loc; (void)base; return nullptr; }
__attribute__((sysv_abi)) void w_freelocale(void* loc) { (void)loc; }
__attribute__((sysv_abi)) void w_android_set_abort_message(const char* msg) { (void)msg; }
__attribute__((sysv_abi)) void w_openlog(const char* ident, int option, int facility) {
    (void)ident; (void)option; (void)facility;
}
__attribute__((sysv_abi)) void w_closelog() {}
__attribute__((sysv_abi)) int w_syslog(int priority, const char* fmt, ...) { (void)priority; (void)fmt; return 0; }

// dl_iterate_phdr: walk every image the registry has loaded. The
// callback signature is int (*)(struct dl_phdr_info*, size_t).
struct DlPhdrInfo {
    void* dlpi_addr;
    void* dlpi_phdr;
    unsigned long dlpi_phnum;
    const char* dlpi_name;
    void* dlpi_phdr_addr;
};
__attribute__((sysv_abi, noinline)) int w_dl_iterate_phdr(int (*cb)(void*, std::size_t), std::size_t data) noexcept {
    for (auto* h : win32port::active_registry_handles()) {
        DlPhdrInfo info;
        info.dlpi_addr = win32port::handle_base(h);
        info.dlpi_phdr = win32port::handle_phdr_array(h);
        info.dlpi_phnum = static_cast<unsigned long>(win32port::handle_phdr_count(h));
        info.dlpi_name = "";
        info.dlpi_phdr_addr = info.dlpi_phdr;
        if (cb(&info, data) != 0) return 0;
    }
    return 0;
}

// Emulated TLS, as in the test harness: one block per control pointer.
__attribute__((sysv_abi)) void* w_emutls_get_address(void* control) {
    static std::map<void*, void*> blocks;
    auto it = blocks.find(control);
    if (it != blocks.end()) return it->second;
    void* block = std::calloc(1, 65536);
    blocks[control] = block;
    return block;
}

} // namespace

void* host_symbol(const std::string& name) {
    static const std::pair<const char*, void*> table[] = {
        {"malloc", reinterpret_cast<void*>(&w_malloc)},
        {"free", reinterpret_cast<void*>(&w_free)},
        {"calloc", reinterpret_cast<void*>(&w_calloc)},
        {"realloc", reinterpret_cast<void*>(&w_realloc)},
        {"memcpy", reinterpret_cast<void*>(&w_memcpy)},
        {"memset", reinterpret_cast<void*>(&w_memset)},
        {"memmove", reinterpret_cast<void*>(&w_memmove)},
        {"memcmp", reinterpret_cast<void*>(&w_memcmp)},
        {"memchr", reinterpret_cast<void*>(&w_memchr)},
        {"strlen", reinterpret_cast<void*>(&w_strlen)},
        {"strcmp", reinterpret_cast<void*>(&w_strcmp)},
        {"strncmp", reinterpret_cast<void*>(&w_strncmp)},
        {"strcpy", reinterpret_cast<void*>(&w_strcpy)},
        {"strncpy", reinterpret_cast<void*>(&w_strncpy)},
        {"strcat", reinterpret_cast<void*>(&w_strcat)},
        {"strncat", reinterpret_cast<void*>(&w_strncat)},
        {"strchr", reinterpret_cast<void*>(&w_strchr)},
        {"strrchr", reinterpret_cast<void*>(&w_strrchr)},
        {"strstr", reinterpret_cast<void*>(&w_strstr)},
        {"strdup", reinterpret_cast<void*>(&w_strdup)},
        {"strtol", reinterpret_cast<void*>(&w_strtol)},
        {"strtoul", reinterpret_cast<void*>(&w_strtoul)},
        {"strtod", reinterpret_cast<void*>(&w_strtod)},
        {"printf", reinterpret_cast<void*>(&w_printf)},
        {"fprintf", reinterpret_cast<void*>(&w_fprintf)},
        {"sprintf", reinterpret_cast<void*>(&w_sprintf)},
        {"snprintf", reinterpret_cast<void*>(&w_snprintf)},
        {"vsnprintf", reinterpret_cast<void*>(&w_vsnprintf)},
        {"vfprintf", reinterpret_cast<void*>(&w_vfprintf)},
        {"fopen", reinterpret_cast<void*>(&w_fopen)},
        {"fclose", reinterpret_cast<void*>(&w_fclose)},
        {"fread", reinterpret_cast<void*>(&w_fread)},
        {"fwrite", reinterpret_cast<void*>(&w_fwrite)},
        {"fseek", reinterpret_cast<void*>(&w_fseek)},
        {"ftell", reinterpret_cast<void*>(&w_ftell)},
        {"feof", reinterpret_cast<void*>(&w_feof)},
        {"ferror", reinterpret_cast<void*>(&w_ferror)},
        {"fflush", reinterpret_cast<void*>(&w_fflush)},
        {"remove", reinterpret_cast<void*>(&w_remove)},
        {"rename", reinterpret_cast<void*>(&w_rename)},
        {"abort", reinterpret_cast<void*>(&w_abort)},
        {"exit", reinterpret_cast<void*>(&w_exit)},
        {"_exit", reinterpret_cast<void*>(&w__exit)},
        {"getenv", reinterpret_cast<void*>(&w_getenv)},
        {"time", reinterpret_cast<void*>(&w_time)},
        {"clock", reinterpret_cast<void*>(&w_clock)},
        {"localtime", reinterpret_cast<void*>(&w_localtime)},
        {"gmtime", reinterpret_cast<void*>(&w_gmtime)},
        {"strftime", reinterpret_cast<void*>(&w_strftime)},
        {"mktime", reinterpret_cast<void*>(&w_mktime)},
        {"getpid", reinterpret_cast<void*>(&w_getpid)},
        {"sleep", reinterpret_cast<void*>(&w_sleep)},
        {"usleep", reinterpret_cast<void*>(&w_usleep)},
        {"nanosleep", reinterpret_cast<void*>(&w_nanosleep)},
        {"clock_gettime", reinterpret_cast<void*>(&w_clock_gettime)},
        {"sin", reinterpret_cast<void*>(&w_sin)},
        {"cos", reinterpret_cast<void*>(&w_cos)},
        {"tan", reinterpret_cast<void*>(&w_tan)},
        {"exp", reinterpret_cast<void*>(&w_exp)},
        {"log", reinterpret_cast<void*>(&w_log)},
        {"pow", reinterpret_cast<void*>(&w_pow)},
        {"sqrt", reinterpret_cast<void*>(&w_sqrt)},
        {"floor", reinterpret_cast<void*>(&w_floor)},
        {"ceil", reinterpret_cast<void*>(&w_ceil)},
        {"fabs", reinterpret_cast<void*>(&w_fabs)},
        {"open", reinterpret_cast<void*>(&w_open)},
        {"close", reinterpret_cast<void*>(&w_close)},
        {"read", reinterpret_cast<void*>(&w_read)},
        {"write", reinterpret_cast<void*>(&w_write)},
        {"lseek", reinterpret_cast<void*>(&w_lseek)},
        {"access", reinterpret_cast<void*>(&w_access)},
        {"mkdir", reinterpret_cast<void*>(&w_mkdir)},
        {"rmdir", reinterpret_cast<void*>(&w_rmdir)},
        {"unlink", reinterpret_cast<void*>(&w_unlink)},
        {"chmod", reinterpret_cast<void*>(&w_chmod)},
        {"stat", reinterpret_cast<void*>(&w_stat)},
        {"fstat", reinterpret_cast<void*>(&w_fstat)},
        {"mmap", reinterpret_cast<void*>(&w_mmap)},
        {"munmap", reinterpret_cast<void*>(&w_munmap)},
        {"mprotect", reinterpret_cast<void*>(&w_mprotect)},
        {"pthread_create", reinterpret_cast<void*>(&w_pthread_create)},
        {"pthread_join", reinterpret_cast<void*>(&w_pthread_join)},
        {"pthread_self", reinterpret_cast<void*>(&w_pthread_self)},
        {"sigaction", reinterpret_cast<void*>(&w_sigaction)},
        {"pthread_equal", reinterpret_cast<void*>(&w_pthread_equal)},
        {"pthread_detach", reinterpret_cast<void*>(&w_pthread_detach)},
        {"pthread_exit", reinterpret_cast<void*>(&w_pthread_exit)},
        {"pthread_once", reinterpret_cast<void*>(&w_pthread_once)},
        {"pthread_setspecific", reinterpret_cast<void*>(&w_pthread_setspecific)},
        {"pthread_getspecific", reinterpret_cast<void*>(&w_pthread_getspecific)},
        {"pthread_key_create", reinterpret_cast<void*>(&w_pthread_key_create)},
        {"pthread_key_delete", reinterpret_cast<void*>(&w_pthread_key_delete)},
        {"pthread_mutex_init", reinterpret_cast<void*>(&w_pthread_mutex_init)},
        {"pthread_mutex_destroy", reinterpret_cast<void*>(&w_pthread_mutex_destroy)},
        {"pthread_mutex_lock", reinterpret_cast<void*>(&w_pthread_mutex_lock)},
        {"pthread_mutex_unlock", reinterpret_cast<void*>(&w_pthread_mutex_unlock)},
        {"pthread_mutex_trylock", reinterpret_cast<void*>(&w_pthread_mutex_trylock)},
        {"pthread_cond_init", reinterpret_cast<void*>(&w_pthread_cond_init)},
        {"pthread_cond_destroy", reinterpret_cast<void*>(&w_pthread_cond_destroy)},
        {"pthread_cond_signal", reinterpret_cast<void*>(&w_pthread_cond_signal)},
        {"pthread_cond_broadcast", reinterpret_cast<void*>(&w_pthread_cond_broadcast)},
        {"pthread_cond_wait", reinterpret_cast<void*>(&w_pthread_cond_wait)},
        {"pthread_cond_timedwait", reinterpret_cast<void*>(&w_pthread_cond_timedwait)},
        {"pthread_rwlock_init", reinterpret_cast<void*>(&w_pthread_rwlock_init)},
        {"pthread_rwlock_destroy", reinterpret_cast<void*>(&w_pthread_rwlock_destroy)},
        {"pthread_rwlock_rdlock", reinterpret_cast<void*>(&w_pthread_rwlock_rdlock)},
        {"pthread_rwlock_wrlock", reinterpret_cast<void*>(&w_pthread_rwlock_wrlock)},
        {"pthread_rwlock_unlock", reinterpret_cast<void*>(&w_pthread_rwlock_unlock)},
        {"__cxa_guard_acquire", reinterpret_cast<void*>(&w_cxa_guard_acquire)},
        {"__cxa_guard_release", reinterpret_cast<void*>(&w_cxa_guard_release)},
        {"__cxa_guard_abort", reinterpret_cast<void*>(&w_cxa_guard_abort)},
        {"__emutls_get_address", reinterpret_cast<void*>(&w_emutls_get_address)},
        {"inflateInit2_", reinterpret_cast<void*>(&w_inflateInit2_)},
        {"inflate", reinterpret_cast<void*>(&w_inflate)},
        {"inflateEnd", reinterpret_cast<void*>(&w_inflateEnd)},
        {"deflateInit2_", reinterpret_cast<void*>(&w_deflateInit2_)},
        {"deflate", reinterpret_cast<void*>(&w_deflate)},
        {"deflateEnd", reinterpret_cast<void*>(&w_deflateEnd)},
        {"compressBound", reinterpret_cast<void*>(&w_compressBound)},
        {"sinf", reinterpret_cast<void*>(&w_sinf)},
        {"cosf", reinterpret_cast<void*>(&w_cosf)},
        {"tanf", reinterpret_cast<void*>(&w_tanf)},
        {"expf", reinterpret_cast<void*>(&w_expf)},
        {"logf", reinterpret_cast<void*>(&w_logf)},
        {"powf", reinterpret_cast<void*>(&w_powf)},
        {"sqrtf", reinterpret_cast<void*>(&w_sqrtf)},
        {"floorf", reinterpret_cast<void*>(&w_floorf)},
        {"ceilf", reinterpret_cast<void*>(&w_ceilf)},
        {"fabsf", reinterpret_cast<void*>(&w_fabsf)},
        {"acosf", reinterpret_cast<void*>(&w_acosf)},
        {"asinf", reinterpret_cast<void*>(&w_asinf)},
        {"atan2f", reinterpret_cast<void*>(&w_atan2f)},
        {"exp2f", reinterpret_cast<void*>(&w_exp2f)},
        {"log10f", reinterpret_cast<void*>(&w_log10f)},
        {"ldexpf", reinterpret_cast<void*>(&w_ldexpf)},
        {"ldexp", reinterpret_cast<void*>(&w_ldexp)},
        {"fmod", reinterpret_cast<void*>(&w_fmod)},
        {"fmodf", reinterpret_cast<void*>(&w_fmodf)},
        {"atoi", reinterpret_cast<void*>(&w_atoi)},
        {"qsort", reinterpret_cast<void*>(&w_qsort)},
        {"fputc", reinterpret_cast<void*>(&w_fputc)},
        {"fdopen", reinterpret_cast<void*>(&w_fdopen)},
        {"fileno", reinterpret_cast<void*>(&w_fileno)},
        {"isatty", reinterpret_cast<void*>(&w_isatty)},
        {"posix_memalign", reinterpret_cast<void*>(&w_posix_memalign)},
        {"getpagesize", reinterpret_cast<void*>(&w_getpagesize)},
        {"sysconf", reinterpret_cast<void*>(&w_sysconf)},
        {"gettid", reinterpret_cast<void*>(&w_gettid)},
        {"pthread_attr_init", reinterpret_cast<void*>(&w_pthread_attr_init)},
        {"pthread_attr_destroy", reinterpret_cast<void*>(&w_pthread_attr_destroy)},
        {"pthread_attr_setstacksize", reinterpret_cast<void*>(&w_pthread_attr_setstacksize)},
        {"pthread_attr_setdetachstate", reinterpret_cast<void*>(&w_pthread_attr_setdetachstate)},
        {"pthread_mutexattr_init", reinterpret_cast<void*>(&w_pthread_mutexattr_init)},
        {"pthread_mutexattr_destroy", reinterpret_cast<void*>(&w_pthread_mutexattr_destroy)},
        {"pthread_mutexattr_settype", reinterpret_cast<void*>(&w_pthread_mutexattr_settype)},
        {"__memcpy_chk", reinterpret_cast<void*>(&w_memcpy_chk)},
        {"__memset_chk", reinterpret_cast<void*>(&w_memset_chk)},
        {"__assert2", reinterpret_cast<void*>(&w___assert2)},
        {"__cxa_atexit", reinterpret_cast<void*>(&w___cxa_atexit)},
        {"__cxa_finalize", reinterpret_cast<void*>(&w___cxa_finalize)},
        {"opendir", reinterpret_cast<void*>(&w_opendir)},
        {"closedir", reinterpret_cast<void*>(&w_closedir)},
        {"readdir", reinterpret_cast<void*>(&w_readdir)},
        {"socket", reinterpret_cast<void*>(&w_socket)},
        {"bind", reinterpret_cast<void*>(&w_bind)},
        {"listen", reinterpret_cast<void*>(&w_listen)},
        {"accept", reinterpret_cast<void*>(&w_accept)},
        {"connect", reinterpret_cast<void*>(&w_connect)},
        {"fcntl", reinterpret_cast<void*>(&w_fcntl)},
        {"sem_init", reinterpret_cast<void*>(&w_sem_init)},
        {"sem_destroy", reinterpret_cast<void*>(&w_sem_destroy)},
        {"sem_post", reinterpret_cast<void*>(&w_sem_post)},
        {"sem_wait", reinterpret_cast<void*>(&w_sem_wait)},
        {"__cxa_allocate_exception", reinterpret_cast<void*>(&w_cxa_allocate_exception)},
        {"__cxa_free_exception", reinterpret_cast<void*>(&w_cxa_free_exception)},
        {"__cxa_throw", reinterpret_cast<void*>(&w_cxa_throw)},
        {"__cxa_begin_catch", reinterpret_cast<void*>(&w_cxa_begin_catch)},
        {"__cxa_end_catch", reinterpret_cast<void*>(&w_cxa_end_catch)},
        {"__cxa_rethrow", reinterpret_cast<void*>(&w_cxa_rethrow)},
        {"__cxa_get_exception_ptr", reinterpret_cast<void*>(&w_cxa_get_exception_ptr)},
        {"__cxa_thread_atexit_impl", reinterpret_cast<void*>(&w_cxa_thread_atexit_impl)},
        {"__cxa_thread_atexit", reinterpret_cast<void*>(&w_cxa_thread_atexit)},
        {"__gxx_personality_v0", reinterpret_cast<void*>(&w_gxx_personality_v0)},
        {"iswalpha_l", reinterpret_cast<void*>(&w_iswalpha_l)},
        {"iswblank_l", reinterpret_cast<void*>(&w_iswblank_l)},
        {"iswcntrl_l", reinterpret_cast<void*>(&w_iswcntrl_l)},
        {"iswdigit_l", reinterpret_cast<void*>(&w_iswdigit_l)},
        {"iswlower_l", reinterpret_cast<void*>(&w_iswlower_l)},
        {"iswprint_l", reinterpret_cast<void*>(&w_iswprint_l)},
        {"iswpunct_l", reinterpret_cast<void*>(&w_iswpunct_l)},
        {"iswspace_l", reinterpret_cast<void*>(&w_iswspace_l)},
        {"iswupper_l", reinterpret_cast<void*>(&w_iswupper_l)},
        {"iswxdigit_l", reinterpret_cast<void*>(&w_iswxdigit_l)},
        {"btowc", reinterpret_cast<void*>(&w_btowc)},
        {"wctob", reinterpret_cast<void*>(&w_wctob)},
        {"mbrlen", reinterpret_cast<void*>(&w_mbrlen)},
        {"mbrtowc", reinterpret_cast<void*>(&w_mbrtowc)},
        {"mbtowc", reinterpret_cast<void*>(&w_mbtowc)},
        {"fputwc", reinterpret_cast<void*>(&w_fputwc)},
        {"getwc", reinterpret_cast<void*>(&w_getwc)},
        {"ungetwc", reinterpret_cast<void*>(&w_ungetwc)},
        {"getc", reinterpret_cast<void*>(&w_getc)},
        {"ungetc", reinterpret_cast<void*>(&w_ungetc)},
        {"fseeko", reinterpret_cast<void*>(&w_fseeko)},
        {"ftello", reinterpret_cast<void*>(&w_ftello)},
        {"chdir", reinterpret_cast<void*>(&w_chdir)},
        {"getcwd", reinterpret_cast<void*>(&w_getcwd)},
        {"ftruncate", reinterpret_cast<void*>(&w_ftruncate)},
        {"truncate", reinterpret_cast<void*>(&w_truncate)},
        {"fchmod", reinterpret_cast<void*>(&w_fchmod)},
        {"fchmodat", reinterpret_cast<void*>(&w_fchmodat)},
        {"link", reinterpret_cast<void*>(&w_link)},
        {"symlink", reinterpret_cast<void*>(&w_symlink)},
        {"readlink", reinterpret_cast<void*>(&w_readlink)},
        {"openat", reinterpret_cast<void*>(&w_openat)},
        {"unlinkat", reinterpret_cast<void*>(&w_unlinkat)},
        {"fdopendir", reinterpret_cast<void*>(&w_fdopendir)},
        {"ioctl", reinterpret_cast<void*>(&w_ioctl)},
        {"pathconf", reinterpret_cast<void*>(&w_pathconf)},
        {"newlocale", reinterpret_cast<void*>(&w_newlocale)},
        {"freelocale", reinterpret_cast<void*>(&w_freelocale)},
        {"android_set_abort_message", reinterpret_cast<void*>(&w_android_set_abort_message)},
        {"openlog", reinterpret_cast<void*>(&w_openlog)},
        {"closelog", reinterpret_cast<void*>(&w_closelog)},
        {"syslog", reinterpret_cast<void*>(&w_syslog)},
        {"dl_iterate_phdr", reinterpret_cast<void*>(&w_dl_iterate_phdr)},
    };
    for (const auto& entry : table) {
        if (name == entry.first) return entry.second;
    }
    // Data symbols.
    if (name == "__sF") {
        static FILE* sF[3] = {stdin, stdout, stderr};
        return reinterpret_cast<void*>(&sF[0]);
    }
    if (name == "environ") {
        return reinterpret_cast<void*>(&environ);
    }
    if (name == "stderr") {
        static FILE* stderr_ptr = stderr;
        return reinterpret_cast<void*>(&stderr_ptr);
    }
    if (name == "stdout") {
        static FILE* stdout_ptr = stdout;
        return reinterpret_cast<void*>(&stdout_ptr);
    }
    if (name == "__errno") {
        static thread_local int errno_slot = 0;
        return reinterpret_cast<void*>(&errno_slot);
    }
    if (name == "_ctype_") {
        static unsigned char ctype_table[384] = {};
        return reinterpret_cast<void*>(&ctype_table[0]);
    }
    return nullptr;
}

} // namespace win32port
