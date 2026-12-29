#pragma once
/*
 * Portable Win32 runtime core for fo4-nx (P2).
 *
 * Provides real, zero-stub implementations of the core KERNEL32 / CRT APIs
 * required by Fallout 4 on both POSIX host tests and Nintendo Switch (libnx).
 */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef int32_t  fo4_bool_t;
typedef uint32_t fo4_dword_t;
typedef int32_t  fo4_long_t;
typedef uint64_t fo4_u64_t;
typedef int64_t  fo4_i64_t;
typedef void*    fo4_handle_t;

typedef struct fo4_critical_section {
    void*    impl;
    uint32_t spin_count;
} fo4_critical_section;

typedef struct fo4_srwlock {
    void* ptr;
} fo4_srwlock;

typedef struct fo4_condvar {
    void* ptr;
} fo4_condvar;

#define FO4_TLS_OUT_OF_INDEXES 0xFFFFFFFFu
#define FO4_TLS_MAX_SLOTS      128u

/* Error state (per-thread) */
fo4_dword_t fo4_get_last_error(void);
void        fo4_set_last_error(fo4_dword_t err);

/* Thread / timing */
fo4_dword_t fo4_get_current_thread_id(void);
void        fo4_sleep_ms(fo4_dword_t ms);
fo4_bool_t  fo4_switch_to_thread(void);
fo4_dword_t fo4_get_tick_count(void);
fo4_u64_t   fo4_get_tick_count64(void);
fo4_bool_t  fo4_qpc(fo4_i64_t* out_counter);
fo4_bool_t  fo4_qpf(fo4_i64_t* out_freq);

/* Recursive critical section */
void       fo4_cs_init(fo4_critical_section* cs);
fo4_bool_t fo4_cs_init_spin(fo4_critical_section* cs, fo4_dword_t spin);
void       fo4_cs_destroy(fo4_critical_section* cs);
void       fo4_cs_enter(fo4_critical_section* cs);
fo4_bool_t fo4_cs_try_enter(fo4_critical_section* cs);
void       fo4_cs_leave(fo4_critical_section* cs);

/* SRWLock (lazy-initialized on first use to match Win32 SRWLOCK_INIT = {0}) */
void fo4_srw_init(fo4_srwlock* lock);
void fo4_srw_lock_exclusive(fo4_srwlock* lock);
void fo4_srw_unlock_exclusive(fo4_srwlock* lock);
void fo4_srw_lock_shared(fo4_srwlock* lock);
void fo4_srw_unlock_shared(fo4_srwlock* lock);
void fo4_srw_destroy(fo4_srwlock* lock);

/* TLS slot table (128 slots, zero-initialized per slot) */
fo4_dword_t fo4_tls_alloc(void);
void*       fo4_tls_get(fo4_dword_t index);
fo4_bool_t  fo4_tls_set(fo4_dword_t index, void* value);
fo4_bool_t  fo4_tls_free(fo4_dword_t index);

/* Virtual memory (page-aligned reserve/commit/release tracking) */
void*      fo4_virtual_alloc(void* addr, size_t size, fo4_dword_t alloc_type, fo4_dword_t protect);
fo4_bool_t fo4_virtual_free(void* addr, size_t size, fo4_dword_t free_type);
fo4_bool_t fo4_virtual_protect(void* addr, size_t size, fo4_dword_t new_prot, fo4_dword_t* old_prot);

/* System info */
fo4_dword_t fo4_get_processor_count(void);
fo4_u64_t   fo4_get_total_ram_bytes(void);

#ifdef __cplusplus
}
#endif
