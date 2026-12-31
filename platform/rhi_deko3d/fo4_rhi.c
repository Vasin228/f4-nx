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
    uint32_t image_desc_valid_mask;
    uint32_t sampler_desc_valid_mask;
#if defined(__SWITCH__)
    DkDevice device;
    DkQueue queue;
    DkMemBlock cmd_mem;
    DkMemBlock gpu_mem;
    DkMemBlock desc_mem;
    DkGpuAddr desc_gpu_addr;
    uint32_t sampler_desc_offset;
    DkImageDescriptor image_descs[FO4_RHI_MAX_IMAGE_DESCRIPTORS];
    DkSamplerDescriptor sampler_descs[FO4_RHI_MAX_SAMPLER_DESCRIPTORS];
    DkCmdBuf cmd_buf;
    DkImage fb_images[FO4_RHI_MAX_SWAP_IMAGES];
    DkMemBlock fb_mem[FO4_RHI_MAX_SWAP_IMAGES];
    DkImage depth_image;
    DkMemBlock depth_mem;
    int depth_ready;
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

static uint32_t fo4_rhi_to_dk_usage(uint32_t usage) {
    uint32_t flags = 0u;
    /* deko3d has no dedicated sampled-texture bit; the 2D engine bit makes
     * the image a legal destination for upload/copy operations. */
    if ((usage & FO4_RHI_TEX_USAGE_SAMPLED) != 0u) {
        flags |= DkImageFlags_Usage2DEngine;
    }
    if ((usage & FO4_RHI_TEX_USAGE_RENDER) != 0u) {
        flags |= DkImageFlags_UsageRender;
    }
    if ((usage & FO4_RHI_TEX_USAGE_LOAD_STORE) != 0u) {
        flags |= DkImageFlags_UsageLoadStore;
    }
    return flags;
}

static DkStage fo4_rhi_to_dk_stage(fo4_rhi_shader_stage stage) {
    return (stage == FO4_RHI_STAGE_FRAG) ? DkStage_Fragment
         : (stage == FO4_RHI_STAGE_COMP) ? DkStage_Compute
         : DkStage_Vertex;
}

static DkWrapMode fo4_rhi_to_dk_wrap(fo4_rhi_wrap_mode wrap) {
    switch (wrap) {
        case FO4_RHI_WRAP_MIRROR: return DkWrapMode_MirroredRepeat;
        case FO4_RHI_WRAP_CLAMP:  return DkWrapMode_ClampToEdge;
        case FO4_RHI_WRAP_BORDER: return DkWrapMode_ClampToBorder;
        case FO4_RHI_WRAP_REPEAT:
        default:                 return DkWrapMode_Repeat;
    }
}
#endif

int fo4_rhi_create_texture_2d_ex(fo4_rhi_context* ctx, uint32_t width, uint32_t height, uint32_t mip_levels, fo4_rhi_tex_format fmt, uint32_t usage_flags, fo4_rhi_texture* out_tex) {
    if (!ctx || !out_tex || width == 0u || height == 0u) {
        return -1;
    }
    memset(out_tex, 0, sizeof(*out_tex));
    out_tex->width = width;
    out_tex->height = height;
    out_tex->mip_levels = mip_levels ? mip_levels : 1u;
    out_tex->format = fmt;
    out_tex->usage_flags = usage_flags ? usage_flags : FO4_RHI_TEX_USAGE_DEFAULT;
#if defined(__SWITCH__)
    DkImageLayoutMaker lm;
    dkImageLayoutMakerDefaults(&lm, ctx->device);
    lm.type = DkImageType_2D;
    lm.flags = fo4_rhi_to_dk_usage(out_tex->usage_flags);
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

int fo4_rhi_create_texture_2d(fo4_rhi_context* ctx, uint32_t width, uint32_t height, uint32_t mip_levels, fo4_rhi_tex_format fmt, fo4_rhi_texture* out_tex) {
    return fo4_rhi_create_texture_2d_ex(ctx, width, height, mip_levels, fmt, FO4_RHI_TEX_USAGE_DEFAULT, out_tex);
}

int fo4_rhi_upload_texture_rgba8(fo4_rhi_context* ctx, fo4_rhi_texture* tex, const void* pixels, uint32_t row_pitch_bytes) {
    if (!ctx || !tex || !pixels || tex->width == 0u || tex->height == 0u || tex->format != FO4_RHI_FMT_RGBA8_UNORM) {
        return -1;
    }
    const uint32_t min_pitch = tex->width * 4u;
    if (row_pitch_bytes == 0u) {
        row_pitch_bytes = min_pitch;
    }
    if (row_pitch_bytes < min_pitch) {
        return -2;
    }
    if ((tex->usage_flags & FO4_RHI_TEX_USAGE_SAMPLED) == 0u) {
        return -3;
    }
#if defined(__SWITCH__)
    const uint64_t total = (uint64_t)row_pitch_bytes * (uint64_t)tex->height;
    fo4_rhi_buffer staging;
    if (fo4_rhi_create_buffer(ctx, total, NULL, &staging) != 0) {
        return -4;
    }
    if (row_pitch_bytes == min_pitch) {
        memcpy(staging.cpu_ptr, pixels, (size_t)total);
    } else {
        const uint8_t* src = (const uint8_t*)pixels;
        uint8_t* dst = (uint8_t*)staging.cpu_ptr;
        for (uint32_t y = 0u; y < tex->height; ++y) {
            memcpy(dst + (size_t)y * row_pitch_bytes, src + (size_t)y * row_pitch_bytes, min_pitch);
        }
    }
    DkImageView view;
    dkImageViewDefaults(&view, (const DkImage*)tex->dk_image);
    DkCopyBuf copy_src = { staging.gpu_addr, 0u, 0u };
    DkImageRect copy_dst = { 0u, 0u, 0u, tex->width, tex->height, 1u };
    const int own_list = !ctx->frame_open;
    if (own_list) {
        dkCmdBufClear(ctx->cmd_buf);
        dkCmdBufAddMemory(ctx->cmd_buf, ctx->cmd_mem, 0, ctx->cfg.cmd_mem_bytes);
    }
    dkCmdBufCopyBufferToImage(ctx->cmd_buf, &copy_src, &view, &copy_dst, 0u);
    dkCmdBufBarrier(ctx->cmd_buf, DkBarrier_Full, DkInvalidateFlags_Image);
    if (own_list) {
        DkCmdList list = dkCmdBufFinishList(ctx->cmd_buf);
        dkQueueSubmitCommands(ctx->queue, list);
        dkQueueFlush(ctx->queue);
        dkQueueWaitIdle(ctx->queue);
        dkCmdBufClear(ctx->cmd_buf);
        dkCmdBufAddMemory(ctx->cmd_buf, ctx->cmd_mem, 0, ctx->cfg.cmd_mem_bytes);
    }
#else
    (void)row_pitch_bytes;
#endif
    return 0;
}

int fo4_rhi_update_texture_rgba8(fo4_rhi_context* ctx, const fo4_rhi_texture* tex, const fo4_rhi_buffer* staging, const void* pixels, uint32_t row_pitch_bytes) {
    if (!ctx || !tex || !staging || !pixels || tex->width == 0u || tex->height == 0u ||
        tex->format != FO4_RHI_FMT_RGBA8_UNORM) {
        return -1;
    }
    const uint32_t min_pitch = tex->width * 4u;
    if (row_pitch_bytes == 0u) row_pitch_bytes = min_pitch;
    if (row_pitch_bytes < min_pitch) return -2;
    if ((tex->usage_flags & FO4_RHI_TEX_USAGE_SAMPLED) == 0u) return -3;
    const uint64_t total = (uint64_t)row_pitch_bytes * (uint64_t)tex->height;
    if (staging->size < total || !staging->cpu_ptr) return -4;
#if defined(__SWITCH__)
    if (row_pitch_bytes == min_pitch) {
        memcpy(staging->cpu_ptr, pixels, (size_t)total);
    } else {
        const uint8_t* src = (const uint8_t*)pixels;
        uint8_t* dst = (uint8_t*)staging->cpu_ptr;
        for (uint32_t y = 0u; y < tex->height; ++y) {
            memcpy(dst + (size_t)y * row_pitch_bytes, src + (size_t)y * row_pitch_bytes, min_pitch);
        }
    }
    DkImageView view;
    dkImageViewDefaults(&view, (const DkImage*)tex->dk_image);
    DkCopyBuf copy_src = { staging->gpu_addr, 0u, 0u };
    DkImageRect copy_dst = { 0u, 0u, 0u, tex->width, tex->height, 1u };
    const int own_list = !ctx->frame_open;
    if (own_list) {
        dkCmdBufClear(ctx->cmd_buf);
        dkCmdBufAddMemory(ctx->cmd_buf, ctx->cmd_mem, 0, ctx->cfg.cmd_mem_bytes);
    }
    dkCmdBufCopyBufferToImage(ctx->cmd_buf, &copy_src, &view, &copy_dst, 0u);
    dkCmdBufBarrier(ctx->cmd_buf, DkBarrier_Full, DkInvalidateFlags_Image);
    if (own_list) {
        DkCmdList list = dkCmdBufFinishList(ctx->cmd_buf);
        dkQueueSubmitCommands(ctx->queue, list);
        dkQueueFlush(ctx->queue);
        dkQueueWaitIdle(ctx->queue);
        dkCmdBufClear(ctx->cmd_buf);
        dkCmdBufAddMemory(ctx->cmd_buf, ctx->cmd_mem, 0, ctx->cfg.cmd_mem_bytes);
    }
#else
    (void)row_pitch_bytes;
#endif
    return 0;
}

int fo4_rhi_image_descriptor_initialize(fo4_rhi_context* ctx, uint32_t slot, const fo4_rhi_texture* tex) {
    if (!ctx || !tex || slot >= FO4_RHI_MAX_IMAGE_DESCRIPTORS || tex->width == 0u || tex->height == 0u) {
        return -1;
    }
#if defined(__SWITCH__)
    DkImageView view;
    dkImageViewDefaults(&view, (const DkImage*)tex->dk_image);
    dkImageDescriptorInitialize(&ctx->image_descs[slot], &view, false, false);
#else
    (void)slot;
#endif
    ctx->image_desc_valid_mask |= (1u << slot);
    return 0;
}

void fo4_rhi_sampler_desc_defaults(fo4_rhi_sampler_desc* desc) {
    if (!desc) {
        return;
    }
    desc->min_filter = FO4_RHI_FILTER_NEAREST;
    desc->mag_filter = FO4_RHI_FILTER_NEAREST;
    desc->mip_filter = FO4_RHI_MIP_NONE;
    desc->wrap_u = FO4_RHI_WRAP_CLAMP;
    desc->wrap_v = FO4_RHI_WRAP_CLAMP;
    desc->wrap_w = FO4_RHI_WRAP_CLAMP;
}

int fo4_rhi_sampler_descriptor_initialize(fo4_rhi_context* ctx, uint32_t slot, const fo4_rhi_sampler_desc* desc) {
    if (!ctx || !desc || slot >= FO4_RHI_MAX_SAMPLER_DESCRIPTORS) {
        return -1;
    }
    if ((uint32_t)desc->min_filter > (uint32_t)FO4_RHI_FILTER_LINEAR ||
        (uint32_t)desc->mag_filter > (uint32_t)FO4_RHI_FILTER_LINEAR ||
        (uint32_t)desc->mip_filter > (uint32_t)FO4_RHI_MIP_LINEAR ||
        (uint32_t)desc->wrap_u > (uint32_t)FO4_RHI_WRAP_BORDER ||
        (uint32_t)desc->wrap_v > (uint32_t)FO4_RHI_WRAP_BORDER ||
        (uint32_t)desc->wrap_w > (uint32_t)FO4_RHI_WRAP_BORDER) {
        return -2;
    }
#if defined(__SWITCH__)
    DkSampler sampler;
    dkSamplerDefaults(&sampler);
    sampler.minFilter = (desc->min_filter == FO4_RHI_FILTER_LINEAR) ? DkFilter_Linear : DkFilter_Nearest;
    sampler.magFilter = (desc->mag_filter == FO4_RHI_FILTER_LINEAR) ? DkFilter_Linear : DkFilter_Nearest;
    sampler.mipFilter = (desc->mip_filter == FO4_RHI_MIP_LINEAR) ? DkMipFilter_Linear
                      : (desc->mip_filter == FO4_RHI_MIP_NEAREST) ? DkMipFilter_Nearest
                      : DkMipFilter_None;
    sampler.wrapMode[0] = fo4_rhi_to_dk_wrap(desc->wrap_u);
    sampler.wrapMode[1] = fo4_rhi_to_dk_wrap(desc->wrap_v);
    sampler.wrapMode[2] = fo4_rhi_to_dk_wrap(desc->wrap_w);
    dkSamplerDescriptorInitialize(&ctx->sampler_descs[slot], &sampler);
#else
    (void)slot;
#endif
    ctx->sampler_desc_valid_mask |= (1u << slot);
    return 0;
}

int fo4_rhi_bind_descriptor_sets(fo4_rhi_context* ctx, uint32_t image_count, uint32_t sampler_count) {
    if (!ctx || !ctx->frame_open) {
        return -1;
    }
    if (image_count > FO4_RHI_MAX_IMAGE_DESCRIPTORS || sampler_count > FO4_RHI_MAX_SAMPLER_DESCRIPTORS ||
        (image_count == 0u && sampler_count == 0u)) {
        return -2;
    }
    if (image_count > 0u) {
        const uint32_t need = (1u << image_count) - 1u;
        if ((ctx->image_desc_valid_mask & need) != need) {
            return -3;
        }
    }
    if (sampler_count > 0u) {
        const uint32_t need = (1u << sampler_count) - 1u;
        if ((ctx->sampler_desc_valid_mask & need) != need) {
            return -4;
        }
    }
#if defined(__SWITCH__)
    if (image_count > 0u) {
        dkCmdBufPushData(ctx->cmd_buf, ctx->desc_gpu_addr, ctx->image_descs, image_count * (uint32_t)sizeof(DkImageDescriptor));
    }
    if (sampler_count > 0u) {
        dkCmdBufPushData(ctx->cmd_buf, ctx->desc_gpu_addr + ctx->sampler_desc_offset, ctx->sampler_descs, sampler_count * (uint32_t)sizeof(DkSamplerDescriptor));
    }
    dkCmdBufBarrier(ctx->cmd_buf, DkBarrier_None, DkInvalidateFlags_Descriptors);
    if (image_count > 0u) {
        dkCmdBufBindImageDescriptorSet(ctx->cmd_buf, ctx->desc_gpu_addr, image_count);
    }
    if (sampler_count > 0u) {
        dkCmdBufBindSamplerDescriptorSet(ctx->cmd_buf, ctx->desc_gpu_addr + ctx->sampler_desc_offset, sampler_count);
    }
#endif
    return 0;
}

int fo4_rhi_bind_texture_slot(fo4_rhi_context* ctx, fo4_rhi_shader_stage stage, uint32_t slot, uint32_t image_slot, uint32_t sampler_slot) {
    if (!ctx || !ctx->frame_open || slot >= 32u ||
        image_slot >= FO4_RHI_MAX_IMAGE_DESCRIPTORS || sampler_slot >= FO4_RHI_MAX_SAMPLER_DESCRIPTORS) {
        return -1;
    }
    if ((ctx->image_desc_valid_mask & (1u << image_slot)) == 0u ||
        (ctx->sampler_desc_valid_mask & (1u << sampler_slot)) == 0u) {
        return -2;
    }
#if defined(__SWITCH__)
    const DkResHandle handle = dkMakeTextureHandle(image_slot, sampler_slot);
    dkCmdBufBindTextures(ctx->cmd_buf, fo4_rhi_to_dk_stage(stage), slot, &handle, 1u);
#else
    (void)stage;
#endif
    return 0;
}

int fo4_rhi_bind_image_slot(fo4_rhi_context* ctx, fo4_rhi_shader_stage stage, uint32_t slot, uint32_t image_slot) {
    if (!ctx || !ctx->frame_open || slot >= 32u || image_slot >= FO4_RHI_MAX_IMAGE_DESCRIPTORS) {
        return -1;
    }
    if ((ctx->image_desc_valid_mask & (1u << image_slot)) == 0u) {
        return -2;
    }
#if defined(__SWITCH__)
    const DkResHandle handle = dkMakeImageHandle(image_slot);
    dkCmdBufBindImages(ctx->cmd_buf, fo4_rhi_to_dk_stage(stage), slot, &handle, 1u);
#else
    (void)stage;
#endif
    return 0;
}

int fo4_rhi_bind_vertex_attribs(fo4_rhi_context* ctx, const fo4_rhi_vertex_attrib* attribs, uint32_t attrib_count, const uint32_t* buffer_strides, uint32_t buffer_count) {
    if (!ctx || !ctx->frame_open || !attribs || !buffer_strides ||
        attrib_count == 0u || attrib_count > FO4_RHI_MAX_VERTEX_ATTRIBS ||
        buffer_count == 0u || buffer_count > FO4_RHI_MAX_VERTEX_BUFFERS) {
        return -1;
    }
    for (uint32_t i = 0u; i < attrib_count; ++i) {
        if (attribs[i].location != i || attribs[i].components < 1u || attribs[i].components > 4u ||
            attribs[i].buffer_id >= buffer_count || attribs[i].offset > 0x3FFFu) {
            return -2;
        }
    }
    for (uint32_t i = 0u; i < buffer_count; ++i) {
        if (buffer_strides[i] == 0u) {
            return -2;
        }
    }
#if defined(__SWITCH__)
    DkVtxAttribState states[FO4_RHI_MAX_VERTEX_ATTRIBS];
    DkVtxBufferState bufs[FO4_RHI_MAX_VERTEX_BUFFERS];
    memset(states, 0, sizeof(states));
    memset(bufs, 0, sizeof(bufs));
    for (uint32_t i = 0u; i < attrib_count; ++i) {
        DkVtxAttribSize sz = DkVtxAttribSize_4x32;
        switch (attribs[i].components) {
            case 1u: sz = DkVtxAttribSize_1x32; break;
            case 2u: sz = DkVtxAttribSize_2x32; break;
            case 3u: sz = DkVtxAttribSize_3x32; break;
            default: sz = DkVtxAttribSize_4x32; break;
        }
        states[i].bufferId = attribs[i].buffer_id;
        states[i].isFixed = 0u;
        states[i].offset = attribs[i].offset;
        states[i].size = sz;
        states[i].type = DkVtxAttribType_Float;
        states[i].isBgra = 0u;
    }
    for (uint32_t i = 0u; i < buffer_count; ++i) {
        bufs[i].stride = buffer_strides[i];
        bufs[i].divisor = 0u;
    }
    dkCmdBufBindVtxAttribState(ctx->cmd_buf, states, attrib_count);
    dkCmdBufBindVtxBufferState(ctx->cmd_buf, bufs, buffer_count);
#endif
    return 0;
}

int fo4_rhi_draw_shader_pair(fo4_rhi_context* ctx, const fo4_rhi_shader* vs, const fo4_rhi_shader* ps, uint32_t vertex_count, uint32_t first_vertex) {
    if (!ctx || !ctx->frame_open || !vs || !ps || vertex_count == 0u) {
        return -1;
    }
    if (fo4_rhi_bind_shaders(ctx, vs, ps) != 0) {
        return -2;
    }
    return fo4_rhi_draw(ctx, vertex_count, first_vertex);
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

int fo4_rhi_bind_index_buffer(fo4_rhi_context* ctx, const fo4_rhi_buffer* ib, uint32_t offset, int is_uint32) {
    if (!ctx || !ctx->frame_open || !ib || offset >= ib->size) {
        return -1;
    }
#if defined(__SWITCH__)
    dkCmdBufBindIdxBuffer(ctx->cmd_buf, is_uint32 ? DkIdxFormat_Uint32 : DkIdxFormat_Uint16, ib->gpu_addr + offset);
#else
    (void)is_uint32;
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

int fo4_rhi_draw_indexed(fo4_rhi_context* ctx, uint32_t index_count, uint32_t first_index, int32_t vertex_offset) {
    if (!ctx || !ctx->frame_open || index_count == 0u) {
        return -1;
    }
#if defined(__SWITCH__)
    dkCmdBufDrawIndexed(ctx->cmd_buf, DkPrimitive_Triangles, index_count, 1u, first_index, vertex_offset, 0u);
#else
    (void)first_index; (void)vertex_offset;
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

    /* Image/sampler descriptor sets live in their own GPU-visible memblock. */
    _Static_assert(sizeof(DkImageDescriptor) == 32u, "unexpected DkImageDescriptor size");
    _Static_assert(sizeof(DkSamplerDescriptor) == 32u, "unexpected DkSamplerDescriptor size");
    const uint32_t image_set_bytes = FO4_RHI_MAX_IMAGE_DESCRIPTORS * (uint32_t)sizeof(DkImageDescriptor);
    ctx->sampler_desc_offset = (image_set_bytes + DK_SAMPLER_DESCRIPTOR_ALIGNMENT - 1u) & ~(uint32_t)(DK_SAMPLER_DESCRIPTOR_ALIGNMENT - 1u);
    uint32_t desc_total = ctx->sampler_desc_offset + FO4_RHI_MAX_SAMPLER_DESCRIPTORS * (uint32_t)sizeof(DkSamplerDescriptor);
    desc_total = (desc_total + DK_MEMBLOCK_ALIGNMENT - 1u) & ~(uint32_t)(DK_MEMBLOCK_ALIGNMENT - 1u);
    dkMemBlockMakerDefaults(&mb_maker, ctx->device, desc_total);
    mb_maker.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
    ctx->desc_mem = dkMemBlockCreate(&mb_maker);
    if (!ctx->desc_mem) {
        fo4_rhi_shutdown(ctx);
        return -10;
    }
    ctx->desc_gpu_addr = dkMemBlockGetGpuAddr(ctx->desc_mem);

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

    /* p109: 1280x720 Z24S8 depth-stencil target bound together with the swapchain color image.
     * Failure is non-fatal: frames still render with depth testing disabled. */
    dkImageLayoutMakerDefaults(&lm, ctx->device);
    lm.flags = DkImageFlags_UsageRender;
    lm.format = DkImageFormat_Z24S8;
    lm.dimensions[0] = ctx->cfg.width;
    lm.dimensions[1] = ctx->cfg.height;
    dkImageLayoutInitialize(&layout, &lm);
    uint64_t depth_size = dkImageLayoutGetSize(&layout);
    uint32_t depth_align = dkImageLayoutGetAlignment(&layout);
    uint64_t aligned_depth = (depth_size + depth_align - 1u) & ~(uint64_t)(depth_align - 1u);
    dkMemBlockMakerDefaults(&mb_maker, ctx->device, (uint32_t)aligned_depth);
    mb_maker.flags = DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image;
    ctx->depth_mem = dkMemBlockCreate(&mb_maker);
    if (ctx->depth_mem) {
        dkImageInitialize(&ctx->depth_image, &layout, ctx->depth_mem, 0);
        ctx->depth_ready = 1;
        ctx->stats.depth_target_ready = 1u;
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
    DkImageView depth_view;
    if (ctx->depth_ready) {
        dkImageViewDefaults(&depth_view, &ctx->depth_image);
    }
    const DkImageView* color_views[1] = { &color_view };
    dkCmdBufBindRenderTargets(ctx->cmd_buf, color_views, 1, ctx->depth_ready ? &depth_view : NULL);

    DkViewport viewport = { 0.0f, 0.0f, (float)ctx->cfg.width, (float)ctx->cfg.height, 0.0f, 1.0f };
    DkScissor scissor = { 0u, 0u, ctx->cfg.width, ctx->cfg.height };
    dkCmdBufSetViewports(ctx->cmd_buf, 0u, &viewport, 1u);
    dkCmdBufSetScissors(ctx->cmd_buf, 0u, &scissor, 1u);

    DkRasterizerState rasterizer;
    dkRasterizerStateDefaults(&rasterizer);
    rasterizer.cullMode = DkFace_None; /* bring-up: accept either winding */
    DkColorState color_state;
    dkColorStateDefaults(&color_state);
    DkColorWriteState color_write;
    dkColorWriteStateDefaults(&color_write);
    DkDepthStencilState depth_stencil;
    dkDepthStencilStateDefaults(&depth_stencil);
    if (!ctx->depth_ready) {
        depth_stencil.depthTestEnable = 0u;
        depth_stencil.depthWriteEnable = 0u;
    }
    dkCmdBufBindRasterizerState(ctx->cmd_buf, &rasterizer);
    dkCmdBufBindColorState(ctx->cmd_buf, &color_state);
    dkCmdBufBindColorWriteState(ctx->cmd_buf, &color_write);
    dkCmdBufBindDepthStencilState(ctx->cmd_buf, &depth_stencil);

    float clear_rgba[4] = { r, g, b, a };
    dkCmdBufClearColor(ctx->cmd_buf, 0, DkColorMask_RGBA, clear_rgba);
    if (ctx->depth_ready) {
        /* Deterministic depth=1.0 default; compiled ClearDepthStencilView overrides it. */
        dkCmdBufClearDepthStencil(ctx->cmd_buf, true, 1.0f, 0xFFu, 0u);
    }
#else
    (void)r; (void)g; (void)b; (void)a;
#endif
    ctx->frame_open = 1;
    return 0;
}

int fo4_rhi_clear_color(fo4_rhi_context* ctx, float r, float g, float b, float a) {
    if (!ctx || !ctx->frame_open) {
        return -1;
    }
#if defined(__SWITCH__)
    float rgba[4] = { r, g, b, a };
    dkCmdBufClearColor(ctx->cmd_buf, 0u, DkColorMask_RGBA, rgba);
#else
    (void)r; (void)g; (void)b; (void)a;
#endif
    ctx->stats.color_clears++;
    return 0;
}

int fo4_rhi_clear_depth_stencil(fo4_rhi_context* ctx, uint32_t clear_flags, float depth, uint8_t stencil) {
    if (!ctx || !ctx->frame_open) {
        return -1;
    }
#if defined(__SWITCH__)
    if (ctx->depth_ready) {
        int clear_depth = (clear_flags & 1u) != 0u ? 1 : 0;
        uint8_t stencil_mask = (clear_flags & 2u) != 0u ? 0xFFu : 0u;
        dkCmdBufClearDepthStencil(ctx->cmd_buf, clear_depth != 0, depth, stencil_mask, stencil);
    }
#else
    (void)clear_flags; (void)depth; (void)stencil;
#endif
    ctx->stats.depth_clears++;
    return 0;
}

int fo4_rhi_set_viewport(fo4_rhi_context* ctx, float x, float y, float w, float h, float near_z, float far_z) {
    if (!ctx || !ctx->frame_open || w <= 0.0f || h <= 0.0f) {
        return -1;
    }
#if defined(__SWITCH__)
    DkViewport vp = { x, y, w, h, near_z, far_z };
    dkCmdBufSetViewports(ctx->cmd_buf, 0u, &vp, 1u);
#else
    (void)x; (void)y; (void)near_z; (void)far_z;
#endif
    return 0;
}

int fo4_rhi_set_scissor(fo4_rhi_context* ctx, int32_t left, int32_t top, int32_t right, int32_t bottom) {
    if (!ctx || !ctx->frame_open) {
        return -1;
    }
#if defined(__SWITCH__)
    int32_t x0 = left < 0 ? 0 : left;
    int32_t y0 = top < 0 ? 0 : top;
    int32_t x1 = right < x0 ? x0 : right;
    int32_t y1 = bottom < y0 ? y0 : bottom;
    DkScissor sc = { (uint32_t)x0, (uint32_t)y0, (uint32_t)(x1 - x0), (uint32_t)(y1 - y0) };
    dkCmdBufSetScissors(ctx->cmd_buf, 0u, &sc, 1u);
#else
    (void)left; (void)top; (void)right; (void)bottom;
#endif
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
    if (ctx->depth_mem) {
        dkMemBlockDestroy(ctx->depth_mem);
        ctx->depth_mem = NULL;
        ctx->depth_ready = 0;
    }
    if (ctx->cmd_buf) {
        dkCmdBufDestroy(ctx->cmd_buf);
    }
    if (ctx->desc_mem) {
        dkMemBlockDestroy(ctx->desc_mem);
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
