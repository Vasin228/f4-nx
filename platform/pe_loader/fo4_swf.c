#include "fo4_swf.h"

#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static uint32_t read_u32_le(const uint8_t* p) {
    return (uint32_t)p[0]
         | ((uint32_t)p[1] << 8)
         | ((uint32_t)p[2] << 16)
         | ((uint32_t)p[3] << 24);
}

static uint16_t read_u16_le(const uint8_t* p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static size_t read_cstr(const uint8_t* p, size_t avail, char* dst, size_t dst_cap) {
    size_t n = 0u;
    while (n < avail && p[n] != 0u) {
        if (dst && n + 1u < dst_cap) {
            dst[n] = (char)p[n];
        }
        n++;
    }
    if (dst && dst_cap > 0u) {
        size_t term = (n + 1u < dst_cap) ? n : (dst_cap - 1u);
        dst[term] = '\0';
    }
    return (n < avail) ? (n + 1u) : n;
}

typedef struct bit_reader {
    const uint8_t* data;
    size_t len;
    size_t bit_pos;
} bit_reader;

static int br_read_bits(bit_reader* br, unsigned nbits, uint32_t* out) {
    if (nbits > 32u) return -1;
    if (br->bit_pos + nbits > br->len * 8u) return -1;
    uint32_t val = 0u;
    for (unsigned i = 0u; i < nbits; ++i) {
        size_t pos = br->bit_pos + i;
        uint32_t bit = (uint32_t)((br->data[pos >> 3] >> (7u - (pos & 7u))) & 1u);
        val = (val << 1) | bit;
    }
    br->bit_pos += nbits;
    *out = val;
    return 0;
}

static int br_read_sbits(bit_reader* br, unsigned nbits, int32_t* out) {
    if (nbits == 0u) {
        *out = 0;
        return 0;
    }
    uint32_t raw = 0u;
    if (br_read_bits(br, nbits, &raw) != 0) return -1;
    if (nbits < 32u && (raw & (1u << (nbits - 1u)))) {
        raw |= ~((1u << nbits) - 1u);
    }
    *out = (int32_t)raw;
    return 0;
}

int fo4_swf_inflate(const uint8_t* src,
                    size_t src_len,
                    uint8_t** out_fws,
                    size_t* out_len,
                    uint8_t* out_ver) {
    if (!src || !out_fws || !out_len || src_len < 8u) return -1;
    *out_fws = NULL;
    *out_len = 0u;

    int is_fws = (src[0] == 'F' && src[1] == 'W' && src[2] == 'S');
    int is_cws = (src[0] == 'C' && src[1] == 'W' && src[2] == 'S');
    if (!is_fws && !is_cws) return -2;

    uint8_t ver = src[3];
    uint32_t declared_len = read_u32_le(src + 4);
    if (declared_len < 8u || declared_len > FO4_SWF_MAX_UNCOMPRESSED_BYTES) return -3;

    if (out_ver) *out_ver = ver;

    if (is_fws) {
        size_t copy_len = (src_len < (size_t)declared_len) ? src_len : (size_t)declared_len;
        uint8_t* buf = (uint8_t*)malloc((size_t)declared_len);
        if (!buf) return -4;
        memcpy(buf, src, copy_len);
        if (copy_len < (size_t)declared_len) {
            memset(buf + copy_len, 0, (size_t)declared_len - copy_len);
        }
        *out_fws = buf;
        *out_len = copy_len;
        return 0;
    }

    uint8_t* buf = (uint8_t*)malloc((size_t)declared_len);
    if (!buf) return -4;

    buf[0] = 'F';
    buf[1] = 'W';
    buf[2] = 'S';
    buf[3] = ver;
    memcpy(buf + 4, src + 4, 4);

    uLongf dest_len = (uLongf)(declared_len - 8u);
    int zrc = uncompress(buf + 8, &dest_len, src + 8, (uLong)(src_len - 8u));
    if (zrc != Z_OK) {
        free(buf);
        return -10 - zrc;
    }

    *out_fws = buf;
    *out_len = 8u + (size_t)dest_len;
    return 0;
}

int fo4_swf_parse_info(const uint8_t* fws, size_t fws_len, fo4_swf_info* out) {
    if (!fws || !out || fws_len < 12u) return -1;
    if (!(fws[0] == 'F' && fws[1] == 'W' && fws[2] == 'S')) return -2;

    memset(out, 0, sizeof(*out));
    out->version = fws[3];
    out->file_length = read_u32_le(fws + 4);

    bit_reader br;
    br.data = fws + 8;
    br.len = fws_len - 8u;
    br.bit_pos = 0u;

    uint32_t nbits = 0u;
    int32_t xmin = 0, xmax = 0, ymin = 0, ymax = 0;
    if (br_read_bits(&br, 5u, &nbits) != 0) return -3;
    if (br_read_sbits(&br, nbits, &xmin) != 0) return -3;
    if (br_read_sbits(&br, nbits, &xmax) != 0) return -3;
    if (br_read_sbits(&br, nbits, &ymin) != 0) return -3;
    if (br_read_sbits(&br, nbits, &ymax) != 0) return -3;

    out->width_px = (xmax - xmin) / 20;
    out->height_px = (ymax - ymin) / 20;

    size_t rect_bytes = (br.bit_pos + 7u) >> 3;
    size_t off = 8u + rect_bytes;
    if (off + 4u > fws_len) return -4;

    out->frame_rate_fp8 = read_u16_le(fws + off);
    out->frame_count = read_u16_le(fws + off + 2u);
    off += 4u;

    while (off + 2u <= fws_len) {
        uint16_t tag_and_len = read_u16_le(fws + off);
        off += 2u;
        uint16_t tag_code = (uint16_t)(tag_and_len >> 6);
        uint32_t tag_len = (uint32_t)(tag_and_len & 0x3fu);
        if (tag_len == 0x3fu) {
            if (off + 4u > fws_len) break;
            tag_len = read_u32_le(fws + off);
            off += 4u;
        }
        if (tag_len > fws_len - off) break;

        const uint8_t* payload = fws + off;
        out->tag_count++;
        switch (tag_code) {
            case 0u:
                out->saw_end_tag = 1;
                return 0;
            case 2u:
            case 22u:
            case 32u:
            case 83u:
                out->shape_tags++;
                break;
            case 10u:
            case 48u:
            case 75u:
                out->font_tags++;
                break;
            case 37u:
                out->text_tags++;
                break;
            case 39u:
                out->sprite_tags++;
                break;
            case 56u: /* ExportAssets */
                if (tag_len >= 2u) {
                    out->export_count += (uint32_t)read_u16_le(payload);
                }
                break;
            case 57u: /* ImportAssets */
            case 71u: /* ImportAssets2 */
                out->import_count++;
                if (out->import_url[0] == '\0' && tag_len > 0u) {
                    read_cstr(payload, (size_t)tag_len, out->import_url, sizeof(out->import_url));
                }
                break;
            case 69u: /* FileAttributes */
                if (tag_len >= 4u) {
                    out->file_attrs = read_u32_le(payload);
                }
                break;
            case 76u: /* SymbolClass */
                out->symbol_class_tags++;
                if (tag_len >= 2u) {
                    uint16_t cnt = read_u16_le(payload);
                    size_t p = 2u;
                    out->symbol_count += (uint32_t)cnt;
                    for (uint16_t i = 0u; i < cnt && p + 2u <= (size_t)tag_len; ++i) {
                        uint16_t cid = read_u16_le(payload + p);
                        p += 2u;
                        char tmp[FO4_SWF_NAME_MAX];
                        size_t consumed = read_cstr(payload + p, (size_t)tag_len - p, tmp, sizeof(tmp));
                        p += consumed;
                        if (out->symbol_saved < FO4_SWF_MAX_SYMBOLS) {
                            out->symbols[out->symbol_saved].char_id = cid;
                            memcpy(out->symbols[out->symbol_saved].name, tmp, sizeof(tmp));
                            out->symbol_saved++;
                        }
                    }
                }
                break;
            case 82u: /* DoABC (AS3) */
                out->doabc_tags++;
                if (tag_len >= 4u) {
                    size_t p = 4u; /* flags */
                    char tmp[FO4_SWF_NAME_MAX];
                    size_t consumed = read_cstr(payload + p, (size_t)tag_len - p, tmp, sizeof(tmp));
                    p += consumed;
                    if (out->abc_name[0] == '\0') {
                        memcpy(out->abc_name, tmp, sizeof(tmp));
                    }
                    if (p <= (size_t)tag_len) {
                        out->abc_bytes += (uint32_t)((size_t)tag_len - p);
                    }
                }
                break;
            default:
                break;
        }
        off += (size_t)tag_len;
    }

    return 0;
}
