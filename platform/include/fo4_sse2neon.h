#pragma once
/* Wrapper around sse2neon.h that preserves Clang's built-in `__int64` keyword
 * under -fms-extensions (sse2neon.h otherwise does `#define __int64 int64_t`,
 * breaking `unsigned __int64`). */
#include "sse2neon.h"
#if defined(__clang__) && defined(__int64)
#undef __int64
#endif

#ifdef __cplusplus
/* Typed lane-array view for MSVC __m128/__m128i/__m128d field accesses (.m128_f32, .m128i_u32, etc.)
 * when compiled against NEON vector typedefs via sse2neon.h (little-endian ARM64). */
template <typename Elem, typename Vec>
static inline Elem* fo4_m128_ptr(Vec& v) {
    return reinterpret_cast<Elem*>(&v);
}
template <typename Elem, typename Vec>
static inline const Elem* fo4_m128_ptr(const Vec& v) {
    return reinterpret_cast<const Elem*>(&v);
}
#endif
