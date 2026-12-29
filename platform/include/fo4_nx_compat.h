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
#include <string.h>
#include <errno.h>

#ifndef FO4_NX_COMPAT_H
#define FO4_NX_COMPAT_H

/* Safe Annex-K / MSVCRT bounds-checked copy helpers used by f4_decomp. */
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

#ifdef __cplusplus
}
#endif

#endif
