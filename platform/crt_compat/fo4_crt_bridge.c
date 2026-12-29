#define _POSIX_C_SOURCE 200809L
#include "fo4_crt_bridge.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <wctype.h>

#include "../win32_compat/fo4_win32_abi.h"
#include "../win32_compat/fo4_win32_extra.h"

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

/* ---- p030: additional MSVC CRT ABI helpers ---- */
uint64_t fo4_strtoui64(const char* str, char** endptr, int base) {
    if (!str) return 0u;
    return (uint64_t)strtoull(str, endptr, base);
}

int fo4_wcsicoll(const uint16_t* a, const uint16_t* b) {
    if (!a || !b) return (a == b) ? 0 : (a ? 1 : -1);
    while (*a && *b) {
        int ca = towlower((wint_t)*a);
        int cb = towlower((wint_t)*b);
        if (ca != cb) return ca - cb;
        ++a; ++b;
    }
    return towlower((wint_t)*a) - towlower((wint_t)*b);
}

int fo4_wcsnicmp(const uint16_t* a, const uint16_t* b, size_t n) {
    if (!a || !b) return (a == b) ? 0 : (a ? 1 : -1);
    for (size_t i = 0; i < n; ++i) {
        int ca = towlower((wint_t)a[i]);
        int cb = towlower((wint_t)b[i]);
        if (ca != cb) return ca - cb;
        if (a[i] == 0u) return 0;
    }
    return 0;
}

int fo4_wstat64(const uint16_t* path, void* out_stat) {
    if (!path || !out_stat) { errno = EINVAL; return -1; }
    char utf8[1024];
    if (fo4_wide_to_utf8(path, -1, utf8, (int32_t)sizeof(utf8)) <= 0) { errno = ENAMETOOLONG; return -1; }
    struct stat st;
    if (stat(utf8, &st) != 0) return -1;
    fo4_stat64* out = (fo4_stat64*)out_stat;
    memset(out, 0, sizeof(*out));
    out->st_dev = (uint32_t)st.st_dev;
    out->st_ino = (uint16_t)st.st_ino;
    out->st_mode = (uint16_t)(S_ISDIR(st.st_mode) ? 0x41FFu : 0x81B6u);
    out->st_nlink = (int16_t)st.st_nlink;
    out->st_uid = 0;
    out->st_gid = 0;
    out->st_rdev = (uint32_t)st.st_rdev;
    out->st_size = (int64_t)st.st_size;
    out->atime = (int64_t)st.st_atime;
    out->mtime = (int64_t)st.st_mtime;
    out->ctime = (int64_t)st.st_ctime;
    return 0;
}

int fo4_access(const char* path, int mode) {
    if (!path) { errno = EINVAL; return -1; }
    int flags = 0;
    if (mode == 0) {
        flags = F_OK;
    } else {
        if (mode & 4) flags |= R_OK;
        if (mode & 2) flags |= W_OK;
        if (mode & 1) flags |= X_OK;
        if (flags == 0) flags = F_OK;
    }
    return access(path, flags);
}

int fo4_configthreadlocale(int mode) {
    static int g_locale_mode = 0;
    int prev = g_locale_mode;
    if (mode != -1) g_locale_mode = mode;
    return prev;
}

void* fo4_calloc_crt(size_t count, size_t size) {
    return calloc(count, size);
}

int* fo4_errno(void) {
    return &errno;
}

#define FO4_CRT_LOCK_COUNT 64
static pthread_mutex_t g_crt_locks[FO4_CRT_LOCK_COUNT];
static pthread_once_t  g_crt_locks_once = PTHREAD_ONCE_INIT;
static void crt_locks_init(void) {
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    for (int i = 0; i < FO4_CRT_LOCK_COUNT; ++i) {
        pthread_mutex_init(&g_crt_locks[i], &attr);
    }
    pthread_mutexattr_destroy(&attr);
}

void fo4_crt_lock(int index) {
    if (index < 0 || index >= FO4_CRT_LOCK_COUNT) return;
    pthread_once(&g_crt_locks_once, crt_locks_init);
    pthread_mutex_lock(&g_crt_locks[index]);
}

void fo4_crt_unlock(int index) {
    if (index < 0 || index >= FO4_CRT_LOCK_COUNT) return;
    pthread_once(&g_crt_locks_once, crt_locks_init);
    pthread_mutex_unlock(&g_crt_locks[index]);
}

uint64_t fo4_xtime_get_ticks(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_REALTIME, &ts) != 0) {
        return (uint64_t)((int64_t)time(NULL) + 11644473600LL) * 10000000ULL;
    }
    return (uint64_t)((int64_t)ts.tv_sec + 11644473600LL) * 10000000ULL + (uint64_t)(ts.tv_nsec / 100L);
}

int fo4_finite(double x) {
    return isfinite(x) ? 1 : 0;
}

int fo4_isnan(double x) {
    return isnan(x) ? 1 : 0;
}

int fo4_strerror_s(char* buf, size_t buf_sz, int errnum) {
    if (!buf || buf_sz == 0u) return EINVAL;
    const char* msg = strerror(errnum);
    if (!msg) msg = "Unknown error";
    size_t len = strlen(msg);
    if (len + 1u > buf_sz) {
        memcpy(buf, msg, buf_sz - 1u);
        buf[buf_sz - 1u] = '\0';
        return ERANGE;
    }
    memcpy(buf, msg, len + 1u);
    return 0;
}

int fo4_vsprintf_s(char* buf, size_t buf_sz, const char* fmt, va_list ap) {
    if (!buf || buf_sz == 0u || !fmt) return -1;
    int r = vsnprintf(buf, buf_sz, fmt, ap);
    if (r < 0 || (size_t)r >= buf_sz) {
        buf[0] = '\0';
        return -1;
    }
    return r;
}

void fo4_wassert(const uint16_t* expr, const uint16_t* file, uint32_t line) {
    char e[512]; char f[512];
    e[0] = '\0'; f[0] = '\0';
    if (expr) (void)fo4_wide_to_utf8(expr, -1, e, (int32_t)sizeof(e));
    if (file) (void)fo4_wide_to_utf8(file, -1, f, (int32_t)sizeof(f));
    fprintf(stderr, "Assertion failed: %s, file %s, line %u\n", e, f, (unsigned)line);
    fflush(stderr);
    abort();
}

void fo4_purecall(void) {
    fputs("[fo4-nx] Pure virtual function call\n", stderr);
    fflush(stderr);
    abort();
}

void fo4_throw_exception(void* obj, void* info) {
    (void)obj; (void)info;
    fputs("[fo4-nx] C++ exception thrown (MSVC SEH runtime not available on Switch)\n", stderr);
    fflush(stderr);
    abort();
}

void fo4_ftime64(void* out_timeb) {
    if (!out_timeb) return;
    fo4_timeb64* tb = (fo4_timeb64*)out_timeb;
    memset(tb, 0, sizeof(*tb));
    struct timespec ts;
    if (clock_gettime(CLOCK_REALTIME, &ts) != 0) {
        tb->time = (int64_t)time(NULL);
        return;
    }
    tb->time = (int64_t)ts.tv_sec;
    tb->millitm = (uint16_t)(ts.tv_nsec / 1000000L);
    tb->timezone = 0;
    tb->dstflag = 0;
}

void* fo4_gmtime64(const int64_t* timer) {
    static struct tm g_tm;
    if (!timer) return NULL;
    time_t t = (time_t)*timer;
    if (!gmtime_r(&t, &g_tm)) return NULL;
    return &g_tm;
}
