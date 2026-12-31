/*
 * AArch64 COFF Win32/Input/CRT import shim for fo4-nx (p030).
 *
 * Compiled with `clang -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18`
 * (and with devkitA64 for the real Switch ELF link) so `lld-link-18 /machine:arm64`
 * resolves all implemented Win32/XInput/WINMM symbols directly to our portable
 * `fo4_*` runtime implementations.
 */
#include <stdint.h>

#include "fo4_win32_abi.h"
#include "fo4_win32_core.h"
#include "fo4_win32_extra.h"
#include "fo4_win32_fs_sync.h"
#include "fo4_win32_io.h"
#include "fo4_input_time.h"

/* Window / COM / message pump (boot chain) */
int32_t CoInitialize(void* reserved) { return fo4_co_initialize(reserved); }
void    CoUninitialize(void) { fo4_co_uninitialize(); }
void*   FindWindowA(const char* c, const char* w) { return fo4_find_window(c, w); }
void*   GetActiveWindow(void) { return fo4_get_active_window(); }
int32_t SetForegroundWindow(void* hwnd) { return fo4_set_foreground_window(hwnd); }
void*   SetUnhandledExceptionFilter(void* filter) { return fo4_set_unhandled_exception_filter(filter); }
int32_t PeekMessageA(void* msg, void* hwnd, uint32_t mn, uint32_t mx, uint32_t rm) { return fo4_peek_message(msg, hwnd, mn, mx, rm); }
int32_t TranslateMessage(const void* msg) { return fo4_translate_message(msg); }
int64_t DispatchMessageA(const void* msg) { return fo4_dispatch_message(msg); }
int32_t ClientToScreen(void* hwnd, void* pt) { (void)hwnd; (void)pt; return 1; }
int32_t SetCursorPos(int32_t x, int32_t y) { (void)x; (void)y; return 1; }
int32_t GetClipCursor(void* rect) { if (rect) { int32_t* p = (int32_t*)rect; for (int i = 0; i < 4; ++i) p[i] = 0; } return 1; }
int32_t ClipCursor(const void* rect) { (void)rect; return 1; }
void*   GetForegroundWindow(void) { return fo4_get_active_window(); }
int32_t GetClientRect(void* hwnd, void* rect) {
    (void)hwnd;
    if (rect) { int32_t* p = (int32_t*)rect; p[0] = 0; p[1] = 0; p[2] = 1280; p[3] = 720; }
    return 1;
}
int32_t GetWindowRect(void* hwnd, void* rect) {
    (void)hwnd;
    if (rect) { int32_t* p = (int32_t*)rect; p[0] = 0; p[1] = 0; p[2] = 1280; p[3] = 720; }
    return 1;
}
uint16_t RtlCaptureStackBackTrace(uint32_t frames_to_skip, uint32_t frames_to_capture, void** back_trace, uint32_t* back_trace_hash) {
    (void)frames_to_skip;
    if (back_trace && frames_to_capture) {
        for (uint32_t i = 0; i < frames_to_capture; ++i) back_trace[i] = 0;
    }
    if (back_trace_hash) *back_trace_hash = 0;
    return 0;
}

/* Core timing, TLS, threads, sync, memory */
void     Sleep(uint32_t ms) { fo4_sleep_ms(ms); }
int32_t  SwitchToThread(void) { return fo4_switch_to_thread(); }
uint32_t GetLastError(void) { return fo4_get_last_error(); }
void     SetLastError(uint32_t err) { fo4_set_last_error(err); }
uint32_t GetCurrentThreadId(void) { return fo4_get_current_thread_id(); }
uint32_t GetTickCount(void) { return fo4_get_tick_count(); }
uint64_t GetTickCount64(void) { return fo4_get_tick_count64(); }
int32_t  QueryPerformanceCounter(int64_t* out) { return fo4_qpc(out); }
int32_t  QueryPerformanceFrequency(int64_t* out) { return fo4_qpf(out); }

void     InitializeCriticalSection(fo4_critical_section* cs) { fo4_cs_init(cs); }
int32_t  InitializeCriticalSectionAndSpinCount(fo4_critical_section* cs, uint32_t spin) { return fo4_cs_init_spin(cs, spin); }
void     DeleteCriticalSection(fo4_critical_section* cs) { fo4_cs_destroy(cs); }
void     EnterCriticalSection(fo4_critical_section* cs) { fo4_cs_enter(cs); }
int32_t  TryEnterCriticalSection(fo4_critical_section* cs) { return fo4_cs_try_enter(cs); }
void     LeaveCriticalSection(fo4_critical_section* cs) { fo4_cs_leave(cs); }

void     InitializeSRWLock(fo4_srwlock* l) { fo4_srw_init(l); }
void     AcquireSRWLockExclusive(fo4_srwlock* l) { fo4_srw_lock_exclusive(l); }
void     ReleaseSRWLockExclusive(fo4_srwlock* l) { fo4_srw_unlock_exclusive(l); }
void     AcquireSRWLockShared(fo4_srwlock* l) { fo4_srw_lock_shared(l); }
void     ReleaseSRWLockShared(fo4_srwlock* l) { fo4_srw_unlock_shared(l); }

uint32_t TlsAlloc(void) { return fo4_tls_alloc(); }
void*    TlsGetValue(uint32_t idx) { return fo4_tls_get(idx); }
int32_t  TlsSetValue(uint32_t idx, void* v) { return fo4_tls_set(idx, v); }
int32_t  TlsFree(uint32_t idx) { return fo4_tls_free(idx); }

void*    VirtualAlloc(void* addr, size_t sz, uint32_t t, uint32_t p) { return fo4_virtual_alloc(addr, sz, t, p); }
int32_t  VirtualFree(void* addr, size_t sz, uint32_t t) { return fo4_virtual_free(addr, sz, t); }
int32_t  VirtualProtect(void* addr, size_t sz, uint32_t np, uint32_t* op) { return fo4_virtual_protect(addr, sz, np, op); }

/* File I/O, Events, Threads */
void*    CreateFileA(const char* path, uint32_t access, uint32_t share, void* sa, uint32_t disp, uint32_t flags, void* tmpl) { (void)share; (void)sa; (void)flags; (void)tmpl; return fo4_create_file(path, access, disp); }
int32_t  ReadFile(void* h, void* buf, uint32_t n, uint32_t* out_n, void* ov) { (void)ov; return fo4_read_file(h, buf, n, out_n); }
int32_t  WriteFile(void* h, const void* buf, uint32_t n, uint32_t* out_n, void* ov) { (void)ov; return fo4_write_file(h, buf, n, out_n); }
int32_t  SetFilePointerEx(void* h, int64_t dist, int64_t* out_pos, uint32_t method) { return fo4_set_file_pointer_ex(h, dist, out_pos, method); }
int32_t  GetFileSizeEx(void* h, int64_t* out_sz) { return fo4_get_file_size_ex(h, out_sz); }
void*    CreateEventA(void* sa, int32_t manual, int32_t init, const char* name) { (void)sa; (void)name; return fo4_create_event(manual, init); }
int32_t  SetEvent(void* h) { return fo4_set_event(h); }
int32_t  ResetEvent(void* h) { return fo4_reset_event(h); }
void*    CreateThread(void* sa, size_t stack, fo4_thread_entry_fn fn, void* param, uint32_t flags, uint32_t* out_tid) { (void)sa; (void)stack; (void)flags; return fo4_create_thread(fn, param, out_tid); }
uint32_t WaitForSingleObject(void* h, uint32_t ms) { return fo4_wait_for_single_object(h, ms); }
int32_t  CloseHandle(void* h) { return fo4_close_handle(h); }

/* Extra Win32 / Heap / COM / FS / MSVC static init */
void     _Init_thread_header(int32_t* p) { fo4_init_thread_header(p); }
void     _Init_thread_footer(int32_t* p) { fo4_init_thread_footer(p); }
void     _Init_thread_abort(int32_t* p) { fo4_init_thread_abort(p); }
void*    GetProcessHeap(void) { return fo4_get_process_heap(); }
void*    HeapAlloc(void* h, uint32_t f, size_t sz) { return fo4_heap_alloc(h, f, sz); }
int32_t  HeapFree(void* h, uint32_t f, void* p) { return fo4_heap_free(h, f, p); }
void*    CoTaskMemAlloc(size_t sz) { return fo4_cotask_alloc(sz); }
void     CoTaskMemFree(void* p) { fo4_cotask_free(p); }
void*    LocalFree(void* p) { return fo4_local_free(p); }
void*    EncodePointer(void* p) { return fo4_encode_pointer(p); }
void*    DecodePointer(void* p) { return fo4_decode_pointer(p); }
int32_t  IsDebuggerPresent(void) { return fo4_is_debugger_present(); }
void     OutputDebugStringA(const char* s) { fo4_output_debug_string(s); }
void*    GetCurrentProcess(void) { return fo4_get_current_process(); }
void*    GetCurrentThread(void) { return fo4_get_current_thread(); }
void     GetSystemInfo(fo4_win32_sysinfo* si) { fo4_get_system_info(si); }
uint32_t GetFileAttributesA(const char* p) { return fo4_get_file_attributes(p); }
uint32_t GetPrivateProfileStringA(const char* app, const char* key, const char* def, char* out, uint32_t size, const char* file) {
    uint32_t n = 0u;
    (void)app; (void)key; (void)file;
    if (!out || size == 0u) return 0u;
    if (def) { while (def[n] && n + 1u < size) { out[n] = def[n]; ++n; } }
    out[n] = 0;
    return n;
}
int32_t  CreateDirectoryA(const char* p, void* sa) { (void)sa; return fo4_create_directory(p); }
int32_t  DeleteFileA(const char* p) { return fo4_delete_file(p); }
int32_t  CopyFileA(const char* s, const char* d, int32_t fail) { return fo4_copy_file(s, d, fail); }
uint32_t GetCurrentDirectoryA(uint32_t n, char* buf) { return fo4_get_current_directory(n, buf); }
int32_t  CompareFileTime(const uint64_t* a, const uint64_t* b) { return fo4_compare_filetime(a ? *a : 0u, b ? *b : 0u); }
int32_t  WideCharToMultiByte(uint32_t cp, uint32_t flags, const uint16_t* src, int32_t sl, char* dst, int32_t dl, const char* def, int32_t* used) { (void)cp; (void)flags; (void)def; if (used) *used = 0; return fo4_wide_to_utf8(src, sl, dst, dl); }

/* XINPUT1_3 & WINMM */
void     XInputEnable(int32_t enable) { fo4_xinput_enable(enable); }
uint32_t XInputGetState(uint32_t idx, fo4_xinput_state* st) { return fo4_xinput_get_state(idx, st); }
uint32_t XInputSetState(uint32_t idx, const fo4_xinput_vibration* vib) { return fo4_xinput_set_state(idx, vib); }
uint32_t timeBeginPeriod(uint32_t ms) { return fo4_time_begin_period(ms); }
uint32_t timeEndPeriod(uint32_t ms) { return fo4_time_end_period(ms); }
uint32_t timeGetTime(void) { return fo4_time_get_time(); }
uint32_t timeGetDevCaps(fo4_timecaps* caps, uint32_t sz) { return fo4_time_get_dev_caps(caps, sz); }

/* ---- p030: directory enumeration / file info / attributes ---- */
void*    FindFirstFileA(const char* pattern, fo4_win32_find_data_a* out_data) { return fo4_find_first_file_a(pattern, out_data); }
void*    FindFirstFileW(const uint16_t* pattern, fo4_win32_find_data_w* out_data) { return fo4_find_first_file_w(pattern, out_data); }
int32_t  FindNextFileA(void* find_handle, fo4_win32_find_data_a* out_data) { return fo4_find_next_file_a(find_handle, out_data); }
int32_t  FindNextFileW(void* find_handle, fo4_win32_find_data_w* out_data) { return fo4_find_next_file_w(find_handle, out_data); }
int32_t  FindClose(void* find_handle) { return fo4_find_close(find_handle); }
uint32_t GetFileAttributesW(const uint16_t* path) { return fo4_get_file_attributes_w(path); }
int32_t  SetFileAttributesA(const char* path, uint32_t attrs) { return fo4_set_file_attributes_a(path, attrs); }
void*    CreateFileW(const uint16_t* path, uint32_t access, uint32_t share, void* sa, uint32_t disp, uint32_t flags, void* tmpl) { (void)share; (void)sa; (void)flags; (void)tmpl; return fo4_create_file_w(path, access, disp); }
uint32_t GetCurrentDirectoryW(uint32_t buf_len, uint16_t* out_buf) { return fo4_get_current_directory_w(buf_len, out_buf); }
uint32_t GetModuleFileNameA(void* module, char* out_buf, uint32_t buf_len) { return fo4_get_module_file_name_a(module, out_buf, buf_len); }
uint32_t GetModuleFileNameW(void* module, uint16_t* out_buf, uint32_t buf_len) { return fo4_get_module_file_name_w(module, out_buf, buf_len); }
int32_t  GetFileInformationByHandle(void* handle, fo4_by_handle_file_information* out_info) { return fo4_get_file_information_by_handle(handle, out_info); }
int32_t  GetFileInformationByHandleEx(void* handle, uint32_t info_class, void* out_info, uint32_t buf_len, uint32_t* out_return_len) { return fo4_get_file_information_by_handle_ex(handle, info_class, out_info, buf_len, out_return_len); }
uint32_t GetDriveTypeA(const char* root_path) { return fo4_get_drive_type_a(root_path); }
uint32_t GetLogicalDriveStringsA(uint32_t buf_len, char* out_buf) { return fo4_get_logical_drive_strings_a(buf_len, out_buf); }
int32_t  GetUserNameA(char* out_buf, uint32_t* inout_size) { return fo4_get_user_name_a(out_buf, inout_size); }

/* ---- p030: FILETIME / SYSTEMTIME / time zone ---- */
void     GetSystemTime(fo4_systemtime* out_st) { fo4_get_system_time(out_st); }
void     GetLocalTime(fo4_systemtime* out_st) { fo4_get_local_time(out_st); }
int32_t  SystemTimeToFileTime(const fo4_systemtime* st, fo4_filetime* out_ft) { return fo4_system_time_to_file_time(st, out_ft); }
int32_t  FileTimeToSystemTime(const fo4_filetime* ft, fo4_systemtime* out_st) { return fo4_file_time_to_system_time(ft, out_st); }
int32_t  FileTimeToLocalFileTime(const fo4_filetime* ft, fo4_filetime* out_local_ft) { return fo4_file_time_to_local_file_time(ft, out_local_ft); }
int32_t  LocalFileTimeToFileTime(const fo4_filetime* local_ft, fo4_filetime* out_ft) { return fo4_local_file_time_to_file_time(local_ft, out_ft); }
uint32_t GetTimeZoneInformation(fo4_time_zone_information* out_tz) { return fo4_get_time_zone_information(out_tz); }
int32_t  SystemTimeToTzSpecificLocalTime(const fo4_time_zone_information* tz, const fo4_systemtime* utc_st, fo4_systemtime* out_local_st) { return fo4_system_time_to_tz_specific_local_time(tz, utc_st, out_local_st); }

/* ---- p030: mutexes / semaphores / alertable wait ---- */
void*    CreateMutexA(void* sa, int32_t initial_owner, const char* name) { (void)sa; return fo4_create_mutex(name, initial_owner); }
int32_t  ReleaseMutex(void* h) { return fo4_release_mutex(h); }
void*    CreateSemaphoreA(void* sa, int32_t initial, int32_t max_count, const char* name) { (void)sa; return fo4_create_semaphore(initial, max_count, name); }
void*    CreateSemaphoreW(void* sa, int32_t initial, int32_t max_count, const uint16_t* name) {
    (void)sa;
    if (!name) return fo4_create_semaphore(initial, max_count, NULL);
    char utf8[256];
    if (fo4_wide_to_utf8(name, -1, utf8, (int32_t)sizeof(utf8)) <= 0) utf8[0] = '\0';
    return fo4_create_semaphore(initial, max_count, utf8);
}
int32_t  ReleaseSemaphore(void* h, int32_t release, int32_t* out_prev) { return fo4_release_semaphore(h, release, out_prev); }
uint32_t WaitForSingleObjectEx(void* h, uint32_t timeout_ms, int32_t alertable) { return fo4_wait_for_single_object_ex(h, timeout_ms, alertable); }

/* ---- p030: thread lifecycle extras ---- */
void     ExitThread(uint32_t exit_code) { fo4_exit_thread(exit_code); }
int32_t  GetExitCodeThread(void* h, uint32_t* out_code) { return fo4_get_exit_code_thread(h, out_code); }
int32_t  SetThreadPriority(void* h, int32_t priority) { return fo4_set_thread_priority(h, priority); }
uint32_t SuspendThread(void* h) { (void)h; return 0u; /* no cooperative suspend on Switch */ }
uint32_t ResumeThread(void* h) { return fo4_resume_thread(h); }
int32_t  TerminateThread(void* h, uint32_t exit_code) { return fo4_terminate_thread(h, exit_code); }

/* ---- p030: misc Win32 (diagnostics, modules, GDI info, COM) ---- */
void     DebugBreak(void) { fo4_debug_break(); }
uint32_t FormatMessageA(uint32_t flags, const void* src, uint32_t message_id, uint32_t language_id, char* buf, uint32_t size, void* args) { return fo4_format_message_a(flags, src, message_id, language_id, buf, size, args); }
int32_t  lstrlenW(const uint16_t* str) { return fo4_lstrlen_w(str); }
void*    LoadLibraryA(const char* file_name) { return fo4_load_library_a(file_name); }
void*    LoadLibraryW(const uint16_t* file_name) {
    if (!file_name) return fo4_load_library_a(NULL);
    char utf8[256];
    if (fo4_wide_to_utf8(file_name, -1, utf8, (int32_t)sizeof(utf8)) <= 0) utf8[0] = '\0';
    return fo4_load_library_a(utf8);
}
void*    GetProcAddress(void* module, const char* proc_name) { return fo4_get_proc_address(module, proc_name); }
int32_t  FreeLibrary(void* module) { return fo4_free_library(module); }
void*    GetDC(void* hwnd) { return fo4_get_dc(hwnd); }
int32_t  GetDeviceCaps(void* hdc, int32_t index) { return fo4_get_device_caps(hdc, index); }
int16_t  GetAsyncKeyState(int32_t vkey) { return fo4_get_async_key_state(vkey); }
int32_t  CoCreateInstance(const void* clsid, void* outer, uint32_t cls_ctx, const void* riid, void** out_obj) { return fo4_co_create_instance(clsid, outer, cls_ctx, riid, out_obj); }
int32_t  CoSetProxyBlanket(void* proxy, uint32_t authn_svc, uint32_t authz_svc, void* server_princ_name, uint32_t authn_level, uint32_t imp_level, void* auth_info, uint32_t capabilities) { return fo4_co_set_proxy_blanket(proxy, authn_svc, authz_svc, server_princ_name, authn_level, imp_level, auth_info, capabilities); }
int32_t  SHGetFolderPathA(void* hwnd, int32_t csidl, void* token, uint32_t flags, char* out_path) { return fo4_sh_get_folder_path_a(hwnd, csidl, token, flags, out_path); }
int32_t  GlobalMemoryStatusEx(void* out_status) { return fo4_global_memory_status_ex(out_status); }
int32_t  MessageBoxA(void* hwnd, const char* text, const char* caption, uint32_t type) { return fo4_message_box_a(hwnd, text, caption, type); }
