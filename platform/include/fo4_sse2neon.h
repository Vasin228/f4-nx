#pragma once
/* Wrapper around sse2neon.h that preserves Clang's built-in `__int64` keyword
 * under -fms-extensions (sse2neon.h otherwise does `#define __int64 int64_t`,
 * breaking `unsigned __int64`). */
#include "sse2neon.h"
#if defined(__clang__) && defined(__int64)
#undef __int64
#endif
