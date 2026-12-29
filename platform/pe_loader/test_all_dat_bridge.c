#include <stdio.h>
#include "fo4_pe_loader.h"

extern const size_t fo4_all_dat_count;
extern size_t fo4_all_dat_check(const fo4_pe_image* pe, size_t* out_missing);

int main(int argc, char** argv) {
    const char* exe = (argc > 1) ? argv[1] : "/mnt/d/Games/Fallout 4 GOTY/Fallout4.exe";
    fo4_pe_image pe;
    int rc = fo4_pe_load(exe, NULL, NULL, &pe);
    if (rc != 0) {
        fprintf(stderr, "fo4_pe_load failed: %d\n", rc);
        return 1;
    }
    size_t missing = 0u;
    size_t ok = fo4_all_dat_check(&pe, &missing);
    printf("ALL_DAT_VERIFY: ok=%zu missing=%zu total=%zu (%.2f%%)\n",
           ok, missing, fo4_all_dat_count,
           fo4_all_dat_count ? (100.0 * (double)ok / (double)fo4_all_dat_count) : 0.0);
    fo4_pe_free(&pe);
    return 0;
}
