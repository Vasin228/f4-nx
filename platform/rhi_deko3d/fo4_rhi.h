#pragma once
/*
 * Minimal f4rhi (D3D11 -> deko3d) backend backbone for fo4-nx (P3/p031).
 *
 * Explicit memory-budgeted pools (staging + GPU local), image/sampler
 * descriptor sets, vertex layouts, shaders and draw submission. Designed for
 * the Nintendo Switch ~3.2 GiB shared RAM/VRAM pool. Compiles cleanly against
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
#define FO4_RHI_MAX_IMAGE_DESCRIPTORS   8u
#define FO4_RHI_MAX_SAMPLER_DESCRIPTORS 8u
#define FO4_RHI_MAX_VERTEX_ATTRIBS      16u
#define FO4_RHI_MAX_VERTEX_BUFFERS      8u

/* Texture usage flags for fo4_rhi_create_texture_2d_ex(). deko3d has no
 * dedicated "sampled" image flag; sampled textures get
 * DkImageFlags_Usage2DEngine so the 2D engine can upload/copy into them. */
#define FO4_RHI_TEX_USAGE_SAMPLED    (1u << 0)
#define FO4_RHI_TEX_USAGE_RENDER     (1u << 1)
#define FO4_RHI_TEX_USAGE_LOAD_STORE (1u << 2)
#define FO4_RHI_TEX_USAGE_DEFAULT    FO4_RHI_TEX_USAGE_SAMPLED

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
    /* p109: real render-target clear counters (color / depth-stencil) + depth image state */
    uint64_t color_clears;
    uint64_t depth_clears;
    uint32_t depth_target_ready;
} fo4_rhi_stats;

typedef struct fo4_rhi_context fo4_rhi_context;

typedef enum fo4_rhi_shader_stage {
    FO4_RHI_STAGE_VERT = 0,
    FO4_RHI_STAGE_FRAG = 1,
    FO4_RHI_STAGE_COMP = 2
} fo4_rhi_shader_stage;

typedef enum fo4_rhi_tex_format {
    FO4_RHI_FMT_RGBA8_UNORM = 0,
    FO4_RHI_FMT_BC1_UNORM   = 1,
    FO4_RHI_FMT_BC3_UNORM   = 2,
    FO4_RHI_FMT_BC4_UNORM   = 3,
    FO4_RHI_FMT_BC5_UNORM   = 4,
    FO4_RHI_FMT_BC7_UNORM   = 5
} fo4_rhi_tex_format;

typedef enum fo4_rhi_filter {
    FO4_RHI_FILTER_NEAREST = 0,
    FO4_RHI_FILTER_LINEAR  = 1
} fo4_rhi_filter;

typedef enum fo4_rhi_mip_filter {
    FO4_RHI_MIP_NONE    = 0,
    FO4_RHI_MIP_NEAREST = 1,
    FO4_RHI_MIP_LINEAR  = 2
} fo4_rhi_mip_filter;

typedef enum fo4_rhi_wrap_mode {
    FO4_RHI_WRAP_REPEAT = 0,
    FO4_RHI_WRAP_MIRROR = 1,
    FO4_RHI_WRAP_CLAMP  = 2,
    FO4_RHI_WRAP_BORDER = 3
} fo4_rhi_wrap_mode;

typedef struct fo4_rhi_sampler_desc {
    fo4_rhi_filter     min_filter;
    fo4_rhi_filter     mag_filter;
    fo4_rhi_mip_filter mip_filter;
    fo4_rhi_wrap_mode  wrap_u;
    fo4_rhi_wrap_mode  wrap_v;
    fo4_rhi_wrap_mode  wrap_w;
} fo4_rhi_sampler_desc;

typedef struct fo4_rhi_vertex_attrib {
    uint32_t location;   /* GLSL attribute location, contiguous from 0 */
    uint32_t buffer_id;  /* vertex buffer slot (0..FO4_RHI_MAX_VERTEX_BUFFERS-1) */
    uint32_t offset;     /* byte offset within the vertex stride */
    uint32_t components; /* 1..4 float32 components */
} fo4_rhi_vertex_attrib;

typedef struct fo4_rhi_texture {
    uint32_t           width;
    uint32_t           height;
    uint32_t           mip_levels;
    fo4_rhi_tex_format format;
    uint32_t           usage_flags;
    uint64_t           pool_offset;
    uint64_t           size;
#if defined(__SWITCH__)
    uint64_t           dk_image[16]; /* opaque DkImage storage */
#endif
} fo4_rhi_texture;

typedef struct fo4_rhi_buffer {
    uint64_t pool_offset;
    uint64_t size;
    uint64_t gpu_addr;
    void*    cpu_ptr;
} fo4_rhi_buffer;

typedef struct fo4_rhi_shader {
    fo4_rhi_shader_stage stage;
    uint64_t             pool_offset;
    uint64_t             size;
#if defined(__SWITCH__)
    uint64_t             dk_handle[16]; /* opaque DkShader storage */
#endif
} fo4_rhi_shader;

/* Initialize deko3d device, queue, command/GPU/descriptor pools, and swapchain.
 * Returns 0 on success. */
int  fo4_rhi_init(const fo4_rhi_config* cfg, fo4_rhi_context** out_ctx);

/* Allocate & optionally upload a GPU buffer from the budgeted GPU pool. */
int  fo4_rhi_create_buffer(fo4_rhi_context* ctx, uint64_t size, const void* init_data, fo4_rhi_buffer* out_buf);

/* Load a precompiled Maxwell .dksh shader module into the GPU code pool. */
int  fo4_rhi_create_shader_dksh(fo4_rhi_context* ctx, fo4_rhi_shader_stage stage, const void* dksh_bytes, uint64_t size, fo4_rhi_shader* out_shader);

/* Create a 2D texture with explicit usage flags, or with the default
 * (sampled + 2D-engine uploadable) flags. */
int  fo4_rhi_create_texture_2d_ex(fo4_rhi_context* ctx, uint32_t width, uint32_t height, uint32_t mip_levels, fo4_rhi_tex_format fmt, uint32_t usage_flags, fo4_rhi_texture* out_tex);
int  fo4_rhi_create_texture_2d(fo4_rhi_context* ctx, uint32_t width, uint32_t height, uint32_t mip_levels, fo4_rhi_tex_format fmt, fo4_rhi_texture* out_tex);

/* Upload tightly packed RGBA8 pixels (row_pitch_bytes == 0 means width*4) into
 * an RGBA8 texture through a staging buffer and the deko3d 2D engine. */
int  fo4_rhi_upload_texture_rgba8(fo4_rhi_context* ctx, fo4_rhi_texture* tex, const void* pixels, uint32_t row_pitch_bytes);

/* Fill image descriptor slot [0..FO4_RHI_MAX_IMAGE_DESCRIPTORS) from a texture. */
int  fo4_rhi_update_texture_rgba8(fo4_rhi_context* ctx, const fo4_rhi_texture* tex, const fo4_rhi_buffer* staging, const void* pixels, uint32_t row_pitch_bytes);
int  fo4_rhi_image_descriptor_initialize(fo4_rhi_context* ctx, uint32_t slot, const fo4_rhi_texture* tex);

/* Fill default sampler description (nearest/nearest, no mip, clamp to edge). */
void fo4_rhi_sampler_desc_defaults(fo4_rhi_sampler_desc* desc);

/* Fill sampler descriptor slot [0..FO4_RHI_MAX_SAMPLER_DESCRIPTORS) with a
 * DkSampler configured from the filter/wrap description. */
int  fo4_rhi_sampler_descriptor_initialize(fo4_rhi_context* ctx, uint32_t slot, const fo4_rhi_sampler_desc* desc);

/* Push & bind the image and sampler descriptor sets into the command buffer. */
int  fo4_rhi_bind_descriptor_sets(fo4_rhi_context* ctx, uint32_t image_count, uint32_t sampler_count);

/* Bind descriptor slots to a shader stage: combined texture handle (image +
 * sampler) for sampler2D-style bindings, or an image handle for load/store. */
int  fo4_rhi_bind_texture_slot(fo4_rhi_context* ctx, fo4_rhi_shader_stage stage, uint32_t slot, uint32_t image_slot, uint32_t sampler_slot);
int  fo4_rhi_bind_image_slot(fo4_rhi_context* ctx, fo4_rhi_shader_stage stage, uint32_t slot, uint32_t image_slot);

/* Bind vertex attribute layout (float32 components) and per-buffer strides. */
int  fo4_rhi_bind_vertex_attribs(fo4_rhi_context* ctx, const fo4_rhi_vertex_attrib* attribs, uint32_t attrib_count, const uint32_t* buffer_strides, uint32_t buffer_count);

/* Bind vertex/fragment shaders, vertex/index/constant buffers, and issue draw calls. */
int  fo4_rhi_bind_shaders(fo4_rhi_context* ctx, const fo4_rhi_shader* vs, const fo4_rhi_shader* ps);
int  fo4_rhi_bind_constant_buffer(fo4_rhi_context* ctx, fo4_rhi_shader_stage stage, uint32_t slot, const fo4_rhi_buffer* cb);
int  fo4_rhi_bind_vertex_buffer(fo4_rhi_context* ctx, const fo4_rhi_buffer* vb, uint32_t offset, uint32_t size);
int  fo4_rhi_bind_index_buffer(fo4_rhi_context* ctx, const fo4_rhi_buffer* ib, uint32_t offset, int is_uint32);
int  fo4_rhi_draw(fo4_rhi_context* ctx, uint32_t vertex_count, uint32_t first_vertex);
int  fo4_rhi_draw_indexed(fo4_rhi_context* ctx, uint32_t index_count, uint32_t first_index, int32_t vertex_offset);

/* Bind a VS/PS pair and draw in one call. */
int  fo4_rhi_draw_shader_pair(fo4_rhi_context* ctx, const fo4_rhi_shader* vs, const fo4_rhi_shader* ps, uint32_t vertex_count, uint32_t first_vertex);

/* Acquire next swapchain slot, begin command recording, and bind/clear main color target. */
int  fo4_rhi_begin_frame(fo4_rhi_context* ctx, float r, float g, float b, float a);

/* p109: clear the currently bound color / depth-stencil render targets inside an open
 * frame (deko3d dkCmdBufClearColor / dkCmdBufClearDepthStencil). clear_flags follows
 * D3D11_CLEAR_DEPTH (1) | D3D11_CLEAR_STENCIL (2). */
int  fo4_rhi_clear_color(fo4_rhi_context* ctx, float r, float g, float b, float a);
int  fo4_rhi_clear_depth_stencil(fo4_rhi_context* ctx, uint32_t clear_flags, float depth, uint8_t stencil);

/* p109: apply a D3D11 viewport (6 floats: x, y, w, h, minDepth, maxDepth) or a scissor
 * rectangle (left, top, right, bottom) to the active deko3d command buffer. */
int  fo4_rhi_set_viewport(fo4_rhi_context* ctx, float x, float y, float w, float h, float near_z, float far_z);
int  fo4_rhi_set_scissor(fo4_rhi_context* ctx, int32_t left, int32_t top, int32_t right, int32_t bottom);

/* End command recording, submit to queue, and present the acquired swapchain slot. */
int  fo4_rhi_end_frame(fo4_rhi_context* ctx);

/* Query live VRAM/command pool usage and presented frame count. */
void fo4_rhi_get_stats(const fo4_rhi_context* ctx, fo4_rhi_stats* out_stats);

/* Wait for GPU idle and cleanly release all deko3d resources. */
void fo4_rhi_shutdown(fo4_rhi_context* ctx);

#ifdef __cplusplus
}
#endif
