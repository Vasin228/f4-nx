/*
 * MSVC CRT ABI exports for fo4-nx (p030).
 *
 * Compiled three ways:
 *   - aarch64-pc-windows-msvc COFF (full-game lld-link-18 dry-run shim)
 *   - aarch64-none-elf devkitA64 (real Switch ELF link)
 *   - host clang (unit tests)
 *
 * Every export is a thin forwarder to the portable fo4_* implementation in
 * fo4_crt_bridge.c (or a real primitive, e.g. __atomic builtins for the
 * Interlocked family). No libc headers are used so the COFF target compiles
 * without an MSVC/UCRT SDK.
 */
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

#include "fo4_crt_bridge.h"

/* Provided by libc on Switch (newlib) and on host tests; plain externs keep the
   COFF target free of system headers. */
extern void* calloc(size_t count, size_t size);
extern char* strtok_r(char* str, const char* delim, char** saveptr);

/* MSVC thread-safe static-init epoch and TLS index (referenced by inlined code). */
int32_t  _Init_thread_epoch = 0;
uint32_t _tls_index = 0;

/* ---- string.h family ---- */
int _stricmp(const char* a, const char* b) { return fo4_stricmp(a, b); }
int _strnicmp(const char* a, const char* b, size_t n) { return fo4_strnicmp(a, b, n); }
char* _strdup(const char* s) { return fo4_strdup(s); }
int memcpy_s(void* dst, size_t dst_sz, const void* src, size_t count) { return fo4_memcpy_s(dst, dst_sz, src, count); }
int memmove_s(void* dst, size_t dst_sz, const void* src, size_t count) { return fo4_memmove_s(dst, dst_sz, src, count); }
int strcpy_s(char* dst, size_t dst_sz, const char* src) { return fo4_strcpy_s(dst, dst_sz, src); }
int strncpy_s(char* dst, size_t dst_sz, const char* src, size_t count) { return fo4_strncpy_s(dst, dst_sz, src, count); }
int strcat_s(char* dst, size_t dst_sz, const char* src) { return fo4_strcat_s(dst, dst_sz, src); }
int strerror_s(char* buf, size_t buf_sz, int errnum) { return fo4_strerror_s(buf, buf_sz, errnum); }
char* strtok_s(char* str, const char* delim, char** context) { return strtok_r(str, delim, context); }

/* ---- stdio.h family ---- */
int _vsnprintf_s(char* buf, size_t buf_sz, size_t count, const char* fmt, va_list ap) { return fo4_vsnprintf_s(buf, buf_sz, count, fmt, ap); }
int _snprintf_s(char* buf, size_t buf_sz, size_t count, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int r = fo4_vsnprintf_s(buf, buf_sz, count, fmt, ap);
    va_end(ap);
    return r;
}
int sprintf_s(char* buf, size_t buf_sz, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int r = fo4_vsprintf_s(buf, buf_sz, fmt, ap);
    va_end(ap);
    return r;
}
#if defined(_WIN32)
int sprintf(char* buf, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int r = fo4_vsnprintf_s(buf, 4096u, (size_t)-1, fmt, ap);
    va_end(ap);
    return r;
}
#endif
int vsprintf_s(char* buf, size_t buf_sz, const char* fmt, va_list ap) { return fo4_vsprintf_s(buf, buf_sz, fmt, ap); }

/* ---- time.h family ---- */
int64_t _time64(int64_t* out_time) { return fo4_time64(out_time); }
void _ftime64(void* out_timeb) { fo4_ftime64(out_timeb); }
void* _gmtime64(const int64_t* timer) { return fo4_gmtime64(timer); }
uint64_t _Xtime_get_ticks(void) { return fo4_xtime_get_ticks(); }

/* ---- stdlib / wchar / errno family ---- */
uint64_t _strtoui64(const char* str, char** endptr, int base) { return fo4_strtoui64(str, endptr, base); }
int _wcsicoll(const uint16_t* a, const uint16_t* b) { return fo4_wcsicoll(a, b); }
int _wcsnicmp(const uint16_t* a, const uint16_t* b, size_t n) { return fo4_wcsnicmp(a, b, n); }
int _wstat64(const uint16_t* path, void* out_stat) { return fo4_wstat64(path, out_stat); }
int _access(const char* path, int mode) { return fo4_access(path, mode); }
void* _calloc_crt(size_t count, size_t size) { return fo4_calloc_crt(count, size); }
int _configthreadlocale(int mode) { return fo4_configthreadlocale(mode); }
int* _errno(void) { return fo4_errno(); }

/* ---- MSVC stdio lock table ---- */
void _lock(int index) { fo4_crt_lock(index); }
void _unlock(int index) { fo4_crt_unlock(index); }

/* ---- float classification ---- */
int _finite(double x) { return fo4_finite(x); }
int _isnan(double x) { return fo4_isnan(x); }

/* ---- MSVC compiler intrinsics (real __atomic implementations) ----
 * Switch build (gcc, no builtins): real definitions under the MSVC names with
 * 32-bit int32_t (LP64 `long` would touch 8 bytes). COFF build: fo4_* names
 * + /alternatename rules from dry_run_full_link.py. Host Linux: skipped.
 */
#if defined(__SWITCH__)
void _mm_prefetch(const char* p, int hint) { (void)hint; __builtin_prefetch(p); }
int32_t _InterlockedIncrement(int32_t volatile* value) { return __atomic_add_fetch(value, 1, __ATOMIC_SEQ_CST); }
int32_t _InterlockedDecrement(int32_t volatile* value) { return __atomic_sub_fetch(value, 1, __ATOMIC_SEQ_CST); }
int32_t _InterlockedExchange(int32_t volatile* target, int32_t value) { return __atomic_exchange_n(target, value, __ATOMIC_SEQ_CST); }
int32_t _InterlockedExchangeAdd(int32_t volatile* target, int32_t value) { return __atomic_fetch_add(target, value, __ATOMIC_SEQ_CST); }
int32_t _InterlockedCompareExchange(int32_t volatile* dest, int32_t exchange, int32_t comparand) {
    int32_t expected = comparand;
    (void)__atomic_compare_exchange_n(dest, &expected, exchange, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    return expected;
}
#elif defined(_WIN32)
/* clang/MSVC treat the Interlocked names and _mm_prefetch as compiler builtins on the
   Windows target, which forbids defining them as C functions. Export real fo4_*
   implementations instead; tools/dry_run_full_link.py adds /alternatename rules
   mapping the builtin symbol names to these. */
void fo4_mm_prefetch(const char* p, int hint) { (void)hint; __builtin_prefetch(p); }
int32_t fo4_interlocked_increment(int32_t volatile* value) { return __atomic_add_fetch(value, 1, __ATOMIC_SEQ_CST); }
int32_t fo4_interlocked_decrement(int32_t volatile* value) { return __atomic_sub_fetch(value, 1, __ATOMIC_SEQ_CST); }
int32_t fo4_interlocked_exchange(int32_t volatile* target, int32_t value) { return __atomic_exchange_n(target, value, __ATOMIC_SEQ_CST); }
int32_t fo4_interlocked_exchange_add(int32_t volatile* target, int32_t value) { return __atomic_fetch_add(target, value, __ATOMIC_SEQ_CST); }
int32_t fo4_interlocked_compare_exchange(int32_t volatile* dest, int32_t exchange, int32_t comparand) {
    int32_t expected = comparand;
    (void)__atomic_compare_exchange_n(dest, &expected, exchange, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    return expected;
}
#endif

/* ---- MSVC fail-fast handlers & AArch64 CRT primitives ---- */
void _wassert(const uint16_t* expr, const uint16_t* file, uint32_t line) { fo4_wassert(expr, file, line); }
void _purecall(void) { fo4_purecall(); }
void _CxxThrowException(void* obj, void* info) { fo4_throw_exception(obj, info); }
void __std_terminate(void) { __builtin_trap(); }

/* Real hardware virtual counter read on AArch64 (19.2 MHz on Nintendo Switch). */
uint64_t fo4_rdtsc(void) {
#if defined(__aarch64__)
    uint64_t v = 0;
    __asm__ __volatile__("mrs %0, cntvct_el0" : "=r"(v));
    return v;
#else
    return fo4_xtime_get_ticks();
#endif
}
#if defined(__SWITCH__)
uint64_t __rdtsc(void) { return fo4_rdtsc(); }
void __chkstk(void) { /* Switch libnx uses mapped stacks, no Windows guard-page probe. */ }
#endif
