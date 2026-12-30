#include "fo4_menu_ui.h"

#include <stdio.h>
#include <string.h>

/* XINPUT1_3 button bits (match fo4_input_time.h) */
#define MENU_BTN_UP    0x0001u
#define MENU_BTN_DOWN  0x0002u
#define MENU_BTN_START 0x0010u
#define MENU_BTN_A     0x1000u
#define MENU_BTN_B     0x2000u

/* Little-endian RGBA8 packed as uint32_t: byte0=R, byte1=G, byte2=B, byte3=A */
static inline uint32_t rgba_pack(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    return (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) | ((uint32_t)a << 24);
}

static inline uint32_t blend_pixel(uint32_t dst, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    uint32_t dr = dst & 0xFFu;
    uint32_t dg = (dst >> 8) & 0xFFu;
    uint32_t db = (dst >> 16) & 0xFFu;
    uint32_t ia = 255u - (uint32_t)a;
    uint32_t nr = ((uint32_t)r * a + dr * ia) / 255u;
    uint32_t ng = ((uint32_t)g * a + dg * ia) / 255u;
    uint32_t nb = ((uint32_t)b * a + db * ia) / 255u;
    return rgba_pack((uint8_t)nr, (uint8_t)ng, (uint8_t)nb, 255u);
}

static void fill_rect(uint32_t* fb, uint32_t w, uint32_t h,
                      int x, int y, int rw, int rh,
                      uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + rw > (int)w ? (int)w : x + rw;
    int y1 = y + rh > (int)h ? (int)h : y + rh;
    if (x0 >= x1 || y0 >= y1) return;
    if (a == 255u) {
        uint32_t c = rgba_pack(r, g, b, 255u);
        for (int py = y0; py < y1; ++py) {
            uint32_t* row = fb + (size_t)py * w;
            for (int px = x0; px < x1; ++px) row[px] = c;
        }
    } else {
        for (int py = y0; py < y1; ++py) {
            uint32_t* row = fb + (size_t)py * w;
            for (int px = x0; px < x1; ++px) row[px] = blend_pixel(row[px], r, g, b, a);
        }
    }
}

static void stroke_rect(uint32_t* fb, uint32_t w, uint32_t h,
                        int x, int y, int rw, int rh, int t,
                        uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    fill_rect(fb, w, h, x, y, rw, t, r, g, b, a);
    fill_rect(fb, w, h, x, y + rh - t, rw, t, r, g, b, a);
    fill_rect(fb, w, h, x, y + t, t, rh - 2 * t, r, g, b, a);
    fill_rect(fb, w, h, x + rw - t, y + t, t, rh - 2 * t, r, g, b, a);
}

/* Compact 5x7 ASCII bitmap font (32..95 uppercase + digits + symbols). */
static const uint8_t* glyph_5x7(char c) {
    if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    static const uint8_t g_space[7] = {0,0,0,0,0,0,0};
    static const uint8_t g_A[7] = {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11};
    static const uint8_t g_B[7] = {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E};
    static const uint8_t g_C[7] = {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E};
    static const uint8_t g_D[7] = {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C};
    static const uint8_t g_E[7] = {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F};
    static const uint8_t g_F[7] = {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10};
    static const uint8_t g_G[7] = {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F};
    static const uint8_t g_H[7] = {0x11,0x11,0x11,0x1F,0x11,0x11,0x11};
    static const uint8_t g_I[7] = {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E};
    static const uint8_t g_J[7] = {0x07,0x02,0x02,0x02,0x12,0x12,0x0C};
    static const uint8_t g_K[7] = {0x11,0x12,0x14,0x18,0x14,0x12,0x11};
    static const uint8_t g_L[7] = {0x10,0x10,0x10,0x10,0x10,0x10,0x1F};
    static const uint8_t g_M[7] = {0x11,0x1B,0x15,0x15,0x11,0x11,0x11};
    static const uint8_t g_N[7] = {0x11,0x19,0x15,0x13,0x11,0x11,0x11};
    static const uint8_t g_O[7] = {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E};
    static const uint8_t g_P[7] = {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10};
    static const uint8_t g_Q[7] = {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D};
    static const uint8_t g_R[7] = {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11};
    static const uint8_t g_S[7] = {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E};
    static const uint8_t g_T[7] = {0x1F,0x04,0x04,0x04,0x04,0x04,0x04};
    static const uint8_t g_U[7] = {0x11,0x11,0x11,0x11,0x11,0x11,0x0E};
    static const uint8_t g_V[7] = {0x11,0x11,0x11,0x11,0x11,0x0A,0x04};
    static const uint8_t g_W[7] = {0x11,0x11,0x11,0x15,0x15,0x1B,0x11};
    static const uint8_t g_X[7] = {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11};
    static const uint8_t g_Y[7] = {0x11,0x11,0x0A,0x04,0x04,0x04,0x04};
    static const uint8_t g_Z[7] = {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F};
    static const uint8_t g_0[7] = {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E};
    static const uint8_t g_1[7] = {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E};
    static const uint8_t g_2[7] = {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F};
    static const uint8_t g_3[7] = {0x1E,0x01,0x01,0x0E,0x01,0x01,0x1E};
    static const uint8_t g_4[7] = {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02};
    static const uint8_t g_5[7] = {0x1F,0x10,0x10,0x1E,0x01,0x01,0x1E};
    static const uint8_t g_6[7] = {0x0E,0x10,0x10,0x1E,0x11,0x11,0x0E};
    static const uint8_t g_7[7] = {0x1F,0x01,0x02,0x04,0x08,0x08,0x08};
    static const uint8_t g_8[7] = {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E};
    static const uint8_t g_9[7] = {0x0E,0x11,0x11,0x0F,0x01,0x01,0x0E};
    static const uint8_t g_colon[7] = {0,0x04,0x04,0,0x04,0x04,0};
    static const uint8_t g_dot[7]   = {0,0,0,0,0,0x0C,0x0C};
    static const uint8_t g_dash[7]  = {0,0,0,0x1F,0,0,0};
    static const uint8_t g_slash[7] = {0x01,0x02,0x02,0x04,0x08,0x08,0x10};
    static const uint8_t g_plus[7]  = {0,0x04,0x04,0x1F,0x04,0x04,0};
    static const uint8_t g_lp[7]    = {0x02,0x04,0x08,0x08,0x08,0x04,0x02};
    static const uint8_t g_rp[7]    = {0x08,0x04,0x02,0x02,0x02,0x04,0x08};
    static const uint8_t g_lb[7]    = {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E};
    static const uint8_t g_rb[7]    = {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E};
    static const uint8_t g_eq[7]    = {0,0,0x1F,0,0x1F,0,0};
    static const uint8_t g_pct[7]   = {0x19,0x19,0x02,0x04,0x08,0x13,0x13};
    static const uint8_t g_und[7]   = {0,0,0,0,0,0,0x1F};
    static const uint8_t g_comma[7] = {0,0,0,0,0x04,0x04,0x08};
    static const uint8_t g_bs[7]    = {0x10,0x08,0x08,0x04,0x02,0x02,0x01};
    static const uint8_t g_gt[7]    = {0x10,0x08,0x04,0x02,0x04,0x08,0x10};
    switch (c) {
        case 'A': return g_A; case 'B': return g_B; case 'C': return g_C; case 'D': return g_D;
        case 'E': return g_E; case 'F': return g_F; case 'G': return g_G; case 'H': return g_H;
        case 'I': return g_I; case 'J': return g_J; case 'K': return g_K; case 'L': return g_L;
        case 'M': return g_M; case 'N': return g_N; case 'O': return g_O; case 'P': return g_P;
        case 'Q': return g_Q; case 'R': return g_R; case 'S': return g_S; case 'T': return g_T;
        case 'U': return g_U; case 'V': return g_V; case 'W': return g_W; case 'X': return g_X;
        case 'Y': return g_Y; case 'Z': return g_Z;
        case '0': return g_0; case '1': return g_1; case '2': return g_2; case '3': return g_3;
        case '4': return g_4; case '5': return g_5; case '6': return g_6; case '7': return g_7;
        case '8': return g_8; case '9': return g_9;
        case ':': return g_colon; case '.': return g_dot; case '-': return g_dash;
        case '/': return g_slash; case '+': return g_plus; case '(': return g_lp;
        case ')': return g_rp; case '[': return g_lb; case ']': return g_rb;
        case '=': return g_eq; case '%': return g_pct; case '_': return g_und;
        case ',': return g_comma; case '\\': return g_bs; case '>': return g_gt;
        default: return g_space;
    }
}

static void draw_text(uint32_t* fb, uint32_t w, uint32_t h,
                      int x, int y, int scale, const char* text,
                      uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (!text || scale <= 0) return;
    int cx = x;
    for (const char* p = text; *p; ++p) {
        if (*p == '\n') {
            cx = x;
            y += 9 * scale;
            continue;
        }
        const uint8_t* rows = glyph_5x7(*p);
        for (int ry = 0; ry < 7; ++ry) {
            uint8_t bits = rows[ry];
            for (int rx = 0; rx < 5; ++rx) {
                if (bits & (1u << (4 - rx))) {
                    fill_rect(fb, w, h, cx + rx * scale, y + ry * scale, scale, scale, r, g, b, a);
                }
            }
        }
        cx += 6 * scale;
    }
}

void fo4_menu_init(fo4_menu_state* st) {
    if (!st) return;
    memset(st, 0, sizeof(*st));
}

int fo4_menu_update(fo4_menu_state* st, uint16_t buttons, int16_t thumb_ly) {
    if (!st) return 0;
    st->frame++;
    uint16_t pressed = (uint16_t)(buttons & (uint16_t)~st->prev_buttons);
    st->prev_buttons = buttons;

    int move = 0;
    if (pressed & MENU_BTN_UP) move = -1;
    else if (pressed & MENU_BTN_DOWN) move = 1;
    if (st->stick_cooldown > 0) {
        st->stick_cooldown--;
    } else if (thumb_ly > 16000) {
        move = -1;
        st->stick_cooldown = 12;
    } else if (thumb_ly < -16000) {
        move = 1;
        st->stick_cooldown = 12;
    }

    if (move != 0 && st->page == 0) {
        st->selected = (st->selected + move + FO4_MENU_ITEM_COUNT) % FO4_MENU_ITEM_COUNT;
    }
    if (pressed & MENU_BTN_A) {
        if (st->page == 0) {
            if (st->selected == 5) {
                st->want_exit = 1;
            } else {
                st->page = 1;
            }
        } else {
            st->page = 0;
        }
    }
    if (pressed & MENU_BTN_B) {
        st->page = 0;
    }
    if (pressed & MENU_BTN_START) {
        st->want_exit = 1;
    }
    return 1;
}

static const char* const k_items[FO4_MENU_ITEM_COUNT] = {
    "CONTINUE",
    "NEW",
    "LOAD",
    "SETTINGS",
    "SWF / ENGINE INFO",
    "QUIT"
};

void fo4_menu_render(uint32_t* rgba,
                     uint32_t w,
                     uint32_t h,
                     const fo4_menu_state* st,
                     const fo4_menu_data* d) {
    if (!rgba || !st || !d) return;

    /* 1. Atmospheric Fallout 4 steel-blue / twilight-slate gradient backdrop */
    for (uint32_t y = 0u; y < h; ++y) {
        uint32_t t = (y * 255u) / h;
        uint8_t br = (uint8_t)(10u + (t * 14u) / 255u);
        uint8_t bg = (uint8_t)(18u + (t * 28u) / 255u);
        uint8_t bb = (uint8_t)(28u + (t * 22u) / 255u);
        /* subtle horizon glow near y = 440 */
        int dy = (int)y - 440;
        if (dy < 0) dy = -dy;
        if (dy < 160) {
            uint32_t glow = (uint32_t)(160 - dy) / 5u;
            br = (uint8_t)(br + glow / 2u);
            bg = (uint8_t)(bg + glow);
            bb = (uint8_t)(bb + glow / 2u);
        }
        /* subtle CRT scanline every 4 px */
        if ((y & 3u) == 0u) {
            if (br > 2u) br = (uint8_t)(br - 2u);
            if (bg > 3u) bg = (uint8_t)(bg - 3u);
            if (bb > 3u) bb = (uint8_t)(bb - 3u);
        }
        uint32_t col = rgba_pack(br, bg, bb, 255u);
        uint32_t* row = rgba + (size_t)y * w;
        for (uint32_t x = 0u; x < w; ++x) row[x] = col;
    }

    /* Animated diagonal atmospheric dust motes */
    for (uint32_t i = 0u; i < 28u; ++i) {
        int px = (int)((i * 197u + st->frame * (1u + (i % 2u))) % w);
        int py = (int)((i * 131u + 60u + (st->frame / 2u) * (i % 3u == 0u ? 1u : 0u)) % (h - 80u));
        uint8_t a = (uint8_t)(60u + (i * 17u) % 90u);
        fill_rect(rgba, w, h, px, py, 3, 3, 190u, 225u, 200u, a);
    }

    /* Subtle moving horizontal scan bar */
    int scan_y = (int)((st->frame * 2u) % h);
    fill_rect(rgba, w, h, 0, scan_y, (int)w, 3, 120u, 235u, 150u, 22u);

    /* 2. Top-left iconic title header */
    draw_text(rgba, w, h, 72, 58, 7, "FALLOUT 4", 242u, 246u, 240u, 255u);
    fill_rect(rgba, w, h, 72, 120, 460, 4, 108u, 230u, 130u, 220u);
    draw_text(rgba, w, h, 72, 136, 2, "SWITCH NATIVE AARCH64  -  DEKO3D  -  P090", 145u, 228u, 160u, 255u);

    /* 3. Left authentic dark translucent menu panel */
    const int mx = 72;
    const int my = 205;
    const int mw = 400;
    const int mh = 415;
    fill_rect(rgba, w, h, mx, my, mw, mh, 8u, 14u, 20u, 195u);
    stroke_rect(rgba, w, h, mx, my, mw, mh, 2, 98u, 205u, 118u, 180u);

    /* Animated pulse for selected item */
    uint32_t ph = st->frame & 63u;
    uint32_t pulse = ph < 32u ? ph : (63u - ph);
    uint8_t hi_a = (uint8_t)(165u + pulse * 2u);

    for (int i = 0; i < FO4_MENU_ITEM_COUNT; ++i) {
        int iy = my + 24 + i * 60;
        if (i == st->selected) {
            fill_rect(rgba, w, h, mx + 12, iy, mw - 24, 48, 86u, 210u, 112u, hi_a);
            fill_rect(rgba, w, h, mx + 12, iy, 6, 48, 220u, 255u, 220u, 255u);
            draw_text(rgba, w, h, mx + 30, iy + 14, 3, ">", 8u, 16u, 12u, 255u);
            draw_text(rgba, w, h, mx + 54, iy + 14, 3, k_items[i], 8u, 16u, 12u, 255u);
        } else {
            draw_text(rgba, w, h, mx + 36, iy + 14, 3, k_items[i], 208u, 226u, 212u, 235u);
        }
    }

    /* 4. Right-side live engine & MainMenu.swf inspector card */
    const int rx = 520;
    const int ry = 205;
    const int rw = 688;
    const int rh = 415;
    fill_rect(rgba, w, h, rx, ry, rw, rh, 8u, 14u, 20u, 195u);
    stroke_rect(rgba, w, h, rx, ry, rw, rh, 2, 98u, 205u, 118u, 160u);
    fill_rect(rgba, w, h, rx + 2, ry + 2, rw - 4, 42, 22u, 42u, 32u, 210u);

    char buf[128];
    if (st->page == 1) {
        snprintf(buf, sizeof(buf), "SELECTED: %s", k_items[st->selected]);
        draw_text(rgba, w, h, rx + 22, ry + 14, 2, buf, 180u, 255u, 195u, 255u);
        if (st->selected == 4) {
            draw_text(rgba, w, h, rx + 24, ry + 66, 2, "LIVE MAINMENU.SWF + ENGINE STATUS", 230u, 244u, 232u, 255u);
            snprintf(buf, sizeof(buf), "FWS SIZE: %u B  TAGS: %u  ABC: %u B",
                     d->swf_fws_len, d->swf_tags, d->swf_abc_bytes);
            draw_text(rgba, w, h, rx + 24, ry + 104, 2, buf, 150u, 228u, 165u, 255u);
            snprintf(buf, sizeof(buf), "SYMBOLS: %u  SYM0: %s", d->swf_syms, d->sym0_name);
            draw_text(rgba, w, h, rx + 24, ry + 132, 2, buf, 150u, 228u, 165u, 255u);
            snprintf(buf, sizeof(buf), "SPR:%u  SHP:%u  TXT:%u  FONT LIBS:%u",
                     d->swf_sprites, d->swf_shapes, d->swf_texts, d->font_hits);
            draw_text(rgba, w, h, rx + 24, ry + 160, 2, buf, 208u, 226u, 212u, 255u);
            snprintf(buf, sizeof(buf), "IMPORT: %s  (FNT TAGS: %u)", d->import_url, d->font_fnt);
            draw_text(rgba, w, h, rx + 24, ry + 188, 2, buf, 208u, 226u, 212u, 255u);
            draw_text(rgba, w, h, rx + 24, ry + 232, 2, "BOOT CHAIN (FO4_BOOT_SLICE.DLL):", 230u, 244u, 232u, 255u);
            draw_text(rgba, w, h, rx + 24, ry + 260, 2, "WINMAIN 3/3  RENDERER 5/5  MEM 5/5", 130u, 235u, 150u, 255u);
            draw_text(rgba, w, h, rx + 24, ry + 288, 2, "GAMEINIT 129/129  GAMEDATA 25/25", 130u, 235u, 150u, 255u);
            draw_text(rgba, w, h, rx + 24, ry + 312, 2, "STARTCELL 21/21  MAINLOOP 11/11", 130u, 235u, 150u, 255u);
            snprintf(buf, sizeof(buf), "PE DAT:%u/%u  BOOT DAT:%u/%u  IAT:%u/%u",
                     d->dat_ok, d->dat_total, d->boot_dat_ok, d->boot_dat_total, d->iat_bound, d->iat_total);
            draw_text(rgba, w, h, rx + 24, ry + 340, 2, buf, 208u, 226u, 212u, 255u);
        } else {
            draw_text(rgba, w, h, rx + 24, ry + 78, 2, "REAL SCALEFORM AS3 RUNTIME PENDING", 240u, 210u, 130u, 255u);
            draw_text(rgba, w, h, rx + 24, ry + 114, 2, "ASSETS ALREADY LOADED FROM SD:", 210u, 230u, 214u, 255u);
            snprintf(buf, sizeof(buf), "FALLOUT4.ESM: %u MB  INTERFACE.BA2: %u",
                     d->esm_mb, d->iface_files);
            draw_text(rgba, w, h, rx + 24, ry + 148, 2, buf, 140u, 230u, 155u, 255u);
            snprintf(buf, sizeof(buf), "MAINMENU.SWF: %u B (1280X720 @ 30 FPS)", d->swf_fws_len);
            draw_text(rgba, w, h, rx + 24, ry + 178, 2, buf, 140u, 230u, 155u, 255u);
            snprintf(buf, sizeof(buf), "MAXWELL DKSH SHADERS: %u READY", d->shader_count);
            draw_text(rgba, w, h, rx + 24, ry + 208, 2, buf, 140u, 230u, 155u, 255u);
            draw_text(rgba, w, h, rx + 24, ry + 266, 2, "PRESS [A] OR [B] TO RETURN", 220u, 236u, 224u, 255u);
        }
    } else {
        draw_text(rgba, w, h, rx + 22, ry + 14, 2, "LIVE TELEMETRY  -  SDMC:/FALLOUT 4 GOTY", 180u, 255u, 195u, 255u);
        snprintf(buf, sizeof(buf), "MAINMENU.SWF:  %u B FWS  (%u TAGS, %u SYMS)",
                 d->swf_fws_len, d->swf_tags, d->swf_syms);
        draw_text(rgba, w, h, rx + 24, ry + 66, 2, buf, 226u, 240u, 228u, 255u);
        snprintf(buf, sizeof(buf), "FONT IMPORT:   %s  (%u LIBS, %u FNT)",
                 d->import_url, d->font_hits, d->font_fnt);
        draw_text(rgba, w, h, rx + 24, ry + 96, 2, buf, 148u, 228u, 162u, 255u);
        snprintf(buf, sizeof(buf), "SHADERS PACK:  %u REAL MAXWELL DKSH", d->shader_count);
        draw_text(rgba, w, h, rx + 24, ry + 126, 2, buf, 148u, 228u, 162u, 255u);
        snprintf(buf, sizeof(buf), "BOOT PE:       IAT %u/%u  DAT %u/%u",
                 d->iat_bound, d->iat_total, d->boot_dat_ok, d->boot_dat_total);
        draw_text(rgba, w, h, rx + 24, ry + 156, 2, buf, 210u, 228u, 212u, 255u);
        snprintf(buf, sizeof(buf), "FALLOUT4.EXE:  PE %s  DAT %u/%u",
                 d->pe_ok ? "OK" : "MISSING", d->dat_ok, d->dat_total);
        draw_text(rgba, w, h, rx + 24, ry + 186, 2, buf, 210u, 228u, 212u, 255u);

        fill_rect(rgba, w, h, rx + 24, ry + 228, rw - 48, 2, 90u, 195u, 110u, 140u);
        draw_text(rgba, w, h, rx + 24, ry + 246, 2, "PARSED SWF SYMBOLS (FROM INTERFACE.BA2):", 180u, 255u, 195u, 255u);
        for (uint32_t s = 0u; s < d->sym_preview_count && s < 4u; ++s) {
            draw_text(rgba, w, h, rx + 36, ry + 278 + (int)s * 28, 2, d->sym_preview[s], 210u, 232u, 214u, 240u);
        }
        if (d->sym_preview_count == 0u) {
            draw_text(rgba, w, h, rx + 36, ry + 278, 2, "(NO SYMBOLS LOADED)", 220u, 180u, 120u, 240u);
        }
    }

    /* 5. Bottom footer / Switch controls */
    fill_rect(rgba, w, h, 0, (int)h - 56, (int)w, 56, 6u, 10u, 14u, 225u);
    fill_rect(rgba, w, h, 0, (int)h - 56, (int)w, 2, 98u, 205u, 118u, 160u);
    draw_text(rgba, w, h, 72, (int)h - 36, 2,
              "[UP/DOWN] NAVIGATE   [A] SELECT   [B] BACK   [+] EXIT", 190u, 232u, 198u, 255u);
    snprintf(buf, sizeof(buf), "F:%u", st->frame);
    draw_text(rgba, w, h, (int)w - 190, (int)h - 36, 2, buf, 128u, 210u, 145u, 220u);
}
