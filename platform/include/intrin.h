#pragma once
/*
 * Minimal ARM64 / Switch replacement for MSVC <intrin.h>.
 *
 * Under Clang with -fms-extensions/-fms-compatibility, Clang already provides
 * builtins for _InterlockedCompareExchange8/16, _Interlocked*Pointer,
 * _BitScanForward/Reverse, _rotl/_rotr*, _ReadWriteBarrier, __debugbreak, and
 * _ReturnAddress. Do not redefine those builtins on Clang.
 *
 * NOTE on LLP64 vs LP64:
 * Fallout 4 targets MSVC x64 (sizeof(long) == 4). On aarch64-none-elf,
 * sizeof(long) == 8. The 32-bit _Interlocked* helpers operate strictly on
 * 32-bit lanes even when called with `long*` casts from Win64 source.
 */

#include <stdint.h>
#include <stddef.h>
#include "fo4_sse2neon.h"

#ifdef __cplusplus
extern "C" {
#endif

#if !defined(_MSC_VER)
static inline int32_t _InterlockedExchange(volatile void* target, int32_t value) {
    return __atomic_exchange_n((volatile int32_t*)target, value, __ATOMIC_SEQ_CST);
}

static inline int64_t _InterlockedExchange64(volatile int64_t* target, int64_t value) {
    return __atomic_exchange_n(target, value, __ATOMIC_SEQ_CST);
}

static inline int32_t _InterlockedCompareExchange(volatile void* dest, int32_t exch, int32_t comp) {
    __atomic_compare_exchange_n((volatile int32_t*)dest, &comp, exch, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    return comp;
}

static inline int64_t _InterlockedCompareExchange64(volatile int64_t* dest, int64_t exch, int64_t comp) {
    __atomic_compare_exchange_n(dest, &comp, exch, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    return comp;
}

static inline int32_t _InterlockedIncrement(volatile void* addend) {
    return __atomic_add_fetch((volatile int32_t*)addend, 1, __ATOMIC_SEQ_CST);
}

static inline int32_t _InterlockedDecrement(volatile void* addend) {
    return __atomic_sub_fetch((volatile int32_t*)addend, 1, __ATOMIC_SEQ_CST);
}

static inline int64_t _InterlockedIncrement64(volatile int64_t* addend) {
    return __atomic_add_fetch(addend, 1, __ATOMIC_SEQ_CST);
}

static inline int64_t _InterlockedDecrement64(volatile int64_t* addend) {
    return __atomic_sub_fetch(addend, 1, __ATOMIC_SEQ_CST);
}

static inline int32_t _InterlockedExchangeAdd(volatile void* addend, int32_t value) {
    return __atomic_fetch_add((volatile int32_t*)addend, value, __ATOMIC_SEQ_CST);
}

static inline int64_t _InterlockedExchangeAdd64(volatile int64_t* addend, int64_t value) {
    return __atomic_fetch_add(addend, value, __ATOMIC_SEQ_CST);
}

static inline int32_t _InterlockedOr(volatile void* dest, int32_t mask) {
    return __atomic_fetch_or((volatile int32_t*)dest, mask, __ATOMIC_SEQ_CST);
}

static inline int32_t _InterlockedAnd(volatile void* dest, int32_t mask) {
    return __atomic_fetch_and((volatile int32_t*)dest, mask, __ATOMIC_SEQ_CST);
}

static inline int32_t _InterlockedXor(volatile void* dest, int32_t mask) {
    return __atomic_fetch_xor((volatile int32_t*)dest, mask, __ATOMIC_SEQ_CST);
}

static inline uint8_t _BitScanForward64(uint32_t* index, uint64_t mask) {
    if (!mask) return 0;
    *index = (uint32_t)__builtin_ctzll(mask);
    return 1;
}

static inline uint8_t _BitScanReverse64(uint32_t* index, uint64_t mask) {
    if (!mask) return 0;
    *index = (uint32_t)(63 - __builtin_clzll(mask));
    return 1;
}
#endif

static inline uint16_t _byteswap_ushort(uint16_t v) { return __builtin_bswap16(v); }
static inline uint32_t _byteswap_ulong(uint32_t v) { return __builtin_bswap32(v); }
static inline uint64_t _byteswap_uint64(uint64_t v) { return __builtin_bswap64(v); }

static inline uint64_t __rdtsc(void) {
#if defined(__aarch64__)
    uint64_t v;
    __asm__ __volatile__("mrs %0, cntvct_el0" : "=r"(v));
    return v;
#else
    return __builtin_readcyclecounter();
#endif
}

#if !defined(__clang__)
static inline void* _InterlockedExchangePointer(void* volatile* target, void* value) {
    return __atomic_exchange_n(target, value, __ATOMIC_SEQ_CST);
}
static inline void* _InterlockedCompareExchangePointer(void* volatile* dest, void* exch, void* comp) {
    __atomic_compare_exchange_n(dest, &comp, exch, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    return comp;
}
static inline int16_t _InterlockedCompareExchange16(volatile int16_t* dest, int16_t exch, int16_t comp) {
    __atomic_compare_exchange_n(dest, &comp, exch, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    return comp;
}
static inline char _InterlockedCompareExchange8(volatile char* dest, char exch, char comp) {
    __atomic_compare_exchange_n(dest, &comp, exch, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    return comp;
}
static inline uint8_t _BitScanForward(uint32_t* index, uint32_t mask) {
    if (!mask) return 0;
    *index = (uint32_t)__builtin_ctz(mask);
    return 1;
}
static inline uint8_t _BitScanReverse(uint32_t* index, uint32_t mask) {
    if (!mask) return 0;
    *index = (uint32_t)(31 - __builtin_clz(mask));
    return 1;
}
static inline uint32_t _rotl(uint32_t v, int s) {
    uint32_t n = (uint32_t)s & 31u;
    return n ? ((v << n) | (v >> (32u - n))) : v;
}
static inline uint32_t _rotr(uint32_t v, int s) {
    uint32_t n = (uint32_t)s & 31u;
    return n ? ((v >> n) | (v << (32u - n))) : v;
}
static inline uint64_t _rotl64(uint64_t v, int s) {
    uint32_t n = (uint32_t)s & 63u;
    return n ? ((v << n) | (v >> (64u - n))) : v;
}
static inline uint64_t _rotr64(uint64_t v, int s) {
    uint32_t n = (uint32_t)s & 63u;
    return n ? ((v >> n) | (v << (64u - n))) : v;
}
static inline void _ReadWriteBarrier(void) { __asm__ __volatile__("" ::: "memory"); }
static inline void __debugbreak(void) {
#if defined(__aarch64__)
    __asm__ __volatile__("brk #0" ::: "memory");
#else
    __builtin_trap();
#endif
}
static inline void* _ReturnAddress(void) { return __builtin_return_address(0); }
#endif

#ifdef __cplusplus
}
#if !defined(_MSC_VER)
static inline long _InterlockedCompareExchange(volatile long* d, long e, long c) {
    return (long)_InterlockedCompareExchange((volatile void*)d, (int32_t)e, (int32_t)c);
}
static inline long _InterlockedExchange(volatile long* d, long v) {
    return (long)_InterlockedExchange((volatile void*)d, (int32_t)v);
}
static inline long _InterlockedIncrement(volatile long* a) {
    return (long)_InterlockedIncrement((volatile void*)a);
}
static inline long _InterlockedDecrement(volatile long* a) {
    return (long)_InterlockedDecrement((volatile void*)a);
}
static inline long _InterlockedExchangeAdd(volatile long* a, long v) {
    return (long)_InterlockedExchangeAdd((volatile void*)a, (int32_t)v);
}
static inline long _InterlockedOr(volatile long* d, long m) {
    return (long)_InterlockedOr((volatile void*)d, (int32_t)m);
}
static inline long _InterlockedAnd(volatile long* d, long m) {
    return (long)_InterlockedAnd((volatile void*)d, (int32_t)m);
}
static inline long _InterlockedXor(volatile long* d, long m) {
    return (long)_InterlockedXor((volatile void*)d, (int32_t)m);
}
#endif
#endif
