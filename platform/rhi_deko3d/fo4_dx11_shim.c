#include "fo4_dx11_shim.h"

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
static fo4_dx11_object g_swapchain_obj;
static fo4_dx11_object g_device_obj;
static fo4_dx11_object g_context_obj;
static fo4_dx11_object g_factory_obj;
static int g_shim_objects_ready;
static int g_factory_created;
static fo4_rhi_context* g_shim_rhi;
static int g_shim_owns_rhi;
static uint32_t g_shim_width;
static uint32_t g_shim_height;
static uint32_t g_stat_buffers;
static uint32_t g_stat_textures;
static uint32_t g_stat_draws;
static uint32_t g_stat_clears;
static uint32_t g_stat_presents;

#define FO4_DX11_MAX_BUFFERS  64u
#define FO4_DX11_MAX_TEXTURES 32u
#define FO4_DX11_OBJ_BUFFER   5u
#define FO4_DX11_OBJ_TEX2D    6u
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
static fo4_dx11_buffer_obj g_dx11_buffers[FO4_DX11_MAX_BUFFERS];
static fo4_dx11_tex2d_obj  g_dx11_textures[FO4_DX11_MAX_TEXTURES];

static int32_t FO4_DX11_API fo4_dx11_query_interface(void* self, const void* riid, void** out) {
    fo4_dx11_object* obj = (fo4_dx11_object*)self;
    (void)riid;
    if (!obj || !out) {
        return FO4_DX11_E_POINTER;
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

/* IDXGISwapChain::Present (vtable slot 8 -> stubs[5]) */
static int32_t FO4_DX11_API fo4_dx11_swapchain_present(void* self, uint32_t sync_interval, uint32_t flags) {
    (void)self;
    (void)sync_interval;
    (void)flags;
    if (!g_shim_rhi) return FO4_DX11_E_FAIL;
    int rc = fo4_rhi_end_frame(g_shim_rhi);
    if (rc == 0) g_stat_presents++;
    return (rc == 0) ? FO4_DX11_S_OK : FO4_DX11_E_FAIL;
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

/* ID3D11DeviceContext::Draw (vtable slot 13 -> stubs[10]) */
static void FO4_DX11_API fo4_dx11_ctx_draw(void* self, uint32_t vertex_count, uint32_t start_vertex) {
    (void)self;
    if (!g_shim_rhi || vertex_count == 0u) return;
    if (fo4_rhi_draw(g_shim_rhi, vertex_count, start_vertex) == 0) {
        g_stat_draws++;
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

/* ID3D11DeviceContext::ClearRenderTargetView (vtable slot 50 -> stubs[47]) */
static void FO4_DX11_API fo4_dx11_ctx_clear_rtv(void* self, void* rtv, const float color_rgba[4]) {
    (void)self;
    (void)rtv;
    if (!g_shim_rhi || !color_rgba) return;
    if (fo4_rhi_begin_frame(g_shim_rhi, color_rgba[0], color_rgba[1], color_rgba[2], color_rgba[3]) == 0) {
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

    g_swapchain_vtable.stubs[5] = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_swapchain_present;
    g_device_vtable.stubs[0]    = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_device_create_buffer;
    g_device_vtable.stubs[2]    = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_device_create_texture2d;
    g_context_vtable.stubs[10]  = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_draw;
    g_context_vtable.stubs[15]  = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_ia_set_vbs;
    g_context_vtable.stubs[47]  = (fo4_dx11_stub_fn)(uintptr_t)&fo4_dx11_ctx_clear_rtv;

    fo4_dx11_object* objs[4] = { &g_swapchain_obj, &g_device_obj, &g_context_obj, &g_factory_obj };
    const fo4_dx11_vtable* vtbls[4] = { &g_swapchain_vtable, &g_device_vtable, &g_context_vtable, &g_shim_vtable };
    const uint32_t kinds[4] = { FO4_DX11_OBJ_SWAPCHAIN, FO4_DX11_OBJ_DEVICE, FO4_DX11_OBJ_CONTEXT, FO4_DX11_OBJ_FACTORY };
    for (uint32_t i = 0u; i < 4u; ++i) {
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
    g_stat_draws = 0u;
    g_stat_clears = 0u;
    g_stat_presents = 0u;
    return 0;
}
