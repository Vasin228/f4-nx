/*
 * AArch64 COFF Win32/Input/CRT import shim for fo4-nx (p029).
 *
 * Compiled with `clang -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18`
 * so `lld-link-18 /machine:arm64` resolves all implemented Win32/XInput/WINMM/CRT
 * symbols directly to our portable `fo4_*` runtime implementations.
 */
#include <stdint.h>

#include "fo4_win32_core.h"
#include "fo4_win32_extra.h"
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
