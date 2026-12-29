#pragma once
/*
 * Minimal f4rhi (D3D11 -> deko3d) backend backbone for fo4-nx (P3).
 *
 * Explicit memory-budgeted pools (staging + GPU local) designed for the
 * Nintendo Switch ~3.2 GiB shared RAM/VRAM pool. Compiles cleanly against
 * pinned deko3d headers on Switch and offers a pure-CPU accounting API on host.
 */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FO4_RHI_MAX_SWAP_IMAGES 2u
#define FO4_RHI_DEFAULT_W       1280u
#define FO4_RHI_DEFAULT_H       720u
#define FO4_RHI_CMD_MEM_BYTES   (4u * 1024u * 1024u)
#define FO4_RHI_GPU_POOL_BYTES  (256u * 1024u * 1024u)

typedef struct fo4_rhi_config {
    uint32_t width;
    uint32_t height;
    uint32_t cmd_mem_bytes;
    uint32_t gpu_pool_bytes;
    uint32_t swap_interval;
} fo4_rhi_config;

typedef struct fo4_rhi_stats {
    uint64_t frames_presented;
    uint64_t gpu_pool_capacity;
    uint64_t gpu_pool_used;
    uint64_t cmd_pool_capacity;
} fo4_rhi_stats;

typedef struct fo4_rhi_context fo4_rhi_context;

/* Initialize deko3d device, queue, command/GPU pools, and swapchain. Returns 0 on success. */
int  fo4_rhi_init(const fo4_rhi_config* cfg, fo4_rhi_context** out_ctx);

/* Acquire next swapchain slot, begin command recording, and bind/clear main color target. */
int  fo4_rhi_begin_frame(fo4_rhi_context* ctx, float r, float g, float b, float a);

/* End command recording, submit to queue, and present the acquired swapchain slot. */
int  fo4_rhi_end_frame(fo4_rhi_context* ctx);

/* Query live VRAM/command pool usage and presented frame count. */
void fo4_rhi_get_stats(const fo4_rhi_context* ctx, fo4_rhi_stats* out_stats);

/* Wait for GPU idle and cleanly release all deko3d resources. */
void fo4_rhi_shutdown(fo4_rhi_context* ctx);

#ifdef __cplusplus
}
#endif
