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

#ifdef __cplusplus
}
#endif
