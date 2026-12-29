#include "fo4_pe_loader.h"

#include <stdio.h>
#include <stdint.h>

static uint64_t mock_resolver(uint64_t pc_va, void* user) {
    (void)user;
    /* Deterministic sentinel marking patched code pointers in this host test. */
    return 0xAA00000000000000ULL | (pc_va & 0xFFFFFFFFULL);
}

int main(int argc, char** argv) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s /path/to/Fallout4.exe\n", argv[0]);
        return 2;
    }
    fo4_pe_image img;
    int rc = fo4_pe_load(argv[1], mock_resolver, NULL, &img);
    if (rc != 0) {
        fprintf(stderr, "FAIL: fo4_pe_load returned %d\n", rc);
        return 1;
    }
    printf("PASS: mapped .rdata=%.2f MiB, .data=%.2f MiB (raw %.2f MiB), .tls=%u B, total=%.2f MiB\n",
           img.rdata.vsize / 1048576.0,
           img.data.vsize / 1048576.0,
           img.data.raw_size / 1048576.0,
           img.tls.vsize,
           img.stats.total_mapped_bytes / 1048576.0);
    printf("RELOCS: total_dir64=%u in_text_skipped=%u data_rebased=%u code_patched=%u code_unresolved=%u other=%u unsupported=%u\n",
           img.stats.relocs_total_dir64,
           img.stats.relocs_in_text_skipped,
           img.stats.relocs_data_rebased,
           img.stats.relocs_code_patched,
           img.stats.relocs_code_unresolved,
           img.stats.relocs_other_target,
           img.stats.relocs_unsupported_type);

    /* Sanity check: IAIWorldLocation vtable (DAT_142c489e8) must translate & contain patched code slots. */
    uint64_t* vtbl = (uint64_t*)fo4_pe_translate_data(&img, 0x142c489e8ULL);
    if (!vtbl) {
        fprintf(stderr, "FAIL: DAT_142c489e8 did not translate\n");
        fo4_pe_free(&img);
        return 1;
    }
    printf("CHECK DAT_142c489e8[0] = 0x%016llx (expected 0xaa0000004xxxxxxx sentinel)\n",
           (unsigned long long)vtbl[0]);
    if ((vtbl[0] >> 56) != 0xAAu) {
        fprintf(stderr, "FAIL: vtable slot 0 was not patched by resolver\n");
        fo4_pe_free(&img);
        return 1;
    }

    fo4_pe_free(&img);
    printf("ALL PE LOADER CHECKS PASS\n");
    return 0;
}
