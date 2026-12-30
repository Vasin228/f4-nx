#pragma once
/*
 * Portable Win32 filesystem enumeration, file/handle info, drives, user,
 * module path, and FILETIME/SYSTEMTIME helpers for fo4-nx (p030).
 *
 * Backed by POSIX opendir/stat/fstat on host and Switch libnx/newlib.
 */
#include "fo4_win32_abi.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- FindFirstFile / FindNextFile / FindClose ---- */
void*    fo4_find_first_file_a(const char* pattern, fo4_win32_find_data_a* out_data);
void*    fo4_find_first_file_w(const uint16_t* pattern, fo4_win32_find_data_w* out_data);
int32_t  fo4_find_next_file_a(void* find_handle, fo4_win32_find_data_a* out_data);
int32_t  fo4_find_next_file_w(void* find_handle, fo4_win32_find_data_w* out_data);
int32_t  fo4_find_close(void* find_handle);

/* ---- File attributes / handle info ---- */
uint32_t fo4_get_file_attributes_w(const uint16_t* path);
int32_t  fo4_set_file_attributes_a(const char* path, uint32_t attrs);
void*    fo4_create_file_w(const uint16_t* path, uint32_t access, uint32_t creation_disp);
int32_t  fo4_get_file_information_by_handle(void* handle, fo4_by_handle_file_information* out_info);
int32_t  fo4_get_file_information_by_handle_ex(void* handle, uint32_t info_class, void* out_info, uint32_t buf_len, uint32_t* out_return_len);

/* ---- Directory / module path / drive / user info ---- */
uint32_t fo4_get_current_directory_w(uint32_t buf_len, uint16_t* out_buf);
uint32_t fo4_get_module_file_name_a(void* module, char* out_buf, uint32_t buf_len);
uint32_t fo4_get_module_file_name_w(void* module, uint16_t* out_buf, uint32_t buf_len);
void     fo4_set_module_file_name_a(const char* path);
uint32_t fo4_get_drive_type_a(const char* root_path);
uint32_t fo4_get_logical_drive_strings_a(uint32_t buf_len, char* out_buf);
int32_t  fo4_get_user_name_a(char* out_buf, uint32_t* inout_size);
int32_t  fo4_sh_get_folder_path_a(void* hwnd, int32_t csidl, void* token, uint32_t flags, char* out_path);

/* ---- UTF-8 <-> UTF-16 helpers ---- */
int32_t  fo4_utf8_to_utf16(const char* src, uint16_t* dst, int32_t dst_cap);

/* ---- Time ---- */
void     fo4_get_system_time(fo4_systemtime* out_st);
void     fo4_get_local_time(fo4_systemtime* out_st);
int32_t  fo4_system_time_to_file_time(const fo4_systemtime* st, fo4_filetime* out_ft);
int32_t  fo4_file_time_to_system_time(const fo4_filetime* ft, fo4_systemtime* out_st);
int32_t  fo4_file_time_to_local_file_time(const fo4_filetime* ft, fo4_filetime* out_local_ft);
int32_t  fo4_local_file_time_to_file_time(const fo4_filetime* local_ft, fo4_filetime* out_ft);
int32_t  fo4_get_time_zone_information(fo4_time_zone_information* out_tz);
int32_t  fo4_system_time_to_tz_specific_local_time(const fo4_time_zone_information* tz, const fo4_systemtime* utc_st, fo4_systemtime* out_local_st);

#ifdef __cplusplus
}
#endif