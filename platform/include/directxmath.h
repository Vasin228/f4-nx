#pragma once
/* Route DirectXMath to Microsoft's MIT-licensed ARM64 NEON implementation. */
#ifndef _XM_ARM_NEON_INTRINSICS_
#define _XM_ARM_NEON_INTRINSICS_
#endif
#ifndef _XM_NO_INTRINSICS_
/* NEON enabled */
#endif
#include "../../vendor/DirectXMath/Inc/DirectXMath.h"
#ifndef XM_PERMUTE_PS
#define XM_PERMUTE_PS(v, c) _mm_shuffle_ps((v), (v), (c))
#endif
