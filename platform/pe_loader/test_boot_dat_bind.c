#include <stdio.h>
#include <stdlib.h>
#include "fo4_pe_loader.h"
#include "fo4_pe_exec.h"

size_t fo4_boot_dat_total(void);
size_t fo4_boot_dat_populate_from_pe(fo4_pe_exec_image* exec, const fo4_pe_image* pe, size_t* out_missing);

int main(int argc, char** argv) {
    const char* exe_path = (argc > 1) ? argv[1] : "/mnt/d/Games/Fallout 4 GOTY/Fallout4.exe";
    const char* dll_path = (argc > 2) ? argv[2] : "/mnt/d/Anti/fo4-nx/build/p032/fo4_boot_slice.dll";

    fo4_pe_image pe;
    if (fo4_pe_load(exe_path, NULL, NULL, &pe) != 0) {
        fprintf(stderr, "FAIL: fo4_pe_load(%s)\n", exe_path);
        return 1;
    }

    fo4_pe_exec_image exec;
    if (fo4_pe_exec_load(dll_path, &exec) != 0) {
        fprintf(stderr, "FAIL: fo4_pe_exec_load(%s)\n", dll_path);
        fo4_pe_free(&pe);
        return 2;
    }

    size_t missing = 0;
    size_t ok = fo4_boot_dat_populate_from_pe(&exec, &pe, &missing);
    size_t total = fo4_boot_dat_total();
    printf("BOOT_DAT_LIVE: ok=%zu missing=%zu total=%zu (%.2f%%)\n",
           ok, missing, total, total ? (100.0 * (double)ok / (double)total) : 0.0);

    fo4_pe_exec_free(&exec);
    fo4_pe_free(&pe);
    return (ok > 0) ? 0 : 3;
}
