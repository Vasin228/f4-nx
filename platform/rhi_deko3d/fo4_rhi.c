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
    uint64_t gpu_pool_cursor;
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

static int fo4_rhi_pool_alloc(fo4_rhi_context* ctx, uint64_t size, uint64_t align, uint64_t* out_offset) {
    if (!ctx || !out_offset || size == 0u || align == 0u) {
        return -1;
    }
    uint64_t aligned = (ctx->gpu_pool_cursor + (align - 1u)) & ~(align - 1u);
    if (aligned > ctx->cfg.gpu_pool_bytes || size > (uint64_t)ctx->cfg.gpu_pool_bytes - aligned) {
        return -2;
    }
    *out_offset = aligned;
    ctx->gpu_pool_cursor = aligned + size;
    ctx->stats.gpu_pool_used = ctx->gpu_pool_cursor;
    return 0;
}

int fo4_rhi_create_buffer(fo4_rhi_context* ctx, uint64_t size, const void* init_data, fo4_rhi_buffer* out_buf) {
    if (!ctx || !out_buf || size == 0u) {
        return -1;
    }
    memset(out_buf, 0, sizeof(*out_buf));
    uint64_t off = 0u;
    if (fo4_rhi_pool_alloc(ctx, size, 256u, &off) != 0) {
        return -2;
    }
    out_buf->pool_offset = off;
    out_buf->size = size;
#if defined(__SWITCH__)
    uint8_t* base_cpu = (uint8_t*)dkMemBlockGetCpuAddr(ctx->gpu_mem);
    uint64_t base_gpu = (uint64_t)dkMemBlockGetGpuAddr(ctx->gpu_mem);
    out_buf->cpu_ptr = base_cpu + off;
    out_buf->gpu_addr = base_gpu + off;
    if (init_data != NULL) {
        memcpy(out_buf->cpu_ptr, init_data, (size_t)size);
    }
#else
    (void)init_data;
#endif
    return 0;
}

int fo4_rhi_create_shader_dksh(fo4_rhi_context* ctx, fo4_rhi_shader_stage stage, const void* dksh_bytes, uint64_t size, fo4_rhi_shader* out_shader) {
    if (!ctx || !out_shader || !dksh_bytes || size == 0u) {
        return -1;
    }
    memset(out_shader, 0, sizeof(*out_shader));
    uint64_t off = 0u;
    if (fo4_rhi_pool_alloc(ctx, size, 256u, &off) != 0) {
        return -2;
    }
    out_shader->stage = stage;
    out_shader->pool_offset = off;
    out_shader->size = size;
#if defined(__SWITCH__)
    uint8_t* dst = (uint8_t*)dkMemBlockGetCpuAddr(ctx->gpu_mem) + off;
    memcpy(dst, dksh_bytes, (size_t)size);
    DkShaderMaker maker;
    dkShaderMakerDefaults(&maker, ctx->gpu_mem, (uint32_t)off);
    DkShader* sh = (DkShader*)out_shader->dk_handle;
    _Static_assert(sizeof(DkShader) <= sizeof(out_shader->dk_handle), "dk_handle too small for DkShader");
    dkShaderInitialize(sh, &maker);
#endif
    return 0;
}

#if defined(__SWITCH__)
static DkImageFormat fo4_rhi_to_dk_fmt(fo4_rhi_tex_format fmt) {
    switch (fmt) {
        case FO4_RHI_FMT_BC1_UNORM: return DkImageFormat_RGBA_BC1;
        case FO4_RHI_FMT_BC3_UNORM: return DkImageFormat_RGBA_BC3;
        case FO4_RHI_FMT_BC4_UNORM: return DkImageFormat_R_BC4_Unorm;
        case FO4_RHI_FMT_BC5_UNORM: return DkImageFormat_RG_BC5_Unorm;
        case FO4_RHI_FMT_BC7_UNORM: return DkImageFormat_RGBA_BC7_Unorm;
        case FO4_RHI_FMT_RGBA8_UNORM:
        default:                    return DkImageFormat_RGBA8_Unorm;
    }
}
#endif

int fo4_rhi_create_texture_2d(fo4_rhi_context* ctx, uint32_t width, uint32_t height, uint32_t mip_levels, fo4_rhi_tex_format fmt, fo4_rhi_texture* out_tex) {
    if (!ctx || !out_tex || width == 0u || height == 0u) {
        return -1;
    }
    memset(out_tex, 0, sizeof(*out_tex));
    out_tex->width = width;
    out_tex->height = height;
    out_tex->mip_levels = mip_levels ? mip_levels : 1u;
    out_tex->format = fmt;
#if defined(__SWITCH__)
    DkImageLayoutMaker lm;
    dkImageLayoutMakerDefaults(&lm, ctx->device);
    lm.type = DkImageType_2D;
    lm.format = fo4_rhi_to_dk_fmt(fmt);
    lm.dimensions[0] = width;
    lm.dimensions[1] = height;
    lm.mipLevels = out_tex->mip_levels;
    DkImageLayout layout;
    dkImageLayoutInitialize(&layout, &lm);
    uint64_t sz = dkImageLayoutGetSize(&layout);
    uint32_t al = dkImageLayoutGetAlignment(&layout);
    uint64_t off = 0u;
    if (fo4_rhi_pool_alloc(ctx, sz, al ? al : 256u, &off) != 0) {
        return -2;
    }
    out_tex->pool_offset = off;
    out_tex->size = sz;
    _Static_assert(sizeof(DkImage) <= sizeof(out_tex->dk_image), "dk_image too small for DkImage");
    dkImageInitialize((DkImage*)out_tex->dk_image, &layout, ctx->gpu_mem, (uint32_t)off);
#else
    uint64_t est = (uint64_t)width * (uint64_t)height * (fmt == FO4_RHI_FMT_RGBA8_UNORM ? 4u : 1u);
    uint64_t off = 0u;
    if (fo4_rhi_pool_alloc(ctx, est ? est : 256u, 256u, &off) != 0) {
        return -2;
    }
    out_tex->pool_offset = off;
    out_tex->size = est;
#endif
    return 0;
}

int fo4_rhi_bind_constant_buffer(fo4_rhi_context* ctx, fo4_rhi_shader_stage stage, uint32_t slot, const fo4_rhi_buffer* cb) {
    if (!ctx || !ctx->frame_open || !cb) {
        return -1;
    }
#if defined(__SWITCH__)
    DkStage dk_stage = (stage == FO4_RHI_STAGE_FRAG) ? DkStage_Fragment
                     : (stage == FO4_RHI_STAGE_COMP) ? DkStage_Compute
                     : DkStage_Vertex;
    dkCmdBufBindUniformBuffer(ctx->cmd_buf, dk_stage, slot, cb->gpu_addr, (uint32_t)cb->size);
#else
    (void)stage; (void)slot;
#endif
    return 0;
}

int fo4_rhi_bind_shaders(fo4_rhi_context* ctx, const fo4_rhi_shader* vs, const fo4_rhi_shader* ps) {
    if (!ctx || !ctx->frame_open) {
        return -1;
    }
#if defined(__SWITCH__)
    const DkShader* shaders[2];
    uint32_t count = 0u;
    uint32_t mask = 0u;
    if (vs) { shaders[count++] = (const DkShader*)vs->dk_handle; mask |= DkStageFlag_Vertex; }
    if (ps) { shaders[count++] = (const DkShader*)ps->dk_handle; mask |= DkStageFlag_Fragment; }
    if (count > 0u) {
        dkCmdBufBindShaders(ctx->cmd_buf, mask, shaders, count);
    }
#else
    (void)vs; (void)ps;
#endif
    return 0;
}

int fo4_rhi_bind_vertex_buffer(fo4_rhi_context* ctx, const fo4_rhi_buffer* vb, uint32_t offset, uint32_t size) {
    if (!ctx || !ctx->frame_open || !vb) {
        return -1;
    }
#if defined(__SWITCH__)
    DkBufExtents ext = { vb->gpu_addr + offset, size ? size : (uint32_t)(vb->size - offset) };
    dkCmdBufBindVtxBuffers(ctx->cmd_buf, 0u, &ext, 1u);
#else
    (void)offset; (void)size;
#endif
    return 0;
}

int fo4_rhi_draw(fo4_rhi_context* ctx, uint32_t vertex_count, uint32_t first_vertex) {
    if (!ctx || !ctx->frame_open || vertex_count == 0u) {
        return -1;
    }
#if defined(__SWITCH__)
    dkCmdBufDraw(ctx->cmd_buf, DkPrimitive_Triangles, vertex_count, 1u, first_vertex, 0u);
#else
    (void)first_vertex;
#endif
    return 0;
}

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
    mb_maker.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image | DkMemBlockFlags_Code;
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
