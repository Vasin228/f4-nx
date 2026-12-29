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
static fo4_dx11_object g_swapchain_obj;
static fo4_dx11_object g_device_obj;
static fo4_dx11_object g_context_obj;
static fo4_dx11_object g_factory_obj;
static int g_shim_objects_ready;
static int g_factory_created;
static fo4_rhi_context* g_shim_rhi;
static uint32_t g_shim_width;
static uint32_t g_shim_height;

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
    fo4_dx11_object* objs[4] = { &g_swapchain_obj, &g_device_obj, &g_context_obj, &g_factory_obj };
    const uint32_t kinds[4] = { FO4_DX11_OBJ_SWAPCHAIN, FO4_DX11_OBJ_DEVICE, FO4_DX11_OBJ_CONTEXT, FO4_DX11_OBJ_FACTORY };
    for (uint32_t i = 0u; i < 4u; ++i) {
        objs[i]->vtable = &g_shim_vtable;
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

int fo4_dx11_shim_get_swap_size(uint32_t* out_width, uint32_t* out_height) {
    if (!g_shim_rhi || !out_width || !out_height) {
        return -1;
    }
    *out_width = g_shim_width;
    *out_height = g_shim_height;
    return 0;
}

int fo4_dx11_shim_shutdown(void) {
    if (g_shim_rhi) {
        fo4_rhi_shutdown(g_shim_rhi);
        g_shim_rhi = NULL;
    }
    g_shim_width = 0u;
    g_shim_height = 0u;
    return 0;
}
