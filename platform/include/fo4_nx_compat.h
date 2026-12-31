#pragma once
/* Ensure newlib <_ansi.h> uses noexcept/nothrow under Clang -fms-compatibility
 * (where __GNUC__ is not defined, so __GNUC_PREREQ(3,3) is false). */
#if defined(__cplusplus) && defined(__clang__) && !defined(_BEGIN_STD_C)
#define _BEGIN_STD_C extern "C" {
#define _END_STD_C }
#define _NOTHROW __attribute__((__nothrow__))
#endif
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <strings.h>
#include <wchar.h>
#include <wctype.h>
#include <errno.h>
#include <new>

#ifndef _ERRNO_T_DEFINED
#define _ERRNO_T_DEFINED
typedef int errno_t;
#endif

/* Newlib <sys/cdefs.h> defines __alignof(x) using an unnamed struct inside __offsetof,
 * which is illegal in C++ constexpr/template arguments under Clang MSVC mode.
 * Undefine it after system headers load so Clang's built-in __alignof applies. */
#if defined(__cplusplus) && defined(__clang__) && defined(__alignof)
#undef __alignof
#endif

#ifndef FO4_NX_COMPAT_H
#define FO4_NX_COMPAT_H

/* Safe Annex-K / MSVCRT bounds-checked helpers used by f4_decomp. */
#ifdef __cplusplus
extern "C" {
#endif

static inline int memcpy_s(void* dest, size_t destsz, const void* src, size_t count) {
    if (count == 0) return 0;
    if (!dest) return EINVAL;
    if (!src || count > destsz) {
        memset(dest, 0, destsz);
        return src ? ERANGE : EINVAL;
    }
    memcpy(dest, src, count);
    return 0;
}

static inline int memmove_s(void* dest, size_t destsz, const void* src, size_t count) {
    if (count == 0) return 0;
    if (!dest) return EINVAL;
    if (!src || count > destsz) {
        memset(dest, 0, destsz);
        return src ? ERANGE : EINVAL;
    }
    memmove(dest, src, count);
    return 0;
}

static inline int strcpy_s(char* dest, size_t destsz, const char* src) {
    if (!dest || destsz == 0) return EINVAL;
    if (!src) { dest[0] = '\0'; return EINVAL; }
    size_t len = strlen(src);
    if (len + 1 > destsz) { dest[0] = '\0'; return ERANGE; }
    memcpy(dest, src, len + 1);
    return 0;
}

static inline int strncpy_s(char* dest, size_t destsz, const char* src, size_t count) {
    if (!dest || destsz == 0) return EINVAL;
    if (!src) { dest[0] = '\0'; return EINVAL; }
    size_t max_copy = (count == (size_t)-1) ? (destsz - 1) : count;
    size_t len = strnlen(src, max_copy);
    if (len >= destsz) {
        if (count == (size_t)-1) {
            memcpy(dest, src, destsz - 1);
            dest[destsz - 1] = '\0';
            return 0;
        }
        dest[0] = '\0';
        return ERANGE;
    }
    memcpy(dest, src, len);
    dest[len] = '\0';
    return 0;
}

static inline int strcat_s(char* dest, size_t destsz, const char* src) {
    if (!dest || destsz == 0) return EINVAL;
    if (!src) { dest[0] = '\0'; return EINVAL; }
    size_t dlen = strnlen(dest, destsz);
    size_t slen = strlen(src);
    if (dlen + slen + 1 > destsz) { dest[0] = '\0'; return ERANGE; }
    memcpy(dest + dlen, src, slen + 1);
    return 0;
}

static inline int strncat_s(char* dest, size_t destsz, const char* src, size_t count) {
    if (!dest || destsz == 0) return EINVAL;
    if (!src) { dest[0] = '\0'; return EINVAL; }
    size_t dlen = strnlen(dest, destsz);
    size_t max_copy = (count == (size_t)-1) ? (destsz - dlen - 1) : count;
    size_t slen = strnlen(src, max_copy);
    if (dlen + slen + 1 > destsz) {
        if (count == (size_t)-1 && dlen < destsz) {
            size_t avail = destsz - dlen - 1;
            memcpy(dest + dlen, src, avail);
            dest[dlen + avail] = '\0';
            return 0;
        }
        dest[0] = '\0';
        return ERANGE;
    }
    memcpy(dest + dlen, src, slen);
    dest[dlen + slen] = '\0';
    return 0;
}

static inline int vsprintf_s(char* buf, size_t bufsz, const char* fmt, va_list ap) {
    if (!buf || bufsz == 0 || !fmt) return -1;
    int r = vsnprintf(buf, bufsz, fmt, ap);
    if (r < 0 || (size_t)r >= bufsz) { buf[0] = '\0'; return -1; }
    return r;
}

static inline int sprintf_s(char* buf, size_t bufsz, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int r = vsprintf_s(buf, bufsz, fmt, ap);
    va_end(ap);
    return r;
}

static inline int _snprintf_s(char* buf, size_t bufsz, size_t count, const char* fmt, ...) {
    if (!buf || bufsz == 0 || !fmt) return -1;
    size_t lim = (count == (size_t)-1 || count + 1 > bufsz) ? bufsz : (count + 1);
    va_list ap;
    va_start(ap, fmt);
    int r = vsnprintf(buf, lim, fmt, ap);
    va_end(ap);
    if (r < 0) { buf[0] = '\0'; return -1; }
    if ((size_t)r >= bufsz && count != (size_t)-1) { buf[0] = '\0'; return -1; }
    buf[bufsz - 1] = '\0';
    return r;
}

static inline int wcscpy_s(wchar_t* dest, size_t destsz, const wchar_t* src) {
    if (!dest || destsz == 0) return EINVAL;
    if (!src) { dest[0] = L'\0'; return EINVAL; }
    size_t len = wcslen(src);
    if (len + 1 > destsz) { dest[0] = L'\0'; return ERANGE; }
    memcpy(dest, src, (len + 1) * sizeof(wchar_t));
    return 0;
}

static inline int wcscat_s(wchar_t* dest, size_t destsz, const wchar_t* src) {
    if (!dest || destsz == 0) return EINVAL;
    if (!src) { dest[0] = L'\0'; return EINVAL; }
    size_t dlen = wcsnlen(dest, destsz);
    size_t slen = wcslen(src);
    if (dlen + slen + 1 > destsz) { dest[0] = L'\0'; return ERANGE; }
    memcpy(dest + dlen, src, (slen + 1) * sizeof(wchar_t));
    return 0;
}

#ifndef _TRUNCATE
#define _TRUNCATE ((size_t)-1)
#endif

#ifndef _TIME64_T_DEFINED
#define _TIME64_T_DEFINED
typedef int64_t __time64_t;
#endif
__time64_t _time64(__time64_t* timer);

#ifndef _RSIZE_T_DEFINED
#define _RSIZE_T_DEFINED
typedef size_t rsize_t;
#endif
static inline int _wcsicmp(const wchar_t* a, const wchar_t* b) {
    if (!a) return b ? -1 : 0;
    if (!b) return 1;
    for (;;) {
        wchar_t ca = *a++, cb = *b++;
        if (ca >= L'A' && ca <= L'Z') ca = (wchar_t)(ca + (L'a' - L'A'));
        if (cb >= L'A' && cb <= L'Z') cb = (wchar_t)(cb + (L'a' - L'A'));
        if (ca != cb) return (int)ca - (int)cb;
        if (ca == L'\0') return 0;
    }
}
static inline int _stricmp(const char* a, const char* b) { return strcasecmp(a, b); }
static inline int _strnicmp(const char* a, const char* b, size_t n) { return strncasecmp(a, b, n); }
static inline int _strcmpi(const char* a, const char* b) { return strcasecmp(a, b); }
static inline char* strtok_s(char* str, const char* delim, char** ctx) { return strtok_r(str, delim, ctx); }
static inline int _splitpath_s(
    const char* path,
    char* drive, size_t drive_sz,
    char* dir, size_t dir_sz,
    char* fname, size_t fname_sz,
    char* ext, size_t ext_sz) {
    if (drive && drive_sz > 0) drive[0] = '\0';
    if (dir && dir_sz > 0) dir[0] = '\0';
    if (fname && fname_sz > 0) fname[0] = '\0';
    if (ext && ext_sz > 0) ext[0] = '\0';
    if (!path) return EINVAL;
    const char* p = path;
    if (p[0] && p[1] == ':') {
        if (drive && drive_sz > 0) {
            if (drive_sz < 3) return ERANGE;
            drive[0] = p[0]; drive[1] = ':'; drive[2] = '\0';
        }
        p += 2;
    }
    const char* last_slash = NULL;
    const char* last_dot = NULL;
    for (const char* s = p; *s; ++s) {
        if (*s == '/' || *s == '\\') { last_slash = s; last_dot = NULL; }
        else if (*s == '.') { last_dot = s; }
    }
    const char* name_start = last_slash ? (last_slash + 1) : p;
    if (dir && dir_sz > 0 && last_slash) {
        size_t len = (size_t)(last_slash - p + 1);
        if (len + 1 > dir_sz) return ERANGE;
        memcpy(dir, p, len); dir[len] = '\0';
    }
    const char* ext_start = (last_dot && last_dot >= name_start) ? last_dot : (name_start + strlen(name_start));
    if (fname && fname_sz > 0) {
        size_t len = (size_t)(ext_start - name_start);
        if (len + 1 > fname_sz) return ERANGE;
        memcpy(fname, name_start, len); fname[len] = '\0';
    }
    if (ext && ext_sz > 0 && *ext_start) {
        size_t len = strlen(ext_start);
        if (len + 1 > ext_sz) return ERANGE;
        memcpy(ext, ext_start, len + 1);
    }
    return 0;
}

static inline int _strlwr_s(char* str, size_t sz) {
    if (!str || sz == 0) return EINVAL;
    size_t i = 0;
    for (; i < sz && str[i] != '\0'; ++i) {
        if (str[i] >= 'A' && str[i] <= 'Z') str[i] = (char)(str[i] + ('a' - 'A'));
    }
    if (i == sz) { str[0] = '\0'; return EINVAL; }
    return 0;
}
static inline void __stosq(uint64_t* dest, uint64_t data, size_t count) {
    for (size_t i = 0; i < count; ++i) dest[i] = data;
}
static inline int* _errno(void) { return __errno(); }
static inline int sscanf_s(const char* buf, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int r = vsscanf(buf, fmt, ap);
    va_end(ap);
    return r;
}
static inline int fopen_s(FILE** pfile, const char* filename, const char* mode) {
    if (!pfile) return EINVAL;
    *pfile = fopen(filename, mode);
    return *pfile ? 0 : ENOENT;
}
static inline int _isnan(double x) { return x != x; }

uint64_t _strtoui64(const char* str, char** endptr, int base);
size_t _msize(void* memblock);
int atexit(void (*func)(void));
#if defined(__clang__)
static inline void __nop(void) { __asm__ volatile("nop"); }
#endif

#if defined(_MSC_VER) && defined(__clang__) && !defined(InterlockedExchangeAdd)
static inline long InterlockedExchangeAdd(volatile long* addend, long value) {
    return _InterlockedExchangeAdd(addend, value);
}
#endif

/* MSVC CRT assertion & RTTI entry points (implemented in platform/crt_compat). */
void _wassert(const wchar_t* message, const wchar_t* file, unsigned int line);
void* __RTDynamicCast(void* inptr, long vfDelta, void* srcType, void* targetType, int isReference);

#ifdef __cplusplus
}

namespace std {
template <class _Ty, size_t _Len>
union _Align_type {
    _Ty _Val;
    char _Pad[_Len];
};
template <class _Alloc>
struct _Wrap_alloc : _Alloc {};
struct _Nonscalar_ptr_iterator_tag {};
struct _Scalar_ptr_iterator_tag {};
struct _Container_base0 {
    void _Orphan_all() noexcept {}
    void _Swap_all(_Container_base0&) noexcept {}
};
struct _Iterator_base0 {
    void _Adopt(const void*) noexcept {}
};
inline void _Xbad_alloc() {
    __builtin_trap();
}
inline void _Xlength_error(const char*) {
    __builtin_trap();
}
inline void _Xout_of_range(const char*) {
    __builtin_trap();
}
inline void _Xinvalid_argument(const char*) {
    __builtin_trap();
}
inline void _Xbad_function_call() {
    __builtin_trap();
}
}
template <size_t N>
static inline int strcpy_s(char (&dest)[N], const char* src) {
    return strcpy_s(dest, N, src);
}
template <size_t N>
static inline int strcat_s(char (&dest)[N], const char* src) {
    return strcat_s(dest, N, src);
}
template <size_t N>
static inline int strncpy_s(char (&dest)[N], const char* src, size_t count) {
    return strncpy_s(dest, N, src, count);
}
template <size_t N>
static inline int strncat_s(char (&dest)[N], const char* src, size_t count) {
    return strncat_s(dest, N, src, count);
}
template <size_t N>
static inline int wcscpy_s(wchar_t (&dest)[N], const wchar_t* src) {
    return wcscpy_s(dest, N, src);
}
template <size_t N>
static inline int wcscat_s(wchar_t (&dest)[N], const wchar_t* src) {
    return wcscat_s(dest, N, src);
}
static inline int _itoa_s(int value, char* buffer, size_t size_in_chars, int radix) {
    if (!buffer || size_in_chars == 0u || radix != 10) return EINVAL;
    char tmp[32];
    int n = snprintf(tmp, sizeof(tmp), "%d", value);
    if (n < 0 || (size_t)n >= size_in_chars) {
        buffer[0] = 0;
        return ERANGE;
    }
    memcpy(buffer, tmp, (size_t)n + 1u);
    return 0;
}
static inline long long _abs64(long long x) { return x < 0 ? -x : x; }
static inline void __stosd(unsigned long* dest, unsigned long data, size_t count) {
    uint32_t* d = (uint32_t*)dest;
    for (size_t i = 0; i < count; ++i) d[i] = (uint32_t)data;
}

/* Scaleform atomic helpers (plain loads/stores for init paths) + static temp-address helper. */
template <class T, class U> static inline void WriteNoFence(T* p, U v) { *p = (T)v; }
template <class T> static inline T ReadPointerNoFence(const T* p) { return *p; }
template <class T, class U> static inline void WritePointerNoFence(T* p, U v) { *p = (T)v; }
template <class T> static inline T* fo4_perm_temp() { static T obj{}; return &obj; }
static inline int _itow_s(int value, wchar_t* buffer, size_t size_in_words, int radix) {
    if (!buffer || size_in_words == 0u || radix != 10) return EINVAL;
    char tmp[32];
    int n = snprintf(tmp, sizeof(tmp), "%d", value);
    if (n < 0 || (size_t)n >= size_in_words) {
        buffer[0] = 0;
        return ERANGE;
    }
    for (int i = 0; i <= n; ++i) buffer[i] = (wchar_t)(unsigned char)tmp[i];
    return 0;
}
#endif

#ifndef _countof
#define _countof(array) (sizeof(array) / sizeof((array)[0]))
#endif

#ifdef __cplusplus
/* Bit-preserving cast used by the normalizer to replace simple-type
 * reinterpret_cast<T>(expr) that clang rejects when casting away const. */
template <class To, class From>
static inline To fo4_reinterpret_cast(From f) {
    To t = To();
    __builtin_memcpy(&t, &f, sizeof(t) < sizeof(f) ? sizeof(t) : sizeof(f));
    return t;
}
#endif

#endif
