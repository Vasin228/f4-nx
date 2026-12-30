#pragma once
/*
 * Portable C11 Fallout 4 BA2 (BTDX GNRL/DX10) & ESM (TES4) archive reader.
 *
 * Streams only the 24-byte header, entry table, and optional name table so
 * multi-gigabyte archives on Switch SD stay well within the 2 GiB RAM budget.
 */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FO4_BA2_TYPE_GNRL 0u
#define FO4_BA2_TYPE_DX10 1u
#define FO4_BA2_MAX_RAM_BYTES (2ULL * 1024ULL * 1024ULL * 1024ULL)

typedef struct fo4_ba2_entry {
    uint32_t name_hash;
    char     ext[5];
    uint32_t dir_hash;
    uint32_t flags;
    uint64_t offset;
    uint32_t packed_size;
    uint32_t unpacked_size;
    char*    name; /* optional pointer into name_blob (or NULL) */
} fo4_ba2_entry;

typedef struct fo4_ba2_archive {
    uint32_t       version;
    uint32_t       type; /* FO4_BA2_TYPE_GNRL or FO4_BA2_TYPE_DX10 */
    uint32_t       file_count;
    uint64_t       name_table_offset;
    uint64_t       file_size;
    uint64_t       ram_used;
    fo4_ba2_entry* entries; /* populated for GNRL; NULL for DX10 header-only */
    char*          name_blob;
    uint64_t       name_blob_size;
} fo4_ba2_archive;

typedef struct fo4_esm_info {
    uint32_t version;
    uint32_t header_data_size;
    uint32_t flags;
    uint16_t form_version;
    uint64_t file_size;
} fo4_esm_info;

/* Open a BA2 archive (streams header; for GNRL also loads entry + name tables
 * when load_index != 0 and within max_ram_bytes). Returns 0 on success. */
int  fo4_ba2_open(const char* path, int load_index, uint64_t max_ram_bytes, fo4_ba2_archive* out);

/* Case-insensitive, slash-normalized lookup inside a loaded GNRL archive.
 * Returns entry index >= 0, or -1 if not found. */
int  fo4_ba2_find_name(const fo4_ba2_archive* arc, const char* needle);

/* Read a single GNRL entry's bytes from the BA2 file into a newly allocated
 * buffer (caller frees *out_buf). If entry->packed_size > 0, returns the raw
 * compressed payload and sets *out_is_packed = 1. Returns 0 on success. */
int  fo4_ba2_read_entry(const char* path, const fo4_ba2_entry* entry,
                        uint8_t** out_buf, size_t* out_size, int* out_is_packed);

/* Release all memory owned by a fo4_ba2_archive. */
void fo4_ba2_close(fo4_ba2_archive* arc);

/* Validate TES4 header of an ESM/ESP file without reading the whole file. */
int  fo4_esm_probe(const char* path, fo4_esm_info* out);

#ifdef __cplusplus
}
#endif
