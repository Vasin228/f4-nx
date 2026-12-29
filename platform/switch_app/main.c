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
#include <string.h>
#include <switch.h>

#include "../crt_compat/fo4_crt_bridge.h"
#include "../pe_loader/fo4_pe_loader.h"
#include "../rhi_deko3d/fo4_rhi.h"
#include "../win32_compat/fo4_input_time.h"
#include "../win32_compat/fo4_win32_core.h"
#include "../win32_compat/fo4_win32_io.h"

extern const size_t fo4_dat_binding_count;
extern size_t fo4_dat_check_all(const fo4_pe_image* pe, size_t* out_missing);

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

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;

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
    } else if (pe_rc == -2) {
        log_line(logh, "[PE] Fallout4.exe not found on SD card (amber status)\n");
    } else {
        cr = 0.35f; cg = 0.04f; cb = 0.04f; /* red: PE parse/load error */
        snprintf(line, sizeof(line), "[PE] FAIL rc=%d path=%s\n", pe_rc, found_path ? found_path : "(none)");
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
    } else {
        snprintf(line, sizeof(line), "[RHI] init rc=%d\n", rhi_rc);
        log_line(logh, line);
    }
    (void)res_rc;

    if (rhi_rc == 0) {
        fo4_xinput_state xst;
        while (appletMainLoop()) {
            if (fo4_xinput_get_state(0u, &xst) == FO4_ERROR_SUCCESS &&
                (xst.Gamepad.wButtons & FO4_XINPUT_GAMEPAD_START)) {
                break;
            }
            if (fo4_rhi_begin_frame(rhi, cr, cg, cb, 1.0f) == 0) {
                fo4_rhi_end_frame(rhi);
            }
        }
        fo4_rhi_stats st;
        fo4_rhi_get_stats(rhi, &st);
        snprintf(line, sizeof(line), "[RHI] shutdown frames=%llu\n",
                 (unsigned long long)st.frames_presented);
        log_line(logh, line);
        fo4_rhi_shutdown(rhi);
    }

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
