/*
 * AArch64 COFF Win32 import shim for fo4-nx (p028).
 *
 * Compiled with `clang -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18`
 * so `lld-link-18 /machine:arm64` resolves the boot-chain Win32 imports directly
 * to our portable `fo4_win32_*` runtime implementations.
 */
#include <stdint.h>

#include "fo4_win32_core.h"
#include "fo4_win32_extra.h"

int32_t CoInitialize(void* reserved) {
    return fo4_co_initialize(reserved);
}

void CoUninitialize(void) {
    fo4_co_uninitialize();
}

void* FindWindowA(const char* class_name, const char* window_name) {
    return fo4_find_window(class_name, window_name);
}

void* GetActiveWindow(void) {
    return fo4_get_active_window();
}

int32_t SetForegroundWindow(void* hwnd) {
    return fo4_set_foreground_window(hwnd);
}

void* SetUnhandledExceptionFilter(void* filter) {
    return fo4_set_unhandled_exception_filter(filter);
}

int32_t PeekMessageA(void* msg, void* hwnd, uint32_t msg_min, uint32_t msg_max, uint32_t remove_msg) {
    return fo4_peek_message(msg, hwnd, msg_min, msg_max, remove_msg);
}

int32_t TranslateMessage(const void* msg) {
    return fo4_translate_message(msg);
}

int64_t DispatchMessageA(const void* msg) {
    return fo4_dispatch_message(msg);
}

void Sleep(uint32_t dwMilliseconds) {
    fo4_sleep_ms(dwMilliseconds);
}
