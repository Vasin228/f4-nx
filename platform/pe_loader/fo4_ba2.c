#include "fo4_ba2.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint16_t rd_u16(const uint8_t* p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t rd_u32(const uint8_t* p) {
    return (uint32_t)p[0]
         | ((uint32_t)p[1] << 8)
         | ((uint32_t)p[2] << 16)
         | ((uint32_t)p[3] << 24);
}

static uint64_t rd_u64(const uint8_t* p) {
    return (uint64_t)rd_u32(p) | ((uint64_t)rd_u32(p + 4u) << 32);
}

static int fo4_path_eq_ci(const char* a, const char* b) {
    if (!a || !b) return 0;
    for (;;) {
        unsigned char ca = (unsigned char)*a++;
        unsigned char cb = (unsigned char)*b++;
        if (ca == '/') ca = '\\';
        if (cb == '/') cb = '\\';
        if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca + ('a' - 'A'));
        if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb + ('a' - 'A'));
        if (ca != cb) return 0;
        if (ca == '\0') return 1;
    }
}

void fo4_ba2_close(fo4_ba2_archive* arc) {
    if (!arc) return;
    free(arc->entries);
    free(arc->name_blob);
    memset(arc, 0, sizeof(*arc));
}

int fo4_ba2_open(const char* path, int load_index, uint64_t max_ram_bytes, fo4_ba2_archive* out) {
    if (!path || !out) return -1;
    memset(out, 0, sizeof(*out));
    if (max_ram_bytes == 0u) max_ram_bytes = FO4_BA2_MAX_RAM_BYTES;

    FILE* fp = fopen(path, "rb");
    if (!fp) return -2;

    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return -3; }
    long fsz = ftell(fp);
    if (fsz < 24) { fclose(fp); return -4; }
    out->file_size = (uint64_t)fsz;
    if (fseek(fp, 0, SEEK_SET) != 0) { fclose(fp); return -3; }

    uint8_t hdr[24];
    if (fread(hdr, 1u, sizeof(hdr), fp) != sizeof(hdr)) { fclose(fp); return -5; }
    if (memcmp(hdr, "BTDX", 4u) != 0) { fclose(fp); return -6; }

    out->version = rd_u32(hdr + 4u);
    if (memcmp(hdr + 8u, "GNRL", 4u) == 0) {
        out->type = FO4_BA2_TYPE_GNRL;
    } else if (memcmp(hdr + 8u, "DX10", 4u) == 0) {
        out->type = FO4_BA2_TYPE_DX10;
    } else {
        fclose(fp);
        return -7;
    }
    out->file_count = rd_u32(hdr + 12u);
    out->name_table_offset = rd_u64(hdr + 16u);

    if (!load_index || out->type != FO4_BA2_TYPE_GNRL || out->file_count == 0u) {
        fclose(fp);
        return 0;
    }

    uint64_t entry_bytes = (uint64_t)out->file_count * (uint64_t)sizeof(fo4_ba2_entry);
    uint64_t raw_table_bytes = (uint64_t)out->file_count * 36ULL;
    if (24ULL + raw_table_bytes > out->file_size) { fclose(fp); return -8; }
    if (entry_bytes > max_ram_bytes) { fclose(fp); return -9; }

    fo4_ba2_entry* entries = (fo4_ba2_entry*)calloc(out->file_count, sizeof(fo4_ba2_entry));
    if (!entries) { fclose(fp); return -10; }
    out->entries = entries;
    out->ram_used += entry_bytes;

    for (uint32_t i = 0u; i < out->file_count; ++i) {
        uint8_t rec[36];
        if (fread(rec, 1u, sizeof(rec), fp) != sizeof(rec)) {
            fclose(fp);
            fo4_ba2_close(out);
            return -11;
        }
        entries[i].name_hash = rd_u32(rec + 0u);
        memcpy(entries[i].ext, rec + 4u, 4u);
        entries[i].ext[4] = '\0';
        entries[i].dir_hash = rd_u32(rec + 8u);
        entries[i].flags = rd_u32(rec + 12u);
        entries[i].offset = rd_u64(rec + 16u);
        entries[i].packed_size = rd_u32(rec + 24u);
        entries[i].unpacked_size = rd_u32(rec + 28u);
    }

    /* Optional name table: sequence of uint16 length + UTF-8 bytes per entry. */
    if (out->name_table_offset > 0u && out->name_table_offset < out->file_size) {
        uint64_t nt_bytes = out->file_size - out->name_table_offset;
        if (out->ram_used + nt_bytes <= max_ram_bytes && fseek(fp, (long)out->name_table_offset, SEEK_SET) == 0) {
            char* blob = (char*)malloc((size_t)(nt_bytes + 1u));
            if (blob && fread(blob, 1u, (size_t)nt_bytes, fp) == (size_t)nt_bytes) {
                /* Convert length-prefixed strings in-place? No, allocate compact copy with NULs. */
                char* strs = (char*)malloc((size_t)(nt_bytes + out->file_count + 1u));
                if (strs && out->ram_used + nt_bytes + out->file_count <= max_ram_bytes) {
                    size_t src = 0u, dst = 0u;
                    for (uint32_t i = 0u; i < out->file_count && src + 2u <= (size_t)nt_bytes; ++i) {
                        uint16_t len = rd_u16((const uint8_t*)blob + src);
                        src += 2u;
                        if (src + len > (size_t)nt_bytes) break;
                        entries[i].name = strs + dst;
                        memcpy(strs + dst, blob + src, len);
                        dst += len;
                        strs[dst++] = '\0';
                        src += len;
                    }
                    out->name_blob = strs;
                    out->name_blob_size = (uint64_t)dst;
                    out->ram_used += (uint64_t)(nt_bytes + out->file_count + 1u);
                } else {
                    free(strs);
                }
            }
            free(blob);
        }
    }

    fclose(fp);
    return 0;
}

int fo4_ba2_find_name(const fo4_ba2_archive* arc, const char* needle) {
    if (!arc || !arc->entries || !needle) return -1;
    for (uint32_t i = 0u; i < arc->file_count; ++i) {
        if (arc->entries[i].name && fo4_path_eq_ci(arc->entries[i].name, needle)) {
            return (int)i;
        }
    }
    return -1;
}

int fo4_ba2_read_entry(const char* path, const fo4_ba2_entry* entry,
                       uint8_t** out_buf, size_t* out_size, int* out_is_packed) {
    if (!path || !entry || !out_buf || !out_size) return -1;
    *out_buf = NULL;
    *out_size = 0u;
    if (out_is_packed) *out_is_packed = 0;

    int is_packed = (entry->packed_size > 0u) ? 1 : 0;
    size_t read_sz = is_packed ? (size_t)entry->packed_size : (size_t)entry->unpacked_size;
    if (read_sz == 0u || read_sz > (256u * 1024u * 1024u)) return -2;

    FILE* fp = fopen(path, "rb");
    if (!fp) return -3;
    if (fseek(fp, (long)entry->offset, SEEK_SET) != 0) { fclose(fp); return -4; }

    uint8_t* buf = (uint8_t*)malloc(read_sz);
    if (!buf) { fclose(fp); return -5; }
    size_t got = fread(buf, 1u, read_sz, fp);
    fclose(fp);
    if (got != read_sz) { free(buf); return -6; }

    *out_buf = buf;
    *out_size = read_sz;
    if (out_is_packed) *out_is_packed = is_packed;
    return 0;
}

int fo4_esm_probe(const char* path, fo4_esm_info* out) {
    if (!path || !out) return -1;
    memset(out, 0, sizeof(*out));
    FILE* fp = fopen(path, "rb");
    if (!fp) return -2;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return -3; }
    long fsz = ftell(fp);
    if (fsz < 24) { fclose(fp); return -4; }
    out->file_size = (uint64_t)fsz;
    if (fseek(fp, 0, SEEK_SET) != 0) { fclose(fp); return -3; }
    uint8_t hdr[24];
    if (fread(hdr, 1u, sizeof(hdr), fp) != sizeof(hdr)) { fclose(fp); return -5; }
    fclose(fp);
    if (memcmp(hdr, "TES4", 4u) != 0) return -6;
    out->header_data_size = rd_u32(hdr + 4u);
    out->flags = rd_u32(hdr + 8u);
    out->version = rd_u32(hdr + 12u);
    out->form_version = rd_u16(hdr + 20u);
    return 0;
}
