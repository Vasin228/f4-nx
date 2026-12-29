#include "fo4_pe_exec.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__SWITCH__)
#include <malloc.h>
#include <switch.h>
#elif defined(__linux__) || defined(__APPLE__)
#include <sys/mman.h>
#endif

#define FO4_PE_MACHINE_ARM64 0xAA64u
#define FO4_PE_OPT_MAGIC_64  0x020Bu
#define FO4_REL_ABSOLUTE     0u
#define FO4_REL_DIR64        10u

static uint16_t rd_u16(const uint8_t* p) {
    uint16_t v = 0;
    memcpy(&v, p, sizeof(v));
    return v;
}

static uint32_t rd_u32(const uint8_t* p) {
    uint32_t v = 0;
    memcpy(&v, p, sizeof(v));
    return v;
}

static uint64_t rd_u64(const uint8_t* p) {
    uint64_t v = 0;
    memcpy(&v, p, sizeof(v));
    return v;
}

static void wr_u64(uint8_t* p, uint64_t v) {
    memcpy(p, &v, sizeof(v));
}

static int apply_dir64_pass(
    uint8_t* mapped,
    size_t aligned_sz,
    uint64_t old_base,
    uint64_t new_data_base,
    uint64_t new_text_base,
    uint32_t text_rva,
    uint32_t text_size,
    uint32_t reloc_rva,
    uint32_t reloc_sz,
    uint32_t* out_dir64,
    uint32_t* out_text_rebased,
    uint32_t* out_pad)
{
    uint32_t n_dir64 = 0u, n_text = 0u, n_pad = 0u;
    if (reloc_rva == 0u || reloc_sz == 0u) {
        if (out_dir64) *out_dir64 = 0u;
        if (out_text_rebased) *out_text_rebased = 0u;
        if (out_pad) *out_pad = 0u;
        return 0;
    }
    if ((uint64_t)reloc_rva + (uint64_t)reloc_sz > (uint64_t)aligned_sz) {
        return -14;
    }
    uint32_t off = reloc_rva;
    uint32_t end = reloc_rva + reloc_sz;
    while (off + 8u <= end) {
        uint32_t page_rva = rd_u32(mapped + off);
        uint32_t blk_sz   = rd_u32(mapped + off + 4u);
        if (blk_sz < 8u || off + blk_sz > end) {
            break;
        }
        uint32_t n_ent = (blk_sz - 8u) / 2u;
        for (uint32_t j = 0u; j < n_ent; ++j) {
            uint16_t ent  = rd_u16(mapped + off + 8u + j * 2u);
            uint32_t type = ent >> 12;
            uint32_t pg_o = ent & 0x0FFFu;
            if (type == FO4_REL_ABSOLUTE) {
                ++n_pad;
            } else if (type == FO4_REL_DIR64) {
                uint64_t slot_rva = (uint64_t)page_rva + (uint64_t)pg_o;
                if (slot_rva + 8u > (uint64_t)aligned_sz) {
                    return -15;
                }
                uint64_t val = rd_u64(mapped + slot_rva);
                uint64_t tgt_rva = val - old_base;
                if (new_text_base != 0u &&
                    tgt_rva >= (uint64_t)text_rva &&
                    tgt_rva < (uint64_t)text_rva + (uint64_t)text_size) {
                    wr_u64(mapped + slot_rva, new_text_base + (tgt_rva - (uint64_t)text_rva));
                    ++n_text;
                } else {
                    wr_u64(mapped + slot_rva, new_data_base + tgt_rva);
                }
                ++n_dir64;
            } else {
                return -16; /* unsupported relocation type */
            }
        }
        off += blk_sz;
    }
    if (out_dir64) *out_dir64 = n_dir64;
    if (out_text_rebased) *out_text_rebased = n_text;
    if (out_pad) *out_pad = n_pad;
    return 0;
}

int fo4_pe_exec_load(const char* path, fo4_pe_exec_image* out_img) {
    if (!path || !out_img) {
        return -1;
    }
    memset(out_img, 0, sizeof(*out_img));

    FILE* f = fopen(path, "rb");
    if (!f) {
        return -2;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return -3;
    }
    long fsz = ftell(f);
    if (fsz < 0x100 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return -3;
    }
    uint8_t* file_buf = (uint8_t*)malloc((size_t)fsz);
    if (!file_buf) {
        fclose(f);
        return -4;
    }
    if (fread(file_buf, 1u, (size_t)fsz, f) != (size_t)fsz) {
        free(file_buf);
        fclose(f);
        return -5;
    }
    fclose(f);

    if (file_buf[0] != 'M' || file_buf[1] != 'Z') {
        free(file_buf);
        return -6;
    }
    uint32_t pe_off = rd_u32(file_buf + 0x3C);
    if ((size_t)pe_off + 24u > (size_t)fsz || memcmp(file_buf + pe_off, "PE\0\0", 4) != 0) {
        free(file_buf);
        return -7;
    }

    const uint8_t* coff = file_buf + pe_off + 4u;
    uint16_t machine = rd_u16(coff + 0u);
    uint16_t nsec    = rd_u16(coff + 2u);
    uint16_t opt_sz  = rd_u16(coff + 16u);
    if (machine != FO4_PE_MACHINE_ARM64 || nsec == 0u || opt_sz < 112u + 6u * 8u) {
        free(file_buf);
        return -8;
    }

    const uint8_t* opt = coff + 20u;
    if ((size_t)(opt - file_buf) + opt_sz + (size_t)nsec * 40u > (size_t)fsz) {
        free(file_buf);
        return -9;
    }
    if (rd_u16(opt + 0u) != FO4_PE_OPT_MAGIC_64) {
        free(file_buf);
        return -10;
    }

    uint32_t entry_rva     = rd_u32(opt + 16u);
    uint64_t image_base    = rd_u64(opt + 24u);
    uint32_t size_of_image = rd_u32(opt + 56u);
    uint32_t reloc_rva     = rd_u32(opt + 112u + 5u * 8u);
    uint32_t reloc_sz      = rd_u32(opt + 112u + 5u * 8u + 4u);

    if (size_of_image == 0u || size_of_image > 256u * 1024u * 1024u) {
        free(file_buf);
        return -11;
    }

    size_t aligned_sz = ((size_t)size_of_image + 4095u) & ~(size_t)4095u;
    uint8_t* mapped = NULL;
    int is_exec = 0;

#if defined(__SWITCH__)
    /* Allocate page-aligned image buffer; RX transition uses jitCreate on live exec path. */
    mapped = (uint8_t*)memalign(4096u, aligned_sz);
    if (mapped) {
        memset(mapped, 0, aligned_sz);
    }
#elif defined(__linux__) || defined(__APPLE__)
    void* mp = mmap(NULL, aligned_sz, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mp != MAP_FAILED) {
        mapped = (uint8_t*)mp;
    }
#else
    mapped = (uint8_t*)calloc(1u, aligned_sz);
#endif
    if (!mapped) {
        free(file_buf);
        return -12;
    }

    /* Copy sections into mapped image at exact RVAs */
    uint32_t text_rva = 0u;
    uint32_t text_vsize = 0u;
    const uint8_t* sec = opt + opt_sz;
    for (uint16_t i = 0u; i < nsec; ++i, sec += 40u) {
        uint32_t vsize  = rd_u32(sec + 8u);
        uint32_t rva    = rd_u32(sec + 12u);
        uint32_t raw_sz = rd_u32(sec + 16u);
        uint32_t raw_pt = rd_u32(sec + 20u);
        if (memcmp(sec, ".text\0\0\0", 8) == 0) {
            text_rva = rva;
            text_vsize = vsize ? vsize : raw_sz;
        }
        if (raw_sz == 0u) {
            continue;
        }
        if ((uint64_t)raw_pt + (uint64_t)raw_sz > (uint64_t)fsz ||
            (uint64_t)rva + (uint64_t)raw_sz > (uint64_t)aligned_sz) {
            free(file_buf);
            out_img->base = mapped;
            out_img->size = aligned_sz;
            fo4_pe_exec_free(out_img);
            return -13;
        }
        memcpy(mapped + rva, file_buf + raw_pt, raw_sz);
    }
    free(file_buf);

    /* Apply IMAGE_REL_BASED_DIR64 base relocations (single-base pass on load) */
    uint64_t mapped_addr = (uint64_t)(uintptr_t)mapped;
    uint32_t n_dir64 = 0u, n_text = 0u, n_pad = 0u;
    int rel_rc = apply_dir64_pass(
        mapped, aligned_sz,
        image_base, mapped_addr, 0u,
        text_rva, text_vsize,
        reloc_rva, reloc_sz,
        &n_dir64, &n_text, &n_pad);
    if (rel_rc != 0) {
        out_img->base = mapped;
        out_img->size = aligned_sz;
        fo4_pe_exec_free(out_img);
        return rel_rc;
    }

#if defined(__SWITCH__)
    armDCacheFlush(mapped, aligned_sz);
    armICacheInvalidate(mapped, aligned_sz);
#elif defined(__linux__) || defined(__APPLE__)
    is_exec = 0; /* keep RW unless explicitly promoted by caller */
#endif

    out_img->base = mapped;
    out_img->size = aligned_sz;
    out_img->is_exec_mapped = is_exec;
    out_img->stats.preferred_base = image_base;
    out_img->stats.mapped_base = mapped_addr;
    out_img->stats.size_of_image = size_of_image;
    out_img->stats.entry_rva = entry_rva;
    out_img->stats.text_rva = text_rva;
    out_img->stats.text_size = text_vsize;
    out_img->stats.reloc_rva = reloc_rva;
    out_img->stats.reloc_size = reloc_sz;
    out_img->stats.section_count = nsec;
    out_img->stats.relocs_dir64 = n_dir64;
    out_img->stats.relocs_text_rebased = n_text;
    out_img->stats.relocs_abs_pad = n_pad;
    return 0;
}

int fo4_pe_exec_make_executable(fo4_pe_exec_image* img) {
    if (!img || !img->base || img->stats.text_size == 0u) {
        return -1;
    }
    if (img->is_exec_mapped) {
        return 0;
    }
    uint32_t rva = img->stats.text_rva;
    size_t sz = ((size_t)img->stats.text_size + 4095u) & ~(size_t)4095u;
    if ((size_t)rva + sz > img->size) {
        return -2;
    }

#if defined(__SWITCH__)
    Jit* jit = (Jit*)calloc(1u, sizeof(*jit));
    if (!jit) {
        return -3;
    }
    Result rc = jitCreate(jit, sz);
    if (R_FAILED(rc)) {
        free(jit);
        return -4;
    }
    rc = jitTransitionToWritable(jit);
    if (R_FAILED(rc)) {
        jitClose(jit);
        free(jit);
        return -5;
    }
    uint8_t* rw = (uint8_t*)jitGetRwAddr(jit);
    uint8_t* rx = (uint8_t*)jitGetRxAddr(jit);
    memcpy(rw, img->base + rva, img->stats.text_size);
    /* Patch any DIR64 literal-pool slots located INSIDE .text directly inside jit_rw_base! */
    if (img->stats.reloc_rva != 0u && img->stats.reloc_size != 0u) {
        uint32_t off = img->stats.reloc_rva;
        uint32_t end = off + img->stats.reloc_size;
        while (off + 8u <= end) {
            uint32_t page_rva = rd_u32(img->base + off);
            uint32_t blk_sz   = rd_u32(img->base + off + 4u);
            if (blk_sz < 8u || off + blk_sz > end) break;
            uint32_t n_ent = (blk_sz - 8u) / 2u;
            for (uint32_t j = 0u; j < n_ent; ++j) {
                uint16_t ent  = rd_u16(img->base + off + 8u + j * 2u);
                if ((ent >> 12) != FO4_REL_DIR64) continue;
                uint64_t slot_rva = (uint64_t)page_rva + (uint64_t)(ent & 0x0FFFu);
                if (slot_rva >= (uint64_t)rva &&
                    slot_rva + 8u <= (uint64_t)rva + (uint64_t)img->stats.text_size) {
                    /* Value was already rebased to mapped_base in load(); if target is in .text, redirect to rx. */
                    uint64_t cur = rd_u64(img->base + slot_rva);
                    uint64_t tgt_rva = cur - img->stats.mapped_base;
                    if (tgt_rva >= (uint64_t)rva && tgt_rva < (uint64_t)rva + (uint64_t)img->stats.text_size) {
                        wr_u64(rw + (slot_rva - (uint64_t)rva), (uint64_t)(uintptr_t)rx + (tgt_rva - (uint64_t)rva));
                    } else {
                        wr_u64(rw + (slot_rva - (uint64_t)rva), cur);
                    }
                }
            }
            off += blk_sz;
        }
    }
    rc = jitTransitionToExecutable(jit);
    if (R_FAILED(rc)) {
        jitClose(jit);
        free(jit);
        return -6;
    }
    armDCacheFlush(rx, sz);
    armICacheInvalidate(rx, sz);
    /* Rebase .text DIR64 targets inside data/rdata to the live jit_rx_base */
    uint32_t n_d64 = 0u, n_txt = 0u, n_pd = 0u;
    int rrc = apply_dir64_pass(
        img->base, img->size,
        img->stats.mapped_base, img->stats.mapped_base,
        (uint64_t)(uintptr_t)rx,
        img->stats.text_rva, img->stats.text_size,
        img->stats.reloc_rva, img->stats.reloc_size,
        &n_d64, &n_txt, &n_pd);
    if (rrc != 0) {
        jitClose(jit);
        free(jit);
        return rrc;
    }
    img->stats.relocs_text_rebased = n_txt;
    img->jit_impl = jit;
    img->jit_rw_base = rw;
    img->jit_rx_base = rx;
    img->jit_size = sz;
    img->is_exec_mapped = 1;
    return 0;
#elif defined(__linux__) || defined(__APPLE__)
    if (mprotect(img->base + rva, sz, PROT_READ | PROT_EXEC) != 0) {
        return -4;
    }
    img->is_exec_mapped = 1;
    return 0;
#else
    return -7;
#endif
}

void* fo4_pe_exec_rva(const fo4_pe_exec_image* img, uint32_t rva) {
    if (!img || !img->base || rva >= img->size) {
        return NULL;
    }
#if defined(__SWITCH__)
    if (img->is_exec_mapped && img->jit_rx_base &&
        rva >= img->stats.text_rva &&
        rva < img->stats.text_rva + img->stats.text_size) {
        return img->jit_rx_base + (rva - img->stats.text_rva);
    }
#endif
    return img->base + rva;
}

void fo4_pe_exec_free(fo4_pe_exec_image* img) {
    if (!img) {
        return;
    }
#if defined(__SWITCH__)
    if (img->jit_impl) {
        jitClose((Jit*)img->jit_impl);
        free(img->jit_impl);
    }
#endif
    if (img->base) {
#if defined(__SWITCH__)
        free(img->base);
#elif defined(__linux__) || defined(__APPLE__)
        munmap(img->base, img->size);
#else
        free(img->base);
#endif
    }
    memset(img, 0, sizeof(*img));
}
