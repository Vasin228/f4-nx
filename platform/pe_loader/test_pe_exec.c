#include <assert.h>
#include <stdio.h>
#include "fo4_pe_exec.h"

int main(int argc, char** argv) {
    const char* path = (argc > 1) ? argv[1] : "/mnt/d/Anti/fo4-nx/build/p032/fo4_boot_slice.dll";
    fo4_pe_exec_image img;
    int rc = fo4_pe_exec_load(path, &img);
    if (rc != 0) {
        fprintf(stderr, "fo4_pe_exec_load failed: %d\n", rc);
        return 1;
    }
    assert(img.base != NULL);
    assert(img.stats.section_count >= 3u);
    assert(fo4_pe_exec_rva(&img, 0x1000u) != NULL);
    assert(fo4_pe_exec_rva(&img, img.stats.size_of_image + 4096u) == NULL);
    printf("PE_EXEC_VERIFY: OK base=0x%llx pref=0x%llx size=%u secs=%u dir64=%u pad=%u\n",
           (unsigned long long)img.stats.mapped_base,
           (unsigned long long)img.stats.preferred_base,
           img.stats.size_of_image,
           img.stats.section_count,
           img.stats.relocs_dir64,
           img.stats.relocs_abs_pad);
    fo4_pe_exec_free(&img);
    return 0;
}
