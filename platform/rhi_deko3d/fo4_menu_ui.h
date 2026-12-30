#pragma once
/*
 * Portable C11 1280x720 RGBA8 Main Menu UI renderer for fo4-nx (p090).
 *
 * Driven by real runtime data extracted from Fallout4.exe, Fallout4.esm,
 * Fallout4 - Interface.ba2 (MainMenu.swf + fonts_en.swf), fo4_shaders.pack,
 * and fo4_boot_slice.dll. Uploaded to deko3d and drawn through real Fallout 4
 * Maxwell VS/PS shaders.
 */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FO4_MENU_W 1280u
#define FO4_MENU_H 720u
#define FO4_MENU_ITEM_COUNT 6

typedef struct fo4_menu_data {
    /* Runtime verification facts populated live on Switch */
    int      pe_ok;
    uint32_t dat_ok;
    uint32_t dat_total;
    uint32_t boot_dat_ok;
    uint32_t boot_dat_total;
    uint32_t iat_bound;
    uint32_t iat_total;
    uint32_t shader_count;
    uint32_t esm_mb;
    uint32_t iface_files;
    uint32_t swf_fws_len;
    uint32_t swf_tags;
    uint32_t swf_abc_bytes;
    uint32_t swf_syms;
    uint32_t swf_sprites;
    uint32_t swf_shapes;
    uint32_t swf_texts;
    uint32_t font_hits;
    uint32_t font_fnt;
    char     sym0_name[48];
    char     import_url[48];
    char     sym_preview[4][40];
    uint32_t sym_preview_count;
} fo4_menu_data;

typedef struct fo4_menu_state {
    int      selected;
    int      page;        /* 0 = main menu, 1 = info/details modal */
    int      want_exit;
    uint32_t frame;
    uint16_t prev_buttons;
    int      stick_cooldown;
} fo4_menu_state;

void fo4_menu_init(fo4_menu_state* st);

/* Process XINPUT1_3 gamepad state. Returns 1 if framebuffer needs re-upload. */
int  fo4_menu_update(fo4_menu_state* st, uint16_t buttons, int16_t thumb_ly);

/* Render full 1280x720 RGBA8 (little-endian R,G,B,A bytes) frame into `rgba`. */
void fo4_menu_render(uint32_t* rgba,
                     uint32_t width,
                     uint32_t height,
                     const fo4_menu_state* st,
                     const fo4_menu_data* data);

#ifdef __cplusplus
}
#endif
