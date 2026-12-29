#include "fo4_pe_loader.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint16_t rd_u16(const uint8_t* p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t rd_u32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t rd_u64(const uint8_t* p) {
    return (uint64_t)rd_u32(p) | ((uint64_t)rd_u32(p + 4) << 32);
}

static void wr_u64(uint8_t* p, uint64_t v) {
    for (int i = 0; i < 8; ++i) {
        p[i] = (uint8_t)((v >> (i * 8)) & 0xFFu);
    }
}

typedef struct raw_sec {
    char name[9];
    uint32_t va;
    uint32_t vsize;
    uint32_t raw_size;
    uint32_t raw_off;
    uint32_t flags;
} raw_sec;

static const raw_sec* find_sec_by_rva(const raw_sec* secs, uint16_t nsec, uint32_t rva) {
    for (uint16_t i = 0; i < nsec; ++i) {
        uint32_t span = secs[i].vsize > secs[i].raw_size ? secs[i].vsize : secs[i].raw_size;
        if (rva >= secs[i].va && rva < secs[i].va + span) {
            return &secs[i];
        }
    }
    return NULL;
}

static const raw_sec* find_sec_by_name(const raw_sec* secs, uint16_t nsec, const char* name) {
    for (uint16_t i = 0; i < nsec; ++i) {
        if (strcmp(secs[i].name, name) == 0) {
            return &secs[i];
        }
    }
    return NULL;
}

static int map_section(FILE* fp, uint64_t image_base, const raw_sec* rs, fo4_pe_section* dst) {
    if (!rs || rs->vsize == 0) {
        return -1;
    }
    size_t alloc_sz = (size_t)rs->vsize;
    if (rs->raw_size > alloc_sz) {
        alloc_sz = (size_t)rs->raw_size;
    }
    /* Allocate page-aligned memory (zero-filled for BSS tail in .data). */
    uint8_t* mem = (uint8_t*)calloc(1, alloc_sz);
    if (!mem) {
        return -2;
    }
    if (rs->raw_size > 0) {
        if (fseek(fp, (long)rs->raw_off, SEEK_SET) != 0) {
            free(mem);
            return -3;
        }
        size_t to_read = rs->raw_size < alloc_sz ? rs->raw_size : alloc_sz;
        if (fread(mem, 1, to_read, fp) != to_read) {
            free(mem);
            return -4;
        }
    }
    memcpy(dst->name, rs->name, sizeof(dst->name));
    dst->pc_va = image_base + rs->va;
    dst->vsize = rs->vsize;
    dst->raw_size = rs->raw_size;
    dst->raw_off = rs->raw_off;
    dst->flags = rs->flags;
    dst->mem = mem;
    return 0;
}

void* fo4_pe_translate_data(const fo4_pe_image* img, uint64_t pc_va) {
    if (!img) {
        return NULL;
    }
    const fo4_pe_section* list[3] = { &img->rdata, &img->data, &img->tls };
    for (int i = 0; i < 3; ++i) {
        const fo4_pe_section* s = list[i];
        if (s->mem && pc_va >= s->pc_va && pc_va < s->pc_va + s->vsize) {
            return s->mem + (pc_va - s->pc_va);
        }
    }
    return NULL;
}

static uint8_t* translate_data_slot(fo4_pe_image* img, uint64_t pc_va, uint32_t width) {
    fo4_pe_section* list[3] = { &img->rdata, &img->data, &img->tls };
    for (int i = 0; i < 3; ++i) {
        fo4_pe_section* s = list[i];
        if (s->mem && pc_va >= s->pc_va && (pc_va - s->pc_va) + width <= s->vsize) {
            return s->mem + (pc_va - s->pc_va);
        }
    }
    return NULL;
}

int fo4_pe_load(
    const char* exe_path,
    fo4_pe_code_resolver_fn resolver,
    void* user,
    fo4_pe_image* out_img)
{
    if (!exe_path || !out_img) {
        return -1;
    }
    memset(out_img, 0, sizeof(*out_img));

    FILE* fp = fopen(exe_path, "rb");
    if (!fp) {
        return -2;
    }

    uint8_t dos[64];
    if (fread(dos, 1, sizeof(dos), fp) != sizeof(dos) || dos[0] != 'M' || dos[1] != 'Z') {
        fclose(fp);
        return -3;
    }
    uint32_t pe_off = rd_u32(dos + 0x3C);
    if (fseek(fp, (long)pe_off, SEEK_SET) != 0) {
        fclose(fp);
        return -4;
    }
    uint8_t coff[24];
    if (fread(coff, 1, sizeof(coff), fp) != sizeof(coff) || memcmp(coff, "PE\0\0", 4) != 0) {
        fclose(fp);
        return -5;
    }
    uint16_t machine = rd_u16(coff + 4);
    uint16_t nsec = rd_u16(coff + 6);
    uint16_t opt_sz = rd_u16(coff + 20);
    if (machine != 0x8664u || nsec == 0 || nsec > 64 || opt_sz < 160) {
        fclose(fp);
        return -6;
    }

    uint8_t* opt = (uint8_t*)malloc(opt_sz);
    if (!opt) {
        fclose(fp);
        return -7;
    }
    if (fread(opt, 1, opt_sz, fp) != opt_sz || rd_u16(opt) != 0x20Bu) {
        free(opt);
        fclose(fp);
        return -8;
    }

    uint64_t image_base = rd_u64(opt + 24);
    uint32_t entry_rva = rd_u32(opt + 16);
    uint32_t size_of_image = rd_u32(opt + 56);
    uint32_t reloc_rva = rd_u32(opt + 112 + 5 * 8);
    uint32_t reloc_sz = rd_u32(opt + 112 + 5 * 8 + 4);
    free(opt);

    if (image_base != FO4_PE_EXPECTED_BASE) {
        fclose(fp);
        return -9;
    }

    raw_sec secs[64];
    memset(secs, 0, sizeof(secs));
    for (uint16_t i = 0; i < nsec; ++i) {
        uint8_t sh[40];
        if (fread(sh, 1, sizeof(sh), fp) != sizeof(sh)) {
            fclose(fp);
            return -10;
        }
        memcpy(secs[i].name, sh, 8);
        secs[i].name[8] = '\0';
        secs[i].vsize = rd_u32(sh + 8);
        secs[i].va = rd_u32(sh + 12);
        secs[i].raw_size = rd_u32(sh + 16);
        secs[i].raw_off = rd_u32(sh + 20);
        secs[i].flags = rd_u32(sh + 36);
    }

    const raw_sec* s_rdata = find_sec_by_name(secs, nsec, ".rdata");
    const raw_sec* s_data = find_sec_by_name(secs, nsec, ".data");
    const raw_sec* s_tls = find_sec_by_name(secs, nsec, ".tls");
    if (!s_rdata || !s_data || !s_tls) {
        fclose(fp);
        return -11;
    }

    if (map_section(fp, image_base, s_rdata, &out_img->rdata) != 0 ||
        map_section(fp, image_base, s_data, &out_img->data) != 0 ||
        map_section(fp, image_base, s_tls, &out_img->tls) != 0) {
        fo4_pe_free(out_img);
        fclose(fp);
        return -12;
    }

    out_img->stats.image_base = image_base;
    out_img->stats.size_of_image = size_of_image;
    out_img->stats.entry_rva = entry_rva;
    out_img->stats.total_mapped_bytes =
        (uint64_t)out_img->rdata.vsize + (uint64_t)out_img->data.vsize + (uint64_t)out_img->tls.vsize;

    /* Walk .reloc DIR64 entries */
    if (reloc_rva != 0 && reloc_sz >= 8) {
        const raw_sec* s_reloc = find_sec_by_rva(secs, nsec, reloc_rva);
        if (!s_reloc || reloc_rva + reloc_sz > s_reloc->va + s_reloc->raw_size) {
            fo4_pe_free(out_img);
            fclose(fp);
            return -13;
        }
        uint8_t* rel_buf = (uint8_t*)malloc(reloc_sz);
        if (!rel_buf) {
            fo4_pe_free(out_img);
            fclose(fp);
            return -14;
        }
        uint32_t file_off = s_reloc->raw_off + (reloc_rva - s_reloc->va);
        if (fseek(fp, (long)file_off, SEEK_SET) != 0 || fread(rel_buf, 1, reloc_sz, fp) != reloc_sz) {
            free(rel_buf);
            fo4_pe_free(out_img);
            fclose(fp);
            return -15;
        }

        uint32_t pos = 0;
        while (pos + 8 <= reloc_sz) {
            uint32_t page_rva = rd_u32(rel_buf + pos);
            uint32_t bsz = rd_u32(rel_buf + pos + 4);
            if (bsz < 8 || pos + bsz > reloc_sz) {
                break;
            }
            uint32_t count = (bsz - 8) / 2;
            for (uint32_t j = 0; j < count; ++j) {
                uint16_t entry = rd_u16(rel_buf + pos + 8 + j * 2);
                uint16_t type = (uint16_t)(entry >> 12);
                uint16_t off = (uint16_t)(entry & 0x0FFFu);
                if (type == 0) {
                    continue;
                }
                if (type != 10) {
                    out_img->stats.relocs_unsupported_type++;
                    continue;
                }
                out_img->stats.relocs_total_dir64++;
                uint64_t site_va = image_base + page_rva + off;
                uint8_t* slot = translate_data_slot(out_img, site_va, 8);
                if (!slot) {
                    /* Relocation lives inside .text or non-mapped metadata section. */
                    out_img->stats.relocs_in_text_skipped++;
                    continue;
                }
                uint64_t target_va = rd_u64(slot);
                void* data_dst = fo4_pe_translate_data(out_img, target_va);
                if (data_dst) {
                    wr_u64(slot, (uint64_t)(uintptr_t)data_dst);
                    out_img->stats.relocs_data_rebased++;
                } else if (target_va >= FO4_PE_CODE_START && target_va < FO4_PE_CODE_END) {
                    uint64_t native_fn = resolver ? resolver(target_va, user) : 0;
                    if (native_fn != 0) {
                        wr_u64(slot, native_fn);
                        out_img->stats.relocs_code_patched++;
                    } else {
                        out_img->stats.relocs_code_unresolved++;
                    }
                } else {
                    out_img->stats.relocs_other_target++;
                }
            }
            pos += bsz;
        }
        free(rel_buf);
    }

    fclose(fp);
    return 0;
}

void fo4_pe_free(fo4_pe_image* img) {
    if (!img) {
        return;
    }
    free(img->rdata.mem);
    free(img->data.mem);
    free(img->tls.mem);
    memset(img, 0, sizeof(*img));
}
