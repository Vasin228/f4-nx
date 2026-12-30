#include "fo4_swf.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static void build_synth_fws(uint8_t** out_buf, size_t* out_len) {
    /*
     * 8-byte header + 9-byte RECT (nbits=16, 0..1280*20, 0..720*20) + 4-byte rate/count
     * + FileAttributes(69, len=4) + DoABC(82, len=2) + SymbolClass(76, len=2) + End(0, len=0)
     *
     * RECT bit layout (69 bits -> 9 bytes):
     * nbits = 16 (SB[16] covers -32768..32767)
     * xmin  = 0
     * xmax  = 25600
     * ymin  = 0
     * ymax  = 14400
     */
    uint8_t rect[9] = {0};
    uint32_t fields[5] = {16u, 0u, 25600u, 0u, 14400u};
    unsigned widths[5] = {5u, 16u, 16u, 16u, 16u};
    size_t bp = 0u;
    for (int f = 0; f < 5; ++f) {
        for (unsigned b = 0u; b < widths[f]; ++b) {
            uint32_t bit = (fields[f] >> (widths[f] - 1u - b)) & 1u;
            rect[bp >> 3] |= (uint8_t)(bit << (7u - (bp & 7u)));
            bp++;
        }
    }

    size_t total = 8u + 9u + 4u + (2u + 4u) + (2u + 2u) + (2u + 2u) + 2u;
    uint8_t* buf = (uint8_t*)calloc(1u, total);
    assert(buf != NULL);

    buf[0] = 'F'; buf[1] = 'W'; buf[2] = 'S'; buf[3] = 15u;
    buf[4] = (uint8_t)(total & 0xffu);
    buf[5] = (uint8_t)((total >> 8) & 0xffu);
    buf[6] = (uint8_t)((total >> 16) & 0xffu);
    buf[7] = (uint8_t)((total >> 24) & 0xffu);

    size_t off = 8u;
    memcpy(buf + off, rect, sizeof(rect));
    off += sizeof(rect);

    /* frame_rate = 30.0 (0x1e00 LE), frame_count = 1 */
    buf[off++] = 0x00u; buf[off++] = 0x1eu;
    buf[off++] = 0x01u; buf[off++] = 0x00u;

    /* FileAttributes (69), len=4 */
    uint16_t t69 = (uint16_t)((69u << 6) | 4u);
    buf[off++] = (uint8_t)(t69 & 0xffu); buf[off++] = (uint8_t)(t69 >> 8);
    off += 4u;

    /* DoABC (82), len=2 */
    uint16_t t82 = (uint16_t)((82u << 6) | 2u);
    buf[off++] = (uint8_t)(t82 & 0xffu); buf[off++] = (uint8_t)(t82 >> 8);
    off += 2u;

    /* SymbolClass (76), len=2 */
    uint16_t t76 = (uint16_t)((76u << 6) | 2u);
    buf[off++] = (uint8_t)(t76 & 0xffu); buf[off++] = (uint8_t)(t76 >> 8);
    off += 2u;

    /* End (0), len=0 */
    buf[off++] = 0u; buf[off++] = 0u;
    assert(off == total);

    *out_buf = buf;
    *out_len = total;
}

int main(void) {
    uint8_t* fws = NULL;
    size_t fws_len = 0u;
    build_synth_fws(&fws, &fws_len);

    /* Compress body into CWS */
    uLongf zcap = compressBound((uLong)(fws_len - 8u));
    uint8_t* cws = (uint8_t*)malloc(8u + (size_t)zcap);
    assert(cws != NULL);
    cws[0] = 'C'; cws[1] = 'W'; cws[2] = 'S'; cws[3] = fws[3];
    memcpy(cws + 4, fws + 4, 4);
    int zrc = compress(cws + 8, &zcap, fws + 8, (uLong)(fws_len - 8u));
    assert(zrc == Z_OK);
    size_t cws_len = 8u + (size_t)zcap;

    uint8_t* out = NULL;
    size_t out_len = 0u;
    uint8_t ver = 0u;
    int irc = fo4_swf_inflate(cws, cws_len, &out, &out_len, &ver);
    assert(irc == 0);
    assert(ver == 15u);
    assert(out_len == fws_len);
    assert(memcmp(out, fws, fws_len) == 0);

    fo4_swf_info info;
    int prc = fo4_swf_parse_info(out, out_len, &info);
    assert(prc == 0);
    assert(info.version == 15u);
    assert(info.width_px == 1280);
    assert(info.height_px == 720);
    assert((info.frame_rate_fp8 >> 8) == 30u);
    assert(info.frame_count == 1u);
    assert(info.tag_count == 4u);
    assert(info.doabc_tags == 1u);
    assert(info.symbol_class_tags == 1u);
    assert(info.saw_end_tag == 1);

    free(out);
    free(cws);
    free(fws);
    printf("SWF_SYNTH_TEST_OK\n");
    return 0;
}
