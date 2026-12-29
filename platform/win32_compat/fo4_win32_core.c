#define _POSIX_C_SOURCE 200809L
#include "fo4_win32_core.h"

#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(__SWITCH__)
#include <malloc.h>
#include <switch.h>
#endif

#define FO4_MEM_RELEASE 0x8000u
#define FO4_PAGE_SIZE   4096u

static _Thread_local fo4_dword_t g_last_error = 0;

fo4_dword_t fo4_get_last_error(void) {
    return g_last_error;
}

void fo4_set_last_error(fo4_dword_t err) {
    g_last_error = err;
}

fo4_dword_t fo4_get_current_thread_id(void) {
#if defined(__SWITCH__)
    return (fo4_dword_t)(uintptr_t)threadGetSelf();
#else
    return (fo4_dword_t)(uintptr_t)pthread_self();
#endif
}

void fo4_sleep_ms(fo4_dword_t ms) {
#if defined(__SWITCH__)
    svcSleepThread((int64_t)ms * 1000000LL);
#else
    struct timespec ts;
    ts.tv_sec = (time_t)(ms / 1000u);
    ts.tv_nsec = (long)(ms % 1000u) * 1000000L;
    nanosleep(&ts, NULL);
#endif
}

fo4_bool_t fo4_switch_to_thread(void) {
#if defined(__SWITCH__)
    svcSleepThread(0);
    return 1;
#else
    struct timespec ts = { 0, 0 };
    nanosleep(&ts, NULL);
    return 1;
#endif
}

fo4_bool_t fo4_qpf(fo4_i64_t* out_freq) {
    if (!out_freq) {
        fo4_set_last_error(87u);
        return 0;
    }
#if defined(__SWITCH__)
    *out_freq = 19200000LL; /* Tegra X1 CNTFREQ = 19.2 MHz */
#else
    *out_freq = 1000000000LL;
#endif
    return 1;
}

fo4_bool_t fo4_qpc(fo4_i64_t* out_counter) {
    if (!out_counter) {
        fo4_set_last_error(87u);
        return 0;
    }
#if defined(__SWITCH__)
    *out_counter = (fo4_i64_t)armGetSystemTick();
#else
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        fo4_set_last_error((fo4_dword_t)errno);
        return 0;
    }
    *out_counter = (fo4_i64_t)ts.tv_sec * 1000000000LL + (fo4_i64_t)ts.tv_nsec;
#endif
    return 1;
}

fo4_u64_t fo4_get_tick_count64(void) {
    fo4_i64_t cnt = 0, freq = 1;
    fo4_qpc(&cnt);
    fo4_qpf(&freq);
    return (fo4_u64_t)(((__uint128_t)(fo4_u64_t)cnt * 1000u) / (fo4_u64_t)freq);
}

fo4_dword_t fo4_get_tick_count(void) {
    return (fo4_dword_t)(fo4_get_tick_count64() & 0xFFFFFFFFu);
}

/* ---- Recursive Critical Section ---- */
void fo4_cs_init(fo4_critical_section* cs) {
    (void)fo4_cs_init_spin(cs, 0);
}

fo4_bool_t fo4_cs_init_spin(fo4_critical_section* cs, fo4_dword_t spin) {
    if (!cs) {
        return 0;
    }
    pthread_mutex_t* m = (pthread_mutex_t*)calloc(1, sizeof(*m));
    if (!m) {
        fo4_set_last_error(8u);
        return 0;
    }
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    int rc = pthread_mutex_init(m, &attr);
    pthread_mutexattr_destroy(&attr);
    if (rc != 0) {
        free(m);
        fo4_set_last_error((fo4_dword_t)rc);
        return 0;
    }
    cs->impl = m;
    cs->spin_count = spin;
    return 1;
}

void fo4_cs_destroy(fo4_critical_section* cs) {
    if (!cs || !cs->impl) {
        return;
    }
    pthread_mutex_t* m = (pthread_mutex_t*)cs->impl;
    pthread_mutex_destroy(m);
    free(m);
    cs->impl = NULL;
}

void fo4_cs_enter(fo4_critical_section* cs) {
    if (cs && cs->impl) {
        pthread_mutex_lock((pthread_mutex_t*)cs->impl);
    }
}

fo4_bool_t fo4_cs_try_enter(fo4_critical_section* cs) {
    if (!cs || !cs->impl) {
        return 0;
    }
    return pthread_mutex_trylock((pthread_mutex_t*)cs->impl) == 0 ? 1 : 0;
}

void fo4_cs_leave(fo4_critical_section* cs) {
    if (cs && cs->impl) {
        pthread_mutex_unlock((pthread_mutex_t*)cs->impl);
    }
}

/* ---- SRWLock (lazy init so static SRWLOCK_INIT = {0} works) ---- */
static pthread_mutex_t g_srw_init_mtx = PTHREAD_MUTEX_INITIALIZER;

static pthread_rwlock_t* ensure_srw(fo4_srwlock* lock) {
    if (!lock) {
        return NULL;
    }
    pthread_rwlock_t* rw = (pthread_rwlock_t*)__atomic_load_n(&lock->ptr, __ATOMIC_ACQUIRE);
    if (rw) {
        return rw;
    }
    pthread_mutex_lock(&g_srw_init_mtx);
    rw = (pthread_rwlock_t*)lock->ptr;
    if (!rw) {
        rw = (pthread_rwlock_t*)calloc(1, sizeof(*rw));
        if (rw && pthread_rwlock_init(rw, NULL) == 0) {
            __atomic_store_n(&lock->ptr, rw, __ATOMIC_RELEASE);
        } else {
            free(rw);
            rw = NULL;
        }
    }
    pthread_mutex_unlock(&g_srw_init_mtx);
    return rw;
}

void fo4_srw_init(fo4_srwlock* lock) {
    if (lock) {
        lock->ptr = NULL;
    }
}

void fo4_srw_lock_exclusive(fo4_srwlock* lock) {
    pthread_rwlock_t* rw = ensure_srw(lock);
    if (rw) {
        pthread_rwlock_wrlock(rw);
    }
}

void fo4_srw_unlock_exclusive(fo4_srwlock* lock) {
    if (lock && lock->ptr) {
        pthread_rwlock_unlock((pthread_rwlock_t*)lock->ptr);
    }
}

void fo4_srw_lock_shared(fo4_srwlock* lock) {
    pthread_rwlock_t* rw = ensure_srw(lock);
    if (rw) {
        pthread_rwlock_rdlock(rw);
    }
}

void fo4_srw_unlock_shared(fo4_srwlock* lock) {
    if (lock && lock->ptr) {
        pthread_rwlock_unlock((pthread_rwlock_t*)lock->ptr);
    }
}

void fo4_srw_destroy(fo4_srwlock* lock) {
    if (lock && lock->ptr) {
        pthread_rwlock_t* rw = (pthread_rwlock_t*)lock->ptr;
        pthread_rwlock_destroy(rw);
        free(rw);
        lock->ptr = NULL;
    }
}

/* ---- TLS Slot Table ---- */
static pthread_mutex_t g_tls_mtx = PTHREAD_MUTEX_INITIALIZER;
static uint8_t         g_tls_used[FO4_TLS_MAX_SLOTS];
static pthread_key_t   g_tls_keys[FO4_TLS_MAX_SLOTS];

fo4_dword_t fo4_tls_alloc(void) {
    pthread_mutex_lock(&g_tls_mtx);
    for (fo4_dword_t i = 0; i < FO4_TLS_MAX_SLOTS; ++i) {
        if (!g_tls_used[i]) {
            if (pthread_key_create(&g_tls_keys[i], NULL) == 0) {
                g_tls_used[i] = 1;
                pthread_mutex_unlock(&g_tls_mtx);
                return i;
            }
            break;
        }
    }
    pthread_mutex_unlock(&g_tls_mtx);
    fo4_set_last_error(8u);
    return FO4_TLS_OUT_OF_INDEXES;
}

void* fo4_tls_get(fo4_dword_t index) {
    if (index >= FO4_TLS_MAX_SLOTS || !g_tls_used[index]) {
        fo4_set_last_error(87u);
        return NULL;
    }
    fo4_set_last_error(0u);
    return pthread_getspecific(g_tls_keys[index]);
}

fo4_bool_t fo4_tls_set(fo4_dword_t index, void* value) {
    if (index >= FO4_TLS_MAX_SLOTS || !g_tls_used[index]) {
        fo4_set_last_error(87u);
        return 0;
    }
    return pthread_setspecific(g_tls_keys[index], value) == 0 ? 1 : 0;
}

fo4_bool_t fo4_tls_free(fo4_dword_t index) {
    pthread_mutex_lock(&g_tls_mtx);
    if (index >= FO4_TLS_MAX_SLOTS || !g_tls_used[index]) {
        pthread_mutex_unlock(&g_tls_mtx);
        fo4_set_last_error(87u);
        return 0;
    }
    pthread_key_delete(g_tls_keys[index]);
    g_tls_used[index] = 0;
    pthread_mutex_unlock(&g_tls_mtx);
    return 1;
}

/* ---- Virtual Memory ---- */
void* fo4_virtual_alloc(void* addr, size_t size, fo4_dword_t alloc_type, fo4_dword_t protect) {
    (void)alloc_type;
    (void)protect;
    if (size == 0) {
        fo4_set_last_error(87u);
        return NULL;
    }
    if (addr) {
        /* Re-commit within an already allocated region. */
        return addr;
    }
    size_t aligned = (size + FO4_PAGE_SIZE - 1u) & ~(size_t)(FO4_PAGE_SIZE - 1u);
    void* mem = NULL;
#if defined(__SWITCH__)
    mem = memalign(FO4_PAGE_SIZE, aligned);
    if (!mem) {
        fo4_set_last_error(8u);
        return NULL;
    }
#else
    if (posix_memalign(&mem, FO4_PAGE_SIZE, aligned) != 0 || !mem) {
        fo4_set_last_error(8u);
        return NULL;
    }
#endif
    memset(mem, 0, aligned);
    return mem;
}

fo4_bool_t fo4_virtual_free(void* addr, size_t size, fo4_dword_t free_type) {
    (void)size;
    if (!addr) {
        return 0;
    }
    if ((free_type & FO4_MEM_RELEASE) != 0) {
        free(addr);
        return 1;
    }
    return 1;
}

fo4_bool_t fo4_virtual_protect(void* addr, size_t size, fo4_dword_t new_prot, fo4_dword_t* old_prot) {
    (void)addr;
    (void)size;
    (void)new_prot;
    if (old_prot) {
        *old_prot = 0x04u; /* PAGE_READWRITE */
    }
    return 1;
}

/* ---- System Info ---- */
fo4_dword_t fo4_get_processor_count(void) {
#if defined(__SWITCH__)
    return 4u; /* 3 default + 4th core via NSP forwarder */
#else
    return 4u;
#endif
}

fo4_u64_t fo4_get_total_ram_bytes(void) {
    /* Nintendo Switch application pool budget (~3,285 MiB). */
    return 3285ULL * 1024ULL * 1024ULL;
}
