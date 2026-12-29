/*
 * fo4_nx_bringup.nro — Nintendo Switch hardware bringup shell (p007).
 *
 * Links libnx + libdeko3d + fo4_pe_loader + fo4_win32_core + fo4_win32_io + fo4_rhi.
 * On launch (Title Override / hold R):
 *   1. Verifies Win32 core timers/TLS/CS and creates bringup log.
 *   2. Attempts to load live data sections (.rdata/.data/.tls) and verify DIR64
 *      relocations from the user's own Fallout4.exe (1.10.163.0) on SD card.
 *   3. Presents live deko3d frames:
 *        - Deep green:  Fallout4.exe loaded & DIR64 relocs verified.
 *        - Deep amber:  Fallout4.exe not found on SD (expected before staging).
 *        - Deep red:    PE load error (see bringup.log).
 *   4. Press '+' to exit cleanly back to hbmenu.
 */
#include <stdio.h>
#include <string.h>
#include <switch.h>

#include "../pe_loader/fo4_pe_loader.h"
#include "../rhi_deko3d/fo4_rhi.h"
#include "../win32_compat/fo4_win32_core.h"
#include "../win32_compat/fo4_win32_io.h"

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

    PadState pad;
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);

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

    fo4_handle_t logh = fo4_create_file(
        "sdmc:/switch/fo4-nx/bringup.log",
        FO4_GENERIC_WRITE,
        FO4_CREATE_ALWAYS);

    char line[256];
    snprintf(line, sizeof(line),
             "[fo4-nx p007-switch-nro-bringup] qpf=%lld ram_mb=%llu cores=%u tls_ok=%d\n",
             (long long)qpf,
             (unsigned long long)(fo4_get_total_ram_bytes() / (1024ULL * 1024ULL)),
             fo4_get_processor_count(),
             (tls_slot != FO4_TLS_OUT_OF_INDEXES && (uintptr_t)fo4_tls_get(tls_slot) == 0xF04F04u) ? 1 : 0);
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
        snprintf(line, sizeof(line),
                 "[PE] OK path=%s mapped=%.2f MiB dir64=%u data_rebased=%u code_patched=%u unresolved=%u\n",
                 found_path,
                 pe.stats.total_mapped_bytes / 1048576.0,
                 pe.stats.relocs_total_dir64,
                 pe.stats.relocs_data_rebased,
                 pe.stats.relocs_code_patched,
                 pe.stats.relocs_code_unresolved);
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
        .gpu_pool_bytes = 64u * 1024u * 1024u, /* lightweight bringup pool */
        .swap_interval = 2u,
    };
    int rhi_rc = fo4_rhi_init(&rcfg, &rhi);
    snprintf(line, sizeof(line), "[RHI] init rc=%d\n", rhi_rc);
    log_line(logh, line);

    if (rhi_rc == 0) {
        while (appletMainLoop()) {
            padUpdate(&pad);
            if (padGetButtonsDown(&pad) & HidNpadButton_Plus) {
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
