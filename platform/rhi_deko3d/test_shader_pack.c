#include <assert.h>
#include <stdio.h>
#include "fo4_shader_pack.h"

int main(int argc, char** argv) {
    const char* path = (argc > 1) ? argv[1] : "/mnt/d/Anti/fo4-nx/build/generated/fo4_shaders.pack";
    fo4_shader_pack pack;
    int rc = fo4_shader_pack_load(path, &pack);
    if (rc != 0) {
        fprintf(stderr, "fo4_shader_pack_load failed: %d\n", rc);
        return 1;
    }
    assert(pack.count > 3800u);
    uint32_t first_off = pack.entries[0].fxp_offset;
    const fo4_shader_entry* e = fo4_shader_pack_find_by_offset(&pack, first_off);
    assert(e != NULL);
    const void* bytes = fo4_shader_pack_get_bytes(&pack, e);
    assert(bytes != NULL);
    printf("SHADER_PACK_VERIFY: OK count=%u size=%.2f MiB first_dksh_sz=%u\n",
           pack.count, (double)pack.blob_size / 1048576.0, e->data_size);
    fo4_shader_pack_free(&pack);
    return 0;
}
