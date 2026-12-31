#pragma once
/*
 * Portable single-file F4SH Maxwell `.dksh` shader pack loader for fo4-nx (P3).
 * Avoids 3,893 individual FAT32 SD opens on Nintendo Switch.
 */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FO4_SHADER_STAGE_VS 0u
#define FO4_SHADER_STAGE_PS 1u
#define FO4_SHADER_STAGE_CS 2u
#define FO4_SHADER_STAGE_HS 3u
#define FO4_SHADER_STAGE_DS 4u

typedef struct fo4_shader_entry {
    uint32_t index;
    uint32_t stage;
    uint32_t fxp_offset;
    uint32_t data_offset;
    uint32_t data_size;
    uint32_t reserved; /* v2: FNV-1a 32 hash of the source DXBC bytecode (0 = unknown) */
} fo4_shader_entry;

typedef struct fo4_shader_pack {
    uint32_t          count;
    fo4_shader_entry* entries;
    uint8_t*          blob;
    size_t            blob_size;
    uint32_t          version; /* 1: no DXBC hashes; 2: reserved = DXBC hash */
} fo4_shader_pack;

int fo4_shader_pack_load(const char* path, fo4_shader_pack* out_pack);
const fo4_shader_entry* fo4_shader_pack_find_by_offset(const fo4_shader_pack* pack, uint32_t fxp_offset);
/* p108: resolve a game DXBC bytecode blob (stage: FO4_SHADER_STAGE_VS/PS) to
 * its compiled Maxwell .dksh entry via the FNV-1a 32 hash stored in v2 packs. */
uint32_t fo4_shader_pack_fnv1a32(const void* data, uint64_t len);
const fo4_shader_entry* fo4_shader_pack_find_by_hash(const fo4_shader_pack* pack, uint32_t stage, uint32_t hash);
const void* fo4_shader_pack_get_bytes(const fo4_shader_pack* pack, const fo4_shader_entry* entry);
void fo4_shader_pack_free(fo4_shader_pack* pack);

#ifdef __cplusplus
}
#endif
