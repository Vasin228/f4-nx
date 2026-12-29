#include "fo4_win32_extra.h"
#include "fo4_win32_core.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define FO4_HEAP_ZERO_MEMORY 0x00000008u
#define FO4_FILE_ATTR_DIR    0x00000010u
#define FO4_FILE_ATTR_NORMAL 0x00000080u
#define FO4_INVALID_ATTR     0xFFFFFFFFu
#define FO4_PTR_COOKIE       ((uintptr_t)0x5A3C96F0A5C3690FULL)

int32_t fo4_init_thread_epoch = 0;

static pthread_mutex_t g_init_mtx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_init_cv  = PTHREAD_COND_INITIALIZER;
static int             g_process_heap_sentinel = 1;

static void norm_path(const char* src, char* dst, size_t cap) {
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

/* MSVC thread-safe static init: -1 = in progress, 0 = uninitialized, >0 = epoch */
void fo4_init_thread_header(int32_t* p_once) {
    if (!p_once) return;
    pthread_mutex_lock(&g_init_mtx);
    while (*p_once == -1) {
        pthread_cond_wait(&g_init_cv, &g_init_mtx);
    }
    if (*p_once == 0) {
        *p_once = -1;
    }
    pthread_mutex_unlock(&g_init_mtx);
}

void fo4_init_thread_footer(int32_t* p_once) {
    if (!p_once) return;
    pthread_mutex_lock(&g_init_mtx);
    fo4_init_thread_epoch++;
    if (fo4_init_thread_epoch <= 0) {
        fo4_init_thread_epoch = 1;
    }
    *p_once = fo4_init_thread_epoch;
    pthread_cond_broadcast(&g_init_cv);
    pthread_mutex_unlock(&g_init_mtx);
}

void fo4_init_thread_abort(int32_t* p_once) {
    if (!p_once) return;
    pthread_mutex_lock(&g_init_mtx);
    *p_once = 0;
    pthread_cond_broadcast(&g_init_cv);
    pthread_mutex_unlock(&g_init_mtx);
}

void* fo4_get_process_heap(void) {
    return &g_process_heap_sentinel;
}

void* fo4_heap_alloc(void* heap, uint32_t flags, size_t bytes) {
    (void)heap;
    size_t sz = bytes ? bytes : 1u;
    if (flags & FO4_HEAP_ZERO_MEMORY) {
        return calloc(1u, sz);
    }
    return malloc(sz);
}

int32_t fo4_heap_free(void* heap, uint32_t flags, void* ptr) {
    (void)heap;
    (void)flags;
    free(ptr);
    return 1;
}

void* fo4_cotask_alloc(size_t bytes) {
    return malloc(bytes ? bytes : 1u);
}

void fo4_cotask_free(void* ptr) {
    free(ptr);
}

void* fo4_local_free(void* ptr) {
    free(ptr);
    return NULL;
}

void* fo4_encode_pointer(void* ptr) {
    return (void*)((uintptr_t)ptr ^ FO4_PTR_COOKIE);
}

void* fo4_decode_pointer(void* ptr) {
    return (void*)((uintptr_t)ptr ^ FO4_PTR_COOKIE);
}

int32_t fo4_is_debugger_present(void) {
    return 0;
}

void fo4_output_debug_string(const char* msg) {
    if (msg) {
        fputs(msg, stderr);
    }
}

void* fo4_get_current_process(void) {
    return (void*)(intptr_t)-1;
}

void* fo4_get_current_thread(void) {
    return (void*)(intptr_t)-2;
}

void fo4_get_system_info(fo4_win32_sysinfo* out_info) {
    if (!out_info) return;
    memset(out_info, 0, sizeof(*out_info));
    out_info->page_size = 4096u;
    out_info->alloc_granularity = 65536u;
    out_info->num_processors = fo4_get_processor_count();
    out_info->active_proc_mask = (1ULL << out_info->num_processors) - 1ULL;
    out_info->min_app_addr = (void*)(uintptr_t)0x10000ULL;
    out_info->max_app_addr = (void*)(uintptr_t)0x7FFFFFFEFFFFULL;
}

uint32_t fo4_get_file_attributes(const char* path) {
    if (!path || !path[0]) return FO4_INVALID_ATTR;
    char np[512];
    norm_path(path, np, sizeof(np));
    struct stat st;
    if (stat(np, &st) != 0) {
        return FO4_INVALID_ATTR;
    }
    return S_ISDIR(st.st_mode) ? FO4_FILE_ATTR_DIR : FO4_FILE_ATTR_NORMAL;
}

int32_t fo4_create_directory(const char* path) {
    if (!path || !path[0]) return 0;
    char np[512];
    norm_path(path, np, sizeof(np));
    return (mkdir(np, 0755) == 0) ? 1 : 0;
}

int32_t fo4_delete_file(const char* path) {
    if (!path || !path[0]) return 0;
    char np[512];
    norm_path(path, np, sizeof(np));
    return (remove(np) == 0) ? 1 : 0;
}

int32_t fo4_copy_file(const char* src, const char* dst, int32_t fail_if_exists) {
    if (!src || !dst) return 0;
    char ns[512], nd[512];
    norm_path(src, ns, sizeof(ns));
    norm_path(dst, nd, sizeof(nd));
    if (fail_if_exists && access(nd, F_OK) == 0) {
        return 0;
    }
    FILE* fi = fopen(ns, "rb");
    if (!fi) return 0;
    FILE* fo = fopen(nd, "wb");
    if (!fo) {
        fclose(fi);
        return 0;
    }
    uint8_t buf[16384];
    size_t n;
    int ok = 1;
    while ((n = fread(buf, 1u, sizeof(buf), fi)) > 0u) {
        if (fwrite(buf, 1u, n, fo) != n) {
            ok = 0;
            break;
        }
    }
    if (ferror(fi)) ok = 0;
    fclose(fi);
    if (fclose(fo) != 0) ok = 0;
    return ok;
}

uint32_t fo4_get_current_directory(uint32_t buf_len, char* out_buf) {
#if defined(__SWITCH__)
    const char* cwd = "sdmc:/switch/fo4-nx";
    uint32_t len = (uint32_t)strlen(cwd);
    if (!out_buf || buf_len <= len) return len + 1u;
    memcpy(out_buf, cwd, len + 1u);
    return len;
#else
    if (!out_buf || buf_len == 0u) return 0u;
    if (!getcwd(out_buf, buf_len)) return 0u;
    return (uint32_t)strlen(out_buf);
#endif
}

int32_t fo4_compare_filetime(uint64_t a, uint64_t b) {
    if (a < b) return -1;
    if (a > b) return 1;
    return 0;
}

int32_t fo4_wide_to_utf8(const uint16_t* src, int32_t src_len, char* dst, int32_t dst_len) {
    if (!src) return 0;
    int32_t n = 0;
    if (src_len < 0) {
        while (src[n] != 0u) ++n;
        ++n; /* include NUL */
    } else {
        n = src_len;
    }
    int32_t out = 0;
    for (int32_t i = 0; i < n; ++i) {
        uint16_t ch = src[i];
        int32_t need = (ch < 0x80u) ? 1 : (ch < 0x800u ? 2 : 3);
        if (dst_len > 0) {
            if (out + need > dst_len) return 0;
            if (need == 1) {
                dst[out++] = (char)ch;
            } else if (need == 2) {
                dst[out++] = (char)(0xC0u | (ch >> 6));
                dst[out++] = (char)(0x80u | (ch & 0x3Fu));
            } else {
                dst[out++] = (char)(0xE0u | (ch >> 12));
                dst[out++] = (char)(0x80u | ((ch >> 6) & 0x3Fu));
                dst[out++] = (char)(0x80u | (ch & 0x3Fu));
            }
        } else {
            out += need;
        }
    }
    return out;
}

static void* g_last_exception_filter = NULL;
static uint8_t g_fo4_hwnd_sentinel = 1u;

int32_t fo4_co_initialize(void* reserved) {
    (void)reserved;
    return 0; /* S_OK */
}

void fo4_co_uninitialize(void) {
}

void* fo4_find_window(const char* class_name, const char* window_name) {
    (void)class_name;
    (void)window_name;
    /* Single-instance guard in GameInit (FUN_140d360a0) aborts if non-NULL. */
    return NULL;
}

void* fo4_get_active_window(void) {
    return &g_fo4_hwnd_sentinel;
}

int32_t fo4_set_foreground_window(void* hwnd) {
    (void)hwnd;
    return 1;
}

void* fo4_set_unhandled_exception_filter(void* filter) {
    void* prev = g_last_exception_filter;
    g_last_exception_filter = filter;
    return prev;
}

int32_t fo4_peek_message(void* msg, void* hwnd, uint32_t msg_min, uint32_t msg_max, uint32_t remove_msg) {
    (void)msg;
    (void)hwnd;
    (void)msg_min;
    (void)msg_max;
    (void)remove_msg;
    /* No Win32 queue on Switch; input flows via XINPUT1_3 (fo4_input_time.c). */
    return 0;
}

int32_t fo4_translate_message(const void* msg) {
    (void)msg;
    return 0;
}

int64_t fo4_dispatch_message(const void* msg) {
    (void)msg;
    return 0;
}
