#include "fo4_rhi.h"

#include <stdlib.h>
#include <string.h>

#if defined(__SWITCH__)
#include <deko3d.h>
#include <switch.h>
#endif

struct fo4_rhi_context {
    fo4_rhi_config cfg;
    fo4_rhi_stats stats;
    int frame_open;
#if defined(__SWITCH__)
    DkDevice device;
    DkQueue queue;
    DkMemBlock cmd_mem;
    DkMemBlock gpu_mem;
    DkCmdBuf cmd_buf;
    DkImage fb_images[FO4_RHI_MAX_SWAP_IMAGES];
    DkMemBlock fb_mem[FO4_RHI_MAX_SWAP_IMAGES];
    DkSwapchain swapchain;
    int active_slot;
#endif
};

int fo4_rhi_init(const fo4_rhi_config* cfg, fo4_rhi_context** out_ctx) {
    if (!out_ctx) {
        return -1;
    }
    *out_ctx = NULL;

    fo4_rhi_context* ctx = (fo4_rhi_context*)calloc(1, sizeof(*ctx));
    if (!ctx) {
        return -2;
    }
    ctx->cfg.width = (cfg && cfg->width) ? cfg->width : FO4_RHI_DEFAULT_W;
    ctx->cfg.height = (cfg && cfg->height) ? cfg->height : FO4_RHI_DEFAULT_H;
    ctx->cfg.cmd_mem_bytes = (cfg && cfg->cmd_mem_bytes) ? cfg->cmd_mem_bytes : FO4_RHI_CMD_MEM_BYTES;
    ctx->cfg.gpu_pool_bytes = (cfg && cfg->gpu_pool_bytes) ? cfg->gpu_pool_bytes : FO4_RHI_GPU_POOL_BYTES;
    ctx->cfg.swap_interval = (cfg && cfg->swap_interval) ? cfg->swap_interval : 2u;

    ctx->stats.cmd_pool_capacity = ctx->cfg.cmd_mem_bytes;
    ctx->stats.gpu_pool_capacity = ctx->cfg.gpu_pool_bytes;

#if defined(__SWITCH__)
    DkDeviceMaker dev_maker;
    dkDeviceMakerDefaults(&dev_maker);
    ctx->device = dkDeviceCreate(&dev_maker);
    if (!ctx->device) {
        fo4_rhi_shutdown(ctx);
        return -3;
    }

    DkQueueMaker q_maker;
    dkQueueMakerDefaults(&q_maker, ctx->device);
    q_maker.flags = DkQueueFlags_Graphics;
    ctx->queue = dkQueueCreate(&q_maker);
    if (!ctx->queue) {
        fo4_rhi_shutdown(ctx);
        return -4;
    }

    DkMemBlockMaker mb_maker;
    dkMemBlockMakerDefaults(&mb_maker, ctx->device, ctx->cfg.cmd_mem_bytes);
    mb_maker.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
    ctx->cmd_mem = dkMemBlockCreate(&mb_maker);
    if (!ctx->cmd_mem) {
        fo4_rhi_shutdown(ctx);
        return -5;
    }

    dkMemBlockMakerDefaults(&mb_maker, ctx->device, ctx->cfg.gpu_pool_bytes);
    mb_maker.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image;
    ctx->gpu_mem = dkMemBlockCreate(&mb_maker);
    if (!ctx->gpu_mem) {
        fo4_rhi_shutdown(ctx);
        return -6;
    }

    DkCmdBufMaker cb_maker;
    dkCmdBufMakerDefaults(&cb_maker, ctx->device);
    ctx->cmd_buf = dkCmdBufCreate(&cb_maker);
    if (!ctx->cmd_buf) {
        fo4_rhi_shutdown(ctx);
        return -7;
    }
    dkCmdBufAddMemory(ctx->cmd_buf, ctx->cmd_mem, 0, ctx->cfg.cmd_mem_bytes);

    DkImageLayoutMaker lm;
    dkImageLayoutMakerDefaults(&lm, ctx->device);
    lm.flags = DkImageFlags_UsageRender | DkImageFlags_UsagePresent | DkImageFlags_HwCompression;
    lm.format = DkImageFormat_RGBA8_Unorm;
    lm.dimensions[0] = ctx->cfg.width;
    lm.dimensions[1] = ctx->cfg.height;
    DkImageLayout layout;
    dkImageLayoutInitialize(&layout, &lm);
    uint64_t fb_size = dkImageLayoutGetSize(&layout);
    uint32_t fb_align = dkImageLayoutGetAlignment(&layout);
    uint64_t aligned_fb = (fb_size + fb_align - 1u) & ~(uint64_t)(fb_align - 1u);

    const DkImage* fb_ptrs[FO4_RHI_MAX_SWAP_IMAGES];
    for (uint32_t i = 0; i < FO4_RHI_MAX_SWAP_IMAGES; ++i) {
        dkMemBlockMakerDefaults(&mb_maker, ctx->device, (uint32_t)aligned_fb);
        mb_maker.flags = DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image;
        ctx->fb_mem[i] = dkMemBlockCreate(&mb_maker);
        if (!ctx->fb_mem[i]) {
            fo4_rhi_shutdown(ctx);
            return -8;
        }
        dkImageInitialize(&ctx->fb_images[i], &layout, ctx->fb_mem[i], 0);
        fb_ptrs[i] = &ctx->fb_images[i];
    }

    DkSwapchainMaker sc_maker;
    dkSwapchainMakerDefaults(&sc_maker, ctx->device, nwindowGetDefault(), fb_ptrs, FO4_RHI_MAX_SWAP_IMAGES);
    ctx->swapchain = dkSwapchainCreate(&sc_maker);
    if (!ctx->swapchain) {
        fo4_rhi_shutdown(ctx);
        return -9;
    }
    dkSwapchainSetSwapInterval(ctx->swapchain, ctx->cfg.swap_interval);
    ctx->active_slot = -1;
#endif

    *out_ctx = ctx;
    return 0;
}

int fo4_rhi_begin_frame(fo4_rhi_context* ctx, float r, float g, float b, float a) {
    if (!ctx || ctx->frame_open) {
        return -1;
    }
#if defined(__SWITCH__)
    ctx->active_slot = dkQueueAcquireImage(ctx->queue, ctx->swapchain);
    if (ctx->active_slot < 0) {
        return -2;
    }
    dkCmdBufClear(ctx->cmd_buf);
    dkCmdBufAddMemory(ctx->cmd_buf, ctx->cmd_mem, 0, ctx->cfg.cmd_mem_bytes);

    DkImageView color_view;
    dkImageViewDefaults(&color_view, &ctx->fb_images[ctx->active_slot]);
    const DkImageView* color_views[1] = { &color_view };
    dkCmdBufBindRenderTargets(ctx->cmd_buf, color_views, 1, NULL);

    float clear_rgba[4] = { r, g, b, a };
    dkCmdBufClearColor(ctx->cmd_buf, 0, DkColorMask_RGBA, clear_rgba);
#else
    (void)r; (void)g; (void)b; (void)a;
#endif
    ctx->frame_open = 1;
    return 0;
}

int fo4_rhi_end_frame(fo4_rhi_context* ctx) {
    if (!ctx || !ctx->frame_open) {
        return -1;
    }
#if defined(__SWITCH__)
    DkCmdList list = dkCmdBufFinishList(ctx->cmd_buf);
    dkQueueSubmitCommands(ctx->queue, list);
    dkQueuePresentImage(ctx->queue, ctx->swapchain, ctx->active_slot);
    ctx->active_slot = -1;
#endif
    ctx->frame_open = 0;
    ctx->stats.frames_presented++;
    return 0;
}

void fo4_rhi_get_stats(const fo4_rhi_context* ctx, fo4_rhi_stats* out_stats) {
    if (!out_stats) {
        return;
    }
    if (!ctx) {
        memset(out_stats, 0, sizeof(*out_stats));
        return;
    }
    *out_stats = ctx->stats;
}

void fo4_rhi_shutdown(fo4_rhi_context* ctx) {
    if (!ctx) {
        return;
    }
#if defined(__SWITCH__)
    if (ctx->queue) {
        dkQueueWaitIdle(ctx->queue);
    }
    if (ctx->swapchain) {
        dkSwapchainDestroy(ctx->swapchain);
    }
    for (uint32_t i = 0; i < FO4_RHI_MAX_SWAP_IMAGES; ++i) {
        if (ctx->fb_mem[i]) {
            dkMemBlockDestroy(ctx->fb_mem[i]);
        }
    }
    if (ctx->cmd_buf) {
        dkCmdBufDestroy(ctx->cmd_buf);
    }
    if (ctx->gpu_mem) {
        dkMemBlockDestroy(ctx->gpu_mem);
    }
    if (ctx->cmd_mem) {
        dkMemBlockDestroy(ctx->cmd_mem);
    }
    if (ctx->queue) {
        dkQueueDestroy(ctx->queue);
    }
    if (ctx->device) {
        dkDeviceDestroy(ctx->device);
    }
#endif
    free(ctx);
}
