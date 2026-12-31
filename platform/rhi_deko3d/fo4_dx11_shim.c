#include "fo4_dx11_shim.h"
#include "fo4_shader_pack.h"

/* Local byte copy/zero helpers keep this shim free of <string.h> so the same
 * source also compiles for the AArch64 COFF full-link dry-run (no MSVC SDK). */
static void fo4_dx11_copy_bytes(void* dst, const void* src, uint32_t count) {
    uint8_t* d = (uint8_t*)dst;
    const uint8_t* s = (const uint8_t*)src;
    for (uint32_t i = 0u; i < count; ++i) {
        d[i] = s[i];
    }
}

static void fo4_dx11_zero_bytes(void* dst, uint32_t count) {
    uint8_t* d = (uint8_t*)dst;
    for (uint32_t i = 0u; i < count; ++i) {
        d[i] = 0u;
    }
}

/* One COM-like vtable shape (128 slots: IUnknown + 125 stubs) is shared by all
 * shim objects. Real ID3D11DeviceContext has ~100 methods; deeper calls than
 * the stubbed range are not expected during bring-up. */
#define FO4_DX11_STUB_SLOTS 125u

#define FO4_DX11_OBJ_SWAPCHAIN 1u
#define FO4_DX11_OBJ_DEVICE    2u
#define FO4_DX11_OBJ_CONTEXT   3u
#define FO4_DX11_OBJ_FACTORY   4u

typedef struct fo4_dx11_object fo4_dx11_object;
typedef int32_t (FO4_DX11_API *fo4_dx11_qi_fn)(void* self, const void* riid, void** out);
typedef uint32_t (FO4_DX11_API *fo4_dx11_ref_fn)(void* self);
typedef int32_t (FO4_DX11_API *fo4_dx11_stub_fn)(void* self);

typedef struct fo4_dx11_vtable {
    fo4_dx11_qi_fn   query_interface;
    fo4_dx11_ref_fn  add_ref;
    fo4_dx11_ref_fn  release;
    fo4_dx11_stub_fn stubs[FO4_DX11_STUB_SLOTS];
} fo4_dx11_vtable;

struct fo4_dx11_object {
    const fo4_dx11_vtable* vtable;
    uint32_t refcount;
    uint32_t kind;
};

static fo4_dx11_vtable g_shim_vtable;
static fo4_dx11_vtable g_swapchain_vtable;
static fo4_dx11_vtable g_device_vtable;
static fo4_dx11_vtable g_context_vtable;
static fo4_dx11_vtable g_dxgi_device_vtable;
static fo4_dx11_vtable g_dxgi_adapter_vtable;
static fo4_dx11_vtable g_dxgi_factory_vtable;
static fo4_dx11_object g_swapchain_obj;
static fo4_dx11_object g_device_obj;
static fo4_dx11_object g_context_obj;
static fo4_dx11_object g_factory_obj;
static fo4_dx11_object g_dxgi_device_obj;
static fo4_dx11_object g_dxgi_adapter_obj;
static fo4_dx11_object g_dxgi_factory_obj;
static int g_shim_objects_ready;
static int g_factory_created;
static fo4_rhi_context* g_shim_rhi;
static int g_shim_owns_rhi;
static uint32_t g_shim_width;
static uint32_t g_shim_height;
static uint32_t g_stat_buffers;
static uint32_t g_stat_textures;
static uint32_t g_stat_rtvs;
static uint32_t g_stat_srvs;
static uint32_t g_stat_dsvs;
static uint32_t g_stat_shaders;
static uint32_t g_stat_samplers;
static uint32_t g_stat_input_layouts;
static uint32_t g_stat_blend_states;
static uint32_t g_stat_ds_states;
static uint32_t g_stat_rast_states;
static uint32_t g_stat_queries;
static uint32_t g_stat_maps;
static uint32_t g_stat_updates;
static uint32_t g_stat_cb_binds;
static uint32_t g_stat_viewports;
static uint32_t g_stat_scissors;
static uint32_t g_stat_get_buffers;
static uint32_t g_stat_resizes;
static uint32_t g_stat_draws;
static uint32_t g_stat_draws_indexed;
static uint32_t g_stat_clears;
static uint32_t g_stat_presents;
/* p109: real depth-stencil clears + OMSetRenderTargets calls */
static uint32_t g_stat_dsv_clears;
static uint32_t g_stat_rt_sets;
/* p108: real device-object binding counters */
static uint32_t g_stat_shader_matches;
static uint32_t g_stat_shader_misses;
static uint32_t g_stat_vs_sets;
static uint32_t g_stat_ps_sets;
static uint32_t g_stat_layout_sets;
static uint32_t g_stat_topology_sets;
static uint32_t g_stat_vs_cb_binds;
static uint32_t g_stat_srv_sets;
static uint32_t g_stat_sampler_sets;
static const fo4_shader_pack* g_shader_pack;

#define FO4_DX11_MAX_BUFFERS  64u
#define FO4_DX11_MAX_TEXTURES 32u
#define FO4_DX11_MAX_VIEWS    64u
#define FO4_DX11_MAX_SHADERS  64u
#define FO4_DX11_MAX_SAMPLERS 16u
#define FO4_DX11_MAX_LAYOUTS  16u
#define FO4_DX11_MAX_STATES   32u

#define FO4_DX11_OBJ_BUFFER       5u
#define FO4_DX11_OBJ_TEX2D        6u
#define FO4_DX11_OBJ_SRV          7u
#define FO4_DX11_OBJ_RTV          8u
#define FO4_DX11_OBJ_DSV          9u
#define FO4_DX11_OBJ_INPUT_LAYOUT 10u
#define FO4_DX11_OBJ_VS           11u
#define FO4_DX11_OBJ_PS           12u
#define FO4_DX11_OBJ_SAMPLER      13u
#define FO4_DX11_OBJ_BLEND_STATE  14u
#define FO4_DX11_OBJ_DS_STATE     15u
#define FO4_DX11_OBJ_RAST_STATE   16u
#define FO4_DX11_OBJ_QUERY        17u
#define FO4_DX11_OBJ_TEX3D        18u
#define FO4_DX11_OBJ_UAV          19u
#define FO4_DX11_OBJ_DXGI_DEVICE  20u
#define FO4_DX11_OBJ_DXGI_ADAPTER 21u

typedef struct fo4_dx11_buffer_obj {
    fo4_dx11_object base;
    fo4_rhi_buffer  rhi_buf;
    uint32_t        in_use;
} fo4_dx11_buffer_obj;

typedef struct fo4_dx11_tex2d_obj {
    fo4_dx11_object base;
    fo4_rhi_texture rhi_tex;
    uint32_t        in_use;
} fo4_dx11_tex2d_obj;

typedef struct fo4_dx11_view_obj {
    fo4_dx11_object        base;
    const fo4_dx11_object* resource;
    uint32_t               format;
    uint32_t               in_use;
} fo4_dx11_view_obj;

typedef struct fo4_dx11_shader_obj {
    fo4_dx11_object      base;
    fo4_rhi_shader_stage stage;
    fo4_rhi_shader       rhi_shader;
    uint32_t             has_rhi_shader;
    uint32_t             fxp_offset; /* p108: matched F4SH entry fxp_offset (0 = none) */
    uint64_t             bytecode_len;
    uint32_t             in_use;
} fo4_dx11_shader_obj;

typedef struct fo4_dx11_sampler_obj {
    fo4_dx11_object      base;
    fo4_rhi_sampler_desc desc;
    uint32_t             slot;
    uint32_t             in_use;
} fo4_dx11_sampler_obj;

typedef struct fo4_dx11_layout_obj {
    fo4_dx11_object base;
    uint32_t        num_elements;
    uint32_t        in_use;
} fo4_dx11_layout_obj;

static fo4_dx11_buffer_obj  g_dx11_buffers[FO4_DX11_MAX_BUFFERS];
static fo4_dx11_tex2d_obj   g_dx11_textures[FO4_DX11_MAX_TEXTURES];
static fo4_dx11_view_obj    g_dx11_views[FO4_DX11_MAX_VIEWS];
static fo4_dx11_shader_obj  g_dx11_shaders[FO4_DX11_MAX_SHADERS];
static fo4_dx11_sampler_obj g_dx11_samplers[FO4_DX11_MAX_SAMPLERS];
static fo4_dx11_layout_obj  g_dx11_layouts[FO4_DX11_MAX_LAYOUTS];
static fo4_dx11_object      g_dx11_states[FO4_DX11_MAX_STATES];
static uint32_t             g_dx11_state_count;
static fo4_dx11_tex2d_obj   g_dx11_backbuffer;

static const fo4_dx11_shader_obj*  g_bound_vs;
static const fo4_dx11_shader_obj*  g_bound_ps;
static const fo4_dx11_layout_obj*  g_bound_layout;
static const fo4_dx11_view_obj*    g_bound_rtv;
static const fo4_dx11_view_obj*    g_bound_dsv;
static const fo4_dx11_object*      g_bound_blend;
static const fo4_dx11_object*      g_bound_ds;
static const fo4_dx11_object*      g_bound_rast;
static uint32_t                    g_bound_topology;
/* p108: last bound SRVs / samplers per slot (stored for binding + audit) */
#define FO4_DX11_MAX_SLOTS 16u
static const void* g_ps_srvs[FO4_DX11_MAX_SLOTS];
static const void* g_vs_srvs[FO4_DX11_MAX_SLOTS];
static const void* g_ps_samplers[FO4_DX11_MAX_SLOTS];
static const void* g_vs_samplers[FO4_DX11_MAX_SLOTS];

static int32_t FO4_DX11_API fo4_dx11_query_interface(void* self, const void* riid, void** out) {
    fo4_dx11_object* obj = (fo4_dx11_object*)self;
    (void)riid;
    if (!obj || !out) {
        return FO4_DX11_E_POINTER;
    }
    /* p107: game Renderer::CreateSwapChain asks the device for IDXGIDevice. */
    if (self == &g_device_obj) {
        g_dxgi_device_obj.refcount++;
        *out = &g_dxgi_device_obj;
        return FO4_DX11_S_OK;
    }
    obj->refcount++;
    *out = self;
    return FO4_DX11_S_OK;
}

static uint32_t FO4_DX11_API fo4_dx11_add_ref(void* self) {
    fo4_dx11_object* obj = (fo4_dx11_object*)self;
    if (!obj) {
        return 0u;
    }
    return ++obj->refcount;
}

static uint32_t FO4_DX11_API fo4_dx11_release(void* self) {
    fo4_dx11_object* obj = (fo4_dx11_object*)self;
    if (!obj) {
        return 0u;
    }
    if (obj->refcount > 1u) {
        obj->refcount--;
    }
    return obj->refcount;
}

static int32_t FO4_DX11_API fo4_dx11_stub(void* self) {
    (void)self;
    return FO4_DX11_E_NOTIMPL;
}

/* IDXGISwapChain::GetDevice (slot 7 -> stubs[4]) */
static int32_t FO4_DX11_API fo4_dx11_swapchain_get_device(void* self, void** out_device) {
    (void)self;
    if (!out_device) return FO4_DX11_E_POINTER;
    g_dxgi_device_obj.refcount++;
    *out_device = &g_dxgi_device_obj;
    return FO4_DX11_S_OK;
}

/* IDXGISwapChain::Present (slot 8 -> stubs[5]) */
static int32_t FO4_DX11_API fo4_dx11_swapchain_present(void* self, uint32_t sync_interval, uint32_t flags) {
    (void)self;
    (void)sync_interval;
    (void)flags;
    if (!g_shim_rhi) return FO4_DX11_E_FAIL;
    int rc = fo4_rhi_end_frame(g_shim_rhi);
    if (rc == 0) g_stat_presents++;
    return (rc == 0) ? FO4_DX11_S_OK : FO4_DX11_E_FAIL;
}

/* IDXGISwapChain::GetBuffer (slot 9 -> stubs[6]) */
static int32_t FO4_DX11_API fo4_dx11_swapchain_get_buffer(
    void* self, uint32_t buffer_idx, const void* riid, void** out_surface) {
    (void)self; (void)riid;
    if (!out_surface) return FO4_DX11_E_POINTER;
    if (buffer_idx != 0u) return FO4_DX11_E_INVALIDARG;
    g_dx11_backbuffer.base.vtable = &g_shim_vtable;
    g_dx11_backbuffer.base.refcount++;
    g_dx11_backbuffer.base.kind = FO4_DX11_OBJ_TEX2D;
    g_dx11_backbuffer.rhi_tex.width = g_shim_width;
    g_dx11_backbuffer.rhi_tex.height = g_shim_height;
    g_dx11_backbuffer.rhi_tex.mip_levels = 1u;
    g_dx11_backbuffer.in_use = 1u;
    *out_surface = &g_dx11_backbuffer.base;
    g_stat_get_buffers++;
    return FO4_DX11_S_OK;
}

/* IDXGISwapChain::SetFullscreenState (slot 10 -> stubs[7]) */
static int32_t FO4_DX11_API fo4_dx11_swapchain_set_fullscreen_state(void* self, int32_t full, void* target) {
    (void)self; (void)full; (void)target;
    return FO4_DX11_S_OK;
}

/* IDXGISwapChain::GetFullscreenState (slot 11 -> stubs[8]) */
static int32_t FO4_DX11_API fo4_dx11_swapchain_get_fullscreen_state(
    void* self, int32_t* fullscreen, void** target) {
    (void)self;
    if (fullscreen) *fullscreen = 0;
    if (target) *target = NULL;
    return FO4_DX11_S_OK;
}

/* IDXGISwapChain::GetDesc (slot 12 -> stubs[9]) */
static int32_t FO4_DX11_API fo4_dx11_swapchain_get_desc(void* self, void* out_desc) {
    (void)self;
    if (out_desc) {
        uint32_t w = g_shim_width;
        uint32_t h = g_shim_height;
        fo4_dx11_zero_bytes(out_desc, 72u);
        fo4_dx11_copy_bytes(out_desc, &w, 4u);
        fo4_dx11_copy_bytes((uint8_t*)out_desc + 4u, &h, 4u);
    }
    return FO4_DX11_S_OK;
}

/* IDXGISwapChain::ResizeBuffers (slot 13 -> stubs[10]) */
static int32_t FO4_DX11_API fo4_dx11_swapchain_resize_buffers(
    void* self, uint32_t buf_count, uint32_t width, uint32_t height, uint32_t format, uint32_t flags) {
    (void)self; (void)buf_count; (void)format; (void)flags;
    if (width > 0u && width <= 8192u) g_shim_width = width;
    if (height > 0u && height <= 8192u) g_shim_height = height;
    g_stat_resizes++;
    return FO4_DX11_S_OK;
}

/* IDXGISwapChain::ResizeTarget (slot 14 -> stubs[11]) */
static int32_t FO4_DX11_API fo4_dx11_swapchain_resize_target(void* self, const void* mode_desc) {
    (void)self; (void)mode_desc;
    return FO4_DX11_S_OK;
}

/* IDXGIObject::GetParent (slot 6 -> stubs[3]) for IDXGIDevice/IDXGIAdapter.
 * Device -> adapter -> factory chain so Renderer::CreateSwapChain resolves. */
static int32_t FO4_DX11_API fo4_dx11_dxgi_get_parent(void* self, const void* riid, void** out) {
    (void)riid;
    if (!out) return FO4_DX11_E_POINTER;
    if (self == &g_dxgi_device_obj) {
        g_dxgi_adapter_obj.refcount++;
        *out = &g_dxgi_adapter_obj;
        return FO4_DX11_S_OK;
    }
    g_dxgi_factory_obj.refcount++;
    *out = &g_dxgi_factory_obj;
    return FO4_DX11_S_OK;
}

/* IDXGIFactory::MakeWindowAssociation (slot 8 -> stubs[5]) */
static int32_t FO4_DX11_API fo4_dx11_dxgi_make_window_assoc(void* self, void* hwnd, uint32_t flags) {
    (void)self; (void)hwnd; (void)flags;
    return FO4_DX11_S_OK;
}

/* IDXGIFactory::CreateSwapChain (slot 10 -> stubs[7]) */
static int32_t FO4_DX11_API fo4_dx11_dxgi_create_swapchain(
    void* self, void* device, const void* desc, void** out_sc) {
    (void)self; (void)device;
    if (!out_sc) return FO4_DX11_E_POINTER;
    if (desc) {
        uint32_t w = 0u, h = 0u;
        /* DXGI_SWAP_CHAIN_DESC starts with DXGI_MODE_DESC { Width, Height, ... }. */
        fo4_dx11_copy_bytes(&w, desc, 4u);
        fo4_dx11_copy_bytes(&h, (const uint8_t*)desc + 4u, 4u);
        if (w > 0u && w <= 8192u) g_shim_width = w;
        if (h > 0u && h <= 8192u) g_shim_height = h;
    }
    g_swapchain_obj.refcount++;
    *out_sc = &g_swapchain_obj;
    return FO4_DX11_S_OK;
}

/* ID3D11Texture2D::GetDesc (slot 3 -> g_shim_vtable.stubs[0]).
 * D3D11_TEXTURE2D_DESC = 11 x 32-bit fields (44 bytes). */
static void FO4_DX11_API fo4_dx11_tex2d_get_desc(void* self, void* out_desc) {
    if (!out_desc) return;
    uint32_t w = g_shim_width, h = g_shim_height, mips = 1u;
    if (self && ((fo4_dx11_object*)self)->kind == FO4_DX11_OBJ_TEX2D) {
        const fo4_dx11_tex2d_obj* t = (const fo4_dx11_tex2d_obj*)self;
        if (t->rhi_tex.width != 0u) w = t->rhi_tex.width;
        if (t->rhi_tex.height != 0u) h = t->rhi_tex.height;
        if (t->rhi_tex.mip_levels != 0u) mips = t->rhi_tex.mip_levels;
    }
    uint32_t d[11];
    d[0] = w; d[1] = h; d[2] = mips; d[3] = 1u; d[4] = 28u; /* DXGI_FORMAT_R8G8B8A8_UNORM */
    d[5] = 1u; d[6] = 0u; d[7] = 0u; d[8] = 0x28u; d[9] = 0u; d[10] = 0u;
    fo4_dx11_copy_bytes(out_desc, d, (uint32_t)sizeof(d));
}

/* Helper to allocate lightweight state/query COM objects (blend/DS/rast/query). */
static int32_t fo4_dx11_alloc_state(uint32_t kind, const void* desc, void** out_obj) {
    if (!desc || !out_obj) return FO4_DX11_E_POINTER;
    if (g_dx11_state_count >= FO4_DX11_MAX_STATES) return FO4_DX11_E_FAIL;
    fo4_dx11_object* obj = &g_dx11_states[g_dx11_state_count++];
    obj->vtable = &g_shim_vtable;
    obj->refcount = 1u;
    obj->kind = kind;
    *out_obj = obj;
    if (kind == FO4_DX11_OBJ_BLEND_STATE) g_stat_blend_states++;
    else if (kind == FO4_DX11_OBJ_DS_STATE) g_stat_ds_states++;
    else if (kind == FO4_DX11_OBJ_RAST_STATE) g_stat_rast_states++;
    else if (kind == FO4_DX11_OBJ_QUERY) g_stat_queries++;
    return FO4_DX11_S_OK;
}

static int32_t FO4_DX11_API fo4_dx11_device_create_blend(void* self, const void* desc, void** out_obj) {
    (void)self; return fo4_dx11_alloc_state(FO4_DX11_OBJ_BLEND_STATE, desc, out_obj);
}
static int32_t FO4_DX11_API fo4_dx11_device_create_ds(void* self, const void* desc, void** out_obj) {
    (void)self; return fo4_dx11_alloc_state(FO4_DX11_OBJ_DS_STATE, desc, out_obj);
}
static int32_t FO4_DX11_API fo4_dx11_device_create_rast(void* self, const void* desc, void** out_obj) {
    (void)self; return fo4_dx11_alloc_state(FO4_DX11_OBJ_RAST_STATE, desc, out_obj);
}
static int32_t FO4_DX11_API fo4_dx11_device_create_query(void* self, const void* desc, void** out_obj) {
    (void)self; return fo4_dx11_alloc_state(FO4_DX11_OBJ_QUERY, desc, out_obj);
}
/* ID3D11Device::CreateTexture3D (vtable slot 6 -> stubs[3]). No deko3d 3D
 * texture path yet: hand out a valid state object so callers can Release it. */
static int32_t FO4_DX11_API fo4_dx11_device_create_texture3d(
    void* self, const void* desc, const void* initial_data, void** out_tex) {
    (void)self; (void)initial_data;
    if (!desc || !out_tex) return FO4_DX11_E_POINTER;
    int32_t rc = fo4_dx11_alloc_state(FO4_DX11_OBJ_TEX3D, desc, out_tex);
    if (rc == FO4_DX11_S_OK) g_stat_textures++;
    return rc;
}

static void fo4_dx11_bind_cbs(fo4_rhi_shader_stage stage, uint32_t start_slot, uint32_t num_bufs, void* const* bufs) {
    if (!g_shim_rhi || !bufs || num_bufs == 0u) return;
    for (uint32_t i = 0u; i < num_bufs; ++i) {
        if (!bufs[i]) continue;
        const fo4_dx11_object* obj = (const fo4_dx11_object*)bufs[i];
        if (obj->kind != FO4_DX11_OBJ_BUFFER) continue;
        const fo4_dx11_buffer_obj* bo = (const fo4_dx11_buffer_obj*)obj;
        if (fo4_rhi_bind_constant_buffer(g_shim_rhi, stage, start_slot + i, &bo->rhi_buf) == 0) {
            g_stat_cb_binds++;
            if (stage == FO4_RHI_STAGE_VERT) g_stat_vs_cb_binds++;
        }
    }
}
static void FO4_DX11_API fo4_dx11_ctx_ps_set_cbs(void* self, uint32_t s, uint32_t n, void* const* b) {
    (void)self; fo4_dx11_bind_cbs(FO4_RHI_STAGE_FRAG, s, n, b);
}
/* ID3D11DeviceContext::VSSetConstantBuffers (real D3D11 slot 7 -> stubs[4]) */
static void FO4_DX11_API fo4_dx11_ctx_vs_set_cbs(void* self, uint32_t s, uint32_t n, void* const* b) {
    (void)self; fo4_dx11_bind_cbs(FO4_RHI_STAGE_VERT, s, n, b);
}

typedef struct fo4_dx11_mapped_subres {
    void*    pData;
    uint32_t RowPitch;
    uint32_t DepthPitch;
} fo4_dx11_mapped_subres;

/* ID3D11DeviceContext::Map (vtable slot 14 -> stubs[11]) */
static int32_t FO4_DX11_API fo4_dx11_ctx_map(
    void* self, void* resource, uint32_t subres, uint32_t map_type, uint32_t flags, void* out_mapped) {
    (void)self; (void)subres; (void)map_type; (void)flags;
    if (!resource || !out_mapped) return FO4_DX11_E_POINTER;
    const fo4_dx11_object* obj = (const fo4_dx11_object*)resource;
    if (obj->kind != FO4_DX11_OBJ_BUFFER) return FO4_DX11_E_NOTIMPL;
    const fo4_dx11_buffer_obj* bo = (const fo4_dx11_buffer_obj*)obj;
    fo4_dx11_mapped_subres m;
    m.pData = bo->rhi_buf.cpu_ptr;
    m.RowPitch = (uint32_t)bo->rhi_buf.size;
    m.DepthPitch = (uint32_t)bo->rhi_buf.size;
    fo4_dx11_copy_bytes(out_mapped, &m, (uint32_t)sizeof(m));
    g_stat_maps++;
    return FO4_DX11_S_OK;
}

/* ID3D11DeviceContext::Unmap (vtable slot 15 -> stubs[12]) */
static void FO4_DX11_API fo4_dx11_ctx_unmap(void* self, void* resource, uint32_t subres) {
    (void)self; (void)resource; (void)subres;
}

/* ID3D11DeviceContext::DrawIndexedInstanced (vtable slot 20 -> stubs[17]) */
static void FO4_DX11_API fo4_dx11_ctx_draw_indexed_inst(
    void* self, uint32_t idx_per_inst, uint32_t inst_count, uint32_t start_idx, int32_t base_vtx, uint32_t start_inst) {
    (void)self; (void)start_inst;
    if (!g_shim_rhi || idx_per_inst == 0u || inst_count == 0u) return;
    if (fo4_rhi_draw_indexed(g_shim_rhi, idx_per_inst, start_idx, base_vtx) == 0) g_stat_draws_indexed++;
}

/* ID3D11DeviceContext::DrawInstanced (vtable slot 21 -> stubs[18]) */
static void FO4_DX11_API fo4_dx11_ctx_draw_inst(
    void* self, uint32_t vtx_per_inst, uint32_t inst_count, uint32_t start_vtx, uint32_t start_inst) {
    (void)self; (void)start_inst;
    if (!g_shim_rhi || vtx_per_inst == 0u || inst_count == 0u) return;
    if (fo4_rhi_draw(g_shim_rhi, vtx_per_inst, start_vtx) == 0) g_stat_draws++;
}

static void FO4_DX11_API fo4_dx11_ctx_om_set_blend(void* self, void* state, const float factor[4], uint32_t mask) {
    (void)self; (void)factor; (void)mask;
    g_bound_blend = (const fo4_dx11_object*)state;
}
static void FO4_DX11_API fo4_dx11_ctx_om_set_ds(void* self, void* state, uint32_t stencil_ref) {
    (void)self; (void)stencil_ref;
    g_bound_ds = (const fo4_dx11_object*)state;
}
static void FO4_DX11_API fo4_dx11_ctx_rs_set_state(void* self, void* state) {
    (void)self;
    g_bound_rast = (const fo4_dx11_object*)state;
}
static void FO4_DX11_API fo4_dx11_ctx_rs_set_viewports(void* self, uint32_t count, const void* viewports) {
    (void)self;
    if (count > 0u) g_stat_viewports++;
    if (count > 0u && viewports && g_shim_rhi) {
        /* D3D11_VIEWPORT = 6 floats: TopLeftX, TopLeftY, Width, Height, MinDepth, MaxDepth */
        float vp[6];
        fo4_dx11_copy_bytes(vp, viewports, (uint32_t)sizeof(vp));
        (void)fo4_rhi_set_viewport(g_shim_rhi, vp[0], vp[1], vp[2], vp[3], vp[4], vp[5]);
    }
}
static void FO4_DX11_API fo4_dx11_ctx_rs_set_scissors(void* self, uint32_t count, const void* rects) {
    (void)self;
    if (count > 0u) g_stat_scissors++;
    if (count > 0u && rects && g_shim_rhi) {
        /* D3D11_RECT = 4 int32: left, top, right, bottom */
        int32_t r[4];
        fo4_dx11_copy_bytes(r, rects, (uint32_t)sizeof(r));
        (void)fo4_rhi_set_scissor(g_shim_rhi, r[0], r[1], r[2], r[3]);
    }
}
static void FO4_DX11_API fo4_dx11_ctx_copy_resource(void* self, void* dst_res, void* src_res) {
    (void)self;
    if (!dst_res || !src_res) return;
    fo4_dx11_object* dobj = (fo4_dx11_object*)dst_res;
    const fo4_dx11_object* sobj = (const fo4_dx11_object*)src_res;
    if (dobj->kind == FO4_DX11_OBJ_BUFFER && sobj->kind == FO4_DX11_OBJ_BUFFER) {
        fo4_dx11_buffer_obj* d = (fo4_dx11_buffer_obj*)dobj;
        const fo4_dx11_buffer_obj* s = (const fo4_dx11_buffer_obj*)sobj;
        if (d->rhi_buf.cpu_ptr && s->rhi_buf.cpu_ptr) {
            uint64_t n = d->rhi_buf.size < s->rhi_buf.size ? d->rhi_buf.size : s->rhi_buf.size;
            fo4_dx11_copy_bytes(d->rhi_buf.cpu_ptr, s->rhi_buf.cpu_ptr, (uint32_t)n);
            g_stat_updates++;
        }
    }
}
static void FO4_DX11_API fo4_dx11_ctx_update_subres(
    void* self, void* dst_res, uint32_t dst_subres, const void* dst_box,
    const void* src_data, uint32_t src_row_pitch, uint32_t src_depth_pitch) {
    (void)self; (void)dst_subres; (void)dst_box; (void)src_depth_pitch;
    if (!dst_res || !src_data) return;
    fo4_dx11_object* dobj = (fo4_dx11_object*)dst_res;
    if (dobj->kind == FO4_DX11_OBJ_BUFFER) {
        fo4_dx11_buffer_obj* d = (fo4_dx11_buffer_obj*)dobj;
        if (d->rhi_buf.cpu_ptr) {
            uint64_t n = (src_row_pitch > 0u && src_row_pitch < d->rhi_buf.size)
                ? (uint64_t)src_row_pitch : d->rhi_buf.size;
            fo4_dx11_copy_bytes(d->rhi_buf.cpu_ptr, src_data, (uint32_t)n);
            g_stat_updates++;
        }
    }
}

/* ID3D11Device::CreateBuffer (vtable slot 3 -> stubs[0]) */
static int32_t FO4_DX11_API fo4_dx11_device_create_buffer(
    void* self, const void* desc, const void* initial_data, void** out_buffer) {
    (void)self;
    if (!desc || !out_buffer) return FO4_DX11_E_POINTER;
    if (!g_shim_rhi) return FO4_DX11_E_FAIL;

    /* D3D11_BUFFER_DESC starts with UINT ByteWidth. */
    uint32_t byte_width = 0u;
    fo4_dx11_copy_bytes(&byte_width, desc, sizeof(byte_width));
    if (byte_width == 0u) return FO4_DX11_E_INVALIDARG;

    /* D3D11_SUBRESOURCE_DATA starts with const void* pSysMem. */
    const void* init_ptr = NULL;
    if (initial_data) {
        fo4_dx11_copy_bytes(&init_ptr, initial_data, (uint32_t)sizeof(init_ptr));
    }

    fo4_dx11_buffer_obj* slot = NULL;
    for (uint32_t i = 0u; i < FO4_DX11_MAX_BUFFERS; ++i) {
        if (!g_dx11_buffers[i].in_use) {
            slot = &g_dx11_buffers[i];
            break;
        }
    }
    if (!slot) return FO4_DX11_E_FAIL;

    fo4_dx11_zero_bytes(slot, (uint32_t)sizeof(*slot));
    int rc = fo4_rhi_create_buffer(g_shim_rhi, (uint64_t)byte_width, init_ptr, &slot->rhi_buf);
    if (rc != 0) return FO4_DX11_E_FAIL;

    slot->base.vtable = &g_shim_vtable;
    slot->base.refcount = 1u;
    slot->base.kind = FO4_DX11_OBJ_BUFFER;
    slot->in_use = 1u;
    *out_buffer = &slot->base;
    g_stat_buffers++;
    return FO4_DX11_S_OK;
}

/* ID3D11Device::CreateTexture2D (vtable slot 5 -> stubs[2]) */
static int32_t FO4_DX11_API fo4_dx11_device_create_texture2d(
    void* self, const void* desc, const void* initial_data, void** out_tex) {
    (void)self;
    (void)initial_data;
    if (!desc || !out_tex) return FO4_DX11_E_POINTER;
    if (!g_shim_rhi) return FO4_DX11_E_FAIL;

    /* D3D11_TEXTURE2D_DESC: Width @0, Height @4, MipLevels @8, ArraySize @12, Format @16. */
    uint32_t w = 0u, h = 0u, mips = 1u;
    fo4_dx11_copy_bytes(&w, desc, 4u);
    fo4_dx11_copy_bytes(&h, (const uint8_t*)desc + 4u, 4u);
    fo4_dx11_copy_bytes(&mips, (const uint8_t*)desc + 8u, 4u);
    if (w == 0u || h == 0u || w > 8192u || h > 8192u) return FO4_DX11_E_INVALIDARG;
    if (mips == 0u) mips = 1u;

    fo4_dx11_tex2d_obj* slot = NULL;
    for (uint32_t i = 0u; i < FO4_DX11_MAX_TEXTURES; ++i) {
        if (!g_dx11_textures[i].in_use) {
            slot = &g_dx11_textures[i];
            break;
        }
    }
    if (!slot) return FO4_DX11_E_FAIL;

    fo4_dx11_zero_bytes(slot, (uint32_t)sizeof(*slot));
    int rc = fo4_rhi_create_texture_2d(g_shim_rhi, w, h, mips, FO4_RHI_FMT_RGBA8_UNORM, &slot->rhi_tex);
    if (rc != 0) return FO4_DX11_E_FAIL;

    slot->base.vtable = &g_shim_vtable;
    slot->base.refcount = 1u;
    slot->base.kind = FO4_DX11_OBJ_TEX2D;
    slot->in_use = 1u;
    *out_tex = &slot->base;
    g_stat_textures++;
    return FO4_DX11_S_OK;
}

/* Helper to allocate a view object (SRV / RTV / DSV). */
static int32_t fo4_dx11_alloc_view(uint32_t kind, const void* resource, const void* desc, void** out_view) {
    if (!resource || !out_view) return FO4_DX11_E_POINTER;
    if (!g_shim_rhi) return FO4_DX11_E_FAIL;
    fo4_dx11_view_obj* slot = NULL;
    for (uint32_t i = 0u; i < FO4_DX11_MAX_VIEWS; ++i) {
        if (!g_dx11_views[i].in_use) {
            slot = &g_dx11_views[i];
            break;
        }
    }
    if (!slot) return FO4_DX11_E_FAIL;
    fo4_dx11_zero_bytes(slot, (uint32_t)sizeof(*slot));
    slot->base.vtable = &g_shim_vtable;
    slot->base.refcount = 1u;
    slot->base.kind = kind;
    slot->resource = (const fo4_dx11_object*)resource;
    if (desc) {
        fo4_dx11_copy_bytes(&slot->format, desc, sizeof(slot->format));
    }
    slot->in_use = 1u;
    *out_view = &slot->base;
    if (kind == FO4_DX11_OBJ_RTV) g_stat_rtvs++;
    else if (kind == FO4_DX11_OBJ_SRV) g_stat_srvs++;
    else if (kind == FO4_DX11_OBJ_DSV) g_stat_dsvs++;
    return FO4_DX11_S_OK;
}

/* ID3D11Device::CreateShaderResourceView (vtable slot 7 -> stubs[4]) */
static int32_t FO4_DX11_API fo4_dx11_device_create_srv(
    void* self, void* resource, const void* desc, void** out_srv) {
    (void)self;
    return fo4_dx11_alloc_view(FO4_DX11_OBJ_SRV, resource, desc, out_srv);
}

/* ID3D11Device::CreateUnorderedAccessView (vtable slot 8 -> stubs[5]) */
static int32_t FO4_DX11_API fo4_dx11_device_create_uav(
    void* self, void* resource, const void* desc, void** out_uav) {
    (void)self;
    return fo4_dx11_alloc_view(FO4_DX11_OBJ_UAV, resource, desc, out_uav);
}

/* ID3D11Device::CreateRenderTargetView (vtable slot 9 -> stubs[6]) */
static int32_t FO4_DX11_API fo4_dx11_device_create_rtv(
    void* self, void* resource, const void* desc, void** out_rtv) {
    (void)self;
    return fo4_dx11_alloc_view(FO4_DX11_OBJ_RTV, resource, desc, out_rtv);
}

/* ID3D11Device::CreateDepthStencilView (vtable slot 10 -> stubs[7]) */
static int32_t FO4_DX11_API fo4_dx11_device_create_dsv(
    void* self, void* resource, const void* desc, void** out_dsv) {
    (void)self;
    return fo4_dx11_alloc_view(FO4_DX11_OBJ_DSV, resource, desc, out_dsv);
}

/* ID3D11Device::CreateInputLayout (vtable slot 11 -> stubs[8]) */
static int32_t FO4_DX11_API fo4_dx11_device_create_input_layout(
    void* self, const void* descs, uint32_t num_elements,
    const void* bytecode, uint64_t bytecode_len, void** out_layout) {
    (void)self; (void)bytecode; (void)bytecode_len;
    if (!descs || !out_layout) return FO4_DX11_E_POINTER;
    if (num_elements == 0u || num_elements > FO4_RHI_MAX_VERTEX_ATTRIBS) return FO4_DX11_E_INVALIDARG;
    fo4_dx11_layout_obj* slot = NULL;
    for (uint32_t i = 0u; i < FO4_DX11_MAX_LAYOUTS; ++i) {
        if (!g_dx11_layouts[i].in_use) {
            slot = &g_dx11_layouts[i];
            break;
        }
    }
    if (!slot) return FO4_DX11_E_FAIL;
    fo4_dx11_zero_bytes(slot, (uint32_t)sizeof(*slot));
    slot->base.vtable = &g_shim_vtable;
    slot->base.refcount = 1u;
    slot->base.kind = FO4_DX11_OBJ_INPUT_LAYOUT;
    slot->num_elements = num_elements;
    slot->in_use = 1u;
    *out_layout = &slot->base;
    g_stat_input_layouts++;
    return FO4_DX11_S_OK;
}

static int32_t fo4_dx11_alloc_shader(
    uint32_t kind, fo4_rhi_shader_stage stage,
    const void* bytecode, uint64_t bytecode_len, void** out_shader) {
    if (!bytecode || !out_shader) return FO4_DX11_E_POINTER;
    if (bytecode_len == 0u) return FO4_DX11_E_INVALIDARG;
    if (!g_shim_rhi) return FO4_DX11_E_FAIL;
    fo4_dx11_shader_obj* slot = NULL;
    for (uint32_t i = 0u; i < FO4_DX11_MAX_SHADERS; ++i) {
        if (!g_dx11_shaders[i].in_use) {
            slot = &g_dx11_shaders[i];
            break;
        }
    }
    if (!slot) return FO4_DX11_E_FAIL;
    fo4_dx11_zero_bytes(slot, (uint32_t)sizeof(*slot));
    /* If caller passed precompiled Maxwell .dksh magic ("DKSH"), load it into deko3d directly. */
    const uint8_t* b = (const uint8_t*)bytecode;
    if (bytecode_len >= 4u && b[0] == 'D' && b[1] == 'K' && b[2] == 'S' && b[3] == 'H') {
        if (fo4_rhi_create_shader_dksh(g_shim_rhi, stage, bytecode, bytecode_len, &slot->rhi_shader) == 0) {
            slot->has_rhi_shader = 1u;
        }
    } else if (g_shader_pack) {
        /* p108: game DXBC bytecode -> F4SH v2 hash lookup -> compiled .dksh -> deko3d. */
        const uint32_t pack_stage = (stage == FO4_RHI_STAGE_VERT) ? FO4_SHADER_STAGE_VS : FO4_SHADER_STAGE_PS;
        const uint32_t hash = fo4_shader_pack_fnv1a32(bytecode, bytecode_len);
        const fo4_shader_entry* e = fo4_shader_pack_find_by_hash(g_shader_pack, pack_stage, hash);
        if (e) {
            const void* dk = fo4_shader_pack_get_bytes(g_shader_pack, e);
            if (dk && fo4_rhi_create_shader_dksh(g_shim_rhi, stage, dk, e->data_size, &slot->rhi_shader) == 0) {
                slot->has_rhi_shader = 1u;
                slot->fxp_offset = e->fxp_offset;
                g_stat_shader_matches++;
            }
        }
        if (!slot->has_rhi_shader) {
            g_stat_shader_misses++;
        }
    }
    slot->base.vtable = &g_shim_vtable;
    slot->base.refcount = 1u;
    slot->base.kind = kind;
    slot->stage = stage;
    slot->bytecode_len = bytecode_len;
    slot->in_use = 1u;
    *out_shader = &slot->base;
    g_stat_shaders++;
    return FO4_DX11_S_OK;
}

/* ID3D11Device::CreateVertexShader (vtable slot 12 -> stubs[9]) */
static int32_t FO4_DX11_API fo4_dx11_device_create_vs(
    void* self, const void* bytecode, uint64_t bytecode_len, void* linkage, void** out_vs) {
    (void)self; (void)linkage;
    return fo4_dx11_alloc_shader(FO4_DX11_OBJ_VS, FO4_RHI_STAGE_VERT, bytecode, bytecode_len, out_vs);
}

/* ID3D11Device::CreatePixelShader (vtable slot 15 -> stubs[12]) */
static int32_t FO4_DX11_API fo4_dx11_device_create_ps(
    void* self, const void* bytecode, uint64_t bytecode_len, void* linkage, void** out_ps) {
    (void)self; (void)linkage;
    return fo4_dx11_alloc_shader(FO4_DX11_OBJ_PS, FO4_RHI_STAGE_FRAG, bytecode, bytecode_len, out_ps);
}

/* ID3D11Device::CreateSamplerState (vtable slot 23 -> stubs[20]) */
static int32_t FO4_DX11_API fo4_dx11_device_create_sampler(
    void* self, const void* desc, void** out_sampler) {
    (void)self; (void)desc;
    if (!desc || !out_sampler) return FO4_DX11_E_POINTER;
    if (!g_shim_rhi) return FO4_DX11_E_FAIL;
    fo4_dx11_sampler_obj* slot = NULL;
    uint32_t idx = 0u;
    for (uint32_t i = 0u; i < FO4_DX11_MAX_SAMPLERS; ++i) {
        if (!g_dx11_samplers[i].in_use) {
            slot = &g_dx11_samplers[i];
            idx = i;
            break;
        }
    }
    if (!slot) return FO4_DX11_E_FAIL;
    fo4_dx11_zero_bytes(slot, (uint32_t)sizeof(*slot));
    fo4_rhi_sampler_desc_defaults(&slot->desc);
    slot->desc.min_filter = FO4_RHI_FILTER_LINEAR;
    slot->desc.mag_filter = FO4_RHI_FILTER_LINEAR;
    if (idx < FO4_RHI_MAX_SAMPLER_DESCRIPTORS) {
        (void)fo4_rhi_sampler_descriptor_initialize(g_shim_rhi, idx, &slot->desc);
    }
    slot->base.vtable = &g_shim_vtable;
    slot->base.refcount = 1u;
    slot->base.kind = FO4_DX11_OBJ_SAMPLER;
    slot->slot = idx;
    slot->in_use = 1u;
    *out_sampler = &slot->base;
    g_stat_samplers++;
    return FO4_DX11_S_OK;
}

/* p108: bind the currently selected game VS/PS pair to deko3d. */
static void fo4_dx11_rebind_shaders(void) {
    if (!g_shim_rhi) return;
    const fo4_rhi_shader* vs = (g_bound_vs && g_bound_vs->has_rhi_shader) ? &g_bound_vs->rhi_shader : NULL;
    const fo4_rhi_shader* ps = (g_bound_ps && g_bound_ps->has_rhi_shader) ? &g_bound_ps->rhi_shader : NULL;
    if (vs || ps) {
        (void)fo4_rhi_bind_shaders(g_shim_rhi, vs, ps);
    }
}

/* ID3D11DeviceContext::PSSetSamplers (real D3D11 slot 10 -> stubs[7]) */
static void FO4_DX11_API fo4_dx11_ctx_ps_set_samplers(
    void* self, uint32_t start_slot, uint32_t num_samplers, void* const* samplers) {
    (void)self;
    if (!samplers) return;
    for (uint32_t i = 0u; i < num_samplers && start_slot + i < FO4_DX11_MAX_SLOTS; ++i) {
        g_ps_samplers[start_slot + i] = samplers[i];
        g_stat_sampler_sets++;
    }
}

/* ID3D11DeviceContext::VSSetSamplers (real D3D11 slot 26 -> stubs[23]) */
static void FO4_DX11_API fo4_dx11_ctx_vs_set_samplers(
    void* self, uint32_t start_slot, uint32_t num_samplers, void* const* samplers) {
    (void)self;
    if (!samplers) return;
    for (uint32_t i = 0u; i < num_samplers && start_slot + i < FO4_DX11_MAX_SLOTS; ++i) {
        g_vs_samplers[start_slot + i] = samplers[i];
        g_stat_sampler_sets++;
    }
}

/* ID3D11DeviceContext::PSSetShaderResources (real D3D11 slot 8 -> stubs[5]) */
static void FO4_DX11_API fo4_dx11_ctx_ps_set_srvs(
    void* self, uint32_t start_slot, uint32_t num_views, void* const* views) {
    (void)self;
    if (!views) return;
    for (uint32_t i = 0u; i < num_views && start_slot + i < FO4_DX11_MAX_SLOTS; ++i) {
        g_ps_srvs[start_slot + i] = views[i];
        g_stat_srv_sets++;
    }
}

/* ID3D11DeviceContext::VSSetShaderResources (real D3D11 slot 25 -> stubs[22]) */
static void FO4_DX11_API fo4_dx11_ctx_vs_set_srvs(
    void* self, uint32_t start_slot, uint32_t num_views, void* const* views) {
    (void)self;
    if (!views) return;
    for (uint32_t i = 0u; i < num_views && start_slot + i < FO4_DX11_MAX_SLOTS; ++i) {
        g_vs_srvs[start_slot + i] = views[i];
        g_stat_srv_sets++;
    }
}

/* ID3D11DeviceContext::PSSetShader (real D3D11 slot 9 -> stubs[6]) */
static void FO4_DX11_API fo4_dx11_ctx_ps_set_shader(
    void* self, void* ps, void* const* class_instances, uint32_t num_instances) {
    (void)self; (void)class_instances; (void)num_instances;
    g_stat_ps_sets++;
    if (!ps) {
        g_bound_ps = NULL;
        fo4_dx11_rebind_shaders();
        return;
    }
    const fo4_dx11_object* obj = (const fo4_dx11_object*)ps;
    if (obj->kind != FO4_DX11_OBJ_PS) return;
    g_bound_ps = (const fo4_dx11_shader_obj*)obj;
    fo4_dx11_rebind_shaders();
}

/* ID3D11DeviceContext::VSSetShader (real D3D11 slot 11 -> stubs[8]) */
static void FO4_DX11_API fo4_dx11_ctx_vs_set_shader(
    void* self, void* vs, void* const* class_instances, uint32_t num_instances) {
    (void)self; (void)class_instances; (void)num_instances;
    g_stat_vs_sets++;
    if (!vs) {
        g_bound_vs = NULL;
        fo4_dx11_rebind_shaders();
        return;
    }
    const fo4_dx11_object* obj = (const fo4_dx11_object*)vs;
    if (obj->kind != FO4_DX11_OBJ_VS) return;
    g_bound_vs = (const fo4_dx11_shader_obj*)obj;
    fo4_dx11_rebind_shaders();
}

/* ID3D11DeviceContext::DrawIndexed (vtable slot 12 -> stubs[9]) */
static void FO4_DX11_API fo4_dx11_ctx_draw_indexed(
    void* self, uint32_t index_count, uint32_t start_index, int32_t base_vertex) {
    (void)self;
    if (!g_shim_rhi || index_count == 0u) return;
    if (fo4_rhi_draw_indexed(g_shim_rhi, index_count, start_index, base_vertex) == 0) {
        g_stat_draws_indexed++;
    }
}

/* ID3D11DeviceContext::Draw (vtable slot 13 -> stubs[10]) */
static void FO4_DX11_API fo4_dx11_ctx_draw(void* self, uint32_t vertex_count, uint32_t start_vertex) {
    (void)self;
    if (!g_shim_rhi || vertex_count == 0u) return;
    if (fo4_rhi_draw(g_shim_rhi, vertex_count, start_vertex) == 0) {
        g_stat_draws++;
    }
}

/* ID3D11DeviceContext::IASetInputLayout (vtable slot 17 -> stubs[14]) */
static void FO4_DX11_API fo4_dx11_ctx_ia_set_input_layout(void* self, void* layout) {
    (void)self;
    g_stat_layout_sets++;
    if (!layout) {
        g_bound_layout = NULL;
        return;
    }
    const fo4_dx11_object* obj = (const fo4_dx11_object*)layout;
    if (obj->kind == FO4_DX11_OBJ_INPUT_LAYOUT) {
        g_bound_layout = (const fo4_dx11_layout_obj*)obj;
    }
}

/* ID3D11DeviceContext::IASetVertexBuffers (vtable slot 18 -> stubs[15]) */
static void FO4_DX11_API fo4_dx11_ctx_ia_set_vbs(
    void* self, uint32_t start_slot, uint32_t num_buffers,
    void* const* buffers, const uint32_t* strides, const uint32_t* offsets) {
    (void)self; (void)start_slot; (void)strides;
    if (!g_shim_rhi || num_buffers == 0u || !buffers || !buffers[0]) return;
    const fo4_dx11_object* obj = (const fo4_dx11_object*)buffers[0];
    if (obj->kind != FO4_DX11_OBJ_BUFFER) return;
    const fo4_dx11_buffer_obj* bo = (const fo4_dx11_buffer_obj*)obj;
    uint32_t off = offsets ? offsets[0] : 0u;
    if (off >= bo->rhi_buf.size) return;
    (void)fo4_rhi_bind_vertex_buffer(g_shim_rhi, &bo->rhi_buf, off, (uint32_t)(bo->rhi_buf.size - off));
}

/* ID3D11DeviceContext::IASetIndexBuffer (vtable slot 19 -> stubs[16]) */
static void FO4_DX11_API fo4_dx11_ctx_ia_set_ib(
    void* self, void* buffer, uint32_t format, uint32_t offset) {
    (void)self;
    if (!g_shim_rhi || !buffer) return;
    const fo4_dx11_object* obj = (const fo4_dx11_object*)buffer;
    if (obj->kind != FO4_DX11_OBJ_BUFFER) return;
    const fo4_dx11_buffer_obj* bo = (const fo4_dx11_buffer_obj*)obj;
    /* DXGI_FORMAT_R32_UINT = 42, DXGI_FORMAT_R16_UINT = 57 */
    int is_u32 = (format == 42u) ? 1 : 0;
    (void)fo4_rhi_bind_index_buffer(g_shim_rhi, &bo->rhi_buf, offset, is_u32);
}

/* ID3D11DeviceContext::IASetPrimitiveTopology (vtable slot 24 -> stubs[21]) */
static void FO4_DX11_API fo4_dx11_ctx_ia_set_topology(void* self, uint32_t topology) {
    (void)self;
    g_bound_topology = topology;
    g_stat_topology_sets++;
}

/* ID3D11DeviceContext::OMSetRenderTargets (vtable slot 33 -> stubs[30]) */
static void FO4_DX11_API fo4_dx11_ctx_om_set_rts(
    void* self, uint32_t num_views, void* const* rtvs, void* dsv) {
    (void)self;
    g_bound_rtv = (num_views > 0u && rtvs && rtvs[0] &&
                   ((const fo4_dx11_object*)rtvs[0])->kind == FO4_DX11_OBJ_RTV)
                  ? (const fo4_dx11_view_obj*)rtvs[0] : NULL;
    g_bound_dsv = (dsv && ((const fo4_dx11_object*)dsv)->kind == FO4_DX11_OBJ_DSV)
                  ? (const fo4_dx11_view_obj*)dsv : NULL;
    g_stat_rt_sets++;
}

/* ID3D11DeviceContext::ClearDepthStencilView (vtable slot 53 -> stubs[50]) */
static void FO4_DX11_API fo4_dx11_ctx_clear_dsv(
    void* self, void* dsv, uint32_t clear_flags, float depth, uint8_t stencil) {
    (void)self; (void)dsv;
    if (!g_shim_rhi) return;
    if (fo4_rhi_clear_depth_stencil(g_shim_rhi, clear_flags, depth, stencil) == 0) {
        g_stat_dsv_clears++;
    }
}

/* ID3D11DeviceContext::ClearState (compiled game ABI slot 9 -> stubs[6]) */
static void FO4_DX11_API fo4_dx11_ctx_clear_state(void* self) {
    (void)self;
    g_bound_vs = NULL;
    g_bound_ps = NULL;
    g_bound_layout = NULL;
    g_bound_rtv = NULL;
    g_bound_dsv = NULL;
    g_bound_blend = NULL;
    g_bound_ds = NULL;
    g_bound_rast = NULL;
    g_bound_topology = 0u;
    fo4_dx11_zero_bytes(g_ps_srvs, (uint32_t)sizeof(g_ps_srvs));
    fo4_dx11_zero_bytes(g_vs_srvs, (uint32_t)sizeof(g_vs_srvs));
    fo4_dx11_zero_bytes(g_ps_samplers, (uint32_t)sizeof(g_ps_samplers));
    fo4_dx11_zero_bytes(g_vs_samplers, (uint32_t)sizeof(g_vs_samplers));
}

/* ID3D11DeviceContext::Flush (real D3D11 slot 111 -> stubs[108]) */
static void FO4_DX11_API fo4_dx11_ctx_flush(void* self) {
    (void)self;
}

/* ID3D11DeviceContext::GetData (compiled game ABI slot 11 -> stubs[8], real DX11 slot 29 -> stubs[26]) */
static int32_t FO4_DX11_API fo4_dx11_ctx_get_data(
    void* self, void* async_obj, void* data, uint32_t data_size, uint32_t flags) {
    (void)self; (void)async_obj; (void)flags;
    if (!data || data_size == 0u) return FO4_DX11_E_POINTER;
    fo4_dx11_zero_bytes(data, data_size);
    if (data_size >= 4u) {
        /* Report query completion (D3D11_QUERY_EVENT returns BOOL TRUE) so
         * synchronous GetData spin loops in the compiled units terminate. */
        const uint32_t done = 1u;
        fo4_dx11_copy_bytes(data, &done, 4u);
    }
    return FO4_DX11_S_OK;
}

/* ID3D11DeviceContext::Begin / End (real DX11 slots 27/28 -> stubs[24]/[25]) */
static void FO4_DX11_API fo4_dx11_ctx_begin(void* self, void* async_obj) {
    (void)self; (void)async_obj;
}
static void FO4_DX11_API fo4_dx11_ctx_end(void* self, void* async_obj) {
    (void)self; (void)async_obj;
}

/* ID3D11DeviceContext::ClearRenderTargetView (vtable slot 50 -> stubs[47]).
 * p109: inside an open frame this clears the bound deko3d color target; if called
 * outside a frame (p031/p064 contract) it opens one with the given clear color. */
static void FO4_DX11_API fo4_dx11_ctx_clear_rtv(void* self, void* rtv, const float color_rgba[4]) {
    (void)self;
    (void)rtv;
    if (!g_shim_rhi || !color_rgba) return;
    int rc = fo4_rhi_clear_color(g_shim_rhi, color_rgba[0], color_rgba[1], color_rgba[2], color_rgba[3]);
    if (rc != 0) {
        rc = fo4_rhi_begin_frame(g_shim_rhi, color_rgba[0], color_rgba[1], color_rgba[2], color_rgba[3]);
    }
    if (rc == 0) {
        g_stat_clears++;
    }
}

static void fo4_dx11_objects_init(void) {
    if (g_shim_objects_ready) {
        return;
    }
    g_shim_vtable.query_interface = fo4_dx11_query_interface;
    g_shim_vtable.add_ref = fo4_dx11_add_ref;
    g_shim_vtable.release = fo4_dx11_release;
    for (uint32_t i = 0u; i < FO4_DX11_STUB_SLOTS; ++i) {
        g_shim_vtable.stubs[i] = fo4_dx11_stub;
    }
    fo4_dx11_copy_bytes(&g_swapchain_vtable, &g_shim_vtable, (uint32_t)sizeof(g_shim_vtable));
    fo4_dx11_copy_bytes(&g_device_vtable, &g_shim_vtable, (uint32_t)sizeof(g_shim_vtable));
    fo4_dx11_copy_bytes(&g_context_vtable, &g_shim_vtable, (uint32_t)sizeof(g_shim_vtable));
    fo4_dx11_copy_bytes(&g_dxgi_device_vtable, &g_shim_vtable, (uint32_t)sizeof(g_shim_vtable));
    fo4_dx11_copy_bytes(&g_dxgi_adapter_vtable, &g_shim_vtable, (uint32_t)sizeof(g_shim_vtable));
    fo4_dx11_copy_bytes(&g_dxgi_factory_vtable, &g_shim_vtable, (uint32_t)sizeof(g_shim_vtable));

    /* IDXGISwapChain ABI (dxgi.h / real DXGI): GetDevice=slot7/stubs[4], Present=slot8/stubs[5],
     * GetBuffer=slot9/stubs[6], SetFullscreenState=slot10/stubs[7], GetFullscreenState=slot11/stubs[8],
     * GetDesc=slot12/stubs[9], ResizeBuffers=slot13/stubs[10], ResizeTarget=slot14/stubs[11]. */
    g_swapchain_vtable.stubs[4] = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_swapchain_get_device;
    g_swapchain_vtable.stubs[5] = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_swapchain_present;
    g_swapchain_vtable.stubs[6] = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_swapchain_get_buffer;
    g_swapchain_vtable.stubs[7] = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_swapchain_set_fullscreen_state;
    g_swapchain_vtable.stubs[8] = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_swapchain_get_fullscreen_state;
    g_swapchain_vtable.stubs[9] = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_swapchain_get_desc;
    g_swapchain_vtable.stubs[10] = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_swapchain_resize_buffers;
    g_swapchain_vtable.stubs[11] = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_swapchain_resize_target;

    /* DXGI device/adapter/factory (IDXGIObject::GetParent = slot6/stubs[3],
     * IDXGIFactory::MakeWindowAssociation = slot8/stubs[5],
     * IDXGIFactory::CreateSwapChain = slot10/stubs[7]). */
    g_dxgi_device_vtable.stubs[3] = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_dxgi_get_parent;
    g_dxgi_adapter_vtable.stubs[3] = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_dxgi_get_parent;
    g_dxgi_factory_vtable.stubs[3] = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_dxgi_get_parent;
    g_dxgi_factory_vtable.stubs[5] = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_dxgi_make_window_assoc;
    g_dxgi_factory_vtable.stubs[7] = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_dxgi_create_swapchain;

    /* Shared shim vtable slot 3 = ID3D11Texture2D::GetDesc. */
    g_shim_vtable.stubs[0] = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_tex2d_get_desc;

    g_device_vtable.stubs[0]    = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_device_create_buffer;
    g_device_vtable.stubs[2]    = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_device_create_texture2d;
    g_device_vtable.stubs[3]    = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_device_create_texture3d;
    g_device_vtable.stubs[4]    = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_device_create_srv;
    g_device_vtable.stubs[5]    = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_device_create_uav;
    g_device_vtable.stubs[6]    = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_device_create_rtv;
    g_device_vtable.stubs[7]    = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_device_create_dsv;
    g_device_vtable.stubs[8]    = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_device_create_input_layout;
    g_device_vtable.stubs[9]    = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_device_create_vs;
    g_device_vtable.stubs[12]   = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_device_create_ps;
    g_device_vtable.stubs[17]   = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_device_create_blend;
    g_device_vtable.stubs[18]   = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_device_create_ds;
    g_device_vtable.stubs[19]   = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_device_create_rast;
    g_device_vtable.stubs[20]   = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_device_create_sampler;
    g_device_vtable.stubs[21]   = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_device_create_query;

    /* p108: ID3D11DeviceContext now uses the real D3D11 vtable order (slots
     * 3..114, see platform/include/d3d11.h and the decompiled local
     * DeviceContext classes). Shim maps vtable slot N -> stubs[N - 3]. */
    /*   3 GetDevice..6 SetPrivateDataInterface -> stubs[0..3] remain stubs */
    g_context_vtable.stubs[4]   = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_vs_set_cbs;   /* 7  VSSetConstantBuffers */
    g_context_vtable.stubs[5]   = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_ps_set_srvs;  /* 8  PSSetShaderResources */
    g_context_vtable.stubs[6]   = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_ps_set_shader; /* 9 PSSetShader */
    g_context_vtable.stubs[7]   = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_ps_set_samplers; /* 10 PSSetSamplers */
    g_context_vtable.stubs[8]   = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_vs_set_shader; /* 11 VSSetShader */
    g_context_vtable.stubs[9]   = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_draw_indexed; /* 12 DrawIndexed */
    g_context_vtable.stubs[10]  = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_draw;         /* 13 Draw */
    g_context_vtable.stubs[11]  = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_map;          /* 14 Map */
    g_context_vtable.stubs[12]  = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_unmap;        /* 15 Unmap */
    g_context_vtable.stubs[13]  = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_ps_set_cbs;   /* 16 PSSetConstantBuffers */
    g_context_vtable.stubs[14]  = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_ia_set_input_layout; /* 17 IASetInputLayout */
    g_context_vtable.stubs[15]  = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_ia_set_vbs;   /* 18 IASetVertexBuffers */
    g_context_vtable.stubs[16]  = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_ia_set_ib;    /* 19 IASetIndexBuffer */
    g_context_vtable.stubs[17]  = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_draw_indexed_inst; /* 20 DrawIndexedInstanced */
    g_context_vtable.stubs[18]  = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_draw_inst;    /* 21 DrawInstanced */
    /*   22 GSSetConstantBuffers, 23 GSSetShader -> remain stubs */
    g_context_vtable.stubs[21]  = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_ia_set_topology; /* 24 IASetPrimitiveTopology */
    g_context_vtable.stubs[22]  = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_vs_set_srvs;  /* 25 VSSetShaderResources */
    g_context_vtable.stubs[23]  = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_vs_set_samplers; /* 26 VSSetSamplers */
    g_context_vtable.stubs[24]  = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_begin;        /* 27 Begin */
    g_context_vtable.stubs[25]  = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_end;          /* 28 End */
    g_context_vtable.stubs[26]  = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_get_data;     /* 29 GetData */
    g_context_vtable.stubs[30]  = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_om_set_rts;   /* 33 OMSetRenderTargets */
    g_context_vtable.stubs[32]  = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_om_set_blend; /* 35 OMSetBlendState */
    g_context_vtable.stubs[33]  = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_om_set_ds;    /* 36 OMSetDepthStencilState */
    g_context_vtable.stubs[40]  = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_rs_set_state; /* 43 RSSetState */
    g_context_vtable.stubs[41]  = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_rs_set_viewports; /* 44 RSSetViewports */
    g_context_vtable.stubs[42]  = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_rs_set_scissors;  /* 45 RSSetScissorRects */
    g_context_vtable.stubs[44]  = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_copy_resource; /* 47 CopyResource */
    g_context_vtable.stubs[45]  = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_update_subres; /* 48 UpdateSubresource */
    g_context_vtable.stubs[47]  = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_clear_rtv;    /* 50 ClearRenderTargetView */
    g_context_vtable.stubs[50]  = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_clear_dsv;    /* 53 ClearDepthStencilView */
    /*   63..70 DS/CS set* -> remain stubs (safe no-ops) */
    g_context_vtable.stubs[107] = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_clear_state;  /* 110 ClearState */
    g_context_vtable.stubs[108] = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_flush;        /* 111 Flush */

    fo4_dx11_object* objs[7] = {
        &g_swapchain_obj, &g_device_obj, &g_context_obj, &g_factory_obj,
        &g_dxgi_device_obj, &g_dxgi_adapter_obj, &g_dxgi_factory_obj
    };
    const fo4_dx11_vtable* vtbls[7] = {
        &g_swapchain_vtable, &g_device_vtable, &g_context_vtable, &g_dxgi_factory_vtable,
        &g_dxgi_device_vtable, &g_dxgi_adapter_vtable, &g_dxgi_factory_vtable
    };
    const uint32_t kinds[7] = {
        FO4_DX11_OBJ_SWAPCHAIN, FO4_DX11_OBJ_DEVICE, FO4_DX11_OBJ_CONTEXT, FO4_DX11_OBJ_FACTORY,
        FO4_DX11_OBJ_DXGI_DEVICE, FO4_DX11_OBJ_DXGI_ADAPTER, FO4_DX11_OBJ_FACTORY
    };
    for (uint32_t i = 0u; i < 7u; ++i) {
        objs[i]->vtable = vtbls[i];
        objs[i]->refcount = 1u;
        objs[i]->kind = kinds[i];
    }
    g_shim_objects_ready = 1;
}

int32_t FO4_DX11_API D3D11CreateDeviceAndSwapChain(
    void* adapter, uint32_t driver_type, void* software, uint32_t flags,
    const void* feature_levels, uint32_t feature_level_count,
    uint32_t sdk_version, const void* swap_chain_desc,
    void** out_swap_chain, void** out_device,
    void* out_feature_level, void** out_immediate_context) {
    (void)adapter;
    (void)driver_type;
    (void)software;
    (void)flags;
    (void)feature_levels;
    (void)feature_level_count;
    (void)sdk_version;
    fo4_dx11_objects_init();

    uint32_t width = FO4_RHI_DEFAULT_W;
    uint32_t height = FO4_RHI_DEFAULT_H;
    if (swap_chain_desc) {
        /* DXGI_SWAP_CHAIN_DESC begins with DXGI_MODE_DESC { Width, Height, ... }. */
        uint32_t w = 0u;
        uint32_t h = 0u;
        fo4_dx11_copy_bytes(&w, swap_chain_desc, sizeof(w));
        fo4_dx11_copy_bytes(&h, (const uint8_t*)swap_chain_desc + sizeof(w), sizeof(h));
        if (w > 0u && w <= 8192u) {
            width = w;
        }
        if (h > 0u && h <= 8192u) {
            height = h;
        }
    }

    if (!g_shim_rhi) {
        fo4_rhi_config cfg;
        fo4_dx11_zero_bytes(&cfg, (uint32_t)sizeof(cfg));
        cfg.width = width;
        cfg.height = height;
        cfg.cmd_mem_bytes = FO4_RHI_CMD_MEM_BYTES;
        cfg.gpu_pool_bytes = 64u * 1024u * 1024u;
        cfg.swap_interval = 2u;
        fo4_rhi_context* ctx = NULL;
        int rc = fo4_rhi_init(&cfg, &ctx);
        if (rc != 0 || !ctx) {
            if (out_swap_chain) { *out_swap_chain = NULL; }
            if (out_device) { *out_device = NULL; }
            if (out_immediate_context) { *out_immediate_context = NULL; }
            return FO4_DX11_E_FAIL;
        }
        g_shim_rhi = ctx;
        g_shim_owns_rhi = 1;
        g_shim_width = width;
        g_shim_height = height;
    }

    if (out_swap_chain) { *out_swap_chain = &g_swapchain_obj; }
    if (out_device) { *out_device = &g_device_obj; }
    if (out_immediate_context) { *out_immediate_context = &g_context_obj; }
    if (out_feature_level) {
        const uint32_t level = 0xB000u; /* D3D_FEATURE_LEVEL_11_0 */
        fo4_dx11_copy_bytes(out_feature_level, &level, sizeof(level));
    }
    return FO4_DX11_S_OK;
}

int32_t FO4_DX11_API CreateDXGIFactory(const void* riid, void** out_factory) {
    (void)riid;
    fo4_dx11_objects_init();
    if (!out_factory) {
        return FO4_DX11_E_POINTER;
    }
    if (g_factory_created) {
        g_factory_obj.refcount++;
    }
    g_factory_created = 1;
    *out_factory = &g_factory_obj;
    return FO4_DX11_S_OK;
}

/* p105: /alternatename target for BSGraphics::WaitBufferUntilReady used by the
 * compiled game DrawTriShape. Shim buffers are CPU-mapped and always ready. */
void f4nx_wait_buffer_ready(const void* buffer, const void* context) {
    (void)buffer;
    (void)context;
}

/* p106: Renderer::Begin path. These five callees have no definition in the
 * decomp units (L2 no_definition traps); shim buffers are CPU-mapped and the
 * renderer is the Switch deko3d swapchain, so they reduce to state resets. */
void f4nx_update_pending_buffer_status(void* renderer) {
    (void)renderer;
}

void f4nx_shadow_state_invalidate(void* state) {
    if (state) {
        *(uint32_t*)state = 0u;
    }
}

void f4nx_rt_set_framebuffer_props(void* manager, const void* props) {
    (void)manager;
    (void)props;
}

void f4nx_flush_commands(void* self, void* head, void* context) {
    (void)self;
    (void)head;
    (void)context;
}

void f4nx_process_deferred_texture_copies(void* self, void* context) {
    (void)self;
    (void)context;
}

/* p109: RenderTargetManager::QCurrentPlatformRenderTarget / QCurrentPlatformDepthStencilTarget
 * overrides (L2 no_definition traps). The slice binds the swapchain color + Z24S8 depth
 * images as the single platform target, index 0. */
int32_t f4nx_current_render_target(void* self) {
    (void)self;
    return 0;
}

int32_t f4nx_current_depth_target(void* self) {
    (void)self;
    return 0;
}

fo4_rhi_context* fo4_dx11_shim_get_rhi(void) {
    return g_shim_rhi;
}

void fo4_dx11_shim_attach_rhi(fo4_rhi_context* ctx, uint32_t width, uint32_t height) {
    fo4_dx11_objects_init();
    g_shim_rhi = ctx;
    g_shim_owns_rhi = 0;
    g_shim_width = width;
    g_shim_height = height;
}

void fo4_dx11_shim_set_shader_pack(const struct fo4_shader_pack* pack) {
    g_shader_pack = pack;
}

void fo4_dx11_shim_get_stats(uint32_t* out_buffers, uint32_t* out_clears, uint32_t* out_presents) {
    if (out_buffers) *out_buffers = g_stat_buffers;
    if (out_clears) *out_clears = g_stat_clears;
    if (out_presents) *out_presents = g_stat_presents;
}

void fo4_dx11_shim_get_stats_ex(uint32_t* out_buffers, uint32_t* out_textures, uint32_t* out_draws, uint32_t* out_clears, uint32_t* out_presents) {
    if (out_buffers) *out_buffers = g_stat_buffers;
    if (out_textures) *out_textures = g_stat_textures;
    if (out_draws) *out_draws = g_stat_draws;
    if (out_clears) *out_clears = g_stat_clears;
    if (out_presents) *out_presents = g_stat_presents;
}

void fo4_dx11_shim_get_stats_v2(fo4_dx11_stats* out_stats) {
    if (!out_stats) return;
    out_stats->buffers = g_stat_buffers;
    out_stats->textures = g_stat_textures;
    out_stats->rtvs = g_stat_rtvs;
    out_stats->srvs = g_stat_srvs;
    out_stats->dsvs = g_stat_dsvs;
    out_stats->shaders = g_stat_shaders;
    out_stats->samplers = g_stat_samplers;
    out_stats->input_layouts = g_stat_input_layouts;
    out_stats->blend_states = g_stat_blend_states;
    out_stats->ds_states = g_stat_ds_states;
    out_stats->rast_states = g_stat_rast_states;
    out_stats->queries = g_stat_queries;
    out_stats->maps = g_stat_maps;
    out_stats->updates = g_stat_updates;
    out_stats->cb_binds = g_stat_cb_binds;
    out_stats->viewports = g_stat_viewports;
    out_stats->scissors = g_stat_scissors;
    out_stats->get_buffers = g_stat_get_buffers;
    out_stats->resizes = g_stat_resizes;
    out_stats->draws = g_stat_draws;
    out_stats->draws_indexed = g_stat_draws_indexed;
    out_stats->clears = g_stat_clears;
    out_stats->presents = g_stat_presents;
    out_stats->dsv_clears = g_stat_dsv_clears;
    out_stats->rt_sets = g_stat_rt_sets;
    out_stats->shader_pack_attached = (g_shader_pack != NULL) ? 1u : 0u;
    out_stats->shader_matches = g_stat_shader_matches;
    out_stats->shader_misses = g_stat_shader_misses;
    out_stats->vs_sets = g_stat_vs_sets;
    out_stats->ps_sets = g_stat_ps_sets;
    out_stats->layout_sets = g_stat_layout_sets;
    out_stats->topology_sets = g_stat_topology_sets;
    out_stats->vs_cb_binds = g_stat_vs_cb_binds;
    out_stats->srv_sets = g_stat_srv_sets;
    out_stats->sampler_sets = g_stat_sampler_sets;
}

int fo4_dx11_shim_get_swap_size(uint32_t* out_width, uint32_t* out_height) {
    if (!g_shim_rhi || !out_width || !out_height) {
        return -1;
    }
    *out_width = g_shim_width;
    *out_height = g_shim_height;
    return 0;
}

int fo4_dx11_shim_shutdown(void) {
    if (g_shim_rhi && g_shim_owns_rhi) {
        fo4_rhi_shutdown(g_shim_rhi);
    }
    g_shim_rhi = NULL;
    g_shim_owns_rhi = 0;
    g_shim_width = 0u;
    g_shim_height = 0u;
    g_stat_buffers = 0u;
    g_stat_textures = 0u;
    g_stat_rtvs = 0u;
    g_stat_srvs = 0u;
    g_stat_dsvs = 0u;
    g_stat_shaders = 0u;
    g_stat_samplers = 0u;
    g_stat_input_layouts = 0u;
    g_stat_blend_states = 0u;
    g_stat_ds_states = 0u;
    g_stat_rast_states = 0u;
    g_stat_queries = 0u;
    g_stat_maps = 0u;
    g_stat_updates = 0u;
    g_stat_cb_binds = 0u;
    g_stat_viewports = 0u;
    g_stat_scissors = 0u;
    g_stat_get_buffers = 0u;
    g_stat_resizes = 0u;
    g_stat_draws = 0u;
    g_stat_draws_indexed = 0u;
    g_stat_clears = 0u;
    g_stat_presents = 0u;
    g_stat_dsv_clears = 0u;
    g_stat_rt_sets = 0u;
    g_stat_shader_matches = 0u;
    g_stat_shader_misses = 0u;
    g_stat_vs_sets = 0u;
    g_stat_ps_sets = 0u;
    g_stat_layout_sets = 0u;
    g_stat_topology_sets = 0u;
    g_stat_vs_cb_binds = 0u;
    g_stat_srv_sets = 0u;
    g_stat_sampler_sets = 0u;
    g_shader_pack = NULL;
    fo4_dx11_zero_bytes(g_ps_srvs, (uint32_t)sizeof(g_ps_srvs));
    fo4_dx11_zero_bytes(g_vs_srvs, (uint32_t)sizeof(g_vs_srvs));
    fo4_dx11_zero_bytes(g_ps_samplers, (uint32_t)sizeof(g_ps_samplers));
    fo4_dx11_zero_bytes(g_vs_samplers, (uint32_t)sizeof(g_vs_samplers));
    g_bound_vs = NULL;
    g_bound_ps = NULL;
    g_bound_layout = NULL;
    g_bound_rtv = NULL;
    g_bound_dsv = NULL;
    g_bound_blend = NULL;
    g_bound_ds = NULL;
    g_bound_rast = NULL;
    g_bound_topology = 0u;
    g_dx11_state_count = 0u;
    fo4_dx11_zero_bytes(g_dx11_buffers, (uint32_t)sizeof(g_dx11_buffers));
    fo4_dx11_zero_bytes(g_dx11_textures, (uint32_t)sizeof(g_dx11_textures));
    fo4_dx11_zero_bytes(g_dx11_views, (uint32_t)sizeof(g_dx11_views));
    fo4_dx11_zero_bytes(g_dx11_shaders, (uint32_t)sizeof(g_dx11_shaders));
    fo4_dx11_zero_bytes(g_dx11_samplers, (uint32_t)sizeof(g_dx11_samplers));
    fo4_dx11_zero_bytes(g_dx11_layouts, (uint32_t)sizeof(g_dx11_layouts));
    fo4_dx11_zero_bytes(g_dx11_states, (uint32_t)sizeof(g_dx11_states));
    fo4_dx11_zero_bytes(&g_dx11_backbuffer, (uint32_t)sizeof(g_dx11_backbuffer));
    return 0;
}
