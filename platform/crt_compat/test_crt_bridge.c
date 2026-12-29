#include "fo4_crt_bridge.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    void* p = fo4_aligned_malloc(128, 64);
    if (!p || ((uintptr_t)p & 63u) != 0) {
        fprintf(stderr, "FAIL: aligned_malloc\n");
        return 1;
    }
    fo4_aligned_free(p);

    if (fo4_stricmp("Fallout4", "fallout4") != 0 || fo4_strnicmp("Vault111", "VAULT999", 5) != 0) {
        fprintf(stderr, "FAIL: stricmp/strnicmp\n");
        return 1;
    }
    char* d = fo4_strdup("Commonwealth");
    if (!d || strcmp(d, "Commonwealth") != 0) {
        fprintf(stderr, "FAIL: strdup\n");
        return 1;
    }
    free(d);

    char buf[8] = {0};
    if (fo4_strcpy_s(buf, sizeof(buf), "FO4") != 0 || fo4_strcat_s(buf, sizeof(buf), "-NX") != 0 ||
        strcmp(buf, "FO4-NX") != 0) {
        fprintf(stderr, "FAIL: strcpy_s/strcat_s\n");
        return 1;
    }
    if (fo4_strcpy_s(buf, sizeof(buf), "TOO_LONG_STRING") != ERANGE || buf[0] != '\0') {
        fprintf(stderr, "FAIL: strcpy_s bounds\n");
        return 1;
    }
    if (fo4_strncpy_s(buf, sizeof(buf), "ABCDEFGHIJK", FO4_CRT_TRUNCATE) != 0 || strcmp(buf, "ABCDEFG") != 0) {
        fprintf(stderr, "FAIL: strncpy_s truncate\n");
        return 1;
    }
    if (fo4_snprintf_s(buf, sizeof(buf), FO4_CRT_TRUNCATE, "%s:%d", "HP", 123456) < 0 ||
        strncmp(buf, "HP:1234", 7) != 0) {
        fprintf(stderr, "FAIL: snprintf_s truncate got '%s'\n", buf);
        return 1;
    }
    if (fo4_time64(NULL) <= 0) {
        fprintf(stderr, "FAIL: time64\n");
        return 1;
    }
    printf("ALL MSVCR110 CRT BRIDGE CHECKS PASS\n");
    return 0;
}
