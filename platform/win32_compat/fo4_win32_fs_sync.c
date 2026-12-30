#define _POSIX_C_SOURCE 200809L
#include "fo4_win32_fs_sync.h"
#include "fo4_win32_core.h"
#include "fo4_win32_extra.h"
#include "fo4_win32_io.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#if defined(__SWITCH__)
#include <switch.h>
#endif

#define FO4_FIND_MAGIC 0x46494E44u
#define FO4_FT_UNIX_EPOCH_100NS 116444736000000000LL

/* Compile-time ABI checks against MSVC ARM64 layouts. */
typedef char fo4_chk_ft[sizeof(fo4_filetime) == 8 ? 1 : -1];
typedef char fo4_chk_st[sizeof(fo4_systemtime) == 16 ? 1 : -1];
typedef char fo4_chk_fda[sizeof(fo4_win32_find_data_a) == 320 ? 1 : -1];
typedef char fo4_chk_fdw[sizeof(fo4_win32_find_data_w) == 592 ? 1 : -1];
typedef char fo4_chk_bhfi[sizeof(fo4_by_handle_file_information) == 52 ? 1 : -1];
typedef char fo4_chk_fbi[sizeof(fo4_file_basic_info) == 40 ? 1 : -1];
typedef char fo4_chk_fsi[sizeof(fo4_file_standard_info) == 24 ? 1 : -1];
typedef char fo4_chk_tzi[sizeof(fo4_time_zone_information) == 172 ? 1 : -1];
typedef char fo4_chk_tb[sizeof(fo4_timeb64) == 16 ? 1 : -1];
typedef char fo4_chk_stat64[sizeof(fo4_stat64) == 56 ? 1 : -1];

typedef struct fo4_find_state {
    uint32_t magic;
    DIR* dir;
    int is_wide;
    char dir_path[FO4_MAX_PATH + 8];
    char pattern[FO4_MAX_PATH + 4];
} fo4_find_state;

static void fs_norm_path(const char* src, char* dst, size_t cap) {
    if (!src || !dst || cap == 0u) {
        if (dst && cap > 0u) dst[0] = '\0';
        return;
    }
    size_t i = 0u;
    for (; src[i] && i + 1u < cap; ++i) {
        dst[i] = (src[i] == '\\') ? '/' : src[i];
    }
    dst[i] = '\0';
}

/* ---- UTF-8 <-> UTF-16 ---- */
int32_t fo4_utf8_to_utf16(const char* src, uint16_t* dst, int32_t dst_cap) {
    if (!src) return 0;
    int32_t out = 0;
    const unsigned char* s = (const unsigned char*)src;
    while (*s) {
        uint32_t cp = *s++;
        if (cp < 0x80u) {
            /* as-is */
        } else if ((cp & 0xE0u) == 0xC0u && (s[0] & 0xC0u) == 0x80u) {
            cp = ((cp & 0x1Fu) << 6) | (uint32_t)(s[0] & 0x3Fu);
            s += 1;
        } else if ((cp & 0xF0u) == 0xE0u && (s[0] & 0xC0u) == 0x80u && (s[1] & 0xC0u) == 0x80u) {
            cp = ((cp & 0x0Fu) << 12) | ((uint32_t)(s[0] & 0x3Fu) << 6) | (uint32_t)(s[1] & 0x3Fu);
            s += 2;
        } else if ((cp & 0xF8u) == 0xF0u && (s[0] & 0xC0u) == 0x80u && (s[1] & 0xC0u) == 0x80u && (s[2] & 0xC0u) == 0x80u) {
            cp = ((cp & 0x07u) << 18) | ((uint32_t)(s[0] & 0x3Fu) << 12) | ((uint32_t)(s[1] & 0x3Fu) << 6) | (uint32_t)(s[2] & 0x3Fu);
            s += 3;
        } else {
            cp = 0xFFFDu;
        }
        if (cp <= 0xFFFFu) {
            if (dst && out < dst_cap) dst[out] = (uint16_t)cp;
            out += 1;
        } else {
            cp -= 0x10000u;
            if (dst && out < dst_cap) dst[out] = (uint16_t)(0xD800u + (cp >> 10));
            if (dst && out + 1 < dst_cap) dst[out + 1] = (uint16_t)(0xDC00u + (cp & 0x3FFu));
            out += 2;
        }
    }
    if (dst && out < dst_cap) dst[out] = 0u;
    if (dst && out >= dst_cap) {
        /* report required size including NUL as negative */
        return -(out + 1);
    }
    return out;
}

/* ---- Case-insensitive wildcard match (* and ?) ---- */
static int wild_match_ci(const char* pat, const char* str) {
    const char* star = NULL;
    const char* ss = NULL;
    while (*str) {
        if (*pat == '?') {
            ++pat; ++str;
        } else if (*pat && tolower((unsigned char)*pat) == tolower((unsigned char)*str)) {
            ++pat; ++str;
        } else if (*pat == '*') {
            star = pat++; ss = str;
        } else if (star) {
            pat = star + 1; str = ++ss;
        } else {
            return 0;
        }
    }
    while (*pat == '*') ++pat;
    return *pat == '\0';
}

/* ---- Civil date <-> days since 1970-01-01 ---- */
static int64_t days_from_civil(int y, unsigned m, unsigned d) {
    y -= (m <= 2) ? 1 : 0;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153u * ((m > 2u) ? (m - 3u) : (m + 9u)) + 2u) / 5u + d - 1u;
    const unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    return era * 146097LL + (int64_t)doe - 719468LL;
}

static void civil_from_days(int64_t z, int* out_y, unsigned* out_m, unsigned* out_d) {
    z += 719468LL;
    const int64_t era = (z >= 0 ? z : z - 146096LL) / 146097LL;
    const unsigned doe = (unsigned)(z - era * 146097LL);
    const unsigned yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
    const int64_t y = (int64_t)yoe + era * 400LL;
    const unsigned doy = doe - (365u * yoe + yoe / 4u - yoe / 100u);
    const unsigned mp = (5u * doy + 2u) / 153u;
    const unsigned d = doy - (153u * mp + 2u) / 5u + 1u;
    const unsigned m = mp + ((mp < 10u) ? 3u : (unsigned)-9);
    *out_y = (int)(y + ((m <= 2u) ? 1 : 0));
    *out_m = m;
    *out_d = d;
}

static uint64_t filetime_from_unix(int64_t sec, int64_t nsec) {
    int64_t total = (sec + 11644473600LL) * 10000000LL + nsec / 100LL;
    if (total < 0) total = 0;
    return (uint64_t)total;
}

static void split_filetime(uint64_t ft, uint32_t* lo, uint32_t* hi) {
    if (lo) *lo = (uint32_t)(ft & 0xFFFFFFFFu);
    if (hi) *hi = (uint32_t)(ft >> 32);
}

static uint64_t join_filetime(const fo4_filetime* ft) {
    if (!ft) return 0u;
    return ((uint64_t)ft->dwHighDateTime << 32) | (uint64_t)ft->dwLowDateTime;
}

static int64_t time_to_unix_secs(time_t t) {
    return (int64_t)t;
}

/* ---- Find data helpers ---- */
static void fill_find_common(const char* full_path, const char* name, uint32_t* attr, fo4_filetime* ctime_ft, fo4_filetime* atime_ft, fo4_filetime* mtime_ft, uint32_t* size_hi, uint32_t* size_lo) {
    struct stat st;
    uint32_t attrs = FO4_FILE_ATTRIBUTE_NORMAL;
    fo4_filetime cft = {0u, 0u}, aft = {0u, 0u}, mft = {0u, 0u};
    uint32_t hi = 0u, lo = 0u;
    (void)name;
    if (stat(full_path, &st) == 0) {
        if (S_ISDIR(st.st_mode)) attrs = FO4_FILE_ATTRIBUTE_DIRECTORY;
        uint64_t c64 = filetime_from_unix(time_to_unix_secs(st.st_ctime), 0);
        uint64_t a64 = filetime_from_unix(time_to_unix_secs(st.st_atime), 0);
        uint64_t m64 = filetime_from_unix(time_to_unix_secs(st.st_mtime), 0);
        split_filetime(c64, &cft.dwLowDateTime, &cft.dwHighDateTime);
        split_filetime(a64, &aft.dwLowDateTime, &aft.dwHighDateTime);
        split_filetime(m64, &mft.dwLowDateTime, &mft.dwHighDateTime);
        uint64_t sz = (uint64_t)st.st_size;
        hi = (uint32_t)(sz >> 32);
        lo = (uint32_t)(sz & 0xFFFFFFFFu);
    }
    *attr = attrs;
    *ctime_ft = cft;
    *atime_ft = aft;
    *mtime_ft = mft;
    *size_hi = hi;
    *size_lo = lo;
}

static void fill_find_data_a(const fo4_find_state* st, const char* name, fo4_win32_find_data_a* out) {
    memset(out, 0, sizeof(*out));
    char full[FO4_MAX_PATH * 2 + 16];
    if (strcmp(st->dir_path, "/") == 0 || strcmp(st->dir_path, ".") == 0) {
        snprintf(full, sizeof(full), "%s/%s", st->dir_path, name);
    } else {
        snprintf(full, sizeof(full), "%s/%s", st->dir_path, name);
    }
    fill_find_common(full, name, &out->dwFileAttributes, &out->ftCreationTime, &out->ftLastAccessTime, &out->ftLastWriteTime, &out->nFileSizeHigh, &out->nFileSizeLow);
    size_t n = strlen(name);
    if (n >= FO4_MAX_PATH) n = FO4_MAX_PATH - 1u;
    memcpy(out->cFileName, name, n);
    out->cFileName[n] = '\0';
}

static void find_data_a_to_w(const fo4_win32_find_data_a* a, fo4_win32_find_data_w* w) {
    memset(w, 0, sizeof(*w));
    memcpy(w, a, offsetof(fo4_win32_find_data_w, cFileName));
    (void)fo4_utf8_to_utf16(a->cFileName, w->cFileName, FO4_MAX_PATH);
    (void)fo4_utf8_to_utf16(a->cAlternateFileName, w->cAlternateFileName, 14);
}

static fo4_find_state* find_first_common(const char* pattern, fo4_win32_find_data_a* out) {
    if (!pattern || !pattern[0] || !out) {
        fo4_set_last_error(FO4_ERR_INVALID_PARAMETER);
        return NULL;
    }
    const char* sep = NULL;
    for (const char* p = pattern; *p; ++p) {
        if (*p == '/' || *p == '\\') sep = p;
    }
    char dir_raw[FO4_MAX_PATH + 4];
    const char* pat = pattern;
    if (sep) {
        size_t dlen = (size_t)(sep - pattern);
        if (dlen >= sizeof(dir_raw)) dlen = sizeof(dir_raw) - 1u;
        memcpy(dir_raw, pattern, dlen);
        dir_raw[dlen] = '\0';
        pat = sep + 1;
        if (!dir_raw[0]) {
            strcpy(dir_raw, "/");
        }
    } else {
        strcpy(dir_raw, ".");
    }
    if (!pat[0]) pat = "*";

    fo4_find_state* st = (fo4_find_state*)calloc(1, sizeof(*st));
    if (!st) {
        fo4_set_last_error(FO4_ERR_NOT_ENOUGH_MEMORY);
        return NULL;
    }
    fs_norm_path(dir_raw, st->dir_path, sizeof(st->dir_path));
    size_t plen = strlen(pat);
    if (plen >= sizeof(st->pattern)) plen = sizeof(st->pattern) - 1u;
    memcpy(st->pattern, pat, plen);
    st->pattern[plen] = '\0';
    st->dir = opendir(st->dir_path);
    if (!st->dir) {
        fo4_set_last_error((errno == ENOENT) ? FO4_ERR_PATH_NOT_FOUND : FO4_ERR_ACCESS_DENIED);
        free(st);
        return NULL;
    }
    st->magic = FO4_FIND_MAGIC;
    struct dirent* de;
    while ((de = readdir(st->dir)) != NULL) {
        const char* nm = de->d_name;
        if (strcmp(nm, ".") == 0 || strcmp(nm, "..") == 0) continue;
        if (wild_match_ci(st->pattern, nm)) {
            fill_find_data_a(st, nm, out);
            return st;
        }
    }
    closedir(st->dir);
    free(st);
    fo4_set_last_error(FO4_ERR_FILE_NOT_FOUND);
    return NULL;
}

void* fo4_find_first_file_a(const char* pattern, fo4_win32_find_data_a* out_data) {
    fo4_find_state* st = find_first_common(pattern, out_data);
    if (!st) return FO4_INVALID_HANDLE_VALUE;
    st->is_wide = 0;
    fo4_set_last_error(FO4_ERR_SUCCESS);
    return (void*)st;
}

void* fo4_find_first_file_w(const uint16_t* pattern, fo4_win32_find_data_w* out_data) {
    if (!pattern || !out_data) {
        fo4_set_last_error(FO4_ERR_INVALID_PARAMETER);
        return FO4_INVALID_HANDLE_VALUE;
    }
    char pat_utf8[FO4_MAX_PATH * 3 + 4];
    if (fo4_wide_to_utf8(pattern, -1, pat_utf8, (int32_t)sizeof(pat_utf8)) <= 0) {
        fo4_set_last_error(FO4_ERR_FILENAME_EXCED_RANGE);
        return FO4_INVALID_HANDLE_VALUE;
    }
    fo4_win32_find_data_a adata;
    fo4_find_state* st = find_first_common(pat_utf8, &adata);
    if (!st) return FO4_INVALID_HANDLE_VALUE;
    st->is_wide = 1;
    find_data_a_to_w(&adata, out_data);
    fo4_set_last_error(FO4_ERR_SUCCESS);
    return (void*)st;
}

static int32_t find_next_common(void* find_handle, fo4_win32_find_data_a* out_a) {
    fo4_find_state* st = (fo4_find_state*)find_handle;
    if (!st || st->magic != FO4_FIND_MAGIC || !st->dir) {
        fo4_set_last_error(FO4_ERR_INVALID_HANDLE);
        return 0;
    }
    struct dirent* de;
    while ((de = readdir(st->dir)) != NULL) {
        const char* nm = de->d_name;
        if (strcmp(nm, ".") == 0 || strcmp(nm, "..") == 0) continue;
        if (wild_match_ci(st->pattern, nm)) {
            fill_find_data_a(st, nm, out_a);
            return 1;
        }
    }
    fo4_set_last_error(FO4_ERR_NO_MORE_FILES);
    return 0;
}

int32_t fo4_find_next_file_a(void* find_handle, fo4_win32_find_data_a* out_data) {
    if (!out_data) {
        fo4_set_last_error(FO4_ERR_INVALID_PARAMETER);
        return 0;
    }
    return find_next_common(find_handle, out_data);
}

int32_t fo4_find_next_file_w(void* find_handle, fo4_win32_find_data_w* out_data) {
    if (!out_data) {
        fo4_set_last_error(FO4_ERR_INVALID_PARAMETER);
        return 0;
    }
    fo4_win32_find_data_a adata;
    if (!find_next_common(find_handle, &adata)) return 0;
    find_data_a_to_w(&adata, out_data);
    return 1;
}

int32_t fo4_find_close(void* find_handle) {
    fo4_find_state* st = (fo4_find_state*)find_handle;
    if (!st || st->magic != FO4_FIND_MAGIC) {
        fo4_set_last_error(FO4_ERR_INVALID_HANDLE);
        return 0;
    }
    if (st->dir) closedir(st->dir);
    st->magic = 0u;
    free(st);
    return 1;
}

/* ---- Attributes / handles ---- */
uint32_t fo4_get_file_attributes_w(const uint16_t* path) {
    if (!path) return FO4_INVALID_FILE_ATTRIBUTES;
    char utf8[FO4_MAX_PATH * 3 + 4];
    if (fo4_wide_to_utf8(path, -1, utf8, (int32_t)sizeof(utf8)) <= 0) {
        return FO4_INVALID_FILE_ATTRIBUTES;
    }
    return fo4_get_file_attributes(utf8);
}

int32_t fo4_set_file_attributes_a(const char* path, uint32_t attrs) {
    if (!path || !path[0]) {
        fo4_set_last_error(FO4_ERR_INVALID_PARAMETER);
        return 0;
    }
    char norm[512];
    fs_norm_path(path, norm, sizeof(norm));
    mode_t mode = (attrs & FO4_FILE_ATTRIBUTE_DIRECTORY) ? 0755 : ((attrs & FO4_FILE_ATTRIBUTE_READONLY) ? 0444 : 0644);
    if (chmod(norm, mode) != 0) {
        fo4_set_last_error((errno == ENOENT) ? FO4_ERR_FILE_NOT_FOUND : FO4_ERR_ACCESS_DENIED);
        return 0;
    }
    return 1;
}

void* fo4_create_file_w(const uint16_t* path, uint32_t access, uint32_t creation_disp) {
    if (!path) {
        fo4_set_last_error(FO4_ERR_INVALID_PARAMETER);
        return FO4_INVALID_HANDLE_VALUE;
    }
    char utf8[FO4_MAX_PATH * 3 + 4];
    if (fo4_wide_to_utf8(path, -1, utf8, (int32_t)sizeof(utf8)) <= 0) {
        fo4_set_last_error(FO4_ERR_FILENAME_EXCED_RANGE);
        return FO4_INVALID_HANDLE_VALUE;
    }
    return fo4_create_file(utf8, access, creation_disp);
}

static int32_t stat_to_file_info(const struct stat* st, fo4_by_handle_file_information* info) {
    memset(info, 0, sizeof(*info));
    info->dwFileAttributes = S_ISDIR(st->st_mode) ? FO4_FILE_ATTRIBUTE_DIRECTORY : FO4_FILE_ATTRIBUTE_NORMAL;
    uint64_t c64 = filetime_from_unix(time_to_unix_secs(st->st_ctime), 0);
    uint64_t a64 = filetime_from_unix(time_to_unix_secs(st->st_atime), 0);
    uint64_t m64 = filetime_from_unix(time_to_unix_secs(st->st_mtime), 0);
    split_filetime(c64, &info->ftCreationTime.dwLowDateTime, &info->ftCreationTime.dwHighDateTime);
    split_filetime(a64, &info->ftLastAccessTime.dwLowDateTime, &info->ftLastAccessTime.dwHighDateTime);
    split_filetime(m64, &info->ftLastWriteTime.dwLowDateTime, &info->ftLastWriteTime.dwHighDateTime);
    info->dwVolumeSerialNumber = (uint32_t)st->st_dev;
    uint64_t sz = (uint64_t)st->st_size;
    info->nFileSizeHigh = (uint32_t)(sz >> 32);
    info->nFileSizeLow = (uint32_t)(sz & 0xFFFFFFFFu);
    info->nNumberOfLinks = (uint32_t)st->st_nlink;
    uint64_t ino = (uint64_t)st->st_ino;
    info->nFileIndexHigh = (uint32_t)(ino >> 32);
    info->nFileIndexLow = (uint32_t)(ino & 0xFFFFFFFFu);
    return 1;
}

int32_t fo4_get_file_information_by_handle(void* handle, fo4_by_handle_file_information* out_info) {
    if (!out_info || !handle || handle == FO4_INVALID_HANDLE_VALUE) {
        fo4_set_last_error(FO4_ERR_INVALID_HANDLE);
        return 0;
    }
    int fd = fo4_file_fileno(handle);
    if (fd < 0) {
        fo4_set_last_error(FO4_ERR_INVALID_HANDLE);
        return 0;
    }
    struct stat st;
    if (fstat(fd, &st) != 0) {
        fo4_set_last_error((fo4_dword_t)(errno ? errno : EINVAL));
        return 0;
    }
    return stat_to_file_info(&st, out_info);
}

int32_t fo4_get_file_information_by_handle_ex(void* handle, uint32_t info_class, void* out_info, uint32_t buf_len, uint32_t* out_return_len) {
    if (out_return_len) *out_return_len = 0u;
    if (!handle || handle == FO4_INVALID_HANDLE_VALUE || !out_info) {
        fo4_set_last_error(FO4_ERR_INVALID_HANDLE);
        return 0;
    }
    int fd = fo4_file_fileno(handle);
    if (fd < 0) {
        fo4_set_last_error(FO4_ERR_INVALID_HANDLE);
        return 0;
    }
    struct stat st;
    if (fstat(fd, &st) != 0) {
        fo4_set_last_error((fo4_dword_t)(errno ? errno : EINVAL));
        return 0;
    }
    if (info_class == FO4_FILE_STANDARD_INFO_CLASS) {
        if (buf_len < sizeof(fo4_file_standard_info)) {
            if (out_return_len) *out_return_len = (uint32_t)sizeof(fo4_file_standard_info);
            fo4_set_last_error(FO4_ERR_INSUFFICIENT_BUFFER);
            return 0;
        }
        fo4_file_standard_info* si = (fo4_file_standard_info*)out_info;
        memset(si, 0, sizeof(*si));
        uint64_t sz = (uint64_t)st.st_size;
        si->EndOfFile = (int64_t)sz;
        si->AllocationSize = (int64_t)((sz + 4095u) & ~(uint64_t)4095u);
        si->NumberOfLinks = (uint32_t)st.st_nlink;
        si->DeletePending = 0u;
        si->Directory = S_ISDIR(st.st_mode) ? 1u : 0u;
        if (out_return_len) *out_return_len = (uint32_t)sizeof(*si);
        return 1;
    }
    if (info_class == FO4_FILE_BASIC_INFO_CLASS) {
        if (buf_len < sizeof(fo4_file_basic_info)) {
            if (out_return_len) *out_return_len = (uint32_t)sizeof(fo4_file_basic_info);
            fo4_set_last_error(FO4_ERR_INSUFFICIENT_BUFFER);
            return 0;
        }
        fo4_file_basic_info* bi = (fo4_file_basic_info*)out_info;
        memset(bi, 0, sizeof(*bi));
        bi->CreationTime = (int64_t)filetime_from_unix(time_to_unix_secs(st.st_ctime), 0);
        bi->LastAccessTime = (int64_t)filetime_from_unix(time_to_unix_secs(st.st_atime), 0);
        bi->LastWriteTime = (int64_t)filetime_from_unix(time_to_unix_secs(st.st_mtime), 0);
        bi->ChangeTime = bi->LastWriteTime;
        bi->FileAttributes = S_ISDIR(st.st_mode) ? FO4_FILE_ATTRIBUTE_DIRECTORY : FO4_FILE_ATTRIBUTE_NORMAL;
        if (out_return_len) *out_return_len = (uint32_t)sizeof(*bi);
        return 1;
    }
    fo4_set_last_error(FO4_ERR_INVALID_PARAMETER);
    return 0;
}

/* ---- Current directory / module path / drives / user ---- */
uint32_t fo4_get_current_directory_w(uint32_t buf_len, uint16_t* out_buf) {
    char utf8[512];
    uint32_t n = fo4_get_current_directory((uint32_t)sizeof(utf8), utf8);
    if (n == 0u) return 0u;
    int32_t need = fo4_utf8_to_utf16(utf8, out_buf, (int32_t)(buf_len > 0x7FFFFFFFu ? 0x7FFFFFFFu : buf_len));
    if (need < 0) return (uint32_t)(-need);
    return (uint32_t)need;
}

static char g_module_path[512];
static int   g_module_path_init = 0;

static void ensure_module_path(void) {
    if (g_module_path_init) return;
#if defined(__SWITCH__)
    strcpy(g_module_path, "sdmc:/Fallout 4 GOTY/Fallout4.exe");
#else
    char tmp[512];
    ssize_t n = readlink("/proc/self/exe", tmp, sizeof(tmp) - 1u);
    if (n > 0) {
        tmp[n] = '\0';
        strcpy(g_module_path, tmp);
    } else {
        strcpy(g_module_path, "Fallout4.exe");
    }
#endif
    g_module_path_init = 1;
}

void fo4_set_module_file_name_a(const char* path) {
    if (!path) return;
    size_t n = strlen(path);
    if (n >= sizeof(g_module_path)) n = sizeof(g_module_path) - 1u;
    memcpy(g_module_path, path, n);
    g_module_path[n] = '\0';
    g_module_path_init = 1;
}

uint32_t fo4_get_module_file_name_a(void* module, char* out_buf, uint32_t buf_len) {
    (void)module;
    ensure_module_path();
    size_t len = strlen(g_module_path);
    if (!out_buf || buf_len == 0u) {
        fo4_set_last_error(FO4_ERR_INSUFFICIENT_BUFFER);
        return (uint32_t)(len + 1u);
    }
    if (len >= buf_len) {
        memcpy(out_buf, g_module_path, buf_len);
        out_buf[buf_len - 1u] = '\0';
        fo4_set_last_error(FO4_ERR_INSUFFICIENT_BUFFER);
        return (uint32_t)(len + 1u);
    }
    memcpy(out_buf, g_module_path, len + 1u);
    return (uint32_t)len;
}

uint32_t fo4_get_module_file_name_w(void* module, uint16_t* out_buf, uint32_t buf_len) {
    (void)module;
    ensure_module_path();
    int32_t need = fo4_utf8_to_utf16(g_module_path, out_buf, (int32_t)(buf_len > 0x7FFFFFFFu ? 0x7FFFFFFFu : buf_len));
    if (need < 0) return (uint32_t)(-need);
    return (uint32_t)need;
}

uint32_t fo4_get_drive_type_a(const char* root_path) {
    if (!root_path || !root_path[0]) return FO4_DRIVE_NO_ROOT_DIR;
    if ((tolower((unsigned char)root_path[0]) == 's') && (tolower((unsigned char)root_path[1]) == 'd') &&
        (tolower((unsigned char)root_path[2]) == 'm') && (tolower((unsigned char)root_path[3]) == 'c')) {
        return FO4_DRIVE_REMOVABLE;
    }
    if ((tolower((unsigned char)root_path[0]) == 'n') && (tolower((unsigned char)root_path[1]) == 'a') &&
        (tolower((unsigned char)root_path[2]) == 'n') && (tolower((unsigned char)root_path[3]) == 'd')) {
        return FO4_DRIVE_FIXED;
    }
    if ((tolower((unsigned char)root_path[0]) == 's') && (tolower((unsigned char)root_path[1]) == 'a') &&
        (tolower((unsigned char)root_path[2]) == 't') && (tolower((unsigned char)root_path[3]) == 'a')) {
        return FO4_DRIVE_FIXED;
    }
    if (root_path[0] == '/') return FO4_DRIVE_FIXED;
    return FO4_DRIVE_UNKNOWN;
}

uint32_t fo4_get_logical_drive_strings_a(uint32_t buf_len, char* out_buf) {
    /* "sdmc:\\" NUL "nand:\\" NUL NUL (backslash form, like Windows drive roots) */
    static const char kDrives[] = { 's','d','m','c',':','\\',0,'n','a','n','d',':','\\',0,0 };
    const uint32_t required = (uint32_t)sizeof(kDrives); /* 15: includes final NUL */
    if (!out_buf || buf_len == 0u) return required;
    uint32_t copy = (buf_len < required) ? buf_len : required;
    memcpy(out_buf, kDrives, copy);
    if (buf_len < required) {
        out_buf[buf_len - 1u] = '\0';
        fo4_set_last_error(FO4_ERR_INSUFFICIENT_BUFFER);
        return required;
    }
    return required - 1u; /* payload bytes excluding the final NUL */
}

int32_t fo4_get_user_name_a(char* out_buf, uint32_t* inout_size) {
    if (!inout_size) {
        fo4_set_last_error(FO4_ERR_INVALID_PARAMETER);
        return 0;
    }
    const char* name = getenv("USERNAME");
    if (!name || !name[0]) name = getenv("USER");
    if (!name || !name[0]) name = getenv("LOGNAME");
    if (!name || !name[0]) name = "player";
    size_t len = strlen(name) + 1u;
    if (!out_buf || *inout_size < len) {
        *inout_size = (uint32_t)len;
        fo4_set_last_error(FO4_ERR_INSUFFICIENT_BUFFER);
        return 0;
    }
    memcpy(out_buf, name, len);
    *inout_size = (uint32_t)len;
    fo4_set_last_error(FO4_ERR_SUCCESS);
    return 1;
}

int32_t fo4_sh_get_folder_path_a(void* hwnd, int32_t csidl, void* token, uint32_t flags, char* out_path) {
    (void)hwnd; (void)csidl; (void)token; (void)flags;
    if (!out_path) return (int32_t)0x80070057u; /* E_INVALIDARG */
#if defined(__SWITCH__)
    const char* dir = "sdmc:/switch/fo4-nx";
#else
    const char* dir = "/tmp/fo4-nx";
#endif
    size_t len = strlen(dir) + 1u;
    memcpy(out_path, dir, len);
    return 0; /* S_OK */
}

/* ---- Time ---- */
static void now_utc(int64_t* out_sec, uint32_t* out_ms) {
    struct timespec ts;
    if (clock_gettime(CLOCK_REALTIME, &ts) != 0) {
        time_t t = time(NULL);
        *out_sec = (int64_t)t;
        *out_ms = 0u;
        return;
    }
    *out_sec = (int64_t)ts.tv_sec;
    *out_ms = (uint32_t)(ts.tv_nsec / 1000000L);
}

static void fill_systemtime_from_tm(const struct tm* tm, uint32_t ms, fo4_systemtime* st) {
    memset(st, 0, sizeof(*st));
    st->wYear = (uint16_t)(tm->tm_year + 1900);
    st->wMonth = (uint16_t)(tm->tm_mon + 1);
    st->wDayOfWeek = (uint16_t)tm->tm_wday;
    st->wDay = (uint16_t)tm->tm_mday;
    st->wHour = (uint16_t)tm->tm_hour;
    st->wMinute = (uint16_t)tm->tm_min;
    st->wSecond = (uint16_t)tm->tm_sec;
    st->wMilliseconds = (uint16_t)ms;
}

void fo4_get_system_time(fo4_systemtime* out_st) {
    if (!out_st) return;
    int64_t sec; uint32_t ms;
    now_utc(&sec, &ms);
    time_t t = (time_t)sec;
    struct tm tm;
    if (gmtime_r(&t, &tm)) {
        fill_systemtime_from_tm(&tm, ms, out_st);
    } else {
        memset(out_st, 0, sizeof(*out_st));
    }
}

void fo4_get_local_time(fo4_systemtime* out_st) {
    if (!out_st) return;
    int64_t sec; uint32_t ms;
    now_utc(&sec, &ms);
    time_t t = (time_t)sec;
    struct tm tm;
    if (localtime_r(&t, &tm)) {
        fill_systemtime_from_tm(&tm, ms, out_st);
    } else {
        memset(out_st, 0, sizeof(*out_st));
    }
}

static int st_validate(const fo4_systemtime* st) {
    if (!st) return 0;
    if (st->wMonth < 1u || st->wMonth > 12u) return 0;
    if (st->wDay < 1u || st->wDay > 31u) return 0;
    if (st->wHour > 23u || st->wMinute > 59u || st->wSecond > 60u) return 0;
    return 1;
}

static int64_t st_to_unix_secs(const fo4_systemtime* st) {
    int64_t days = days_from_civil((int)st->wYear, (unsigned)st->wMonth, (unsigned)st->wDay);
    return days * 86400LL + (int64_t)st->wHour * 3600LL + (int64_t)st->wMinute * 60LL + (int64_t)st->wSecond;
}

static void unix_secs_to_st(int64_t secs, uint32_t ms, fo4_systemtime* st) {
    int64_t days = secs / 86400LL;
    int64_t rem = secs % 86400LL;
    if (rem < 0) { rem += 86400LL; days -= 1; }
    int y = 1970; unsigned m = 1, d = 1;
    civil_from_days(days, &y, &m, &d);
    memset(st, 0, sizeof(*st));
    st->wYear = (uint16_t)y;
    st->wMonth = (uint16_t)m;
    st->wDay = (uint16_t)d;
    st->wDayOfWeek = (uint16_t)(((days + 4LL) % 7LL + 7LL) % 7LL);
    st->wHour = (uint16_t)(rem / 3600LL);
    st->wMinute = (uint16_t)((rem % 3600LL) / 60LL);
    st->wSecond = (uint16_t)(rem % 60LL);
    st->wMilliseconds = (uint16_t)ms;
}

int32_t fo4_system_time_to_file_time(const fo4_systemtime* st, fo4_filetime* out_ft) {
    if (!out_ft || !st_validate(st)) return 0;
    int64_t secs = st_to_unix_secs(st);
    uint64_t ft = filetime_from_unix(secs, (int64_t)st->wMilliseconds * 1000000LL);
    split_filetime(ft, &out_ft->dwLowDateTime, &out_ft->dwHighDateTime);
    return 1;
}

int32_t fo4_file_time_to_system_time(const fo4_filetime* ft, fo4_systemtime* out_st) {
    if (!out_st || !ft) return 0;
    uint64_t v = join_filetime(ft);
    uint64_t secs1601 = v / 10000000ULL;
    uint32_t ms = (uint32_t)((v % 10000000ULL) / 10000ULL);
    int64_t unix_secs = (int64_t)secs1601 - 11644473600LL;
    unix_secs_to_st(unix_secs, ms, out_st);
    return 1;
}

int32_t fo4_get_time_zone_information(fo4_time_zone_information* out_tz) {
    if (!out_tz) return FO4_TIME_ZONE_ID_UNKNOWN;
    memset(out_tz, 0, sizeof(*out_tz));
    time_t now = time(NULL);
    struct tm lt, gt;
    int32_t bias = 0;
    if (localtime_r(&now, &lt) && gmtime_r(&now, &gt)) {
        int64_t lsecs = days_from_civil(lt.tm_year + 1900, (unsigned)(lt.tm_mon + 1), (unsigned)lt.tm_mday) * 86400LL
                        + (int64_t)lt.tm_hour * 3600LL + (int64_t)lt.tm_min * 60LL + (int64_t)lt.tm_sec;
        int64_t gsecs = days_from_civil(gt.tm_year + 1900, (unsigned)(gt.tm_mon + 1), (unsigned)gt.tm_mday) * 86400LL
                        + (int64_t)gt.tm_hour * 3600LL + (int64_t)gt.tm_min * 60LL + (int64_t)gt.tm_sec;
        bias = (int32_t)((gsecs - lsecs) / 60LL);
    }
    out_tz->Bias = bias;
    out_tz->StandardBias = 0;
    out_tz->DaylightBias = 0;
    const char* sname = (bias == 0) ? "UTC" : "Local";
    uint16_t wname[16];
    int32_t wn = fo4_utf8_to_utf16(sname, wname, 16);
    if (wn > 0) {
        for (int32_t i = 0; i < wn && i < 31; ++i) {
            out_tz->StandardName[i] = wname[i];
            out_tz->DaylightName[i] = wname[i];
        }
    }
    return FO4_TIME_ZONE_ID_UNKNOWN;
}

static int32_t current_bias_minutes(void) {
    fo4_time_zone_information tz;
    (void)fo4_get_time_zone_information(&tz);
    return tz.Bias;
}

int32_t fo4_system_time_to_tz_specific_local_time(const fo4_time_zone_information* tz, const fo4_systemtime* utc_st, fo4_systemtime* out_local_st) {
    if (!out_local_st || !st_validate(utc_st)) return 0;
    int32_t bias = tz ? tz->Bias : current_bias_minutes();
    if (tz) bias += tz->StandardBias;
    int64_t secs = st_to_unix_secs(utc_st) - (int64_t)bias * 60LL;
    unix_secs_to_st(secs, utc_st->wMilliseconds, out_local_st);
    return 1;
}

int32_t fo4_file_time_to_local_file_time(const fo4_filetime* ft, fo4_filetime* out_local_ft) {
    if (!ft || !out_local_ft) return 0;
    fo4_systemtime st;
    if (!fo4_file_time_to_system_time(ft, &st)) return 0;
    int32_t bias = current_bias_minutes();
    int64_t secs = st_to_unix_secs(&st) - (int64_t)bias * 60LL;
    uint64_t lft = filetime_from_unix(secs, (int64_t)st.wMilliseconds * 1000000LL);
    split_filetime(lft, &out_local_ft->dwLowDateTime, &out_local_ft->dwHighDateTime);
    return 1;
}

int32_t fo4_local_file_time_to_file_time(const fo4_filetime* local_ft, fo4_filetime* out_ft) {
    if (!local_ft || !out_ft) return 0;
    fo4_systemtime st;
    if (!fo4_file_time_to_system_time(local_ft, &st)) return 0;
    int32_t bias = current_bias_minutes();
    int64_t secs = st_to_unix_secs(&st) + (int64_t)bias * 60LL;
    uint64_t uft = filetime_from_unix(secs, (int64_t)st.wMilliseconds * 1000000LL);
    split_filetime(uft, &out_ft->dwLowDateTime, &out_ft->dwHighDateTime);
    return 1;
}