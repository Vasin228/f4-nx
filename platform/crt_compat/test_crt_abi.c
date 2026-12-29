#include "fo4_crt_bridge.h"

#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* Host-side MSVC CRT ABI declarations (fo4_crt_abi.c exports these). */
int _stricmp(const char* a, const char* b);
int _strnicmp(const char* a, const char* b, size_t n);
char* _strdup(const char* s);
int memcpy_s(void* dst, size_t dst_sz, const void* src, size_t count);
int memmove_s(void* dst, size_t dst_sz, const void* src, size_t count);
int strcpy_s(char* dst, size_t dst_sz, const char* src);
int strncpy_s(char* dst, size_t dst_sz, const char* src, size_t count);
int strcat_s(char* dst, size_t dst_sz, const char* src);
int strerror_s(char* buf, size_t buf_sz, int errnum);
int _vsnprintf_s(char* buf, size_t buf_sz, size_t count, const char* fmt, va_list ap);
int _snprintf_s(char* buf, size_t buf_sz, size_t count, const char* fmt, ...);
int vsprintf_s(char* buf, size_t buf_sz, const char* fmt, va_list ap);
char* strtok_s(char* str, const char* delim, char** context);
int64_t _time64(int64_t* out_time);
void _ftime64(void* out_timeb);
void* _gmtime64(const int64_t* timer);
uint64_t _Xtime_get_ticks(void);
uint64_t _strtoui64(const char* str, char** endptr, int base);
int _wcsicoll(const uint16_t* a, const uint16_t* b);
int _wcsnicmp(const uint16_t* a, const uint16_t* b, size_t n);
int _wstat64(const uint16_t* path, void* out_stat);
int _access(const char* path, int mode);
void* _calloc_crt(size_t count, size_t size);
int _configthreadlocale(int mode);
int* _errno(void);
void _lock(int index);
void _unlock(int index);
int _finite(double x);
int _isnan(double x);

static int fails = 0;
#define CHECK(cond) do { if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++fails; } } while (0)

static int call_vsnprintf_s(char* buf, size_t n, size_t count, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int r = _vsnprintf_s(buf, n, count, fmt, ap);
    va_end(ap);
    return r;
}

static int call_vsprintf_s(char* buf, size_t n, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int r = vsprintf_s(buf, n, fmt, ap);
    va_end(ap);
    return r;
}

int main(void) {
    CHECK(_stricmp("Fo4", "fO4") == 0 && _stricmp("a", "b") < 0);
    CHECK(_strnicmp("FoX", "fox", 2) == 0 && _strnicmp("abc", "abd", 3) < 0);
    char* dup = _strdup("Fallout");
    CHECK(dup != NULL && strcmp(dup, "Fallout") == 0);
    free(dup);

    char dst[32] = "XXXXXXXX";
    CHECK(memcpy_s(dst, sizeof(dst), "abc", 3) == 0 && memcmp(dst, "abc", 3) == 0);
    CHECK(memcpy_s(dst, 2, "abcd", 4) != 0);
    CHECK(memmove_s(dst, sizeof(dst), "xyz", 3) == 0 && memcmp(dst, "xyz", 3) == 0);
    CHECK(strcpy_s(dst, sizeof(dst), "hi") == 0 && strcmp(dst, "hi") == 0);
    CHECK(strncpy_s(dst, sizeof(dst), "abcdef", 3) == 0 && strcmp(dst, "abc") == 0);
    CHECK(strcat_s(dst, sizeof(dst), "de") == 0 && strcmp(dst, "abcde") == 0);
    CHECK(strcpy_s(dst, 3, "toolong") != 0 && dst[0] == 0);

    char ebuf[64] = {0};
    CHECK(strerror_s(ebuf, sizeof(ebuf), ENOENT) == 0 && ebuf[0] != 0);
    CHECK(_snprintf_s(ebuf, sizeof(ebuf), 16, "%d-%s", 7, "ok") == 4 && strcmp(ebuf, "7-ok") == 0);
    CHECK(call_vsnprintf_s(ebuf, sizeof(ebuf), (size_t)-1, "%s=%u", "n", 12u) == 4 && strcmp(ebuf, "n=12") == 0);
    CHECK(call_vsprintf_s(ebuf, sizeof(ebuf), "%x", 255) == 2 && strcmp(ebuf, "ff") == 0);
    CHECK(call_vsprintf_s(ebuf, 2, "%s", "abc") == -1);

    char tokbuf[] = "a,b,,c";
    char* ctx = NULL;
    CHECK(strcmp(strtok_s(tokbuf, ",", &ctx), "a") == 0);
    CHECK(strcmp(strtok_s(NULL, ",", &ctx), "b") == 0);
    CHECK(strcmp(strtok_s(NULL, ",", &ctx), "c") == 0);

    int64_t t = 0;
    CHECK(_time64(&t) == t && t > 1700000000LL);
    int64_t epoch = 0;
    void* gtm = _gmtime64(&epoch);
    CHECK(gtm != NULL && ((int*)gtm)[5] == 70); /* tm_year == 1970 - 1900 */
    struct { int64_t time; uint16_t millitm; int16_t timezone; int16_t dstflag; } tb;
    memset(&tb, 0, sizeof(tb));
    _ftime64(&tb);
    CHECK(tb.time > 1700000000LL && tb.millitm < 1000u);
    uint64_t ticks = _Xtime_get_ticks();
    CHECK(ticks > 133000000000000000ULL);

    char* endp = NULL;
    CHECK(_strtoui64("0x1F", &endp, 0) == 31ULL && endp && *endp == 0);
    CHECK(_strtoui64("18446744073709551615", &endp, 10) == 0xFFFFFFFFFFFFFFFFULL);

    const uint16_t wa[] = { 'A', 'b', 'C', 0 };
    const uint16_t wb[] = { 'a', 'B', 'c', 0 };
    const uint16_t wc[] = { 'a', 'B', 'd', 0 };
    CHECK(_wcsicoll(wa, wb) == 0 && _wcsicoll(wa, wc) < 0);
    CHECK(_wcsnicmp(wa, wb, 3) == 0 && _wcsnicmp(wa, wc, 3) < 0);

    const char* tmp = "/tmp/fo4_crt_abi_test.bin";
    FILE* f = fopen(tmp, "wb");
    CHECK(f != NULL);
    if (f) { fputs("1234567890", f); fclose(f); }
    const uint16_t wpath[] = { '/', 't', 'm', 'p', '/', 'f', 'o', '4', '_', 'c', 'r', 't', '_', 'a', 'b', 'i', '_', 't', 'e', 's', 't', '.', 'b', 'i', 'n', 0 };
    unsigned char statbuf[56];
    memset(statbuf, 0, sizeof(statbuf));
    CHECK(_wstat64(wpath, statbuf) == 0);
    /* MSVC _stat64: st_size at offset 24, st_mtime at offset 40 */
    int64_t fsize = 0, fmtime = 0;
    memcpy(&fsize, statbuf + 24, 8);
    memcpy(&fmtime, statbuf + 40, 8);
    CHECK(fsize == 10 && fmtime > 1700000000LL);
    CHECK(_access(tmp, 0) == 0 && _access(tmp, 4) == 0 && _access(tmp, 6) == 0);
    CHECK(_access("/tmp/fo4_crt_abi_missing.xyz", 0) != 0);
    unlink(tmp);

    void* z = _calloc_crt(8u, 4u);
    CHECK(z != NULL);
    if (z) { CHECK(((unsigned char*)z)[31] == 0u); free(z); }
    CHECK(_configthreadlocale(-1) == 0);
    CHECK(_configthreadlocale(1) == 0);
    CHECK(_configthreadlocale(-1) == 1);
    CHECK(_configthreadlocale(0) == 1);
    _lock(0); _lock(0); _unlock(0); _unlock(0);
    _lock(3); _unlock(3);
    CHECK(_errno() == &errno);
    CHECK(_finite(1.5) == 1 && _finite(INFINITY) == 0);
    CHECK(_isnan(NAN) == 1 && _isnan(0.0) == 0);

    if (fails != 0) {
        fprintf(stderr, "CRT ABI TESTS FAILED: %d\n", fails);
        return 1;
    }
    printf("ALL MSVC CRT ABI CHECKS PASS (ticks=%llu, tm_year=%d)\n", (unsigned long long)ticks, ((int*)gtm)[5]);
    return 0;
}