#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fo4_ba2.h"

int main(int argc, char** argv) {
    const char* ba2_path = (argc > 1) ? argv[1] : NULL;
    if (!ba2_path) {
        /* Synthetic BA2 GNRL archive round-trip test */
        const char* tmp = "/tmp/test_fo4.ba2";
        FILE* fp = fopen(tmp, "wb");
        assert(fp != NULL);
        uint8_t hdr[24] = { 'B','T','D','X', 1,0,0,0, 'G','N','R','L', 1,0,0,0, 60,0,0,0,0,0,0,0 };
        uint8_t rec[36]; memset(rec, 0, sizeof(rec));
        memcpy(rec + 4, "swf\0", 4);
        rec[16] = 100;
        const char* nm = "Interface\\MainMenu.swf";
        uint16_t nlen = (uint16_t)strlen(nm);
        fwrite(hdr, 1, sizeof(hdr), fp);
        fwrite(rec, 1, sizeof(rec), fp);
        fwrite(&nlen, 2, 1, fp);
        fwrite(nm, 1, nlen, fp);
        fclose(fp);

        fo4_ba2_archive arc;
        assert(fo4_ba2_open(tmp, 1, FO4_BA2_MAX_RAM_BYTES, &arc) == 0);
        assert(arc.version == 1u && arc.type == FO4_BA2_TYPE_GNRL && arc.file_count == 1u);
        assert(fo4_ba2_find_name(&arc, "interface/mainmenu.swf") == 0);
        assert(fo4_ba2_find_name(&arc, "interface/missing.swf") == -1);
        /* Verify entry read path */
        FILE* fpw = fopen(tmp, "r+b");
        assert(fpw != NULL);
        fseek(fpw, 100, SEEK_SET);
        const char* payload = "GFX\x0aTESTDATA1234";
        fwrite(payload, 1, 16, fpw);
        fclose(fpw);
        arc.entries[0].offset = 100u;
        arc.entries[0].packed_size = 0u;
        arc.entries[0].unpacked_size = 16u;
        uint8_t* rbuf = NULL; size_t rsz = 0u; int rpacked = -1;
        assert(fo4_ba2_read_entry(tmp, &arc.entries[0], &rbuf, &rsz, &rpacked) == 0);
        assert(rpacked == 0 && rsz == 16u && memcmp(rbuf, payload, 16u) == 0);
        free(rbuf);
        fo4_ba2_close(&arc);

        const char* tmp_esm = "/tmp/test_fo4.esm";
        fp = fopen(tmp_esm, "wb");
        assert(fp != NULL);
        uint8_t eh[24]; memset(eh, 0, sizeof(eh));
        memcpy(eh, "TES4", 4);
        eh[4] = 40;
        eh[20] = 131;
        fwrite(eh, 1, sizeof(eh), fp);
        fclose(fp);
        fo4_esm_info ei;
        assert(fo4_esm_probe(tmp_esm, &ei) == 0 && ei.header_data_size == 40u && ei.form_version == 131u);
        printf("BA2_SYNTH_TEST_OK\n");
        return 0;
    }

    fo4_ba2_archive arc;
    int rc = fo4_ba2_open(ba2_path, 1, FO4_BA2_MAX_RAM_BYTES, &arc);
    printf("BA2_OPEN rc=%d ver=%u type=%u files=%u ram_used=%llu size=%llu\n",
           rc, arc.version, arc.type, arc.file_count,
           (unsigned long long)arc.ram_used, (unsigned long long)arc.file_size);
    assert(rc == 0);
    int idx = fo4_ba2_find_name(&arc, "ShadersFX\\Shaders011.fxp");
    if (idx >= 0) printf("  FOUND Shaders011.fxp idx=%d size=%u\n", idx, arc.entries[idx].unpacked_size);
    fo4_ba2_close(&arc);
    return 0;
}
