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
#if defined(_WIN32)
/* Self-contained C string/memory primitives for COFF PE (avoids trapping
 * memcpy/strlen/etc. in boot_stubs.obj across 1,000+ compiled game objs). */
void* memcpy(void* dst, const void* src, size_t n) {
    uint8_t* d = (uint8_t*)dst;
    const uint8_t* s = (const uint8_t*)src;
    for (size_t i = 0u; i < n; ++i) d[i] = s[i];
    return dst;
}
void* memmove(void* dst, const void* src, size_t n) {
    uint8_t* d = (uint8_t*)dst;
    const uint8_t* s = (const uint8_t*)src;
    if (d < s) {
        for (size_t i = 0u; i < n; ++i) d[i] = s[i];
    } else if (d > s) {
        for (size_t i = n; i > 0u; --i) d[i - 1u] = s[i - 1u];
    }
    return dst;
}
void* memset(void* dst, int c, size_t n) {
    uint8_t* d = (uint8_t*)dst;
    uint8_t v = (uint8_t)c;
    for (size_t i = 0u; i < n; ++i) d[i] = v;
    return dst;
}
int memcmp(const void* a, const void* b, size_t n) {
    const uint8_t* x = (const uint8_t*)a;
    const uint8_t* y = (const uint8_t*)b;
    for (size_t i = 0u; i < n; ++i) {
        if (x[i] != y[i]) return (int)x[i] - (int)y[i];
    }
    return 0;
}
size_t strlen(const char* s) {
    if (!s) return 0u;
    size_t n = 0u;
    while (s[n]) ++n;
    return n;
}
size_t strnlen(const char* s, size_t maxlen) {
    if (!s) return 0u;
    size_t n = 0u;
    while (n < maxlen && s[n]) ++n;
    return n;
}
int strcmp(const char* a, const char* b) {
    if (!a) return b ? -1 : 0;
    if (!b) return 1;
    while (*a && (*a == *b)) { ++a; ++b; }
    return (int)(uint8_t)*a - (int)(uint8_t)*b;
}
int strncmp(const char* a, const char* b, size_t n) {
    for (size_t i = 0u; i < n; ++i) {
        uint8_t ca = a ? (uint8_t)a[i] : 0u;
        uint8_t cb = b ? (uint8_t)b[i] : 0u;
        if (ca != cb) return (int)ca - (int)cb;
        if (ca == 0u) break;
    }
    return 0;
}
char* strchr(const char* s, int c) {
    if (!s) return NULL;
    char ch = (char)c;
    for (; *s; ++s) {
        if (*s == ch) return (char*)s;
    }
    return (ch == '\0') ? (char*)s : NULL;
}
char* strrchr(const char* s, int c) {
    if (!s) return NULL;
    char ch = (char)c;
    const char* last = NULL;
    for (; *s; ++s) {
        if (*s == ch) last = s;
    }
    return (ch == '\0') ? (char*)s : (char*)last;
}
char* strcpy(char* dst, const char* src) {
    if (!dst || !src) return dst;
    size_t i = 0u;
    while ((dst[i] = src[i]) != '\0') ++i;
    return dst;
}
char* strncpy(char* dst, const char* src, size_t n) {
    if (!dst || !src) return dst;
    size_t i = 0u;
    for (; i < n && src[i]; ++i) dst[i] = src[i];
    for (; i < n; ++i) dst[i] = '\0';
    return dst;
}
char* strcat(char* dst, const char* src) {
    if (!dst || !src) return dst;
    size_t d = strlen(dst);
    size_t i = 0u;
    while ((dst[d + i] = src[i]) != '\0') ++i;
    return dst;
}
int strcasecmp(const char* a, const char* b) { return fo4_stricmp(a, b); }
int strncasecmp(const char* a, const char* b, size_t n) { return fo4_strnicmp(a, b, n); }
int tolower(int c) {
    return (c >= 'A' && c <= 'Z') ? (c + ('a' - 'A')) : c;
}
char* strtok_r(char* str, const char* delim, char** saveptr) {
    if (!delim || !saveptr) return NULL;
    char* s = str ? str : *saveptr;
    if (!s) return NULL;
    while (*s && strchr(delim, *s)) ++s;
    if (*s == '\0') { *saveptr = NULL; return NULL; }
    char* tok = s;
    while (*s && !strchr(delim, *s)) ++s;
    if (*s) { *s = '\0'; *saveptr = s + 1; }
    else { *saveptr = NULL; }
    return tok;
}
/* Self-contained fixed-capacity __dllonexit table for the COFF boot slice. */
#define FO4_MAX_ONEXIT 256u
typedef int (*fo4_onexit_fn)(void);
static fo4_onexit_fn g_fo4_onexit_tbl[FO4_MAX_ONEXIT];
static size_t g_fo4_onexit_count = 0u;
fo4_onexit_fn __dllonexit(fo4_onexit_fn func, fo4_onexit_fn** pbegin, fo4_onexit_fn** pend) {
    if (!func || g_fo4_onexit_count >= FO4_MAX_ONEXIT) return NULL;
    g_fo4_onexit_tbl[g_fo4_onexit_count++] = func;
    if (pbegin) *pbegin = g_fo4_onexit_tbl;
    if (pend) *pend = g_fo4_onexit_tbl + g_fo4_onexit_count;
    return func;
}
/* Minimal self-contained MSVC-ARM64 variadic formatter (avoids crossing the
 * Windows ARM64 flat-char* va_list <-> GCC AAPCS64 struct va_list boundary). */
static int fo4_coff_format(char* buf, size_t buf_sz, const char* fmt, va_list ap) {
    if (!buf || buf_sz == 0u || !fmt) return -1;
    size_t pos = 0u;
    for (const char* p = fmt; *p && pos + 1u < buf_sz; ++p) {
        if (*p != '%') {
            buf[pos++] = *p;
            continue;
        }
        ++p;
        if (*p == '%') { buf[pos++] = '%'; continue; }
        /* Skip optional width/length modifiers (e.g. %256s, %lld, %08x) */
        while (*p == '-' || *p == '+' || *p == ' ' || *p == '#' || (*p >= '0' && *p <= '9')) ++p;
        int is_long = 0;
        while (*p == 'l' || *p == 'h' || *p == 'z' || *p == 'I') { if (*p == 'l') is_long++; ++p; }
        if (!*p) break;
        if (*p == 's') {
            const char* s = va_arg(ap, const char*);
            if (!s) s = "(null)";
            while (*s && pos + 1u < buf_sz) buf[pos++] = *s++;
        } else if (*p == 'c') {
            int c = va_arg(ap, int);
            buf[pos++] = (char)c;
        } else if (*p == 'd' || *p == 'i') {
            int64_t v = (is_long >= 2) ? va_arg(ap, int64_t) : (int64_t)va_arg(ap, int32_t);
            char tmp[32]; size_t ti = 0u;
            uint64_t uv = (v < 0) ? (uint64_t)(-(v + 1)) + 1u : (uint64_t)v;
            if (v < 0 && pos + 1u < buf_sz) buf[pos++] = '-';
            do { tmp[ti++] = (char)('0' + (uv % 10u)); uv /= 10u; } while (uv && ti < sizeof(tmp));
            while (ti > 0u && pos + 1u < buf_sz) buf[pos++] = tmp[--ti];
        } else if (*p == 'u' || *p == 'x' || *p == 'X' || *p == 'p') {
            uint64_t uv = (*p == 'p' || is_long >= 2) ? (uint64_t)va_arg(ap, uintptr_t) : (uint64_t)va_arg(ap, uint32_t);
            uint32_t base = (*p == 'u') ? 10u : 16u;
            const char* digs = (*p == 'X') ? "0123456789ABCDEF" : "0123456789abcdef";
            if (*p == 'p' && pos + 2u < buf_sz) { buf[pos++] = '0'; buf[pos++] = 'x'; }
            char tmp[32]; size_t ti = 0u;
            do { tmp[ti++] = digs[uv % base]; uv /= base; } while (uv && ti < sizeof(tmp));
            while (ti > 0u && pos + 1u < buf_sz) buf[pos++] = tmp[--ti];
        } else {
            buf[pos++] = *p;
        }
    }
    buf[pos] = '\0';
    return (int)pos;
}

int _vsnprintf_s(char* buf, size_t buf_sz, size_t count, const char* fmt, va_list ap) {
    size_t lim = (count == (size_t)-1 || count + 1u > buf_sz) ? buf_sz : (count + 1u);
    return fo4_coff_format(buf, lim, fmt, ap);
}
int _snprintf_s(char* buf, size_t buf_sz, size_t count, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int r = _vsnprintf_s(buf, buf_sz, count, fmt, ap);
    va_end(ap);
    return r;
}
int sprintf_s(char* buf, size_t buf_sz, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int r = fo4_coff_format(buf, buf_sz, fmt, ap);
    va_end(ap);
    return r;
}
int sprintf(char* buf, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int r = fo4_coff_format(buf, 4096u, fmt, ap);
    va_end(ap);
    return r;
}
int vsprintf_s(char* buf, size_t buf_sz, const char* fmt, va_list ap) {
    return fo4_coff_format(buf, buf_sz, fmt, ap);
}
int printf(const char* fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    int r = fo4_coff_format(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    return r;
}
#else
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
int vsprintf_s(char* buf, size_t buf_sz, const char* fmt, va_list ap) { return fo4_vsprintf_s(buf, buf_sz, fmt, ap); }
int printf(const char* fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    int r = fo4_vsnprintf_s(buf, sizeof(buf), (size_t)-1, fmt, ap);
    va_end(ap);
    return r;
}
#endif

/* MSVC RTTI helper for decompiled dynamic_cast call sites. Without MSVC
 * TypeDescriptor hierarchy data, assume the cast succeeds and pass the
 * source pointer through (matches the common non-null downcast path). */
void* __RTDynamicCast(void* inptr, long vfDelta, void* srcType, void* targetType, int isReference) {
    (void)vfDelta; (void)srcType; (void)targetType; (void)isReference;
    return inptr;
}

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
#if defined(_WIN32)
void exit(int code) { (void)code; __builtin_trap(); }
int atoi(const char* s) {
    if (!s) return 0;
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r' || *s == '\v' || *s == '\f') ++s;
    int neg = 0;
    if (*s == '-') { neg = 1; ++s; }
    else if (*s == '+') { ++s; }
    int val = 0;
    while (*s >= '0' && *s <= '9') {
        val = val * 10 + (*s - '0');
        ++s;
    }
    return neg ? -val : val;
}
#endif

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
