#pragma once
/*
 * Full 154-slot IAT binder for the AArch64 PE32+ boot slice (`fo4_boot_slice.dll`).
 * Generated table lives in gitignored `build/generated/fo4_boot_iat_bind.c`.
 */
#include <stddef.h>
#include "fo4_pe_exec.h"

#ifdef __cplusplus
extern "C" {
#endif

size_t fo4_boot_iat_bind_all(const fo4_pe_exec_image* img);
size_t fo4_boot_iat_slot_count(void);

#ifdef __cplusplus
}
#endif
