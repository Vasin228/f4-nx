#include <stdio.h>
#include <stdlib.h>
#include "fo4_pe_loader.h"

extern const size_t fo4_dat_binding_count;
extern size_t fo4_dat_check_all(const fo4_pe_image* pe, size_t* out_missing);

int main(int argc, char** argv) {
    const char* exe = (argc > 1) ? argv[1] : "/mnt/d/Games/Fallout 4 GOTY/Fallout4.exe";
    fo4_pe_image pe;
    int rc = fo4_pe_load(exe, NULL, NULL, &pe);
    if (rc != 0) {
        fprintf(stderr, "fo4_pe_load failed: %d\n", rc);
        return 1;
    }
    size_t missing = 0;
    size_t ok = fo4_dat_check_all(&pe, &missing);
    printf("DAT_BRIDGE_VERIFY: ok=%zu missing=%zu total=%zu\n", ok, missing, fo4_dat_binding_count);
    fo4_pe_free(&pe);
    return (missing == 0 && ok == fo4_dat_binding_count) ? 0 : 2;
}
