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
    FO4_OBJ_THREAD = 3,
    FO4_OBJ_MUTEX = 4,
    FO4_OBJ_SEMAPHORE = 5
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
            int32_t priority;
        } th;
        struct {
            pthread_mutex_t mtx;
            pthread_cond_t cond;
            fo4_dword_t owner_tid;
            int32_t recursion;
            int32_t refs;
            int32_t has_name;
            char name[64];
        } mut;
        struct {
            pthread_mutex_t mtx;
            pthread_cond_t cond;
            int32_t count;
            int32_t max_count;
            int32_t refs;
            int32_t has_name;
            char name[64];
        } sem;
    } u;
} fo4_obj;

typedef struct fo4_named_entry {
    fo4_obj_kind kind;
    fo4_obj* obj;
    struct fo4_named_entry* next;
} fo4_named_entry;

static pthread_mutex_t  g_named_mtx = PTHREAD_MUTEX_INITIALIZER;
static fo4_named_entry* g_named_list = NULL;
static _Thread_local fo4_obj* g_current_thread_obj = NULL;

#define FO4_STILL_ACTIVE 259u

static void normalize_path(const char* src, char* dst, size_t dst_sz) {
    size_t i = 0;
    while (src[i] && i + 1 < dst_sz) {
        dst[i] = (src[i] == '\\') ? '/' : src[i];
        ++i;
    }
    dst[i] = '\0';
}

static int32_t* named_refs_ptr(fo4_obj* obj) {
    return (obj->kind == FO4_OBJ_MUTEX) ? &obj->u.mut.refs : &obj->u.sem.refs;
}

static fo4_obj* named_acquire(fo4_obj_kind kind, const char* name) {
    if (!name || !name[0]) return NULL;
    fo4_obj* found = NULL;
    pthread_mutex_lock(&g_named_mtx);
    for (fo4_named_entry* e = g_named_list; e; e = e->next) {
        if (e->kind == kind && strncmp(e->obj->kind == FO4_OBJ_MUTEX ? e->obj->u.mut.name : e->obj->u.sem.name, name, 63u) == 0) {
            found = e->obj;
            (*named_refs_ptr(found))++;
            break;
        }
    }
    pthread_mutex_unlock(&g_named_mtx);
    return found;
}

static void named_publish(fo4_obj* obj, const char* name) {
    if (!name || !name[0]) return;
    fo4_named_entry* e = (fo4_named_entry*)calloc(1, sizeof(*e));
    if (!e) return;
    e->kind = obj->kind;
    e->obj = obj;
    pthread_mutex_lock(&g_named_mtx);
    e->next = g_named_list;
    g_named_list = e;
    pthread_mutex_unlock(&g_named_mtx);
}

/* Returns 1 when another reference to the named object remains (do not destroy). */
static int named_unref(fo4_obj* obj) {
    int has_name = (obj->kind == FO4_OBJ_MUTEX) ? obj->u.mut.has_name : obj->u.sem.has_name;
    if (!has_name) return 0;
    int remaining = 0;
    fo4_named_entry* prev = NULL;
    fo4_named_entry* dead = NULL;
    pthread_mutex_lock(&g_named_mtx);
    for (fo4_named_entry* e = g_named_list; e; e = e->next) {
        if (e->obj == obj) {
            int32_t* refs = named_refs_ptr(obj);
            (*refs)--;
            if (*refs <= 0) {
                if (prev) prev->next = e->next; else g_named_list = e->next;
                dead = e;
            } else {
                remaining = 1;
            }
            break;
        }
        prev = e;
    }
    pthread_mutex_unlock(&g_named_mtx);
    free(dead);
    return remaining;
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

int32_t fo4_file_fileno(fo4_handle_t h) {
    if (!h || h == FO4_INVALID_HANDLE) return -1;
    fo4_obj* obj = (fo4_obj*)h;
    if (obj->kind != FO4_OBJ_FILE || !obj->u.file.fp) return -1;
    return fileno(obj->u.file.fp);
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
    fflush(obj->u.file.fp);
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

/* ---- Mutexes ---- */
fo4_handle_t fo4_create_mutex(const char* name, fo4_bool_t initial_owner) {
    fo4_obj* existing = named_acquire(FO4_OBJ_MUTEX, name);
    if (existing) {
        fo4_set_last_error(183u); /* ERROR_ALREADY_EXISTS */
        return existing;
    }
    fo4_obj* obj = (fo4_obj*)calloc(1, sizeof(*obj));
    if (!obj) { fo4_set_last_error(8u); return NULL; }
    obj->kind = FO4_OBJ_MUTEX;
    pthread_mutex_init(&obj->u.mut.mtx, NULL);
    pthread_cond_init(&obj->u.mut.cond, NULL);
    obj->u.mut.owner_tid = initial_owner ? fo4_get_current_thread_id() : 0u;
    obj->u.mut.recursion = initial_owner ? 1 : 0;
    obj->u.mut.refs = 1;
    if (name && name[0]) {
        size_t n = strlen(name);
        if (n >= sizeof(obj->u.mut.name)) n = sizeof(obj->u.mut.name) - 1u;
        memcpy(obj->u.mut.name, name, n);
        obj->u.mut.name[n] = '\0';
        obj->u.mut.has_name = 1;
        named_publish(obj, name);
    }
    fo4_set_last_error(0u);
    return (fo4_handle_t)obj;
}

fo4_bool_t fo4_release_mutex(fo4_handle_t h) {
    if (!h || h == FO4_INVALID_HANDLE) { fo4_set_last_error(6u); return 0; }
    fo4_obj* obj = (fo4_obj*)h;
    if (obj->kind != FO4_OBJ_MUTEX) { fo4_set_last_error(6u); return 0; }
    pthread_mutex_lock(&obj->u.mut.mtx);
    if (obj->u.mut.owner_tid != fo4_get_current_thread_id()) {
        pthread_mutex_unlock(&obj->u.mut.mtx);
        fo4_set_last_error(288u); /* ERROR_NOT_OWNER */
        return 0;
    }
    if (--obj->u.mut.recursion == 0) {
        obj->u.mut.owner_tid = 0u;
        pthread_cond_signal(&obj->u.mut.cond);
    }
    pthread_mutex_unlock(&obj->u.mut.mtx);
    return 1;
}

/* ---- Semaphores ---- */
fo4_handle_t fo4_create_semaphore(int32_t initial_count, int32_t max_count, const char* name) {
    if (initial_count < 0 || max_count <= 0 || initial_count > max_count) {
        fo4_set_last_error(87u);
        return NULL;
    }
    fo4_obj* existing = named_acquire(FO4_OBJ_SEMAPHORE, name);
    if (existing) {
        fo4_set_last_error(183u);
        return existing;
    }
    fo4_obj* obj = (fo4_obj*)calloc(1, sizeof(*obj));
    if (!obj) { fo4_set_last_error(8u); return NULL; }
    obj->kind = FO4_OBJ_SEMAPHORE;
    pthread_mutex_init(&obj->u.sem.mtx, NULL);
    pthread_cond_init(&obj->u.sem.cond, NULL);
    obj->u.sem.count = initial_count;
    obj->u.sem.max_count = max_count;
    obj->u.sem.refs = 1;
    if (name && name[0]) {
        size_t n = strlen(name);
        if (n >= sizeof(obj->u.sem.name)) n = sizeof(obj->u.sem.name) - 1u;
        memcpy(obj->u.sem.name, name, n);
        obj->u.sem.name[n] = '\0';
        obj->u.sem.has_name = 1;
        named_publish(obj, name);
    }
    fo4_set_last_error(0u);
    return (fo4_handle_t)obj;
}

fo4_bool_t fo4_release_semaphore(fo4_handle_t h, int32_t release_count, int32_t* out_previous) {
    if (!h || h == FO4_INVALID_HANDLE) { fo4_set_last_error(6u); return 0; }
    fo4_obj* obj = (fo4_obj*)h;
    if (obj->kind != FO4_OBJ_SEMAPHORE) { fo4_set_last_error(6u); return 0; }
    pthread_mutex_lock(&obj->u.sem.mtx);
    if (release_count <= 0 || obj->u.sem.count + release_count > obj->u.sem.max_count) {
        pthread_mutex_unlock(&obj->u.sem.mtx);
        fo4_set_last_error(298u); /* ERROR_TOO_MANY_POSTS */
        return 0;
    }
    if (out_previous) *out_previous = obj->u.sem.count;
    obj->u.sem.count += release_count;
    pthread_cond_broadcast(&obj->u.sem.cond);
    pthread_mutex_unlock(&obj->u.sem.mtx);
    return 1;
}

/* ---- Threads ---- */
static void* thread_trampoline(void* arg) {
    fo4_obj* obj = (fo4_obj*)arg;
    g_current_thread_obj = obj;
    fo4_dword_t code = obj->u.th.entry ? obj->u.th.entry(obj->u.th.param) : 0;
    pthread_mutex_lock(&obj->u.th.mtx);
    obj->u.th.exit_code = code;
    obj->u.th.done = 1;
    pthread_cond_broadcast(&obj->u.th.cond);
    pthread_mutex_unlock(&obj->u.th.mtx);
    g_current_thread_obj = NULL;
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

    if (obj->kind == FO4_OBJ_MUTEX) {
        pthread_mutex_lock(&obj->u.mut.mtx);
        fo4_dword_t me = fo4_get_current_thread_id();
        if (obj->u.mut.owner_tid == me) {
            obj->u.mut.recursion++;
            pthread_mutex_unlock(&obj->u.mut.mtx);
            return FO4_WAIT_OBJECT_0;
        }
        if (timeout_ms == 0u && obj->u.mut.owner_tid != 0u) {
            pthread_mutex_unlock(&obj->u.mut.mtx);
            return FO4_WAIT_TIMEOUT;
        }
        int timed_out = 0;
        if (obj->u.mut.owner_tid != 0u) {
            if (timeout_ms == FO4_INFINITE) {
                while (obj->u.mut.owner_tid != 0u) {
                    pthread_cond_wait(&obj->u.mut.cond, &obj->u.mut.mtx);
                }
            } else {
                struct timespec ts;
                clock_gettime(CLOCK_REALTIME, &ts);
                add_ms_to_timespec(&ts, timeout_ms);
                while (obj->u.mut.owner_tid != 0u) {
                    int rc = pthread_cond_timedwait(&obj->u.mut.cond, &obj->u.mut.mtx, &ts);
                    if (rc == ETIMEDOUT) {
                        timed_out = (obj->u.mut.owner_tid != 0u);
                        break;
                    }
                }
            }
        }
        if (timed_out) {
            pthread_mutex_unlock(&obj->u.mut.mtx);
            return FO4_WAIT_TIMEOUT;
        }
        obj->u.mut.owner_tid = me;
        obj->u.mut.recursion = 1;
        pthread_mutex_unlock(&obj->u.mut.mtx);
        return FO4_WAIT_OBJECT_0;
    }

    if (obj->kind == FO4_OBJ_SEMAPHORE) {
        pthread_mutex_lock(&obj->u.sem.mtx);
        if (obj->u.sem.count <= 0 && timeout_ms == 0u) {
            pthread_mutex_unlock(&obj->u.sem.mtx);
            return FO4_WAIT_TIMEOUT;
        }
        int timed_out = 0;
        if (obj->u.sem.count <= 0) {
            if (timeout_ms == FO4_INFINITE) {
                while (obj->u.sem.count <= 0) {
                    pthread_cond_wait(&obj->u.sem.cond, &obj->u.sem.mtx);
                }
            } else {
                struct timespec ts;
                clock_gettime(CLOCK_REALTIME, &ts);
                add_ms_to_timespec(&ts, timeout_ms);
                while (obj->u.sem.count <= 0) {
                    int rc = pthread_cond_timedwait(&obj->u.sem.cond, &obj->u.sem.mtx, &ts);
                    if (rc == ETIMEDOUT) {
                        timed_out = (obj->u.sem.count <= 0);
                        break;
                    }
                }
            }
        }
        if (timed_out) {
            pthread_mutex_unlock(&obj->u.sem.mtx);
            return FO4_WAIT_TIMEOUT;
        }
        obj->u.sem.count--;
        pthread_mutex_unlock(&obj->u.sem.mtx);
        return FO4_WAIT_OBJECT_0;
    }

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
    } else if (obj->kind == FO4_OBJ_MUTEX) {
        if (named_unref(obj)) return 1;
        pthread_cond_destroy(&obj->u.mut.cond);
        pthread_mutex_destroy(&obj->u.mut.mtx);
    } else if (obj->kind == FO4_OBJ_SEMAPHORE) {
        if (named_unref(obj)) return 1;
        pthread_cond_destroy(&obj->u.sem.cond);
        pthread_mutex_destroy(&obj->u.sem.mtx);
    }
    free(obj);
    return 1;
}

fo4_dword_t fo4_wait_for_single_object_ex(fo4_handle_t h, fo4_dword_t timeout_ms, fo4_bool_t alertable) {
    (void)alertable; /* No Win32 APC queue on Switch; alertable waits behave as normal waits. */
    return fo4_wait_for_single_object(h, timeout_ms);
}

void fo4_exit_thread(fo4_dword_t exit_code) {
    fo4_obj* obj = g_current_thread_obj;
    if (obj && obj->kind == FO4_OBJ_THREAD) {
        pthread_mutex_lock(&obj->u.th.mtx);
        obj->u.th.exit_code = exit_code;
        obj->u.th.done = 1;
        pthread_cond_broadcast(&obj->u.th.cond);
        pthread_mutex_unlock(&obj->u.th.mtx);
    }
    pthread_exit((void*)(uintptr_t)exit_code);
}

fo4_bool_t fo4_get_exit_code_thread(fo4_handle_t h, fo4_dword_t* out_code) {
    if (!out_code) { fo4_set_last_error(87u); return 0; }
    if (!h || h == FO4_INVALID_HANDLE) { fo4_set_last_error(6u); return 0; }
    fo4_obj* obj = (fo4_obj*)h;
    if (obj->kind != FO4_OBJ_THREAD) { fo4_set_last_error(6u); return 0; }
    pthread_mutex_lock(&obj->u.th.mtx);
    *out_code = obj->u.th.done ? obj->u.th.exit_code : FO4_STILL_ACTIVE;
    pthread_mutex_unlock(&obj->u.th.mtx);
    return 1;
}

fo4_bool_t fo4_set_thread_priority(fo4_handle_t h, int32_t priority) {
    if (!h || h == FO4_INVALID_HANDLE) { fo4_set_last_error(6u); return 0; }
    fo4_obj* obj = (fo4_obj*)h;
    if (obj->kind != FO4_OBJ_THREAD) { fo4_set_last_error(6u); return 0; }
    obj->u.th.priority = priority;
    return 1;
}

fo4_dword_t fo4_resume_thread(fo4_handle_t h) {
    if (!h || h == FO4_INVALID_HANDLE) { fo4_set_last_error(6u); return 0xFFFFFFFFu; }
    fo4_obj* obj = (fo4_obj*)h;
    if (obj->kind != FO4_OBJ_THREAD) { fo4_set_last_error(6u); return 0xFFFFFFFFu; }
    return 0u; /* previous suspend count (SuspendThread is not exposed) */
}

fo4_bool_t fo4_terminate_thread(fo4_handle_t h, fo4_dword_t exit_code) {
    if (!h || h == FO4_INVALID_HANDLE) { fo4_set_last_error(6u); return 0; }
    fo4_obj* obj = (fo4_obj*)h;
    if (obj->kind != FO4_OBJ_THREAD) { fo4_set_last_error(6u); return 0; }
    /* Portable cooperative termination: publish the exit code. Switch libnx pthreads have no
       asynchronous cancel, so the OS thread is released at join/detach. */
    pthread_mutex_lock(&obj->u.th.mtx);
    if (!obj->u.th.done) {
        obj->u.th.exit_code = exit_code;
        obj->u.th.done = 1;
        pthread_cond_broadcast(&obj->u.th.cond);
    }
    pthread_mutex_unlock(&obj->u.th.mtx);
    if (obj == g_current_thread_obj) {
        pthread_exit((void*)(uintptr_t)exit_code);
    }
    return 1;
}
