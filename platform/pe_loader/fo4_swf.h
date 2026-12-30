#ifndef FO4_SWF_H
#define FO4_SWF_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FO4_SWF_MAX_UNCOMPRESSED_BYTES (64u * 1024u * 1024u)
#define FO4_SWF_MAX_SYMBOLS            16u
#define FO4_SWF_NAME_MAX               64u

typedef struct fo4_swf_symbol {
    uint16_t char_id;
    char     name[FO4_SWF_NAME_MAX];
} fo4_swf_symbol;

typedef struct fo4_swf_info {
    uint8_t        version;
    uint32_t       file_length;
    int32_t        width_px;
    int32_t        height_px;
    uint16_t       frame_rate_fp8;
    uint16_t       frame_count;
    uint32_t       file_attrs;
    uint32_t       tag_count;
    uint32_t       doabc_tags;
    char           abc_name[FO4_SWF_NAME_MAX];
    uint32_t       abc_bytes;
    uint32_t       symbol_class_tags;
    uint32_t       symbol_count;
    uint32_t       symbol_saved;
    fo4_swf_symbol symbols[FO4_SWF_MAX_SYMBOLS];
    uint32_t       import_count;
    char           import_url[FO4_SWF_NAME_MAX];
    uint32_t       export_count;
    uint32_t       sprite_tags;
    uint32_t       shape_tags;
    uint32_t       font_tags;
    uint32_t       text_tags;
    int            saw_end_tag;
} fo4_swf_info;

/*
 * Decompresses a SWF buffer (FWS or CWS) into an uncompressed FWS buffer.
 * Caller owns *out_fws and must free() it.
 * Returns 0 on success, negative on error.
 */
int fo4_swf_inflate(const uint8_t* src,
                    size_t src_len,
                    uint8_t** out_fws,
                    size_t* out_len,
                    uint8_t* out_ver);

/*
 * Parses frame geometry, frame rate, frame count, and tag summary from an
 * uncompressed FWS buffer. Returns 0 on success, negative on error.
 */
int fo4_swf_parse_info(const uint8_t* fws, size_t fws_len, fo4_swf_info* out);

#ifdef __cplusplus
}
#endif

#endif /* FO4_SWF_H */
