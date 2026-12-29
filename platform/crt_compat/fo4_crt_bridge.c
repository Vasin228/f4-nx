#define _POSIX_C_SOURCE 200809L
#include "fo4_crt_bridge.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(__SWITCH__)
#include <malloc.h>
#endif

static int is_pow2(size_t v) {
    return v != 0 && (v & (v - 1u)) == 0;
}

void* fo4_aligned_malloc(size_t size, size_t alignment) {
    if (alignment < sizeof(void*)) {
        alignment = sizeof(void*);
    }
    if (!is_pow2(alignment)) {
        errno = EINVAL;
        return NULL;
    }
    if (size == 0) {
        size = 1;
    }
#if defined(__SWITCH__)
    return memalign(alignment, size);
#else
    void* ptr = NULL;
    if (posix_memalign(&ptr, alignment, size) != 0) {
        return NULL;
    }
    return ptr;
#endif
}

void fo4_aligned_free(void* ptr) {
    free(ptr);
}

int fo4_stricmp(const char* a, const char* b) {
    if (!a || !b) {
        return (a == b) ? 0 : (a ? 1 : -1);
    }
    while (*a && *b) {
        int ca = tolower((unsigned char)*a);
        int cb = tolower((unsigned char)*b);
        if (ca != cb) {
            return ca - cb;
        }
        ++a;
        ++b;
    }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

int fo4_strnicmp(const char* a, const char* b, size_t n) {
    if (!a || !b) {
        return (a == b) ? 0 : (a ? 1 : -1);
    }
    for (size_t i = 0; i < n; ++i) {
        int ca = tolower((unsigned char)a[i]);
        int cb = tolower((unsigned char)b[i]);
        if (ca != cb) {
            return ca - cb;
        }
        if (a[i] == '\0') {
            return 0;
        }
    }
    return 0;
}

char* fo4_strdup(const char* s) {
    if (!s) {
        return NULL;
    }
    size_t len = strlen(s);
    char* copy = (char*)malloc(len + 1u);
    if (!copy) {
        return NULL;
    }
    memcpy(copy, s, len + 1u);
    return copy;
}

int fo4_memcpy_s(void* dst, size_t dst_sz, const void* src, size_t count) {
    if (count == 0) {
        return 0;
    }
    if (!dst) {
        return EINVAL;
    }
    if (!src || count > dst_sz) {
        memset(dst, 0, dst_sz);
        return src ? ERANGE : EINVAL;
    }
    memcpy(dst, src, count);
    return 0;
}

int fo4_memmove_s(void* dst, size_t dst_sz, const void* src, size_t count) {
    if (count == 0) {
        return 0;
    }
    if (!dst) {
        return EINVAL;
    }
    if (!src || count > dst_sz) {
        memset(dst, 0, dst_sz);
        return src ? ERANGE : EINVAL;
    }
    memmove(dst, src, count);
    return 0;
}

int fo4_strcpy_s(char* dst, size_t dst_sz, const char* src) {
    if (!dst || dst_sz == 0) {
        return EINVAL;
    }
    if (!src) {
        dst[0] = '\0';
        return EINVAL;
    }
    size_t len = strlen(src);
    if (len + 1u > dst_sz) {
        dst[0] = '\0';
        return ERANGE;
    }
    memcpy(dst, src, len + 1u);
    return 0;
}

int fo4_strncpy_s(char* dst, size_t dst_sz, const char* src, size_t count) {
    if (!dst || dst_sz == 0) {
        return EINVAL;
    }
    if (!src) {
        dst[0] = '\0';
        return EINVAL;
    }
    size_t max_copy = (count == FO4_CRT_TRUNCATE) ? (dst_sz - 1u) : count;
    size_t len = strnlen(src, max_copy);
    if (len >= dst_sz) {
        if (count == FO4_CRT_TRUNCATE) {
            memcpy(dst, src, dst_sz - 1u);
            dst[dst_sz - 1u] = '\0';
            return 0;
        }
        dst[0] = '\0';
        return ERANGE;
    }
    memcpy(dst, src, len);
    dst[len] = '\0';
    return 0;
}

int fo4_strcat_s(char* dst, size_t dst_sz, const char* src) {
    if (!dst || dst_sz == 0) {
        return EINVAL;
    }
    if (!src) {
        dst[0] = '\0';
        return EINVAL;
    }
    size_t dlen = strnlen(dst, dst_sz);
    size_t slen = strlen(src);
    if (dlen + slen + 1u > dst_sz) {
        dst[0] = '\0';
        return ERANGE;
    }
    memcpy(dst + dlen, src, slen + 1u);
    return 0;
}

int fo4_vsnprintf_s(char* buf, size_t buf_sz, size_t count, const char* fmt, va_list ap) {
    if (!buf || buf_sz == 0 || !fmt) {
        return -1;
    }
    size_t lim = (count == FO4_CRT_TRUNCATE || count + 1u > buf_sz) ? buf_sz : (count + 1u);
    int r = vsnprintf(buf, lim, fmt, ap);
    if (r < 0) {
        buf[0] = '\0';
        return -1;
    }
    if ((size_t)r >= buf_sz && count != FO4_CRT_TRUNCATE) {
        buf[0] = '\0';
        return -1;
    }
    buf[buf_sz - 1u] = '\0';
    return r;
}

int fo4_snprintf_s(char* buf, size_t buf_sz, size_t count, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int r = fo4_vsnprintf_s(buf, buf_sz, count, fmt, ap);
    va_end(ap);
    return r;
}

int64_t fo4_time64(int64_t* out_time) {
    int64_t now = (int64_t)time(NULL);
    if (out_time) {
        *out_time = now;
    }
    return now;
}
