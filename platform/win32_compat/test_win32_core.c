#define _POSIX_C_SOURCE 200809L
#include "fo4_win32_core.h"

#include <pthread.h>
#include <stdio.h>
#include <stdint.h>

typedef struct shared_ctx {
    fo4_critical_section cs;
    fo4_srwlock srw;
    fo4_dword_t tls_slot;
    int counter;
    int tls_ok;
} shared_ctx;

static void* worker_fn(void* arg) {
    shared_ctx* ctx = (shared_ctx*)arg;
    uintptr_t tag = (uintptr_t)pthread_self() ^ 0x5A5A5A5AULL;
    if (!fo4_tls_set(ctx->tls_slot, (void*)tag)) {
        return NULL;
    }
    for (int i = 0; i < 1000; ++i) {
        fo4_cs_enter(&ctx->cs);
        fo4_cs_enter(&ctx->cs); /* recursive lock check */
        ctx->counter++;
        fo4_cs_leave(&ctx->cs);
        fo4_cs_leave(&ctx->cs);

        fo4_srw_lock_shared(&ctx->srw);
        fo4_srw_unlock_shared(&ctx->srw);
    }
    if ((uintptr_t)fo4_tls_get(ctx->tls_slot) == tag) {
        fo4_srw_lock_exclusive(&ctx->srw);
        ctx->tls_ok++;
        fo4_srw_unlock_exclusive(&ctx->srw);
    }
    return NULL;
}

int main(void) {
    fo4_i64_t f = 0, t0 = 0, t1 = 0;
    if (!fo4_qpf(&f) || f <= 0 || !fo4_qpc(&t0)) {
        fprintf(stderr, "FAIL: QPC/QPF\n");
        return 1;
    }
    fo4_sleep_ms(10);
    if (!fo4_qpc(&t1) || t1 <= t0) {
        fprintf(stderr, "FAIL: monotonic QPC\n");
        return 1;
    }

    fo4_set_last_error(42u);
    if (fo4_get_last_error() != 42u) {
        fprintf(stderr, "FAIL: GetLastError/SetLastError\n");
        return 1;
    }

    void* vm = fo4_virtual_alloc(NULL, 65536, 0x3000u, 0x04u);
    if (!vm || ((uintptr_t)vm & 4095u) != 0) {
        fprintf(stderr, "FAIL: VirtualAlloc alignment\n");
        return 1;
    }
    fo4_dword_t oldp = 0;
    if (!fo4_virtual_protect(vm, 65536, 0x04u, &oldp) || !fo4_virtual_free(vm, 0, 0x8000u)) {
        fprintf(stderr, "FAIL: VirtualProtect/VirtualFree\n");
        return 1;
    }

    shared_ctx ctx = { {0}, {0}, fo4_tls_alloc(), 0, 0 };
    if (ctx.tls_slot == FO4_TLS_OUT_OF_INDEXES || !fo4_cs_init_spin(&ctx.cs, 4000)) {
        fprintf(stderr, "FAIL: tls/cs init\n");
        return 1;
    }
    fo4_srw_init(&ctx.srw);

    pthread_t th[4];
    for (int i = 0; i < 4; ++i) {
        pthread_create(&th[i], NULL, worker_fn, &ctx);
    }
    for (int i = 0; i < 4; ++i) {
        pthread_join(th[i], NULL);
    }

    int ok = (ctx.counter == 4000 && ctx.tls_ok == 4);
    fo4_srw_destroy(&ctx.srw);
    fo4_cs_destroy(&ctx.cs);
    fo4_tls_free(ctx.tls_slot);

    if (!ok) {
        fprintf(stderr, "FAIL: counter=%d (expected 4000) tls_ok=%d (expected 4)\n", ctx.counter, ctx.tls_ok);
        return 1;
    }
    printf("ALL WIN32 CORE CHECKS PASS (counter=4000, tls_ok=4/4, qpc_delta=%lld, ram_mb=%llu)\n",
           (long long)(t1 - t0),
           (unsigned long long)(fo4_get_total_ram_bytes() / (1024ULL * 1024ULL)));
    return 0;
}
