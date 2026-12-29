#pragma once
/*
 * Portable Win32 HANDLE table, buffered file I/O (64 KiB for Switch SD),
 * Event objects, and Thread launch/wait primitives for fo4-nx (P2).
 *
 * Compiles cleanly with -Wall -Wextra -Werror on POSIX hosts and Switch libnx.
 */
#include "fo4_win32_core.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FO4_INVALID_HANDLE ((fo4_handle_t)(intptr_t)-1)
#define FO4_WAIT_OBJECT_0  0x00000000u
#define FO4_WAIT_TIMEOUT   0x00000102u
#define FO4_WAIT_FAILED    0xFFFFFFFFu
#define FO4_INFINITE       0xFFFFFFFFu

#define FO4_GENERIC_READ   0x80000000u
#define FO4_GENERIC_WRITE  0x40000000u

#define FO4_CREATE_NEW        1u
#define FO4_CREATE_ALWAYS     2u
#define FO4_OPEN_EXISTING     3u
#define FO4_OPEN_ALWAYS       4u
#define FO4_TRUNCATE_EXISTING 5u

#define FO4_FILE_BEGIN   0u
#define FO4_FILE_CURRENT 1u
#define FO4_FILE_END     2u

#define FO4_IO_BUF_SIZE (64u * 1024u)

typedef fo4_dword_t (*fo4_thread_entry_fn)(void* param);

/* File I/O (normalizes '\\' -> '/' and applies 64 KiB read/write buffer) */
fo4_handle_t fo4_create_file(const char* path, fo4_dword_t access, fo4_dword_t creation_disp);
fo4_bool_t   fo4_read_file(fo4_handle_t h, void* buf, fo4_dword_t bytes_to_read, fo4_dword_t* out_read);
fo4_bool_t   fo4_write_file(fo4_handle_t h, const void* buf, fo4_dword_t bytes_to_write, fo4_dword_t* out_written);
fo4_bool_t   fo4_set_file_pointer_ex(fo4_handle_t h, fo4_i64_t distance, fo4_i64_t* out_pos, fo4_dword_t method);
fo4_bool_t   fo4_get_file_size_ex(fo4_handle_t h, fo4_i64_t* out_size);

/* Raw file descriptor behind a file HANDLE (-1 when not a file handle) */
int32_t      fo4_file_fileno(fo4_handle_t h);

/* Events (manual-reset and auto-reset) */
fo4_handle_t fo4_create_event(fo4_bool_t manual_reset, fo4_bool_t initial_state);
fo4_bool_t   fo4_set_event(fo4_handle_t h);
fo4_bool_t   fo4_reset_event(fo4_handle_t h);

/* Mutexes (recursive-owner semantics, optional process-wide name) and semaphores */
fo4_handle_t fo4_create_mutex(const char* name, fo4_bool_t initial_owner);
fo4_bool_t   fo4_release_mutex(fo4_handle_t h);
fo4_handle_t fo4_create_semaphore(int32_t initial_count, int32_t max_count, const char* name);
fo4_bool_t   fo4_release_semaphore(fo4_handle_t h, int32_t release_count, int32_t* out_previous);

/* Threads and unified wait/close */
fo4_handle_t fo4_create_thread(fo4_thread_entry_fn entry, void* param, fo4_dword_t* out_tid);
fo4_dword_t  fo4_wait_for_single_object(fo4_handle_t h, fo4_dword_t timeout_ms);
fo4_dword_t  fo4_wait_for_single_object_ex(fo4_handle_t h, fo4_dword_t timeout_ms, fo4_bool_t alertable);
void         fo4_exit_thread(fo4_dword_t exit_code);
fo4_bool_t   fo4_get_exit_code_thread(fo4_handle_t h, fo4_dword_t* out_code);
fo4_bool_t   fo4_set_thread_priority(fo4_handle_t h, int32_t priority);
fo4_dword_t  fo4_resume_thread(fo4_handle_t h);
fo4_bool_t   fo4_terminate_thread(fo4_handle_t h, fo4_dword_t exit_code);
fo4_bool_t   fo4_close_handle(fo4_handle_t h);

#ifdef __cplusplus
}
#endif
