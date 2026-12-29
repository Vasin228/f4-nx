#pragma once
/*
 * Portable MSVCR110 CRT bridge for fo4-nx (P2).
 *
 * Implements the non-trivial Windows CRT extensions that newlib/POSIX lack,
 * keeping identical error/return semantics for Fallout 4 (1.10.163.0).
 */
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FO4_CRT_TRUNCATE ((size_t)-1)

void* fo4_aligned_malloc(size_t size, size_t alignment);
void  fo4_aligned_free(void* ptr);
int   fo4_stricmp(const char* a, const char* b);
int   fo4_strnicmp(const char* a, const char* b, size_t n);
char* fo4_strdup(const char* s);
int   fo4_memcpy_s(void* dst, size_t dst_sz, const void* src, size_t count);
int   fo4_memmove_s(void* dst, size_t dst_sz, const void* src, size_t count);
int   fo4_strcpy_s(char* dst, size_t dst_sz, const char* src);
int   fo4_strncpy_s(char* dst, size_t dst_sz, const char* src, size_t count);
int   fo4_strcat_s(char* dst, size_t dst_sz, const char* src);
int   fo4_vsnprintf_s(char* buf, size_t buf_sz, size_t count, const char* fmt, va_list ap);
int   fo4_snprintf_s(char* buf, size_t buf_sz, size_t count, const char* fmt, ...);
int64_t fo4_time64(int64_t* out_time);

/* p030: additional MSVC CRT ABI helpers (see fo4_crt_abi.c) */
uint64_t fo4_strtoui64(const char* str, char** endptr, int base);
int      fo4_wcsicoll(const uint16_t* a, const uint16_t* b);
int      fo4_wcsnicmp(const uint16_t* a, const uint16_t* b, size_t n);
int      fo4_wstat64(const uint16_t* path, void* out_stat); /* 56-byte MSVC struct _stat64 */
int      fo4_access(const char* path, int mode);
int      fo4_configthreadlocale(int mode);
void*    fo4_calloc_crt(size_t count, size_t size);
int*     fo4_errno(void);
void     fo4_crt_lock(int index);
void     fo4_crt_unlock(int index);
uint64_t fo4_xtime_get_ticks(void);
int      fo4_finite(double x);
int      fo4_isnan(double x);
int      fo4_strerror_s(char* buf, size_t buf_sz, int errnum);
int      fo4_vsprintf_s(char* buf, size_t buf_sz, const char* fmt, va_list ap);
void     fo4_wassert(const uint16_t* expr, const uint16_t* file, uint32_t line);
void     fo4_purecall(void);
void     fo4_throw_exception(void* obj, void* info);
void     fo4_ftime64(void* out_timeb);
void*    fo4_gmtime64(const int64_t* timer);

#ifdef __cplusplus
}
#endif
