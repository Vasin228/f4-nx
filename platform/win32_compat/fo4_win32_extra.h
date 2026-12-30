#pragma once
/*
 * Extended portable Win32 / MSVC-runtime helpers for fo4-nx (P2).
 *
 * Implements the remaining real KERNEL32/USER32/ole32/MSVC static-init symbols
 * surfaced by the full 25,010-object lld-link-18 dry-run (`p015`).
 */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct fo4_win32_sysinfo {
    uint32_t oem_id;
    uint32_t page_size;
    void*    min_app_addr;
    void*    max_app_addr;
    uint64_t active_proc_mask;
    uint32_t num_processors;
    uint32_t processor_type;
    uint32_t alloc_granularity;
    uint16_t processor_level;
    uint16_t processor_revision;
} fo4_win32_sysinfo;

/* MSVC thread-safe magic-static initialization (epoch lives in fo4_crt_abi.c) */
extern int32_t _Init_thread_epoch;
#define fo4_init_thread_epoch _Init_thread_epoch
void fo4_init_thread_header(int32_t* p_once);
void fo4_init_thread_footer(int32_t* p_once);
void fo4_init_thread_abort(int32_t* p_once);

/* Heap / COM task allocator */
void*    fo4_get_process_heap(void);
void*    fo4_heap_alloc(void* heap, uint32_t flags, size_t bytes);
int32_t  fo4_heap_free(void* heap, uint32_t flags, void* ptr);
void*    fo4_cotask_alloc(size_t bytes);
void     fo4_cotask_free(void* ptr);
void*    fo4_local_free(void* ptr);

/* Pointer encoding & diagnostics */
void*    fo4_encode_pointer(void* ptr);
void*    fo4_decode_pointer(void* ptr);
int32_t  fo4_is_debugger_present(void);
void     fo4_output_debug_string(const char* msg);

/* Process / thread pseudo-handles & sysinfo */
void*    fo4_get_current_process(void);
void*    fo4_get_current_thread(void);
void     fo4_get_system_info(fo4_win32_sysinfo* out_info);

/* Filesystem helpers (normalize '\\' -> '/') */
uint32_t fo4_get_file_attributes(const char* path);
int32_t  fo4_create_directory(const char* path);
int32_t  fo4_delete_file(const char* path);
int32_t  fo4_copy_file(const char* src, const char* dst, int32_t fail_if_exists);
uint32_t fo4_get_current_directory(uint32_t buf_len, char* out_buf);

/* File-time comparison helper */
int32_t  fo4_compare_filetime(uint64_t a, uint64_t b);

/* UTF-16 -> UTF-8 helper (ASCII + BMP safe, no external iconv dependency) */
int32_t  fo4_wide_to_utf8(const uint16_t* src, int32_t src_len, char* dst, int32_t dst_len);

/* Misc Win32 (p030): diagnostics, dynamic modules, GDI info, COM, WinSock-facing helpers */
void     fo4_debug_break(void);
uint32_t fo4_format_message_a(uint32_t flags, const void* source, uint32_t message_id, uint32_t language_id, char* buffer, uint32_t size, void* args);
int32_t  fo4_lstrlen_w(const uint16_t* str);
void*    fo4_load_library_a(const char* file_name);
void*    fo4_get_proc_address(void* module, const char* proc_name);
int32_t  fo4_free_library(void* module);
void*    fo4_get_dc(void* hwnd);
int32_t  fo4_get_device_caps(void* hdc, int32_t index);
int16_t  fo4_get_async_key_state(int32_t vkey);
int32_t  fo4_co_create_instance(const void* clsid, void* outer, uint32_t cls_ctx, const void* riid, void** out_obj);
int32_t  fo4_co_set_proxy_blanket(void* proxy, uint32_t authn_svc, uint32_t authz_svc, void* server_princ_name, uint32_t authn_level, uint32_t imp_level, void* auth_info, uint32_t capabilities);

int32_t  fo4_global_memory_status_ex(void* out_status);
int32_t  fo4_message_box_a(void* hwnd, const char* text, const char* caption, uint32_t type);

/* WinMain boot-chain window / COM / message-pump helpers */
int32_t  fo4_co_initialize(void* reserved);
void     fo4_co_uninitialize(void);
void*    fo4_find_window(const char* class_name, const char* window_name);
void*    fo4_get_active_window(void);
int32_t  fo4_set_foreground_window(void* hwnd);
void*    fo4_set_unhandled_exception_filter(void* filter);
int32_t  fo4_peek_message(void* msg, void* hwnd, uint32_t msg_min, uint32_t msg_max, uint32_t remove_msg);
int32_t  fo4_translate_message(const void* msg);
int64_t  fo4_dispatch_message(const void* msg);

#ifdef __cplusplus
}
#endif
