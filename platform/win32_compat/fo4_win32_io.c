#define _POSIX_C_SOURCE 200809L
#include "fo4_win32_io.h"

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef enum fo4_obj_kind {
    FO4_OBJ_FILE = 1,
    FO4_OBJ_EVENT = 2,
    FO4_OBJ_THREAD = 3
} fo4_obj_kind;

typedef struct fo4_obj {
    fo4_obj_kind kind;
    union {
        struct {
            FILE* fp;
            char* buf;
        } file;
        struct {
            pthread_mutex_t mtx;
            pthread_cond_t cond;
            int manual_reset;
            int signaled;
        } ev;
        struct {
            pthread_t pt;
            pthread_mutex_t mtx;
            pthread_cond_t cond;
            fo4_thread_entry_fn entry;
            void* param;
            fo4_dword_t tid;
            fo4_dword_t exit_code;
            int done;
            int joined;
        } th;
    } u;
} fo4_obj;

static void normalize_path(const char* src, char* dst, size_t dst_sz) {
    size_t i = 0;
    while (src[i] && i + 1 < dst_sz) {
        dst[i] = (src[i] == '\\') ? '/' : src[i];
        ++i;
    }
    dst[i] = '\0';
}

static void add_ms_to_timespec(struct timespec* ts, fo4_dword_t ms) {
    ts->tv_sec += (time_t)(ms / 1000u);
    ts->tv_nsec += (long)(ms % 1000u) * 1000000L;
    if (ts->tv_nsec >= 1000000000L) {
        ts->tv_sec += 1;
        ts->tv_nsec -= 1000000000L;
    }
}

fo4_handle_t fo4_create_file(const char* path, fo4_dword_t access, fo4_dword_t creation_disp) {
    if (!path || !path[0]) {
        fo4_set_last_error(87u);
        return FO4_INVALID_HANDLE;
    }
    char norm[512];
    normalize_path(path, norm, sizeof(norm));

    int want_read = (access & FO4_GENERIC_READ) != 0;
    int want_write = (access & FO4_GENERIC_WRITE) != 0;
    const char* mode = NULL;
    switch (creation_disp) {
        case FO4_OPEN_EXISTING:
            mode = want_write ? (want_read ? "r+b" : "r+b") : "rb";
            break;
        case FO4_CREATE_ALWAYS:
        case FO4_TRUNCATE_EXISTING:
            mode = want_read ? "w+b" : "wb";
            break;
        case FO4_CREATE_NEW: {
            FILE* probe = fopen(norm, "rb");
            if (probe) {
                fclose(probe);
                fo4_set_last_error(183u); /* ERROR_ALREADY_EXISTS */
                return FO4_INVALID_HANDLE;
            }
            mode = want_read ? "w+b" : "wb";
            break;
        }
        case FO4_OPEN_ALWAYS: {
            FILE* probe = fopen(norm, "rb");
            if (probe) {
                fclose(probe);
                mode = want_write ? "r+b" : "rb";
            } else {
                mode = want_read ? "w+b" : "wb";
            }
            break;
        }
        default:
            fo4_set_last_error(87u);
            return FO4_INVALID_HANDLE;
    }

    FILE* fp = fopen(norm, mode);
    if (!fp) {
        fo4_set_last_error(errno == ENOENT ? 2u : (fo4_dword_t)errno);
        return FO4_INVALID_HANDLE;
    }
    fo4_obj* obj = (fo4_obj*)calloc(1, sizeof(*obj));
    if (!obj) {
        fclose(fp);
        fo4_set_last_error(8u);
        return FO4_INVALID_HANDLE;
    }
    char* io_buf = NULL;
    if (!want_write) {
        /* Keep 64 KiB read-ahead buffering for SD reads (BA2/PE); leave writes unbuffered/flushed for crash-safe logs. */
        io_buf = (char*)malloc(FO4_IO_BUF_SIZE);
        if (io_buf) {
            setvbuf(fp, io_buf, _IOFBF, FO4_IO_BUF_SIZE);
        }
    }
    obj->kind = FO4_OBJ_FILE;
    obj->u.file.fp = fp;
    obj->u.file.buf = io_buf;
    fo4_set_last_error(0u);
    return (fo4_handle_t)obj;
}

fo4_bool_t fo4_read_file(fo4_handle_t h, void* buf, fo4_dword_t bytes_to_read, fo4_dword_t* out_read) {
    if (out_read) *out_read = 0;
    if (!h || h == FO4_INVALID_HANDLE) { fo4_set_last_error(6u); return 0; }
    fo4_obj* obj = (fo4_obj*)h;
    if (obj->kind != FO4_OBJ_FILE || !obj->u.file.fp || (!buf && bytes_to_read > 0)) {
        fo4_set_last_error(87u);
        return 0;
    }
    size_t got = (bytes_to_read > 0) ? fread(buf, 1, bytes_to_read, obj->u.file.fp) : 0;
    if (out_read) *out_read = (fo4_dword_t)got;
    if (got < bytes_to_read && ferror(obj->u.file.fp)) {
        fo4_set_last_error((fo4_dword_t)errno);
        return 0;
    }
    return 1;
}

fo4_bool_t fo4_write_file(fo4_handle_t h, const void* buf, fo4_dword_t bytes_to_write, fo4_dword_t* out_written) {
    if (out_written) *out_written = 0;
    if (!h || h == FO4_INVALID_HANDLE) { fo4_set_last_error(6u); return 0; }
    fo4_obj* obj = (fo4_obj*)h;
    if (obj->kind != FO4_OBJ_FILE || !obj->u.file.fp || (!buf && bytes_to_write > 0)) {
        fo4_set_last_error(87u);
        return 0;
    }
    size_t put = (bytes_to_write > 0) ? fwrite(buf, 1, bytes_to_write, obj->u.file.fp) : 0;
    if (out_written) *out_written = (fo4_dword_t)put;
    if (put < bytes_to_write) {
        fo4_set_last_error((fo4_dword_t)errno);
        return 0;
    }
    return 1;
}

fo4_bool_t fo4_set_file_pointer_ex(fo4_handle_t h, fo4_i64_t distance, fo4_i64_t* out_pos, fo4_dword_t method) {
    if (!h || h == FO4_INVALID_HANDLE) { fo4_set_last_error(6u); return 0; }
    fo4_obj* obj = (fo4_obj*)h;
    if (obj->kind != FO4_OBJ_FILE || !obj->u.file.fp) { fo4_set_last_error(87u); return 0; }
    int whence = (method == FO4_FILE_CURRENT) ? SEEK_CUR : (method == FO4_FILE_END ? SEEK_END : SEEK_SET);
    if (fseeko(obj->u.file.fp, (off_t)distance, whence) != 0) {
        fo4_set_last_error((fo4_dword_t)errno);
        return 0;
    }
    off_t cur = ftello(obj->u.file.fp);
    if (cur < 0) {
        fo4_set_last_error((fo4_dword_t)errno);
        return 0;
    }
    if (out_pos) *out_pos = (fo4_i64_t)cur;
    return 1;
}

fo4_bool_t fo4_get_file_size_ex(fo4_handle_t h, fo4_i64_t* out_size) {
    if (!out_size || !h || h == FO4_INVALID_HANDLE) { fo4_set_last_error(6u); return 0; }
    fo4_obj* obj = (fo4_obj*)h;
    if (obj->kind != FO4_OBJ_FILE || !obj->u.file.fp) { fo4_set_last_error(87u); return 0; }
    fflush(obj->u.file.fp);
    off_t saved = ftello(obj->u.file.fp);
    if (saved < 0 || fseeko(obj->u.file.fp, 0, SEEK_END) != 0) {
        fo4_set_last_error((fo4_dword_t)errno);
        return 0;
    }
    off_t end = ftello(obj->u.file.fp);
    fseeko(obj->u.file.fp, saved, SEEK_SET);
    if (end < 0) { fo4_set_last_error((fo4_dword_t)errno); return 0; }
    *out_size = (fo4_i64_t)end;
    return 1;
}

/* ---- Events ---- */
fo4_handle_t fo4_create_event(fo4_bool_t manual_reset, fo4_bool_t initial_state) {
    fo4_obj* obj = (fo4_obj*)calloc(1, sizeof(*obj));
    if (!obj) { fo4_set_last_error(8u); return NULL; }
    obj->kind = FO4_OBJ_EVENT;
    obj->u.ev.manual_reset = manual_reset ? 1 : 0;
    obj->u.ev.signaled = initial_state ? 1 : 0;
    pthread_mutex_init(&obj->u.ev.mtx, NULL);
    pthread_cond_init(&obj->u.ev.cond, NULL);
    return (fo4_handle_t)obj;
}

fo4_bool_t fo4_set_event(fo4_handle_t h) {
    if (!h || h == FO4_INVALID_HANDLE) return 0;
    fo4_obj* obj = (fo4_obj*)h;
    if (obj->kind != FO4_OBJ_EVENT) return 0;
    pthread_mutex_lock(&obj->u.ev.mtx);
    obj->u.ev.signaled = 1;
    if (obj->u.ev.manual_reset) {
        pthread_cond_broadcast(&obj->u.ev.cond);
    } else {
        pthread_cond_signal(&obj->u.ev.cond);
    }
    pthread_mutex_unlock(&obj->u.ev.mtx);
    return 1;
}

fo4_bool_t fo4_reset_event(fo4_handle_t h) {
    if (!h || h == FO4_INVALID_HANDLE) return 0;
    fo4_obj* obj = (fo4_obj*)h;
    if (obj->kind != FO4_OBJ_EVENT) return 0;
    pthread_mutex_lock(&obj->u.ev.mtx);
    obj->u.ev.signaled = 0;
    pthread_mutex_unlock(&obj->u.ev.mtx);
    return 1;
}

/* ---- Threads ---- */
static void* thread_trampoline(void* arg) {
    fo4_obj* obj = (fo4_obj*)arg;
    fo4_dword_t code = obj->u.th.entry ? obj->u.th.entry(obj->u.th.param) : 0;
    pthread_mutex_lock(&obj->u.th.mtx);
    obj->u.th.exit_code = code;
    obj->u.th.done = 1;
    pthread_cond_broadcast(&obj->u.th.cond);
    pthread_mutex_unlock(&obj->u.th.mtx);
    return NULL;
}

fo4_handle_t fo4_create_thread(fo4_thread_entry_fn entry, void* param, fo4_dword_t* out_tid) {
    if (!entry) { fo4_set_last_error(87u); return NULL; }
    fo4_obj* obj = (fo4_obj*)calloc(1, sizeof(*obj));
    if (!obj) { fo4_set_last_error(8u); return NULL; }
    obj->kind = FO4_OBJ_THREAD;
    obj->u.th.entry = entry;
    obj->u.th.param = param;
    pthread_mutex_init(&obj->u.th.mtx, NULL);
    pthread_cond_init(&obj->u.th.cond, NULL);
    int rc = pthread_create(&obj->u.th.pt, NULL, thread_trampoline, obj);
    if (rc != 0) {
        pthread_cond_destroy(&obj->u.th.cond);
        pthread_mutex_destroy(&obj->u.th.mtx);
        free(obj);
        fo4_set_last_error((fo4_dword_t)rc);
        return NULL;
    }
    obj->u.th.tid = (fo4_dword_t)(uintptr_t)obj->u.th.pt;
    if (out_tid) *out_tid = obj->u.th.tid;
    return (fo4_handle_t)obj;
}

fo4_dword_t fo4_wait_for_single_object(fo4_handle_t h, fo4_dword_t timeout_ms) {
    if (!h || h == FO4_INVALID_HANDLE) return FO4_WAIT_FAILED;
    fo4_obj* obj = (fo4_obj*)h;

    if (obj->kind == FO4_OBJ_EVENT) {
        pthread_mutex_lock(&obj->u.ev.mtx);
        if (!obj->u.ev.signaled && timeout_ms == 0) {
            pthread_mutex_unlock(&obj->u.ev.mtx);
            return FO4_WAIT_TIMEOUT;
        }
        int timed_out = 0;
        if (!obj->u.ev.signaled) {
            if (timeout_ms == FO4_INFINITE) {
                while (!obj->u.ev.signaled) {
                    pthread_cond_wait(&obj->u.ev.cond, &obj->u.ev.mtx);
                }
            } else {
                struct timespec ts;
                clock_gettime(CLOCK_REALTIME, &ts);
                add_ms_to_timespec(&ts, timeout_ms);
                while (!obj->u.ev.signaled) {
                    int rc = pthread_cond_timedwait(&obj->u.ev.cond, &obj->u.ev.mtx, &ts);
                    if (rc == ETIMEDOUT) {
                        timed_out = !obj->u.ev.signaled;
                        break;
                    }
                }
            }
        }
        if (timed_out) {
            pthread_mutex_unlock(&obj->u.ev.mtx);
            return FO4_WAIT_TIMEOUT;
        }
        if (!obj->u.ev.manual_reset) {
            obj->u.ev.signaled = 0;
        }
        pthread_mutex_unlock(&obj->u.ev.mtx);
        return FO4_WAIT_OBJECT_0;
    }

    if (obj->kind == FO4_OBJ_THREAD) {
        pthread_mutex_lock(&obj->u.th.mtx);
        if (!obj->u.th.done && timeout_ms == 0) {
            pthread_mutex_unlock(&obj->u.th.mtx);
            return FO4_WAIT_TIMEOUT;
        }
        int timed_out = 0;
        if (!obj->u.th.done) {
            if (timeout_ms == FO4_INFINITE) {
                while (!obj->u.th.done) {
                    pthread_cond_wait(&obj->u.th.cond, &obj->u.th.mtx);
                }
            } else {
                struct timespec ts;
                clock_gettime(CLOCK_REALTIME, &ts);
                add_ms_to_timespec(&ts, timeout_ms);
                while (!obj->u.th.done) {
                    int rc = pthread_cond_timedwait(&obj->u.th.cond, &obj->u.th.mtx, &ts);
                    if (rc == ETIMEDOUT) {
                        timed_out = !obj->u.th.done;
                        break;
                    }
                }
            }
        }
        pthread_mutex_unlock(&obj->u.th.mtx);
        if (timed_out) {
            return FO4_WAIT_TIMEOUT;
        }
        if (!obj->u.th.joined) {
            pthread_join(obj->u.th.pt, NULL);
            obj->u.th.joined = 1;
        }
        return FO4_WAIT_OBJECT_0;
    }

    return FO4_WAIT_FAILED;
}

fo4_bool_t fo4_close_handle(fo4_handle_t h) {
    if (!h || h == FO4_INVALID_HANDLE) return 0;
    fo4_obj* obj = (fo4_obj*)h;
    if (obj->kind == FO4_OBJ_FILE) {
        if (obj->u.file.fp) fclose(obj->u.file.fp);
        free(obj->u.file.buf);
    } else if (obj->kind == FO4_OBJ_EVENT) {
        pthread_cond_destroy(&obj->u.ev.cond);
        pthread_mutex_destroy(&obj->u.ev.mtx);
    } else if (obj->kind == FO4_OBJ_THREAD) {
        if (!obj->u.th.joined) {
            pthread_detach(obj->u.th.pt);
            obj->u.th.joined = 1;
        }
        pthread_cond_destroy(&obj->u.th.cond);
        pthread_mutex_destroy(&obj->u.th.mtx);
    }
    free(obj);
    return 1;
}
