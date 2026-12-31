/*
 * fo4_nx_bringup.nro — Nintendo Switch hardware bringup shell (p021).
 *
 * Links libnx + libdeko3d + fo4_pe_loader + fo4_dat_bridge + fo4_win32_core
 * + fo4_win32_io + fo4_crt_bridge + fo4_input_time + fo4_rhi.
 * On launch (Title Override / hold R):
 *   1. Verifies Win32 core timers/TLS/CS, CRT bridge, and creates flushed bringup.log.
 *   2. Loads live data sections (.rdata/.data/.tls) and verifies DIR64 relocs from
 *      Fallout4.exe (1.10.163.0), then checks all 9,711 DAT_* symbol bindings live.
 *   3. Initializes deko3d, allocates a test vertex buffer + BC7 texture in GPU pool,
 *      and presents live frames (green = OK, amber = EXE missing, red = error).
 *   4. Reads XINPUT1_3-mapped Switch gamepad state; press '+' to exit cleanly.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>

#include "../crt_compat/fo4_crt_bridge.h"
#include "../pe_loader/fo4_ba2.h"
#include "../pe_loader/fo4_swf.h"
#include "../pe_loader/fo4_boot_iat.h"
#include "../pe_loader/fo4_pe_exec.h"
#include "../pe_loader/fo4_pe_loader.h"
#include "../rhi_deko3d/fo4_dx11_shim.h"
#include "../rhi_deko3d/fo4_menu_ui.h"
#include "../rhi_deko3d/fo4_rhi.h"
#include "../rhi_deko3d/fo4_shader_pack.h"
#include "../win32_compat/fo4_input_time.h"
#include "../win32_compat/fo4_win32_core.h"
#include "../win32_compat/fo4_win32_extra.h"
#include "../win32_compat/fo4_win32_io.h"
#include "../../build/generated/fo4_boot_iat_bind.h"

extern const size_t fo4_dat_binding_count;
extern size_t fo4_dat_check_all(const fo4_pe_image* pe, size_t* out_missing);
extern size_t fo4_boot_dat_total(void);
extern size_t fo4_boot_dat_populate_from_pe(fo4_pe_exec_image* exec, const fo4_pe_image* pe, size_t* out_missing);

static uint64_t bringup_code_sentinel(uint64_t pc_va, void* user) {
    (void)user;
    return 0xAA00000000000000ULL | (pc_va & 0xFFFFFFFFULL);
}

static void log_line(fo4_handle_t logh, const char* msg) {
    if (logh == FO4_INVALID_HANDLE || !msg) {
        return;
    }
    fo4_dword_t written = 0;
    fo4_write_file(logh, msg, (fo4_dword_t)strlen(msg), &written);
}

/* p090: Fullscreen 1280x720 quad for real Fallout 4 VS (3642) + PS (3647)
 * from the F4SH pack. V is flipped (1.0 bottom -> 0.0 top) so row 0 of the
 * RGBA8 framebuffer renders right-side up at the top of the Switch screen. */
#define FO4_DRAW_VS_FXP_OFFSET 0xBBED40u
#define FO4_DRAW_PS_FXP_OFFSET 0xBC0D44u
#define FO4_DRAW_TEX_DIM 32u

static const float g_draw_quad[6][6] = {
    { -1.0f, -1.0f, 0.5f, 1.0f, 0.0f, 1.0f },
    {  1.0f, -1.0f, 0.5f, 1.0f, 1.0f, 1.0f },
    {  1.0f,  1.0f, 0.5f, 1.0f, 1.0f, 0.0f },
    { -1.0f, -1.0f, 0.5f, 1.0f, 0.0f, 1.0f },
    {  1.0f,  1.0f, 0.5f, 1.0f, 1.0f, 0.0f },
    { -1.0f,  1.0f, 0.5f, 1.0f, 0.0f, 0.0f },
};

/* ---- p105: compiled Renderer::DrawTriShape -> DX11 shim -> deko3d ---- */
#define FO4_TLS_GAME_BLOCK_SIZE 0x200000u
static uint8_t  g_game_teb[0x100] __attribute__((aligned(16)));
static void*    g_game_tls_array[8];
static uint8_t  g_game_vb_obj[0x50] __attribute__((aligned(16)));
static uint8_t  g_game_ib_obj[0x50] __attribute__((aligned(16)));

/* Overlay quad drawn by the real compiled game function (pos4 + uv2, CCW). */
static const float g_game_quad[4][6] = {
    {  0.10f, -0.90f, 0.5f, 1.0f, 0.0f, 1.0f },
    {  0.90f, -0.90f, 0.5f, 1.0f, 1.0f, 1.0f },
    {  0.90f, -0.10f, 0.5f, 1.0f, 1.0f, 0.0f },
    {  0.10f, -0.10f, 0.5f, 1.0f, 0.0f, 0.0f },
};
static const uint16_t g_game_idx[6] = { 0u, 1u, 2u, 0u, 2u, 3u };

typedef struct fo4_game_trishape {
    uint64_t uiVertexDesc;
    void*    pVB;
    void*    pIB;
    uint32_t uiRefCount;
    uint32_t pad;
} fo4_game_trishape;

/* Call an MSVC-ABI (fixed x18) function with x18 pointed at our fake TEB. */
extern void fo4_call_msvc_x18(uint64_t fn, uint64_t teb, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3);
__asm__(
    ".text\n"
    ".p2align 2\n"
    ".type fo4_call_msvc_x18, %function\n"
    "fo4_call_msvc_x18:\n"
    "    stp x29, x30, [sp, #-16]!\n"
    "    stp x18, x19, [sp, #-16]!\n"
    "    mov x16, x0\n"
    "    mov x18, x1\n"
    "    mov x0, x2\n"
    "    mov x1, x3\n"
    "    mov x2, x4\n"
    "    mov x3, x5\n"
    "    mov x4, xzr\n"
    "    blr x16\n"
    "    ldp x18, x19, [sp], #16\n"
    "    ldp x29, x30, [sp], #16\n"
    "    ret\n"
    ".size fo4_call_msvc_x18, .-fo4_call_msvc_x18\n"
);

/* p108: real ID3D11DeviceContext methods used from the frame loop (slots per platform/include/d3d11.h). */
typedef void (*fo4_ctx_set_cbs_fn)(void*, uint32_t, uint32_t, void* const*);
typedef void (*fo4_ctx_set_shader_fn)(void*, void*, void* const*, uint32_t);
typedef void (*fo4_ctx_set_ptr_fn)(void*, void*);
typedef void (*fo4_ctx_set_u32_fn)(void*, uint32_t);
typedef void (*fo4_ctx_set_res_fn)(void*, uint32_t, uint32_t, void* const*);

static void fo4_put_u32(void* base, size_t off, uint32_t v) {
    memcpy((uint8_t*)base + off, &v, sizeof(v));
}
static void fo4_put_u64(void* base, size_t off, uint64_t v) {
    memcpy((uint8_t*)base + off, &v, sizeof(v));
}

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;

    fo4_rhi_buffer draw_vb = {0};
    fo4_rhi_buffer menu_staging = {0};
    fo4_rhi_texture draw_tex = {0};
    fo4_rhi_shader draw_vs = {0};
    fo4_rhi_shader draw_ps = {0};
    /* p108/p109: shader pack lives until after the frame loop (used by shim shader creation). */
    fo4_shader_pack pack;
    int pack_rc = -1;
    int draw_ready = 0;
    uint64_t draw_ok_frames = 0;
    uint64_t draw_fail_frames = 0;
    uint64_t game_draw_frames = 0;
    uint64_t game_draw_fail_frames = 0;
    int game_draw_ready = 0;
    int first_game_draw_logged = 0;
    void* game_draw_fn = NULL;
    void* game_dx_ctx = NULL;
    void* game_vb = NULL;
    void* game_ib = NULL;
    void* game_perframe_cb = NULL;
    /* p108: game-created D3D objects: DXBC from Shaders011.fxp -> F4SH v2 hash -> dksh */
    void* game_dx_vs = NULL;
    void* game_dx_ps = NULL;
    void* game_dx_il = NULL;
    void* game_dx_srv = NULL;
    void* game_dx_samp = NULL;
    void* game_dx_dsv = NULL;
    uint8_t* game_vs_dxbc = NULL;
    uint32_t game_vs_dxbc_len = 0u;
    uint8_t* game_ps_dxbc = NULL;
    uint32_t game_ps_dxbc_len = 0u;
    int game_shaders_ready = 0;
    fo4_ctx_set_cbs_fn game_ctx_vs_cbs = NULL;
    fo4_ctx_set_shader_fn game_ctx_vs_shader = NULL;
    fo4_ctx_set_shader_fn game_ctx_ps_shader = NULL;
    fo4_ctx_set_ptr_fn game_ctx_il = NULL;
    fo4_ctx_set_u32_fn game_ctx_topo = NULL;
    fo4_ctx_set_res_fn game_ctx_ps_srvs = NULL;
    fo4_ctx_set_res_fn game_ctx_ps_samps = NULL;
    uint8_t* game_tls_block = NULL;
    uint8_t* game_rd = NULL;
    /* p106: real Renderer::Begin frame path */
    void* game_begin_fn = NULL;
    void* game_renderer = NULL;
    void* game_rc = NULL;
    uint64_t game_begin_frames = 0;
    int first_begin_logged = 0;
    /* p107: game swapchain create + present bridge */
    void* game_dx_dev = NULL;
    void* game_dx_sc = NULL;
    void* game_create_swapchain_fn = NULL;
    void* game_present_fn = NULL;
    int game_swapchain_ready = 0;
    uint64_t game_present_frames = 0;
    uint64_t game_present_fail_frames = 0;
    int first_present_logged = 0;
    /* p109: compiled Renderer::ClearColor / ClearDepthStencil over real targets */
    void* game_clear_color_fn = NULL;
    void* game_clear_depth_fn = NULL;
    uint64_t game_clear_frames = 0;
    int first_clear_logged = 0;
    fo4_game_trishape game_shape;
    memset(&game_shape, 0, sizeof(game_shape));
    fo4_menu_data menu_data;
    memset(&menu_data, 0, sizeof(menu_data));
    fo4_menu_state menu_state;
    fo4_menu_init(&menu_state);
    uint32_t* menu_fb = NULL;

    fo4_i64_t qpf = 0, t_start = 0;
    fo4_qpf(&qpf);
    fo4_qpc(&t_start);

    fo4_critical_section cs = {0};
    fo4_cs_init_spin(&cs, 4000);
    fo4_cs_enter(&cs);
    fo4_cs_leave(&cs);

    fo4_dword_t tls_slot = fo4_tls_alloc();
    if (tls_slot != FO4_TLS_OUT_OF_INDEXES) {
        fo4_tls_set(tls_slot, (void*)(uintptr_t)0xF04F04u);
    }

    /* Quick CRT bridge sanity check */
    void* aligned_p = fo4_aligned_malloc(256u, 64u);
    int crt_ok = (aligned_p != NULL && ((uintptr_t)aligned_p & 63u) == 0u && fo4_stricmp("Fo4", "fO4") == 0) ? 1 : 0;
    fo4_aligned_free(aligned_p);

    fo4_handle_t logh = fo4_create_file(
        "sdmc:/switch/fo4-nx/bringup.log",
        FO4_GENERIC_WRITE,
        FO4_CREATE_ALWAYS);

    char line[256];
    snprintf(line, sizeof(line),
             "[fo4-nx p021] qpf=%lld ram_mb=%llu cores=%u tls_ok=%d crt_ok=%d\n",
             (long long)qpf,
             (unsigned long long)(fo4_get_total_ram_bytes() / (1024ULL * 1024ULL)),
             fo4_get_processor_count(),
             (tls_slot != FO4_TLS_OUT_OF_INDEXES && (uintptr_t)fo4_tls_get(tls_slot) == 0xF04F04u) ? 1 : 0,
             crt_ok);
    log_line(logh, line);

    const char* candidates[2] = {
        "sdmc:/Fallout 4 GOTY/Fallout4.exe",
        "sdmc:/switch/fo4-nx/Fallout4.exe",
    };

    fo4_pe_image pe;
    memset(&pe, 0, sizeof(pe));
    int pe_rc = -2;
    const char* found_path = NULL;
    for (int i = 0; i < 2; ++i) {
        pe_rc = fo4_pe_load(candidates[i], bringup_code_sentinel, NULL, &pe);
        if (pe_rc != -2) {
            found_path = candidates[i];
            break;
        }
    }

    float cr = 0.25f, cg = 0.16f, cb = 0.03f; /* amber: EXE not staged */
    if (pe_rc == 0) {
        cr = 0.04f; cg = 0.28f; cb = 0.10f; /* green: PE data + DIR64 verified */
        size_t dat_miss = 0;
        size_t dat_ok = fo4_dat_check_all(&pe, &dat_miss);
        snprintf(line, sizeof(line),
                 "[PE] OK path=%s mapped=%.2f MiB dir64=%u data_rebased=%u code_patched=%u unresolved=%u\n",
                 found_path,
                 pe.stats.total_mapped_bytes / 1048576.0,
                 pe.stats.relocs_total_dir64,
                 pe.stats.relocs_data_rebased,
                 pe.stats.relocs_code_patched,
                 pe.stats.relocs_code_unresolved);
        log_line(logh, line);
        snprintf(line, sizeof(line),
                 "[DAT] ok=%zu missing=%zu total=%zu\n",
                 dat_ok, dat_miss, fo4_dat_binding_count);
        log_line(logh, line);
        menu_data.pe_ok = 1;
        menu_data.dat_ok = (uint32_t)dat_ok;
        menu_data.dat_total = (uint32_t)fo4_dat_binding_count;

        /* ---- p080 Stage 4: real BA2/ESM SD archive probe (2 GiB RAM budget) ---- */
        {
            fo4_esm_info esm;
            int esm_rc = fo4_esm_probe("sdmc:/Fallout 4 GOTY/Data/Fallout4.esm", &esm);
            fo4_ba2_archive iface_arc;
            int if_rc = fo4_ba2_open("sdmc:/Fallout 4 GOTY/Data/Fallout4 - Interface.ba2", 1, FO4_BA2_MAX_RAM_BYTES, &iface_arc);
            int mm_idx = (if_rc == 0) ? fo4_ba2_find_name(&iface_arc, "Interface\\MainMenu.swf") : -1;
            uint32_t mm_sz = (mm_idx >= 0) ? iface_arc.entries[mm_idx].unpacked_size : 0u;
            fo4_ba2_archive sh_arc;
            int sh_rc = fo4_ba2_open("sdmc:/Fallout 4 GOTY/Data/Fallout4 - Shaders.ba2", 1, FO4_BA2_MAX_RAM_BYTES, &sh_arc);
            int fxp_idx = (sh_rc == 0) ? fo4_ba2_find_name(&sh_arc, "ShadersFX\\Shaders011.fxp") : -1;
            uint64_t total_ram = (if_rc == 0 ? iface_arc.ram_used : 0u) + (sh_rc == 0 ? sh_arc.ram_used : 0u);
            snprintf(line, sizeof(line),
                     "[BA2-LIVE] esm_rc=%d esm_mb=%llu fver=%u iface_rc=%d iface_files=%u mainmenu_idx=%d mainmenu_sz=%u "
                     "shaders_rc=%d shaders_files=%u fxp_idx=%d idx_ram_kb=%llu\n",
                     esm_rc, (unsigned long long)(esm.file_size / (1024ULL * 1024ULL)), (unsigned)esm.form_version,
                     if_rc, if_rc == 0 ? iface_arc.file_count : 0u, mm_idx, mm_sz,
                     sh_rc, sh_rc == 0 ? sh_arc.file_count : 0u, fxp_idx,
                     (unsigned long long)(total_ram / 1024ULL));
            log_line(logh, line);
            menu_data.esm_mb = (uint32_t)(esm.file_size / (1024ULL * 1024ULL));
            menu_data.iface_files = (if_rc == 0) ? iface_arc.file_count : 0u;
            /* p108: read ShadersFX\Shaders011.fxp from the shaders BA2 and extract the real DXBC
             * bytecode the engine hands to CreateVertexShader/CreatePixelShader (draw pair). */
            if (sh_rc == 0 && fxp_idx >= 0) {
                uint8_t* fxp_buf = NULL;
                size_t fxp_len = 0u;
                int fxp_packed = 0;
                int fxp_read_rc = fo4_ba2_read_entry(
                    "sdmc:/Fallout 4 GOTY/Data/Fallout4 - Shaders.ba2",
                    &sh_arc.entries[fxp_idx], &fxp_buf, &fxp_len, &fxp_packed);
                if (fxp_read_rc == 0 && fxp_buf && fxp_len > 0xBC0D44u + 32u) {
                    const uint32_t xoffs[2] = { FO4_DRAW_VS_FXP_OFFSET, FO4_DRAW_PS_FXP_OFFSET };
                    uint8_t** xdst[2] = { &game_vs_dxbc, &game_ps_dxbc };
                    uint32_t* xlen[2] = { &game_vs_dxbc_len, &game_ps_dxbc_len };
                    for (int xi = 0; xi < 2; ++xi) {
                        uint32_t off = xoffs[xi];
                        if ((size_t)off + 32u > fxp_len) continue;
                        const uint8_t* p = fxp_buf + off;
                        if (p[0] != 'D' || p[1] != 'X' || p[2] != 'B' || p[3] != 'C') continue;
                        uint32_t total = (uint32_t)p[24] | ((uint32_t)p[25] << 8) |
                                         ((uint32_t)p[26] << 16) | ((uint32_t)p[27] << 24);
                        if (total < 64u || total > 4u * 1024u * 1024u || (size_t)off + total > fxp_len) continue;
                        uint8_t* copy = (uint8_t*)malloc(total);
                        if (!copy) continue;
                        memcpy(copy, p, total);
                        *xdst[xi] = copy;
                        *xlen[xi] = total;
                    }
                }
                snprintf(line, sizeof(line),
                         "[SHADER-FXP] rc=%d idx=%d packed=%d read=%zu vs_dxbc=%u ps_dxbc=%u\n",
                         fxp_read_rc, fxp_idx, fxp_packed, fxp_len,
                         (unsigned)game_vs_dxbc_len, (unsigned)game_ps_dxbc_len);
                log_line(logh, line);
                free(fxp_buf);
            }
            if (if_rc == 0 && mm_idx >= 0) {
                uint8_t* mm_buf = NULL;
                size_t mm_read = 0u;
                int mm_packed = 0;
                int rrc = fo4_ba2_read_entry(
                    "sdmc:/Fallout 4 GOTY/Data/Fallout4 - Interface.ba2",
                    &iface_arc.entries[mm_idx], &mm_buf, &mm_read, &mm_packed);
                uint32_t m0 = (mm_buf && mm_read >= 1u) ? mm_buf[0] : 0u;
                uint32_t m1 = (mm_buf && mm_read >= 2u) ? mm_buf[1] : 0u;
                uint32_t m2 = (mm_buf && mm_read >= 3u) ? mm_buf[2] : 0u;
                uint32_t m3 = (mm_buf && mm_read >= 4u) ? mm_buf[3] : 0u;
                uint32_t fnv = 2166136261u;
                if (mm_buf) {
                    for (size_t k = 0u; k < mm_read; ++k) {
                        fnv ^= (uint32_t)mm_buf[k];
                        fnv *= 16777619u;
                    }
                }
                snprintf(line, sizeof(line),
                         "[SWF-LIVE] rc=%d packed=%d read=%zu magic=%02x%02x%02x%02x tag=%c%c%c ver=%u fnv=0x%08x\n",
                         rrc, mm_packed, mm_read, m0, m1, m2, m3,
                         (m0 >= 32u && m0 < 127u) ? (char)m0 : '.',
                         (m1 >= 32u && m1 < 127u) ? (char)m1 : '.',
                         (m2 >= 32u && m2 < 127u) ? (char)m2 : '.',
                         m3, fnv);
                log_line(logh, line);
                if (rrc == 0 && mm_buf && mm_read >= 8u) {
                    uint8_t* fws = NULL;
                    size_t fws_len = 0u;
                    uint8_t swf_ver = 0u;
                    int inf_rc = fo4_swf_inflate(mm_buf, mm_read, &fws, &fws_len, &swf_ver);
                    if (inf_rc == 0 && fws) {
                        fo4_swf_info si;
                        int p_rc = fo4_swf_parse_info(fws, fws_len, &si);
                        snprintf(line, sizeof(line),
                                 "[SWF-INFLATE] rc=%d parse_rc=%d ver=%u fws_len=%zu size=%dx%d fps=%u.%u "
                                 "frames=%u tags=%u abc=%u sym=%u spr=%u shp=%u fnt=%u txt=%u end=%d\n",
                                 inf_rc, p_rc, (unsigned)swf_ver, fws_len,
                                 si.width_px, si.height_px,
                                 (unsigned)(si.frame_rate_fp8 >> 8),
                                 (unsigned)((si.frame_rate_fp8 & 0xffu) * 100u / 256u),
                                 (unsigned)si.frame_count, si.tag_count,
                                 si.doabc_tags, si.symbol_class_tags,
                                 si.sprite_tags, si.shape_tags,
                                 si.font_tags, si.text_tags, si.saw_end_tag);
                        log_line(logh, line);
                        char swf_line[512];
                        snprintf(swf_line, sizeof(swf_line),
                                 "[SWF-META] attrs=0x%x as3=%d abc_name=\"%s\" abc_bytes=%u "
                                 "syms=%u sym0=%u:\"%s\" imports=%u import_url=\"%s\" exports=%u\n",
                                 si.file_attrs, (si.file_attrs & 0x08u) ? 1 : 0,
                                 si.abc_name, si.abc_bytes,
                                 si.symbol_count,
                                 si.symbol_saved > 0u ? (unsigned)si.symbols[0].char_id : 0u,
                                 si.symbol_saved > 0u ? si.symbols[0].name : "",
                                 si.import_count, si.import_url, si.export_count);
                        log_line(logh, swf_line);
                        menu_data.swf_fws_len = (uint32_t)fws_len;
                        menu_data.swf_tags = si.tag_count;
                        menu_data.swf_abc_bytes = si.abc_bytes;
                        menu_data.swf_syms = si.symbol_count;
                        menu_data.swf_sprites = si.sprite_tags;
                        menu_data.swf_shapes = si.shape_tags;
                        menu_data.swf_texts = si.text_tags;
                        if (si.symbol_saved > 0u) {
                            snprintf(menu_data.sym0_name, sizeof(menu_data.sym0_name), "%.47s", si.symbols[0].name);
                        }
                        snprintf(menu_data.import_url, sizeof(menu_data.import_url), "%.47s", si.import_url);
                        menu_data.sym_preview_count = 0u;
                        for (uint32_t sk = 0u; sk < si.symbol_saved && sk < 4u; ++sk) {
                            snprintf(menu_data.sym_preview[sk], sizeof(menu_data.sym_preview[sk]),
                                     "%u: %.30s", (unsigned)si.symbols[sk].char_id, si.symbols[sk].name);
                            menu_data.sym_preview_count++;
                        }
                        free(fws);
                    } else {
                        snprintf(line, sizeof(line), "[SWF-INFLATE] rc=%d\n", inf_rc);
                        log_line(logh, line);
                    }
                }
                free(mm_buf);
            }
            if (if_rc == 0 && iface_arc.entries) {
                uint32_t font_hits = 0u;
                int first_font_swf = -1;
                char font_list[200];
                size_t flen = 0u;
                font_list[0] = '\0';
                for (uint32_t i = 0u; i < iface_arc.file_count; ++i) {
                    const char* nm = iface_arc.entries[i].name;
                    if (!nm) continue;
                    int has_font = 0;
                    for (const char* p = nm; p[0] && p[1] && p[2] && p[3]; ++p) {
                        char c0 = (p[0] >= 'A' && p[0] <= 'Z') ? (char)(p[0] + 32) : p[0];
                        char c1 = (p[1] >= 'A' && p[1] <= 'Z') ? (char)(p[1] + 32) : p[1];
                        char c2 = (p[2] >= 'A' && p[2] <= 'Z') ? (char)(p[2] + 32) : p[2];
                        char c3 = (p[3] >= 'A' && p[3] <= 'Z') ? (char)(p[3] + 32) : p[3];
                        if (c0 == 'f' && c1 == 'o' && c2 == 'n' && c3 == 't') {
                            has_font = 1;
                            break;
                        }
                    }
                    if (!has_font) continue;
                    font_hits++;
                    if (first_font_swf < 0) {
                        size_t nlen = strlen(nm);
                        if (nlen >= 4u) {
                            char e0 = (nm[nlen - 3] >= 'A' && nm[nlen - 3] <= 'Z') ? (char)(nm[nlen - 3] + 32) : nm[nlen - 3];
                            char e1 = (nm[nlen - 2] >= 'A' && nm[nlen - 2] <= 'Z') ? (char)(nm[nlen - 2] + 32) : nm[nlen - 2];
                            char e2 = (nm[nlen - 1] >= 'A' && nm[nlen - 1] <= 'Z') ? (char)(nm[nlen - 1] + 32) : nm[nlen - 1];
                            if (nm[nlen - 4] == '.' && e0 == 's' && e1 == 'w' && e2 == 'f') {
                                first_font_swf = (int)i;
                            }
                        }
                    }
                    if (flen + strlen(nm) + 2u < sizeof(font_list)) {
                        if (flen > 0u) font_list[flen++] = ',';
                        size_t nlen = strlen(nm);
                        memcpy(font_list + flen, nm, nlen);
                        flen += nlen;
                        font_list[flen] = '\0';
                    }
                }
                int f_rc = -1, f_inf_rc = -1, f_p_rc = -1;
                uint32_t f_tags = 0u, f_fnt = 0u;
                size_t f_fws_len = 0u;
                if (first_font_swf >= 0) {
                    uint8_t* fbuf = NULL;
                    size_t fread_sz = 0u;
                    int fpacked = 0;
                    f_rc = fo4_ba2_read_entry(
                        "sdmc:/Fallout 4 GOTY/Data/Fallout4 - Interface.ba2",
                        &iface_arc.entries[first_font_swf], &fbuf, &fread_sz, &fpacked);
                    if (f_rc == 0 && fbuf) {
                        uint8_t* ffws = NULL;
                        uint8_t fver = 0u;
                        f_inf_rc = fo4_swf_inflate(fbuf, fread_sz, &ffws, &f_fws_len, &fver);
                        if (f_inf_rc == 0 && ffws) {
                            fo4_swf_info fi;
                            f_p_rc = fo4_swf_parse_info(ffws, f_fws_len, &fi);
                            f_tags = fi.tag_count;
                            f_fnt = fi.font_tags;
                            free(ffws);
                        }
                    }
                    free(fbuf);
                }
                char fline[512];
                snprintf(fline, sizeof(fline),
                         "[SWF-FONTS] hits=%u first_idx=%d rc=%d inf_rc=%d parse_rc=%d fws_len=%zu tags=%u fnt=%u names=%s\n",
                         font_hits, first_font_swf, f_rc, f_inf_rc, f_p_rc, f_fws_len, f_tags, f_fnt, font_list);
                log_line(logh, fline);
                menu_data.font_hits = font_hits;
                menu_data.font_fnt = f_fnt;
            }
            if (if_rc == 0) fo4_ba2_close(&iface_arc);
            if (sh_rc == 0) fo4_ba2_close(&sh_arc);
        }
    } else if (pe_rc == -2) {
        log_line(logh, "[PE] Fallout4.exe not found on SD card (amber status)\n");
    } else {
        cr = 0.35f; cg = 0.04f; cb = 0.04f; /* red: PE parse/load error */
        snprintf(line, sizeof(line), "[PE] FAIL rc=%d path=%s\n", pe_rc, found_path ? found_path : "(none)");
        log_line(logh, line);
    }

    /* ---- p038: live AArch64 PE32+ round-trip call (NRO -> PE .text -> IAT -> Switch C -> return) ---- */
    fo4_pe_exec_image boot_img;
    memset(&boot_img, 0, sizeof(boot_img));
    int boot_slice_live = 0;
    int exec_rc = fo4_pe_exec_load("sdmc:/switch/fo4-nx/fo4_boot_slice.dll", &boot_img);
    if (exec_rc == 0) {
        if (pe_rc == 0) {
            size_t bdat_miss = 0;
            size_t bdat_ok = fo4_boot_dat_populate_from_pe(&boot_img, &pe, &bdat_miss);
            snprintf(line, sizeof(line),
                     "[BOOT-DAT] ok=%zu missing=%zu total=%zu\n",
                     bdat_ok, bdat_miss, fo4_boot_dat_total());
            log_line(logh, line);
            menu_data.boot_dat_ok = (uint32_t)bdat_ok;
            menu_data.boot_dat_total = (uint32_t)fo4_boot_dat_total();
        }
        int rx_rc = fo4_pe_exec_make_executable(&boot_img);
        if (rx_rc == 0) {
            boot_slice_live = 1;
            size_t bound = fo4_boot_iat_bind_all(&boot_img);
            size_t total_slots = fo4_boot_iat_slot_count();
            menu_data.iat_bound = (uint32_t)bound;
            menu_data.iat_total = (uint32_t)total_slots;
            typedef int32_t (*pfn_coinit_t)(void*);
            typedef void*   (*pfn_findw_t)(const char*, const char*);
            typedef void*   (*pfn_getaw_t)(void);
            int32_t r_co = -999;
            void* r_fw = (void*)(intptr_t)-1;
            void* r_aw = NULL;
            if (bound == total_slots && total_slots > 0u) {
                pfn_coinit_t fn_co = (pfn_coinit_t)fo4_pe_exec_rva(&boot_img, FO4_BOOT_COINITIALIZE_RVA);
                pfn_findw_t  fn_fw = (pfn_findw_t)fo4_pe_exec_rva(&boot_img, FO4_BOOT_FINDWINDOWA_RVA);
                pfn_getaw_t  fn_aw = (pfn_getaw_t)fo4_pe_exec_rva(&boot_img, FO4_BOOT_GETACTIVEWINDOW_RVA);
                if (fn_co) r_co = fn_co(NULL);
                if (fn_fw) r_fw = fn_fw("Fallout4", "Fallout4");
                if (fn_aw) r_aw = fn_aw();

                /* p052/p053: live calls into REAL compiled Fallout 4 GameInit functions! */
                typedef void (*pfn_void_t)(void);
                typedef void (*pfn_str_t)(char*);
                pfn_void_t fn_nop  = (pfn_void_t)fo4_pe_exec_rva(&boot_img, FO4_BOOT_FUN_141B41A60_RVA);
                pfn_void_t fn_user = (pfn_void_t)fo4_pe_exec_rva(&boot_img, FO4_BOOT_FUN_1401CEA50_RVA);
                pfn_str_t  fn_path = (pfn_str_t)fo4_pe_exec_rva(&boot_img, FO4_BOOT_FUN_140D3EC60_RVA);
                int gi_nop_ok = 0, gi_user_ok = 0, gi_path_ok = 0;
                char gi_save_path[260];
                memset(gi_save_path, 0, sizeof(gi_save_path));
                if (fn_nop && FO4_BOOT_FUN_141B41A60_RVA != 0u) {
                    fn_nop();
                    gi_nop_ok = 1;
                }
                if (fn_user && FO4_BOOT_FUN_1401CEA50_RVA != 0u) {
                    fn_user();
                    gi_user_ok = 1;
                }
                if (fn_path && FO4_BOOT_FUN_140D3EC60_RVA != 0u) {
                    fn_path(gi_save_path);
                    gi_save_path[sizeof(gi_save_path) - 1u] = '\0';
                    gi_path_ok = 1;
                }
                snprintf(line, sizeof(line),
                         "[GAMEINIT-LIVE] fun_141b41a60_ok=%d fun_1401cea50_ok=%d fun_140d3ec60_ok=%d save_path=\"%s\"\n",
                         gi_nop_ok, gi_user_ok, gi_path_ok, gi_save_path);
                log_line(logh, line);

                /* p069/p074: live 0-trap GameInit / BSResource helpers */
                pfn_void_t fn_d69990 = (pfn_void_t)fo4_pe_exec_rva(&boot_img, FO4_BOOT_FUN_140D69990_RVA);
                pfn_void_t fn_kill_a2 = (pfn_void_t)fo4_pe_exec_rva(&boot_img, FO4_BOOT_KILL_ARC2_RVA);
                pfn_void_t fn_b82500 = (pfn_void_t)fo4_pe_exec_rva(&boot_img, FO4_BOOT_FUN_141B82500_RVA);
                int b_d69_ok = 0, b_ka2_ok = 0, b_b82_ok = 0;
                if (fn_d69990 && FO4_BOOT_FUN_140D69990_RVA != 0u) {
                    fn_d69990();
                    b_d69_ok = 1;
                }
                if (fn_kill_a2 && FO4_BOOT_KILL_ARC2_RVA != 0u) {
                    fn_kill_a2();
                    b_ka2_ok = 1;
                }
                if (fn_b82500 && FO4_BOOT_FUN_141B82500_RVA != 0u) {
                    fn_b82500();
                    b_b82_ok = 1;
                }
                snprintf(line, sizeof(line),
                         "[BOOT-LIVE] fun_140d69990_ok=%d kill_arc2_ok=%d fun_141b82500_ok=%d\n",
                         b_d69_ok, b_ka2_ok, b_b82_ok);
                log_line(logh, line);
            }
            snprintf(line, sizeof(line),
                     "[PE-EXEC] OK dir64=%u text_rel=%u bound=%zu/%zu co_init=%d find_win=%p active_hwnd=%p\n",
                     boot_img.stats.relocs_dir64,
                     boot_img.stats.relocs_text_rebased,
                     bound, total_slots, (int)r_co, r_fw, r_aw);
            log_line(logh, line);
        } else {
            snprintf(line, sizeof(line), "[PE-EXEC] make_executable FAIL rx_rc=0x%x\n", (unsigned)rx_rc);
            log_line(logh, line);
        }
        /* p105: keep boot_img mapped for the live game draw path; freed at exit. */
    } else {
        snprintf(line, sizeof(line), "[PE-EXEC] load rc=%d\n", exec_rc);
        log_line(logh, line);
    }

    fo4_rhi_context* rhi = NULL;
    fo4_rhi_config rcfg = {
        .width = FO4_RHI_DEFAULT_W,
        .height = FO4_RHI_DEFAULT_H,
        .cmd_mem_bytes = FO4_RHI_CMD_MEM_BYTES,
        .gpu_pool_bytes = 64u * 1024u * 1024u,
        .swap_interval = 2u,
    };
    int rhi_rc = fo4_rhi_init(&rcfg, &rhi);
    int res_rc = -1;
    if (rhi_rc == 0) {
        const float quad_verts[12] = {
            -0.5f, -0.5f, 0.0f, 1.0f,
             0.5f, -0.5f, 0.0f, 1.0f,
             0.0f,  0.5f, 0.0f, 1.0f,
        };
        fo4_rhi_buffer vb;
        fo4_rhi_texture tex;
        int b_rc = fo4_rhi_create_buffer(rhi, sizeof(quad_verts), quad_verts, &vb);
        int t_rc = fo4_rhi_create_texture_2d(rhi, 256u, 256u, 1u, FO4_RHI_FMT_BC7_UNORM, &tex);
        res_rc = (b_rc == 0 && t_rc == 0) ? 0 : -2;
        fo4_rhi_stats st0;
        fo4_rhi_get_stats(rhi, &st0);
        snprintf(line, sizeof(line),
                 "[RHI] init rc=%d buf_rc=%d bc7_rc=%d tex_bytes=%llu gpu_used=%llu\n",
                 rhi_rc, b_rc, t_rc,
                 (unsigned long long)tex.size,
                 (unsigned long long)st0.gpu_pool_used);
        log_line(logh, line);

        /* ---- p031: F4SH pack -> shaders, RGBA8 texture, descriptors ---- */
        int vs_rc = -1, ps_rc = -1, vbuf_rc = -1, tex_rc = -1;
        int upload_rc = -1, imgdesc_rc = -1, sampdesc_rc = -1;
        int vs_found = 0, ps_found = 0;
        uint32_t vs_idx = 0u, ps_idx = 0u, pack_count = 0u;
        long vs_row = -1, ps_row = -1;
        uint64_t vs_sz = 0u, ps_sz = 0u;
        memset(&pack, 0, sizeof(pack));
        pack_rc = fo4_shader_pack_load("sdmc:/switch/fo4-nx/fo4_shaders.pack", &pack);
        pack_count = pack.count;
        if (pack_rc == 0) {
            const fo4_shader_entry* vs_e = fo4_shader_pack_find_by_offset(&pack, FO4_DRAW_VS_FXP_OFFSET);
            const fo4_shader_entry* ps_e = fo4_shader_pack_find_by_offset(&pack, FO4_DRAW_PS_FXP_OFFSET);
            if (vs_e && vs_e->stage == FO4_SHADER_STAGE_VS) {
                const void* bytes = fo4_shader_pack_get_bytes(&pack, vs_e);
                vs_found = 1;
                vs_idx = vs_e->index;
                vs_row = (long)(vs_e - pack.entries);
                vs_sz = vs_e->data_size;
                if (bytes) {
                    vs_rc = fo4_rhi_create_shader_dksh(rhi, FO4_RHI_STAGE_VERT, bytes, vs_e->data_size, &draw_vs);
                }
            }
            if (ps_e && ps_e->stage == FO4_SHADER_STAGE_PS) {
                const void* bytes = fo4_shader_pack_get_bytes(&pack, ps_e);
                ps_found = 1;
                ps_idx = ps_e->index;
                ps_row = (long)(ps_e - pack.entries);
                ps_sz = ps_e->data_size;
                if (bytes) {
                    ps_rc = fo4_rhi_create_shader_dksh(rhi, FO4_RHI_STAGE_FRAG, bytes, ps_e->data_size, &draw_ps);
                }
            }
        }
        vbuf_rc = fo4_rhi_create_buffer(rhi, sizeof(g_draw_quad), g_draw_quad, &draw_vb);
        menu_data.shader_count = pack_count;
        menu_fb = (uint32_t*)calloc((size_t)FO4_MENU_W * FO4_MENU_H, sizeof(uint32_t));
        tex_rc = fo4_rhi_create_texture_2d(rhi, FO4_MENU_W, FO4_MENU_H, 1u, FO4_RHI_FMT_RGBA8_UNORM, &draw_tex);
        if (tex_rc == 0 && menu_fb) {
            fo4_menu_render(menu_fb, FO4_MENU_W, FO4_MENU_H, &menu_state, &menu_data);
            int stg_rc = fo4_rhi_create_buffer(rhi, (uint64_t)FO4_MENU_W * FO4_MENU_H * 4u, NULL, &menu_staging);
            upload_rc = (stg_rc == 0)
                ? fo4_rhi_update_texture_rgba8(rhi, &draw_tex, &menu_staging, menu_fb, FO4_MENU_W * 4u)
                : stg_rc;
            imgdesc_rc = fo4_rhi_image_descriptor_initialize(rhi, 0u, &draw_tex);
            fo4_rhi_sampler_desc sdesc;
            fo4_rhi_sampler_desc_defaults(&sdesc);
            sdesc.min_filter = FO4_RHI_FILTER_LINEAR;
            sdesc.mag_filter = FO4_RHI_FILTER_LINEAR;
            sdesc.wrap_u = FO4_RHI_WRAP_CLAMP;
            sdesc.wrap_v = FO4_RHI_WRAP_CLAMP;
            sdesc.wrap_w = FO4_RHI_WRAP_CLAMP;
            sampdesc_rc = fo4_rhi_sampler_descriptor_initialize(rhi, 0u, &sdesc);
        }

        /* ---- p054/p060: live D3D11 COM vtables (buffers, tex2d, views, shaders, layout, sampler) AFTER texture upload ---- */
        {
            fo4_dx11_shim_attach_rhi(rhi, FO4_RHI_DEFAULT_W, FO4_RHI_DEFAULT_H);
            /* p108: shim CreateVertexShader/CreatePixelShader resolve game DXBC via F4SH v2 hash. */
            if (pack_rc == 0) fo4_dx11_shim_set_shader_pack(&pack);
            void* dx_sc = NULL; void* dx_dev = NULL; void* dx_ctx = NULL;
            uint32_t dx_fl = 0u;
            uint32_t dx_sc_desc[2] = { FO4_RHI_DEFAULT_W, FO4_RHI_DEFAULT_H };
            int32_t dx_dev_rc = D3D11CreateDeviceAndSwapChain(
                NULL, 1u, NULL, 0u, NULL, 0u, 7u, dx_sc_desc, &dx_sc, &dx_dev, &dx_fl, &dx_ctx);
            int32_t dx_buf_rc = -1, dx_tex_rc = -1, dx_rtv_rc = -1, dx_srv_rc = -1, dx_dsv_rc = -1;
            int32_t dx_il_rc = -1, dx_vs_rc = -1, dx_ps_rc = -1, dx_samp_rc = -1;
            void* dx_buf = NULL; void* dx_tex = NULL;
            void* dx_rtv = NULL; void* dx_srv = NULL; void* dx_dsv = NULL;
            void* dx_il = NULL; void* dx_vs = NULL; void* dx_ps = NULL; void* dx_samp = NULL;
            if (dx_dev_rc == 0 && dx_dev) {
                typedef int32_t (*pfn_create_res_t)(void*, const void*, const void*, void**);
                typedef int32_t (*pfn_create_view_t)(void*, void*, const void*, void**);
                typedef int32_t (*pfn_create_il_t)(void*, const void*, uint32_t, const void*, uint64_t, void**);
                typedef int32_t (*pfn_create_sh_t)(void*, const void*, uint64_t, void*, void**);
                typedef int32_t (*pfn_create_samp_t)(void*, const void*, void**);
                void** vtbl = *(void***)dx_dev;
                pfn_create_res_t fn_cb = (pfn_create_res_t)(uintptr_t)vtbl[3];
                pfn_create_res_t fn_ct = (pfn_create_res_t)(uintptr_t)vtbl[5];
                pfn_create_view_t fn_srv = (pfn_create_view_t)(uintptr_t)vtbl[7];
                pfn_create_view_t fn_rtv = (pfn_create_view_t)(uintptr_t)vtbl[9];
                pfn_create_view_t fn_dsv = (pfn_create_view_t)(uintptr_t)vtbl[10];
                pfn_create_il_t fn_il = (pfn_create_il_t)(uintptr_t)vtbl[11];
                pfn_create_sh_t fn_cvs = (pfn_create_sh_t)(uintptr_t)vtbl[12];
                pfn_create_sh_t fn_cps = (pfn_create_sh_t)(uintptr_t)vtbl[15];
                pfn_create_samp_t fn_cs = (pfn_create_samp_t)(uintptr_t)vtbl[23];
                uint32_t bdesc[6] = { 64u, 0u, 0u, 0u, 0u, 0u };
                struct { const void* pSysMem; uint32_t pitch; uint32_t slice; } sdata = { quad_verts, 0u, 0u };
                dx_buf_rc = fn_cb(dx_dev, bdesc, &sdata, &dx_buf);
                uint32_t tdesc[11] = { 64u, 64u, 1u, 1u, 28u, 1u, 0u, 0u, 8u, 0u, 0u };
                dx_tex_rc = fn_ct(dx_dev, tdesc, NULL, &dx_tex);
                if (dx_tex_rc == 0 && dx_tex) {
                    dx_srv_rc = fn_srv(dx_dev, dx_tex, NULL, &dx_srv);
                    dx_rtv_rc = fn_rtv(dx_dev, dx_tex, NULL, &dx_rtv);
                    dx_dsv_rc = fn_dsv(dx_dev, dx_tex, NULL, &dx_dsv);
                }
                uint32_t il_desc[8] = { 0 };
                uint8_t fake_bc[32]; memset(fake_bc, 0, sizeof(fake_bc));
                dx_il_rc = fn_il(dx_dev, il_desc, 2u, fake_bc, sizeof(fake_bc), &dx_il);
                dx_vs_rc = fn_cvs(dx_dev, fake_bc, sizeof(fake_bc), NULL, &dx_vs);
                dx_ps_rc = fn_cps(dx_dev, fake_bc, sizeof(fake_bc), NULL, &dx_ps);
                uint32_t samp_desc[13] = { 0 };
                dx_samp_rc = fn_cs(dx_dev, samp_desc, &dx_samp);
                /* p079 Stage 3: exercise GetBuffer, Blend/DS/Rast states, Query */
                typedef int32_t (*pfn_get_buf_t)(void*, uint32_t, const void*, void**);
                typedef int32_t (*pfn_create_st_t)(void*, const void*, void**);
                void* dx_bb = NULL; void* dx_bs = NULL; void* dx_dss = NULL; void* dx_rs = NULL; void* dx_q = NULL;
                if (dx_sc) {
                    /* IDXGISwapChain::GetBuffer = slot 9 in real DXGI ABI (GetDevice=7, Present=8). */
                    pfn_get_buf_t fn_gb = (pfn_get_buf_t)(uintptr_t)(*(void***)dx_sc)[9];
                    (void)fn_gb(dx_sc, 0u, NULL, &dx_bb);
                }
                pfn_create_st_t fn_bs = (pfn_create_st_t)(uintptr_t)vtbl[20];
                pfn_create_st_t fn_ds = (pfn_create_st_t)(uintptr_t)vtbl[21];
                pfn_create_st_t fn_rs = (pfn_create_st_t)(uintptr_t)vtbl[22];
                pfn_create_st_t fn_q  = (pfn_create_st_t)(uintptr_t)vtbl[24];
                uint32_t st_desc[16] = { 0 };
                (void)fn_bs(dx_dev, st_desc, &dx_bs);
                (void)fn_ds(dx_dev, st_desc, &dx_dss);
                (void)fn_rs(dx_dev, st_desc, &dx_rs);
                (void)fn_q(dx_dev, st_desc, &dx_q);
                /* p105: game VB/IB owned by the DX11 shim, consumed by compiled DrawTriShape */
                uint32_t gbdesc[6] = { (uint32_t)sizeof(g_game_quad), 0u, 0u, 0u, 0u, 0u };
                struct { const void* pSysMem; uint32_t pitch; uint32_t slice; } gvb_data = { g_game_quad, 0u, 0u };
                int32_t gvb_rc = fn_cb(dx_dev, gbdesc, &gvb_data, &game_vb);
                uint32_t gibdesc[6] = { (uint32_t)sizeof(g_game_idx), 0u, 0u, 0u, 0u, 0u };
                struct { const void* pSysMem; uint32_t pitch; uint32_t slice; } gib_data = { g_game_idx, 0u, 0u };
                int32_t gib_rc = fn_cb(dx_dev, gibdesc, &gib_data, &game_ib);
                /* p106: PerFrameConstantBuffer for SetPerFrameConstants (Map writes ~0x2f0 B). */
                uint32_t gcbdesc[6] = { 0x800u, 0u, 0u, 0u, 0u, 0u };
                int32_t gcb_rc = fn_cb(dx_dev, gcbdesc, NULL, &game_perframe_cb);
                (void)gcb_rc;
                /* p108: game DXBC (Shaders011.fxp) -> shim CreateVertexShader/CreatePixelShader
                 * (F4SH v2 hash -> compiled .dksh -> deko3d) + real input layout object. */
                game_dx_srv = dx_srv;
                game_dx_samp = dx_samp;
                game_dx_dsv = dx_dsv;
                int32_t gvs_rc = -1, gps_rc = -1, gil_rc = -1;
                if (pack_rc == 0 && game_vs_dxbc && game_ps_dxbc) {
                    gvs_rc = fn_cvs(dx_dev, game_vs_dxbc, game_vs_dxbc_len, NULL, &game_dx_vs);
                    gps_rc = fn_cps(dx_dev, game_ps_dxbc, game_ps_dxbc_len, NULL, &game_dx_ps);
                    gil_rc = fn_il(dx_dev, il_desc, 2u, game_vs_dxbc, game_vs_dxbc_len, &game_dx_il);
                }
                game_shaders_ready = (gvs_rc == 0 && gps_rc == 0 && gil_rc == 0 &&
                                      game_dx_vs && game_dx_ps && game_dx_il) ? 1 : 0;
                {
                    fo4_dx11_stats sst;
                    memset(&sst, 0, sizeof(sst));
                    fo4_dx11_shim_get_stats_v2(&sst);
                    snprintf(line, sizeof(line),
                             "[DX11-GAME-SH] vs_rc=%d ps_rc=%d il_rc=%d ready=%d matches=%u misses=%u attached=%u\n",
                             (int)gvs_rc, (int)gps_rc, (int)gil_rc, game_shaders_ready,
                             sst.shader_matches, sst.shader_misses, sst.shader_pack_attached);
                    log_line(logh, line);
                }
                if (dx_ctx) {
                    void** cvt = *(void***)dx_ctx;
                    game_ctx_vs_cbs = (fo4_ctx_set_cbs_fn)(uintptr_t)cvt[7];      /* VSSetConstantBuffers */
                    game_ctx_ps_shader = (fo4_ctx_set_shader_fn)(uintptr_t)cvt[9]; /* PSSetShader */
                    game_ctx_ps_samps = (fo4_ctx_set_res_fn)(uintptr_t)cvt[10];    /* PSSetSamplers */
                    game_ctx_vs_shader = (fo4_ctx_set_shader_fn)(uintptr_t)cvt[11]; /* VSSetShader */
                    game_ctx_ps_srvs = (fo4_ctx_set_res_fn)(uintptr_t)cvt[8];      /* PSSetShaderResources */
                    game_ctx_il = (fo4_ctx_set_ptr_fn)(uintptr_t)cvt[17];          /* IASetInputLayout */
                    game_ctx_topo = (fo4_ctx_set_u32_fn)(uintptr_t)cvt[24];        /* IASetPrimitiveTopology */
                }
                game_dx_dev = dx_dev;
                game_dx_sc = dx_sc;
                game_dx_ctx = dx_ctx;
                snprintf(line, sizeof(line), "[DX11-GAME] ctx=%p vb_rc=%d vb=%p ib_rc=%d ib=%p\n",
                         dx_ctx, (int)gvb_rc, game_vb, (int)gib_rc, game_ib);
                log_line(logh, line);
            }
            fo4_dx11_stats ds;
            memset(&ds, 0, sizeof(ds));
            fo4_dx11_shim_get_stats_v2(&ds);
            snprintf(line, sizeof(line),
                     "[DX11-LIVE] dev_rc=%d fl=0x%x buf=%d/%u tex=%d/%u rtv=%d/%u srv=%d/%u dsv=%d/%u "
                     "il=%d/%u sh=%d,%d/%u samp=%d/%u bb=%u bs=%u ds=%u rs=%u q=%u\n",
                     (int)dx_dev_rc, (unsigned)dx_fl,
                     (int)dx_buf_rc, ds.buffers, (int)dx_tex_rc, ds.textures,
                     (int)dx_rtv_rc, ds.rtvs, (int)dx_srv_rc, ds.srvs, (int)dx_dsv_rc, ds.dsvs,
                     (int)dx_il_rc, ds.input_layouts, (int)dx_vs_rc, (int)dx_ps_rc, ds.shaders,
                     (int)dx_samp_rc, ds.samplers,
                     ds.get_buffers, ds.blend_states, ds.ds_states, ds.rast_states, ds.queries);
            log_line(logh, line);
        }

        /* ---- p105/p106/p107: fake TEB/TLS + Renderer + game swapchain bridge ---- */
        game_draw_fn = boot_slice_live ? fo4_pe_exec_rva(&boot_img, FO4_BOOT_DRAWTRISHAPE_RVA) : NULL;
        /* p106: compiled Renderer::Begin (this = game_renderer, swapChain = 0). */
        game_begin_fn = boot_slice_live ? fo4_pe_exec_rva(&boot_img, FO4_BOOT_RENDERER_BEGIN_RVA) : NULL;
        /* p107: compiled Renderer::CreateSwapChain + present (FUN_141d0b670). */
        game_create_swapchain_fn = boot_slice_live ? fo4_pe_exec_rva(&boot_img, FO4_BOOT_CREATESWAPCHAIN_RVA) : NULL;
        game_present_fn = boot_slice_live ? fo4_pe_exec_rva(&boot_img, FO4_BOOT_SWAPCHAIN_PRESENT_RVA) : NULL;
        /* p109: compiled Renderer::ClearColor / ClearDepthStencil. */
        game_clear_color_fn = boot_slice_live ? fo4_pe_exec_rva(&boot_img, FO4_BOOT_CLEAR_COLOR_RVA) : NULL;
        game_clear_depth_fn = boot_slice_live ? fo4_pe_exec_rva(&boot_img, FO4_BOOT_CLEAR_DEPTH_STENCIL_RVA) : NULL;
        if (boot_slice_live && game_draw_fn && game_begin_fn && game_create_swapchain_fn &&
            game_dx_dev && game_dx_sc && game_dx_ctx && game_vb && game_ib) {
            game_tls_block = (uint8_t*)calloc(1u, FO4_TLS_GAME_BLOCK_SIZE);
            game_rd = (uint8_t*)calloc(1u, 0x4000u);
            game_renderer = calloc(1u, 0x10000u);
            game_rc = calloc(1u, 0x99200u);
            if (game_tls_block && game_rd && game_renderer && game_rc) {
                /* Compiled code reads __declspec(thread) DAT_146a8cb18 (ID3D11DeviceContext*)
                 * and DAT_146a8cb20 (RenderContext*; fallback DAT_1461ddc68) at TLS_block +
                 * <placeholder offset in .data>. That offset shifts with every relink, so it is
                 * exported from the map into fo4_boot_iat_bind.h (p108b). */
                fo4_put_u64(game_tls_block, (size_t)FO4_BOOT_TLS_146A8CB18_OFF, (uint64_t)(uintptr_t)game_dx_ctx);
                fo4_put_u64(game_tls_block, (size_t)FO4_BOOT_TLS_146A8CB20_OFF, (uint64_t)(uintptr_t)game_rd);
                g_game_tls_array[0] = game_tls_block;
                memset(g_game_teb, 0, sizeof(g_game_teb));
                fo4_put_u64(g_game_teb, 0x58u, (uint64_t)(uintptr_t)g_game_tls_array);
                /* p108: compiled SetDirtyStates (FUN_141d16c00) real path. dirty=0x40 makes
                 * DrawTriShape's flush issue IASetPrimitiveTopology itself; useLayout stays 0
                 * (layout cache helpers FUN_141d15e90/FUN_141d1c580 are still trap stubs). */
                game_rd[0x1b9au] = 0u;
                fo4_put_u32(game_rd, 0x2218u, 4u);
                fo4_put_u64(game_rd, 0x21f0u, 0u);
                fo4_put_u32(game_rd, 0x1b70u, 0x40u);
                fo4_put_u32(game_rd, 0x2480u, 0xffffffffu);
                /* p106: Renderer object. Data starts at +0x10:
                 * shadowState(+0x10), resourceCreator(+0x18). */
                fo4_put_u64(game_renderer, 0x10u, (uint64_t)(uintptr_t)(game_rd + 0x1b70u));
                fo4_put_u64(game_renderer, 0x18u, (uint64_t)(uintptr_t)game_rc);
                /* p107: RendererData fields used by CreateSwapChain/Begin/Present. */
                fo4_put_u32(game_renderer, 0x50u, 1u); /* Data.presentInterval */
                fo4_put_u64(game_renderer, 0x58u, (uint64_t)(uintptr_t)game_dx_dev); /* Data.device */
                fo4_put_u64(game_renderer, 0x60u, (uint64_t)(uintptr_t)game_dx_ctx); /* Data.context */
                /* DAT_14609bf80 = &Renderer.Data (RendererData*); +8 = resourceCreator. */
                void** data_slot = (void**)fo4_pe_exec_rva(&boot_img, FO4_BOOT_DAT_14609BF80_RVA);
                if (data_slot) *data_slot = (uint8_t*)game_renderer + 0x10u;
                void** dev_slot = (void**)fo4_pe_exec_rva(&boot_img, FO4_BOOT_DAT_14609BF88_RVA);
                if (dev_slot) *dev_slot = game_dx_dev;
                void** win_slot = (void**)fo4_pe_exec_rva(&boot_img, FO4_BOOT_DAT_14609BF90_RVA);
                if (win_slot) *win_slot = (uint8_t*)game_renderer + 0x68u;
                void** ctx_slot = (void**)fo4_pe_exec_rva(&boot_img, FO4_BOOT_DAT_1461DDC60_RVA);
                if (ctx_slot) *ctx_slot = game_dx_ctx;
                void** ctx_state_slot = (void**)fo4_pe_exec_rva(&boot_img, FO4_BOOT_DAT_1461DDC68_RVA);
                if (ctx_state_slot) *ctx_state_slot = game_rd;
                /* p106: RendererData.PerFrameConstantBuffer (+0x1b38) -> valid shim CB so
                 * SetPerFrameConstants' Map returns a real pData instead of garbage. */
                if (game_perframe_cb) {
                    fo4_put_u64(game_rd, 0x1b38u, (uint64_t)(uintptr_t)game_perframe_cb);
                }
                /* p109: shadow-state clear values for compiled Renderer::ClearColor
                 * (state.ClearColor at game_rd+0x2450) and ClearDepthStencil
                 * (ClearStencil at +0x2470, iDepthStencilSlice at +0x1bc0).
                 * Renderer.Data.depthStencilTargets[0].dsView[0] at game_renderer+0x1d60. */
                {
                    const float clear_rgba[4] = { 0.05f, 0.09f, 0.16f, 1.0f };
                    memcpy(game_rd + 0x2450u, clear_rgba, sizeof(clear_rgba));
                    game_rd[0x2470u] = 0u;
                    fo4_put_u32(game_rd, 0x1bc0u, 0u);
                }
                if (game_dx_dsv) {
                    fo4_put_u64(game_renderer, 0x1d60u, (uint64_t)(uintptr_t)game_dx_dsv);
                }
                fo4_put_u64(g_game_vb_obj, 0u, (uint64_t)(uintptr_t)game_vb);
                fo4_put_u64(g_game_ib_obj, 0u, (uint64_t)(uintptr_t)game_ib);
                fo4_put_u32(g_game_vb_obj, 0x48u, 0u);
                fo4_put_u32(g_game_ib_obj, 0x48u, 0u);
                game_shape.uiVertexDesc = 0u;
                game_shape.pVB = g_game_vb_obj;
                game_shape.pIB = g_game_ib_obj;
                game_shape.uiRefCount = 1u;
                game_draw_ready = 1;
                /* p107: Renderer::CreateSwapChain(scData{hWnd=0}, bCreateRT=1) ->
                 * shim IDXGIFactory::CreateSwapChain + real CreateSwapChainRenderTarget. */
                uint64_t sc_data = 0u;
                fo4_call_msvc_x18((uint64_t)(uintptr_t)game_create_swapchain_fn,
                                  (uint64_t)(uintptr_t)g_game_teb,
                                  (uint64_t)(uintptr_t)game_renderer,
                                  (uint64_t)(uintptr_t)&sc_data, 1u, 0u);
                void* sc_ptr = NULL;
                memcpy(&sc_ptr, (uint8_t*)game_renderer + 0x80u, sizeof(sc_ptr));
                void* sc_rt = NULL; void* sc_srv = NULL; void* sc_uav = NULL;
                memcpy(&sc_rt, (uint8_t*)game_renderer + 0x98u, sizeof(sc_rt));
                memcpy(&sc_srv, (uint8_t*)game_renderer + 0xa0u, sizeof(sc_srv));
                memcpy(&sc_uav, (uint8_t*)game_renderer + 0xb0u, sizeof(sc_uav));
                int32_t sc_w = 0, sc_h = 0;
                memcpy(&sc_w, (uint8_t*)game_renderer + 0x78u, 4u);
                memcpy(&sc_h, (uint8_t*)game_renderer + 0x7cu, 4u);
                game_swapchain_ready = (sc_ptr != NULL && sc_rt != NULL) ? 1 : 0;
                {
                    fo4_dx11_stats sst;
                    memset(&sst, 0, sizeof(sst));
                    fo4_dx11_shim_get_stats_v2(&sst);
                    snprintf(line, sizeof(line),
                             "[RHI-GAME] setup ok fn=%p begin=%p sc_fn=%p present_fn=%p renderer=%p sc=%p rt=%p/%p/%p size=%dx%d ready=%d gb=%u rtv=%u srv=%u\n",
                             game_draw_fn, game_begin_fn, game_create_swapchain_fn, game_present_fn,
                             game_renderer, sc_ptr, sc_rt, sc_srv, sc_uav, sc_w, sc_h, game_swapchain_ready,
                             sst.get_buffers, sst.rtvs, sst.srvs);
                    log_line(logh, line);
                }
            } else {
                snprintf(line, sizeof(line),
                         "[RHI-GAME] alloc FAIL tls=%p rd=%p renderer=%p rc=%p\n",
                         (void*)game_tls_block, (void*)game_rd, (void*)game_renderer, (void*)game_rc);
                log_line(logh, line);
            }
        } else {
            snprintf(line, sizeof(line),
                     "[RHI-GAME] setup skip live=%d fn=%p begin=%p sc_fn=%p present_fn=%p dev=%p ctx=%p vb=%p ib=%p\n",
                     boot_slice_live, game_draw_fn, game_begin_fn, game_create_swapchain_fn,
                     game_present_fn, game_dx_dev, game_dx_ctx, game_vb, game_ib);
            log_line(logh, line);
        }
        draw_ready = (pack_rc == 0 && vs_found && ps_found && vs_rc == 0 && ps_rc == 0 &&
                      vbuf_rc == 0 && tex_rc == 0 && upload_rc == 0 && imgdesc_rc == 0 &&
                      sampdesc_rc == 0) ? 1 : 0;
        {
            char dline[512];
            snprintf(dline, sizeof(dline),
                     "[RHI-DRAW] pack_rc=%d count=%u vs{idx=%u,row=%ld,off=%u,stage=%u,sz=%llu,rc=%d} "
                     "ps{idx=%u,row=%ld,off=%u,stage=%u,sz=%llu,rc=%d} vbuf_rc=%d tex_rc=%d tex_bytes=%llu "
                     "upload_rc=%d imgdesc_rc=%d sampdesc_rc=%d ready=%d\n",
                     pack_rc, pack_count,
                     vs_idx, vs_row, FO4_DRAW_VS_FXP_OFFSET, FO4_SHADER_STAGE_VS,
                     (unsigned long long)vs_sz, vs_rc,
                     ps_idx, ps_row, FO4_DRAW_PS_FXP_OFFSET, FO4_SHADER_STAGE_PS,
                     (unsigned long long)ps_sz, ps_rc,
                     vbuf_rc, tex_rc, (unsigned long long)draw_tex.size,
                     upload_rc, imgdesc_rc, sampdesc_rc, draw_ready);
            log_line(logh, dline);
        }
    } else {
        snprintf(line, sizeof(line), "[RHI] init rc=%d\n", rhi_rc);
        log_line(logh, line);
    }
    (void)res_rc;

    if (rhi_rc == 0) {
        fo4_xinput_state xst;
        int first_draw_logged = 0;
        while (appletMainLoop()) {
            if (fo4_xinput_get_state(0u, &xst) == FO4_ERROR_SUCCESS) {
                fo4_menu_update(&menu_state, xst.Gamepad.wButtons, xst.Gamepad.sThumbLY);
                if (menu_state.want_exit) {
                    break;
                }
            } else {
                fo4_menu_update(&menu_state, 0u, 0);
            }
            if (draw_ready && menu_fb && menu_staging.cpu_ptr) {
                fo4_menu_render(menu_fb, FO4_MENU_W, FO4_MENU_H, &menu_state, &menu_data);
                (void)fo4_rhi_update_texture_rgba8(rhi, &draw_tex, &menu_staging, menu_fb, FO4_MENU_W * 4u);
            }
            if (fo4_rhi_begin_frame(rhi, cr, cg, cb, 1.0f) == 0) {
                if (game_begin_fn && game_renderer) {
                    if (!first_begin_logged) {
                        snprintf(line, sizeof(line), "[RHI-GAME] begin call fn=%p renderer=%p rc=%p\n",
                                 game_begin_fn, game_renderer, game_rc);
                        log_line(logh, line);
                    }
                    /* Compiled BSGraphics::Renderer::Begin: x0=this(Renderer*), w1=swapChain(0). */
                    fo4_call_msvc_x18((uint64_t)(uintptr_t)game_begin_fn,
                                      (uint64_t)(uintptr_t)g_game_teb,
                                      (uint64_t)(uintptr_t)game_renderer, 0u, 0u, 0u);
                    game_begin_frames++;
                    if (!first_begin_logged) {
                        snprintf(line, sizeof(line), "[RHI-GAME] begin ok=1 fn=%p\n", game_begin_fn);
                        log_line(logh, line);
                        first_begin_logged = 1;
                    }
                }
                /* p109: compiled Renderer::ClearColor + ClearDepthStencil(flags=3 DEPTH|STENCIL)
                 * over the real deko3d color + Z24S8 depth targets. */
                if (game_clear_color_fn && game_clear_depth_fn && game_swapchain_ready) {
                    fo4_call_msvc_x18((uint64_t)(uintptr_t)game_clear_color_fn,
                                      (uint64_t)(uintptr_t)g_game_teb,
                                      (uint64_t)(uintptr_t)game_renderer, 0u, 0u, 0u);
                    fo4_call_msvc_x18((uint64_t)(uintptr_t)game_clear_depth_fn,
                                      (uint64_t)(uintptr_t)g_game_teb,
                                      (uint64_t)(uintptr_t)game_renderer, 3u, 0u, 0u);
                    game_clear_frames++;
                    if (!first_clear_logged) {
                        snprintf(line, sizeof(line), "[RHI-GAME] p109 clear_color ok=1 clear_depth flags=3\n");
                        log_line(logh, line);
                        first_clear_logged = 1;
                    }
                }
                {
                    static int game_sh_path_logged = 0;
                    int game_shader_path = (game_shaders_ready && game_draw_ready && draw_ready &&
                                            game_ctx_vs_shader && game_ctx_ps_shader) ? 1 : 0;
                    if (game_shader_path && !game_sh_path_logged) {
                        snprintf(line, sizeof(line),
                                 "[RHI-GAME] shader path=game_shader+real_ctx_slots (synthetic p090 draw off)\n");
                        log_line(logh, line);
                        game_sh_path_logged = 1;
                    }
                    if (draw_ready) {
                        static const fo4_rhi_vertex_attrib draw_attribs[2] = {
                            { .location = 0u, .buffer_id = 0u, .offset = 0u,  .components = 4u },
                            { .location = 1u, .buffer_id = 0u, .offset = 16u, .components = 2u },
                        };
                        static const uint32_t draw_strides[1] = { 24u };
                        int desc_rc = fo4_rhi_bind_descriptor_sets(rhi, 1u, 1u);
                        int texslot_rc = fo4_rhi_bind_texture_slot(rhi, FO4_RHI_STAGE_FRAG, 0u, 0u, 0u);
                        int attrib_rc = fo4_rhi_bind_vertex_attribs(rhi, draw_attribs, 2u, draw_strides, 1u);
                        if (game_shader_path) {
                            /* p108: rebind game state through the real D3D11 context slots (Renderer::Begin
                             * calls ClearState every frame); compiled DrawTriShape then binds the game
                             * VB/IB via the shim and issues DrawIndexed. */
                            void* cbs[1] = { game_perframe_cb };
                            game_ctx_vs_cbs(game_dx_ctx, 0u, 1u, cbs);
                            game_ctx_vs_shader(game_dx_ctx, game_dx_vs, NULL, 0u);
                            game_ctx_ps_shader(game_dx_ctx, game_dx_ps, NULL, 0u);
                            if (game_ctx_il) game_ctx_il(game_dx_ctx, game_dx_il);
                            if (game_ctx_topo) game_ctx_topo(game_dx_ctx, 4u);
                            if (game_ctx_ps_srvs && game_dx_srv) game_ctx_ps_srvs(game_dx_ctx, 0u, 1u, &game_dx_srv);
                            if (game_ctx_ps_samps && game_dx_samp) game_ctx_ps_samps(game_dx_ctx, 0u, 1u, &game_dx_samp);
                            if (desc_rc != 0 || texslot_rc != 0 || attrib_rc != 0) {
                                draw_fail_frames++;
                            }
                        } else {
                            int vbind_rc = fo4_rhi_bind_vertex_buffer(rhi, &draw_vb, 0u, (uint32_t)sizeof(g_draw_quad));
                            int draw_rc = -99;
                            if (desc_rc == 0 && texslot_rc == 0 && attrib_rc == 0 && vbind_rc == 0) {
                                draw_rc = fo4_rhi_draw_shader_pair(rhi, &draw_vs, &draw_ps, 6u, 0u);
                            }
                            if (!first_draw_logged) {
                                char dline[512];
                                snprintf(dline, sizeof(dline),
                                         "[RHI-DRAW] frame bind_desc_rc=%d tex_slot_rc=%d attrib_rc=%d vbuf_bind_rc=%d draw_rc=%d\n",
                                         desc_rc, texslot_rc, attrib_rc, vbind_rc, draw_rc);
                                log_line(logh, dline);
                                first_draw_logged = 1;
                            }
                            if (draw_rc == 0) {
                                draw_ok_frames++;
                            } else {
                                draw_fail_frames++;
                            }
                        }
                    }
                }
                if (game_draw_ready && draw_ready) {
                    static const fo4_rhi_vertex_attrib game_attribs[2] = {
                        { .location = 0u, .buffer_id = 0u, .offset = 0u,  .components = 4u },
                        { .location = 1u, .buffer_id = 0u, .offset = 16u, .components = 2u },
                    };
                    static const uint32_t game_strides[1] = { 24u };
                    int ga_rc = fo4_rhi_bind_vertex_attribs(rhi, game_attribs, 2u, game_strides, 1u);
                    if (ga_rc == 0) {
                        /* Compiled BSGraphics::Renderer::DrawTriShape: x0=this(NULL),
                         * x1=TriShape*, w2=startIndex(0), w3=numTriangles(2), x4=NULL. */
                        fo4_call_msvc_x18((uint64_t)(uintptr_t)game_draw_fn,
                                          (uint64_t)(uintptr_t)g_game_teb,
                                          0u, (uint64_t)(uintptr_t)&game_shape, 0u, 2u);
                        game_draw_frames++;
                        if (!first_game_draw_logged) {
                            fo4_dx11_stats gs;
                            memset(&gs, 0, sizeof(gs));
                            fo4_dx11_shim_get_stats_v2(&gs);
                            snprintf(line, sizeof(line),
                                     "[RHI-GAME] frame0 drawtrishape_ok=1 draws_indexed=%u buffers=%u "
                                     "vs_sets=%u ps_sets=%u layout_sets=%u topo_sets=%u vs_cb=%u srv_sets=%u samp_sets=%u "
                                     "sh_matches=%u sh_misses=%u attached=%u\n",
                                     gs.draws_indexed, gs.buffers, gs.vs_sets, gs.ps_sets, gs.layout_sets,
                                     gs.topology_sets, gs.vs_cb_binds, gs.srv_sets, gs.sampler_sets,
                                     gs.shader_matches, gs.shader_misses, gs.shader_pack_attached);
                            log_line(logh, line);
                            first_game_draw_logged = 1;
                        }
                    } else {
                        game_draw_fail_frames++;
                    }
                }
                if (game_swapchain_ready && game_present_fn) {
                    uint8_t skip_present = 0u;
                    /* p107: compiled FUN_141d0b670 -> swapChain->Present (shim -> fo4_rhi_end_frame). */
                    fo4_call_msvc_x18((uint64_t)(uintptr_t)game_present_fn,
                                      (uint64_t)(uintptr_t)g_game_teb,
                                      (uint64_t)(uintptr_t)&skip_present, 0u, 0u, 0u);
                    game_present_frames++;
                    if (!first_present_logged) {
                        snprintf(line, sizeof(line), "[RHI-GAME] present ok=1 fn=%p\n", game_present_fn);
                        log_line(logh, line);
                        first_present_logged = 1;
                    }
                } else {
                    fo4_rhi_end_frame(rhi);
                }
            }
        }
        {
            char dline[512];
            fo4_rhi_stats dst;
            fo4_rhi_get_stats(rhi, &dst);
            snprintf(dline, sizeof(dline),
                     "[RHI-DRAW] frames_presented=%llu draw_ok_frames=%llu draw_fail_frames=%llu ready=%d "
                     "color_clears=%llu depth_clears=%llu depth_ready=%u\n",
                     (unsigned long long)dst.frames_presented,
                     (unsigned long long)draw_ok_frames,
                     (unsigned long long)draw_fail_frames,
                     draw_ready,
                     (unsigned long long)dst.color_clears,
                     (unsigned long long)dst.depth_clears,
                     dst.depth_target_ready);
            log_line(logh, dline);
        }
        {
            fo4_dx11_stats gs2;
            memset(&gs2, 0, sizeof(gs2));
            fo4_dx11_shim_get_stats_v2(&gs2);
            game_present_fail_frames = game_present_frames > (uint64_t)gs2.presents
                                       ? game_present_frames - (uint64_t)gs2.presents : 0u;
            snprintf(line, sizeof(line),
                     "[RHI-GAME] summary frames=%llu fail=%llu begin=%llu present=%llu present_fail=%llu presents=%u ready=%d swap=%d draws_indexed=%u maps=%u buffers=%u clears=%u dsv_clears=%u rt_sets=%u\n",
                     (unsigned long long)game_draw_frames,
                     (unsigned long long)game_draw_fail_frames,
                     (unsigned long long)game_begin_frames,
                     (unsigned long long)game_present_frames,
                     (unsigned long long)game_present_fail_frames,
                     gs2.presents, game_draw_ready, game_swapchain_ready,
                     gs2.draws_indexed, gs2.maps, gs2.buffers,
                     gs2.clears, gs2.dsv_clears, gs2.rt_sets);
            log_line(logh, line);
            fo4_rhi_stats rst;
            fo4_rhi_get_stats(rhi, &rst);
            snprintf(line, sizeof(line),
                     "[RHI-GAME] p109 clear_frames=%llu depth_ready=%u rhi_color_clears=%llu rhi_depth_clears=%llu\n",
                     (unsigned long long)game_clear_frames, rst.depth_target_ready,
                     (unsigned long long)rst.color_clears, (unsigned long long)rst.depth_clears);
            log_line(logh, line);
            snprintf(line, sizeof(line),
                     "[RHI-GAME] shaders ready=%d vs_sets=%u ps_sets=%u layout_sets=%u topo_sets=%u vs_cb=%u "
                     "srv_sets=%u samp_sets=%u sh_matches=%u sh_misses=%u attached=%u\n",
                     game_shaders_ready, gs2.vs_sets, gs2.ps_sets, gs2.layout_sets, gs2.topology_sets,
                     gs2.vs_cb_binds, gs2.srv_sets, gs2.sampler_sets,
                     gs2.shader_matches, gs2.shader_misses, gs2.shader_pack_attached);
            log_line(logh, line);
        }
        if (pack_rc == 0) {
            fo4_dx11_shim_set_shader_pack(NULL);
            fo4_shader_pack_free(&pack);
        }
        fo4_rhi_stats st;
        fo4_rhi_get_stats(rhi, &st);
        snprintf(line, sizeof(line), "[RHI] shutdown frames=%llu\n",
                 (unsigned long long)st.frames_presented);
        log_line(logh, line);
        fo4_rhi_shutdown(rhi);
    }

    free(game_tls_block);
    free(game_rd);
    free(game_renderer);
    free(game_rc);
    if (exec_rc == 0) {
        fo4_pe_exec_free(&boot_img);
    }
    free(menu_fb);
    if (pe_rc == 0) {
        fo4_pe_free(&pe);
    }
    if (tls_slot != FO4_TLS_OUT_OF_INDEXES) {
        fo4_tls_free(tls_slot);
    }
    fo4_cs_destroy(&cs);
    if (logh != FO4_INVALID_HANDLE) {
        fo4_close_handle(logh);
    }
    return 0;
}
