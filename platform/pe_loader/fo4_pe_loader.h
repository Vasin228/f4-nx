#pragma once
/*
 * PE32+ data-section loader & DIR64 relocation patcher for Fallout 4 (1.10.163.0).
 *
 * Loads only the live data sections (.rdata, .data, .tls) from a user-supplied
 * Fallout4.exe — never executes or allocates the x64 .text section. Walks .reloc
 * DIR64 entries to rebase data pointers and rewrite code pointers (vtables,
 * callbacks) via the caller-provided lookup callback.
 *
 * Portable C11: compiles identically on POSIX host tests and Switch libnx.
 */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FO4_PE_EXPECTED_BASE 0x140000000ULL
#define FO4_PE_CODE_START    0x140001000ULL
#define FO4_PE_CODE_END      0x142C17000ULL

typedef uint64_t (*fo4_pe_code_resolver_fn)(uint64_t pc_va, void* user);

typedef struct fo4_pe_section {
    char name[9];
    uint64_t pc_va;
    uint32_t vsize;
    uint32_t raw_size;
    uint32_t raw_off;
    uint32_t flags;
    uint8_t* mem;
} fo4_pe_section;

typedef struct fo4_pe_stats {
    uint64_t image_base;
    uint32_t size_of_image;
    uint32_t entry_rva;
    uint64_t total_mapped_bytes;
    uint32_t relocs_total_dir64;
    uint32_t relocs_in_text_skipped;
    uint32_t relocs_data_rebased;
    uint32_t relocs_code_patched;
    uint32_t relocs_code_unresolved;
    uint32_t relocs_other_target;
    uint32_t relocs_unsupported_type;
} fo4_pe_stats;

typedef struct fo4_pe_image {
    fo4_pe_section rdata;
    fo4_pe_section data;
    fo4_pe_section tls;
    fo4_pe_stats stats;
} fo4_pe_image;

/* Returns 0 on success, negative error code on failure. */
int fo4_pe_load(
    const char* exe_path,
    fo4_pe_code_resolver_fn resolver,
    void* user,
    fo4_pe_image* out_img);

/* Translate an original PC data VA (.rdata/.data/.tls) into mapped host memory, or NULL. */
void* fo4_pe_translate_data(const fo4_pe_image* img, uint64_t pc_va);

/* Free all mapped section memory and reset struct. */
void fo4_pe_free(fo4_pe_image* img);

#ifdef __cplusplus
}
#endif
