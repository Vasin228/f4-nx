#include "fo4_shader_pack.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int fo4_shader_pack_load(const char* path, fo4_shader_pack* out_pack) {
    if (!path || !out_pack) {
        return -1;
    }
    memset(out_pack, 0, sizeof(*out_pack));

    FILE* f = fopen(path, "rb");
    if (!f) {
        return -2;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return -3;
    }
    long fsz = ftell(f);
    if (fsz < 16 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return -3;
    }

    uint8_t hdr[16];
    if (fread(hdr, 1, sizeof(hdr), f) != sizeof(hdr)) {
        fclose(f);
        return -4;
    }
    if (memcmp(hdr, "F4SH", 4) != 0) {
        fclose(f);
        return -5;
    }
    uint32_t ver = 0u, count = 0u;
    memcpy(&ver, hdr + 4, 4);
    memcpy(&count, hdr + 8, 4);
    if ((ver != 1u && ver != 2u) || count == 0u || count > 65536u) {
        fclose(f);
        return -6;
    }
    size_t table_bytes = (size_t)count * sizeof(fo4_shader_entry);
    if (16u + table_bytes > (size_t)fsz) {
        fclose(f);
        return -7;
    }

    uint8_t* blob = (uint8_t*)malloc((size_t)fsz);
    if (!blob) {
        fclose(f);
        return -8;
    }
    memcpy(blob, hdr, sizeof(hdr));
    if (fread(blob + 16, 1, (size_t)fsz - 16u, f) != (size_t)fsz - 16u) {
        free(blob);
        fclose(f);
        return -9;
    }
    fclose(f);

    fo4_shader_entry* entries = (fo4_shader_entry*)(blob + 16);
    for (uint32_t i = 0u; i < count; ++i) {
        uint64_t end = (uint64_t)entries[i].data_offset + (uint64_t)entries[i].data_size;
        if (entries[i].data_size == 0u || end > (uint64_t)fsz) {
            free(blob);
            return -10;
        }
    }

    out_pack->count = count;
    out_pack->entries = entries;
    out_pack->blob = blob;
    out_pack->blob_size = (size_t)fsz;
    out_pack->version = ver;
    return 0;
}

const fo4_shader_entry* fo4_shader_pack_find_by_offset(const fo4_shader_pack* pack, uint32_t fxp_offset) {
    if (!pack || !pack->entries) {
        return NULL;
    }
    for (uint32_t i = 0u; i < pack->count; ++i) {
        if (pack->entries[i].fxp_offset == fxp_offset) {
            return &pack->entries[i];
        }
    }
    return NULL;
}

uint32_t fo4_shader_pack_fnv1a32(const void* data, uint64_t len) {
    if (!data || len == 0u) {
        return 0u;
    }
    const uint8_t* p = (const uint8_t*)data;
    uint32_t h = 2166136261u;
    for (uint64_t i = 0u; i < len; ++i) {
        h ^= (uint32_t)p[i];
        h *= 16777619u;
    }
    return h;
}

const fo4_shader_entry* fo4_shader_pack_find_by_hash(const fo4_shader_pack* pack, uint32_t stage, uint32_t hash) {
    if (!pack || !pack->entries || pack->version < 2u || hash == 0u) {
        return NULL;
    }
    for (uint32_t i = 0u; i < pack->count; ++i) {
        if (pack->entries[i].stage == stage && pack->entries[i].reserved == hash) {
            return &pack->entries[i];
        }
    }
    return NULL;
}

const void* fo4_shader_pack_get_bytes(const fo4_shader_pack* pack, const fo4_shader_entry* entry) {
    if (!pack || !pack->blob || !entry) {
        return NULL;
    }
    uint64_t end = (uint64_t)entry->data_offset + (uint64_t)entry->data_size;
    if (end > pack->blob_size) {
        return NULL;
    }
    return pack->blob + entry->data_offset;
}

void fo4_shader_pack_free(fo4_shader_pack* pack) {
    if (!pack) {
        return;
    }
    free(pack->blob);
    memset(pack, 0, sizeof(*pack));
}
