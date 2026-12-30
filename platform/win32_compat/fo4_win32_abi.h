#pragma once
/*
 * Win32 ABI struct layouts shared by the fo4-nx portable runtime and the
 * AArch64 COFF shim (p030).
 *
 * Field order, field names, and padding match MSVC ARM64 exactly (natural
 * alignment, 4-byte DWORD/LONG, 8-byte pointers, 16-bit WCHAR). The game's
 * own <windows.h> header is never included by runtime sources.
 */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef FO4_MAX_PATH
#define FO4_MAX_PATH 260
#endif

#define FO4_INVALID_HANDLE_VALUE      ((void*)(intptr_t)-1)
#define FO4_INVALID_FILE_ATTRIBUTES   0xFFFFFFFFu
#define FO4_FILE_ATTRIBUTE_READONLY   0x00000001u
#define FO4_FILE_ATTRIBUTE_HIDDEN     0x00000002u
#define FO4_FILE_ATTRIBUTE_SYSTEM     0x00000004u
#define FO4_FILE_ATTRIBUTE_DIRECTORY  0x00000010u
#define FO4_FILE_ATTRIBUTE_ARCHIVE    0x00000020u
#define FO4_FILE_ATTRIBUTE_NORMAL     0x00000080u
#define FO4_FILE_ATTRIBUTE_TEMPORARY  0x00000100u

#define FO4_DRIVE_UNKNOWN     0u
#define FO4_DRIVE_NO_ROOT_DIR 1u
#define FO4_DRIVE_REMOVABLE   2u
#define FO4_DRIVE_FIXED       3u
#define FO4_DRIVE_REMOTE      4u
#define FO4_DRIVE_CDROM       5u
#define FO4_DRIVE_RAMDISK     6u

#define FO4_ERR_SUCCESS             0u
#define FO4_ERR_FILE_NOT_FOUND      2u
#define FO4_ERR_PATH_NOT_FOUND      3u
#define FO4_ERR_ACCESS_DENIED       5u
#define FO4_ERR_INVALID_HANDLE      6u
#define FO4_ERR_NOT_ENOUGH_MEMORY   8u
#define FO4_ERR_NO_MORE_FILES       18u
#define FO4_ERR_NOT_SUPPORTED       50u
#define FO4_ERR_INVALID_PARAMETER   87u
#define FO4_ERR_INSUFFICIENT_BUFFER 122u
#define FO4_ERR_MOD_NOT_FOUND       126u
#define FO4_ERR_PROC_NOT_FOUND      127u
#define FO4_ERR_ALREADY_EXISTS      183u
#define FO4_ERR_FILENAME_EXCED_RANGE 206u
#define FO4_ERR_MORE_DATA           234u
#define FO4_ERR_TOO_MANY_POSTS      298u
#define FO4_ERR_NOT_OWNER           288u

#define FO4_FILE_BASIC_INFO_CLASS    0u
#define FO4_FILE_STANDARD_INFO_CLASS 1u

#define FO4_TIME_ZONE_ID_UNKNOWN 0u
#define FO4_TIME_ZONE_ID_STANDARD 1u
#define FO4_TIME_ZONE_ID_DAYLIGHT 2u

#define FO4_FINDATTR_DIRECTORY 0x10u

typedef struct fo4_filetime {
    uint32_t dwLowDateTime;
    uint32_t dwHighDateTime;
} fo4_filetime;

typedef struct fo4_systemtime {
    uint16_t wYear;
    uint16_t wMonth;
    uint16_t wDayOfWeek;
    uint16_t wDay;
    uint16_t wHour;
    uint16_t wMinute;
    uint16_t wSecond;
    uint16_t wMilliseconds;
} fo4_systemtime;

typedef struct fo4_win32_find_data_a {
    uint32_t dwFileAttributes;
    fo4_filetime ftCreationTime;
    fo4_filetime ftLastAccessTime;
    fo4_filetime ftLastWriteTime;
    uint32_t nFileSizeHigh;
    uint32_t nFileSizeLow;
    uint32_t dwReserved0;
    uint32_t dwReserved1;
    char cFileName[FO4_MAX_PATH];
    char cAlternateFileName[14];
} fo4_win32_find_data_a;

typedef struct fo4_win32_find_data_w {
    uint32_t dwFileAttributes;
    fo4_filetime ftCreationTime;
    fo4_filetime ftLastAccessTime;
    fo4_filetime ftLastWriteTime;
    uint32_t nFileSizeHigh;
    uint32_t nFileSizeLow;
    uint32_t dwReserved0;
    uint32_t dwReserved1;
    uint16_t cFileName[FO4_MAX_PATH];
    uint16_t cAlternateFileName[14];
} fo4_win32_find_data_w;

typedef struct fo4_by_handle_file_information {
    uint32_t dwFileAttributes;
    fo4_filetime ftCreationTime;
    fo4_filetime ftLastAccessTime;
    fo4_filetime ftLastWriteTime;
    uint32_t dwVolumeSerialNumber;
    uint32_t nFileSizeHigh;
    uint32_t nFileSizeLow;
    uint32_t nNumberOfLinks;
    uint32_t nFileIndexHigh;
    uint32_t nFileIndexLow;
} fo4_by_handle_file_information;

typedef struct fo4_memory_status_ex {
    uint32_t dwLength;
    uint32_t dwMemoryLoad;
    uint64_t ullTotalPhys;
    uint64_t ullAvailPhys;
    uint64_t ullTotalPageFile;
    uint64_t ullAvailPageFile;
    uint64_t ullTotalVirtual;
    uint64_t ullAvailVirtual;
    uint64_t ullAvailExtendedVirtual;
} fo4_memory_status_ex;

typedef struct fo4_file_basic_info {
    int64_t CreationTime;
    int64_t LastAccessTime;
    int64_t LastWriteTime;
    int64_t ChangeTime;
    uint32_t FileAttributes;
} fo4_file_basic_info;

typedef struct fo4_file_standard_info {
    int64_t AllocationSize;
    int64_t EndOfFile;
    uint32_t NumberOfLinks;
    uint8_t DeletePending;
    uint8_t Directory;
} fo4_file_standard_info;

typedef struct fo4_time_zone_information {
    int32_t Bias;
    uint16_t StandardName[32];
    fo4_systemtime StandardDate;
    int32_t StandardBias;
    uint16_t DaylightName[32];
    fo4_systemtime DaylightDate;
    int32_t DaylightBias;
} fo4_time_zone_information;

/* struct __timeb64 (MSVC CRT _ftime64) */
typedef struct fo4_timeb64 {
    int64_t time;
    uint16_t millitm;
    int16_t timezone;
    int16_t dstflag;
} fo4_timeb64;

/* struct _stat64 (MSVC CRT _wstat64), exact 56-byte layout */
typedef struct fo4_stat64 {
    uint32_t st_dev;
    uint16_t st_ino;
    uint16_t st_mode;
    int16_t  st_nlink;
    int16_t  st_uid;
    int16_t  st_gid;
    uint32_t st_rdev;
    int64_t  st_size;
    int64_t  atime;
    int64_t  mtime;
    int64_t  ctime;
} fo4_stat64;

#ifdef __cplusplus
}
#endif