#pragma once
/*
 * Minimal AArch64 PE32+ executable-image mapper & DIR64 relocator for fo4-nx (p033).
 *
 * Maps a linked AArch64 PE32+ DLL/image (e.g. `fo4_boot_slice.dll` produced by
 * `tools/build_boot_pe.py` with `lld-link-18 /machine:arm64`) into contiguous
 * memory, copies all sections at their RVAs, and applies IMAGE_REL_BASED_DIR64
 * base relocations so the Switch ELF NRO can branch into MSVC-ABI ARM64 code.
 */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct fo4_pe_exec_stats {
    uint64_t preferred_base;
    uint64_t mapped_base;
    uint32_t size_of_image;
    uint32_t entry_rva;
    uint32_t text_rva;
    uint32_t text_size;
    uint32_t reloc_rva;
    uint32_t reloc_size;
    uint32_t section_count;
    uint32_t relocs_dir64;
    uint32_t relocs_text_rebased;
    uint32_t relocs_abs_pad;
} fo4_pe_exec_stats;

typedef struct fo4_pe_exec_image {
    uint8_t*           base;
    size_t             size;
    int                is_exec_mapped;
    fo4_pe_exec_stats  stats;
#if defined(__SWITCH__)
    void*              jit_impl;
    void*              vmem_res;
    uint8_t*           jit_rx_base;
    uint8_t*           jit_rw_base;
    size_t             jit_size;
#endif
} fo4_pe_exec_image;

/* Load, map, and relocate an AArch64 PE32+ image. Returns 0 on success. */
int   fo4_pe_exec_load(const char* path, fo4_pe_exec_image* out_img);

/* Transition `.text` to W^X executable memory (libnx Jit on Switch, mprotect RX on POSIX). */
int   fo4_pe_exec_make_executable(fo4_pe_exec_image* img);

/* Translate an RVA inside the mapped image to a live callable/data pointer. */
void* fo4_pe_exec_rva(const fo4_pe_exec_image* img, uint32_t rva);

/* Unmap and release all memory associated with the image. */
void  fo4_pe_exec_free(fo4_pe_exec_image* img);

#ifdef __cplusplus
}
#endif
