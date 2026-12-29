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

typedef struct fo4_rhi_texture {
    uint32_t           width;
    uint32_t           height;
    uint32_t           mip_levels;
    fo4_rhi_tex_format format;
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

/* Initialize deko3d device, queue, command/GPU pools, and swapchain. Returns 0 on success. */
int  fo4_rhi_init(const fo4_rhi_config* cfg, fo4_rhi_context** out_ctx);

/* Allocate & optionally upload a GPU buffer from the budgeted GPU pool. */
int  fo4_rhi_create_buffer(fo4_rhi_context* ctx, uint64_t size, const void* init_data, fo4_rhi_buffer* out_buf);

/* Load a precompiled Maxwell .dksh shader module into the GPU code pool. */
int  fo4_rhi_create_shader_dksh(fo4_rhi_context* ctx, fo4_rhi_shader_stage stage, const void* dksh_bytes, uint64_t size, fo4_rhi_shader* out_shader);

/* Bind vertex/fragment shaders, vertex/constant buffers, and issue a draw call. */
int  fo4_rhi_create_texture_2d(fo4_rhi_context* ctx, uint32_t width, uint32_t height, uint32_t mip_levels, fo4_rhi_tex_format fmt, fo4_rhi_texture* out_tex);
int  fo4_rhi_bind_shaders(fo4_rhi_context* ctx, const fo4_rhi_shader* vs, const fo4_rhi_shader* ps);
int  fo4_rhi_bind_constant_buffer(fo4_rhi_context* ctx, fo4_rhi_shader_stage stage, uint32_t slot, const fo4_rhi_buffer* cb);
int  fo4_rhi_bind_vertex_buffer(fo4_rhi_context* ctx, const fo4_rhi_buffer* vb, uint32_t offset, uint32_t size);
int  fo4_rhi_draw(fo4_rhi_context* ctx, uint32_t vertex_count, uint32_t first_vertex);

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
