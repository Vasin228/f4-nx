/* Host-mode test for p031 RHI descriptor sets + DX11/DXGI entry shim.
 * Build (repo root):
 *   clang -std=c11 -O2 -Wall -Wextra -Werror \
 *     platform/rhi_deko3d/test_rhi_descriptors.c platform/rhi_deko3d/fo4_rhi.c \
 *     platform/rhi_deko3d/fo4_shader_pack.c platform/rhi_deko3d/fo4_dx11_shim.c \
 *     -o build/test_rhi_descriptors.exe
 */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "fo4_dx11_shim.h"
#include "fo4_rhi.h"
#include "fo4_shader_pack.h"

#define PACK_VS_OFFSET 0xBBED40u /* shader index 3642, pack row 3608 */
#define PACK_PS_OFFSET 0xBC0D44u /* shader index 3647, pack row 3613 */

static void test_rhi_core(void) {
    fo4_rhi_config cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.width = 320u;
    cfg.height = 180u;
    cfg.cmd_mem_bytes = 64u * 1024u;
    cfg.gpu_pool_bytes = 4u * 1024u * 1024u;
    fo4_rhi_context* ctx = NULL;
    assert(fo4_rhi_init(&cfg, &ctx) == 0 && ctx != NULL);

    fo4_rhi_buffer vb;
    fo4_rhi_buffer cb;
    uint8_t verts[24 * 6];
    memset(verts, 0, sizeof(verts));
    assert(fo4_rhi_create_buffer(ctx, sizeof(verts), verts, &vb) == 0);
    assert(vb.size == sizeof(verts));
    assert(fo4_rhi_create_buffer(ctx, 64u, NULL, &cb) == 0);

    fo4_rhi_texture r8;
    fo4_rhi_texture bc7;
    assert(fo4_rhi_create_texture_2d_ex(ctx, 16u, 16u, 1u, FO4_RHI_FMT_RGBA8_UNORM, FO4_RHI_TEX_USAGE_SAMPLED, &r8) == 0);
    assert(r8.usage_flags == FO4_RHI_TEX_USAGE_SAMPLED);
    assert(r8.size == 16u * 16u * 4u);
    assert(fo4_rhi_create_texture_2d(ctx, 64u, 64u, 1u, FO4_RHI_FMT_BC7_UNORM, &bc7) == 0);
    assert((bc7.usage_flags & FO4_RHI_TEX_USAGE_SAMPLED) != 0u);

    uint8_t pixels[16u * 16u * 4u];
    memset(pixels, 0x7F, sizeof(pixels));
    assert(fo4_rhi_upload_texture_rgba8(ctx, &r8, pixels, 16u * 4u) == 0);
    assert(fo4_rhi_upload_texture_rgba8(ctx, &r8, pixels, 0u) == 0);
    assert(fo4_rhi_upload_texture_rgba8(ctx, &r8, pixels, 8u) < 0);
    assert(fo4_rhi_upload_texture_rgba8(ctx, &bc7, pixels, 0u) < 0);

    fo4_rhi_texture plain;
    assert(fo4_rhi_create_texture_2d_ex(ctx, 8u, 8u, 1u, FO4_RHI_FMT_RGBA8_UNORM, FO4_RHI_TEX_USAGE_RENDER, &plain) == 0);
    assert(fo4_rhi_upload_texture_rgba8(ctx, &plain, pixels, 0u) < 0);

    assert(fo4_rhi_image_descriptor_initialize(ctx, 0u, &r8) == 0);
    assert(fo4_rhi_image_descriptor_initialize(ctx, FO4_RHI_MAX_IMAGE_DESCRIPTORS, &r8) < 0);
    assert(fo4_rhi_image_descriptor_initialize(ctx, 1u, NULL) < 0);

    fo4_rhi_sampler_desc sd;
    fo4_rhi_sampler_desc_defaults(&sd);
    assert(sd.min_filter == FO4_RHI_FILTER_NEAREST && sd.mag_filter == FO4_RHI_FILTER_NEAREST);
    assert(sd.mip_filter == FO4_RHI_MIP_NONE && sd.wrap_u == FO4_RHI_WRAP_CLAMP && sd.wrap_w == FO4_RHI_WRAP_CLAMP);
    sd.min_filter = FO4_RHI_FILTER_LINEAR;
    sd.mag_filter = FO4_RHI_FILTER_LINEAR;
    sd.mip_filter = FO4_RHI_MIP_NEAREST;
    assert(fo4_rhi_sampler_descriptor_initialize(ctx, 0u, &sd) == 0);
    assert(fo4_rhi_sampler_descriptor_initialize(ctx, FO4_RHI_MAX_SAMPLER_DESCRIPTORS, &sd) < 0);
    assert(fo4_rhi_sampler_descriptor_initialize(ctx, 1u, NULL) < 0);
    sd.min_filter = (fo4_rhi_filter)7;
    assert(fo4_rhi_sampler_descriptor_initialize(ctx, 1u, &sd) < 0);
    sd.min_filter = FO4_RHI_FILTER_NEAREST;

    assert(fo4_rhi_bind_descriptor_sets(ctx, 1u, 1u) == -1);
    assert(fo4_rhi_bind_texture_slot(ctx, FO4_RHI_STAGE_FRAG, 0u, 0u, 0u) == -1);
    assert(fo4_rhi_begin_frame(ctx, 0.1f, 0.2f, 0.3f, 1.0f) == 0);

    assert(fo4_rhi_bind_descriptor_sets(ctx, 1u, 1u) == 0);
    assert(fo4_rhi_bind_descriptor_sets(ctx, 2u, 1u) < 0);
    assert(fo4_rhi_bind_descriptor_sets(ctx, 0u, 0u) < 0);
    assert(fo4_rhi_bind_texture_slot(ctx, FO4_RHI_STAGE_FRAG, 0u, 0u, 0u) == 0);
    assert(fo4_rhi_bind_texture_slot(ctx, FO4_RHI_STAGE_FRAG, 0u, 1u, 0u) < 0);
    assert(fo4_rhi_bind_image_slot(ctx, FO4_RHI_STAGE_FRAG, 0u, 0u) == 0);

    const fo4_rhi_vertex_attrib attribs[2] = {
        { 0u, 0u, 0u, 4u },
        { 1u, 0u, 16u, 2u },
    };
    const uint32_t strides[1] = { 24u };
    assert(fo4_rhi_bind_vertex_attribs(ctx, attribs, 2u, strides, 1u) == 0);
    const fo4_rhi_vertex_attrib bad_order[2] = { { 1u, 0u, 0u, 4u }, { 0u, 0u, 0u, 2u } };
    assert(fo4_rhi_bind_vertex_attribs(ctx, bad_order, 2u, strides, 1u) < 0);
    const uint32_t zero_stride[1] = { 0u };
    assert(fo4_rhi_bind_vertex_attribs(ctx, attribs, 2u, zero_stride, 1u) < 0);
    assert(fo4_rhi_bind_vertex_buffer(ctx, &vb, 0u, (uint32_t)sizeof(verts)) == 0);
    assert(fo4_rhi_bind_vertex_buffer(ctx, &vb, 0u, 0u) == 0);
    fo4_rhi_buffer ib;
    uint16_t indices[6] = { 0u, 1u, 2u, 0u, 2u, 3u };
    assert(fo4_rhi_create_buffer(ctx, sizeof(indices), indices, &ib) == 0);
    assert(fo4_rhi_bind_index_buffer(ctx, &ib, 0u, 0) == 0);
    assert(fo4_rhi_bind_index_buffer(ctx, &ib, (uint32_t)sizeof(indices), 0) < 0);
    assert(fo4_rhi_bind_constant_buffer(ctx, FO4_RHI_STAGE_FRAG, 0u, &cb) == 0);

    fo4_rhi_shader vs;
    fo4_rhi_shader ps;
    uint8_t fake_dksh[256];
    memset(fake_dksh, 0, sizeof(fake_dksh));
    assert(fo4_rhi_create_shader_dksh(ctx, FO4_RHI_STAGE_VERT, fake_dksh, sizeof(fake_dksh), &vs) == 0);
    assert(fo4_rhi_create_shader_dksh(ctx, FO4_RHI_STAGE_FRAG, fake_dksh, sizeof(fake_dksh), &ps) == 0);
    assert(fo4_rhi_draw_shader_pair(ctx, &vs, &ps, 6u, 0u) == 0);
    assert(fo4_rhi_draw_indexed(ctx, 6u, 0u, 0) == 0);
    assert(fo4_rhi_draw_indexed(ctx, 0u, 0u, 0) < 0);
    assert(fo4_rhi_draw_shader_pair(ctx, &vs, &ps, 0u, 0u) < 0);
    assert(fo4_rhi_end_frame(ctx) == 0);
    assert(fo4_rhi_end_frame(ctx) == -1);
    assert(fo4_rhi_draw_shader_pair(ctx, &vs, &ps, 6u, 0u) == -1);
    assert(fo4_rhi_draw_indexed(ctx, 6u, 0u, 0) == -1);

    fo4_rhi_stats st;
    fo4_rhi_get_stats(ctx, &st);
    assert(st.frames_presented == 1u);
    assert(st.gpu_pool_used > 0u && st.gpu_pool_used <= st.gpu_pool_capacity);
    fo4_rhi_shutdown(ctx);
}

static void test_shader_pack_pair(const char* path) {
    fo4_shader_pack pack;
    int rc = fo4_shader_pack_load(path, &pack);
    if (rc != 0) {
        printf("SHADER_PACK_SKIP path=%s rc=%d\n", path, rc);
        return;
    }
    const fo4_shader_entry* vs = fo4_shader_pack_find_by_offset(&pack, PACK_VS_OFFSET);
    const fo4_shader_entry* ps = fo4_shader_pack_find_by_offset(&pack, PACK_PS_OFFSET);
    assert(vs != NULL && vs->stage == FO4_SHADER_STAGE_VS && vs->data_size == 512u);
    assert(ps != NULL && ps->stage == FO4_SHADER_STAGE_PS && ps->data_size == 512u);
    const uint8_t* vs_blob = (const uint8_t*)fo4_shader_pack_get_bytes(&pack, vs);
    const uint8_t* ps_blob = (const uint8_t*)fo4_shader_pack_get_bytes(&pack, ps);
    assert(vs_blob != NULL && ps_blob != NULL);
    assert(memcmp(vs_blob, "DKSH", 4u) == 0 && memcmp(ps_blob, "DKSH", 4u) == 0);

    /* p064: verify real Fallout 4 DKSH shader blobs flow through DX11 CreateVS/CreatePS/VSSet/PSSet */
    {
        void* sc = NULL; void* dev = NULL; void* ctx = NULL; uint32_t fl = 0u;
        assert(D3D11CreateDeviceAndSwapChain(NULL, 1u, NULL, 0u, NULL, 0u, 7u, NULL, &sc, &dev, &fl, &ctx) == FO4_DX11_S_OK);
        void** dvt = *(void***)dev;
        void** cvt = *(void***)ctx;
        typedef int32_t (FO4_DX11_API *fn_sh_t)(void*, const void*, uint64_t, void*, void**);
        typedef void (FO4_DX11_API *fn_set_sh_t)(void*, void*, void* const*, uint32_t);
        typedef void (FO4_DX11_API *fn_clear_t)(void*, void*, const float[4]);
        typedef int32_t (FO4_DX11_API *fn_pres_t)(void*, uint32_t, uint32_t);
        fn_sh_t f_cvs = (fn_sh_t)(uintptr_t)dvt[12];
        fn_sh_t f_cps = (fn_sh_t)(uintptr_t)dvt[15];
        fn_set_sh_t f_svs = (fn_set_sh_t)(uintptr_t)cvt[11];
        fn_clear_t f_clr = (fn_clear_t)(uintptr_t)cvt[7];
        fn_pres_t f_pre = (fn_pres_t)(uintptr_t)(*(void***)sc)[8];
        void* dx_vs = NULL; void* dx_ps = NULL;
        assert(f_cvs(dev, vs_blob, vs->data_size, NULL, &dx_vs) == FO4_DX11_S_OK && dx_vs != NULL);
        assert(f_cps(dev, ps_blob, ps->data_size, NULL, &dx_ps) == FO4_DX11_S_OK && dx_ps != NULL);
        const float col[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
        f_clr(ctx, NULL, col);
        f_svs(ctx, dx_vs, NULL, 0u);
        assert(f_pre(sc, 1u, 0u) == FO4_DX11_S_OK);
        fo4_dx11_stats ds;
        fo4_dx11_shim_get_stats_v2(&ds);
        assert(ds.shaders == 2u && ds.clears == 1u && ds.presents == 1u);
        assert(fo4_dx11_shim_shutdown() == 0);
    }

    printf("PAIR_OK count=%u vs{idx=%u,row=%td,off=%u,sz=%u} ps{idx=%u,row=%td,off=%u,sz=%u}\n",
           pack.count,
           vs->index, vs - pack.entries, vs->fxp_offset, vs->data_size,
           ps->index, ps - pack.entries, ps->fxp_offset, ps->data_size);
    fo4_shader_pack_free(&pack);
}

typedef uint32_t (FO4_DX11_API *test_addref_fn)(void* self);
typedef uint32_t (FO4_DX11_API *test_release_fn)(void* self);
typedef int32_t (FO4_DX11_API *test_qi_fn)(void* self, const void* riid, void** out);
typedef int32_t (FO4_DX11_API *test_stub_fn)(void* self);

static int get_vtable_slot(void* obj, unsigned slot, void* out_fn, size_t fn_size) {
    void*** vt = (void***)obj;
    if (!vt || !*vt || slot >= 128u || fn_size != sizeof(void*)) {
        return -1;
    }
    memcpy(out_fn, &(*vt)[slot], fn_size);
    return 0;
}

static void test_dx11_shim(void) {
    void* factory = NULL;
    assert(CreateDXGIFactory(NULL, &factory) == FO4_DX11_S_OK && factory != NULL);
    assert(CreateDXGIFactory(NULL, NULL) == FO4_DX11_E_POINTER);

    test_qi_fn qi = NULL;
    test_addref_fn add_ref = NULL;
    test_release_fn release = NULL;
    test_stub_fn stub = NULL;
    assert(get_vtable_slot(factory, 0u, &qi, sizeof(qi)) == 0 && qi != NULL);
    assert(get_vtable_slot(factory, 1u, &add_ref, sizeof(add_ref)) == 0 && add_ref != NULL);
    assert(get_vtable_slot(factory, 2u, &release, sizeof(release)) == 0 && release != NULL);
    assert(get_vtable_slot(factory, 3u, &stub, sizeof(stub)) == 0 && stub != NULL);
    assert(stub(factory) == FO4_DX11_E_NOTIMPL);
    assert(add_ref(factory) == 2u);
    assert(release(factory) == 1u);
    void* same = NULL;
    assert(qi(factory, NULL, &same) == FO4_DX11_S_OK && same == factory);
    assert(qi(factory, NULL, NULL) == FO4_DX11_E_POINTER);
    assert(release(factory) == 1u);

    typedef struct fake_swap_desc {
        uint32_t width;
        uint32_t height;
        uint8_t rest[64];
    } fake_swap_desc;
    fake_swap_desc sd;
    memset(&sd, 0, sizeof(sd));
    sd.width = 640u;
    sd.height = 360u;

    void* swapchain = NULL;
    void* device = NULL;
    void* context = NULL;
    uint32_t feature_level = 0u;
    assert(D3D11CreateDeviceAndSwapChain(NULL, 1u, NULL, 0u, NULL, 0u, 7u, &sd,
                                         &swapchain, &device, &feature_level, &context) == FO4_DX11_S_OK);
    assert(swapchain != NULL && device != NULL && context != NULL);
    assert(feature_level == 0xB000u);

    fo4_rhi_context* rhi = fo4_dx11_shim_get_rhi();
    assert(rhi != NULL);
    uint32_t w = 0u;
    uint32_t h = 0u;
    assert(fo4_dx11_shim_get_swap_size(&w, &h) == 0 && w == 640u && h == 360u);

    void* swapchain2 = NULL;
    void* device2 = NULL;
    void* context2 = NULL;
    uint32_t feature_level2 = 0u;
    assert(D3D11CreateDeviceAndSwapChain(NULL, 1u, NULL, 0u, NULL, 0u, 7u, NULL,
                                         &swapchain2, &device2, &feature_level2, &context2) == FO4_DX11_S_OK);
    assert(fo4_dx11_shim_get_rhi() == rhi);
    assert(swapchain2 == swapchain && device2 == device && context2 == context);
    assert(feature_level2 == 0xB000u);
    assert(fo4_dx11_shim_get_swap_size(&w, &h) == 0 && w == 640u && h == 360u);

    /* p060: test expanded D3D11 device + context COM vtables */
    {
        typedef int32_t (FO4_DX11_API *fn_create_res_t)(void*, const void*, const void*, void**);
        typedef int32_t (FO4_DX11_API *fn_create_view_t)(void*, void*, const void*, void**);
        typedef int32_t (FO4_DX11_API *fn_create_il_t)(void*, const void*, uint32_t, const void*, uint64_t, void**);
        typedef int32_t (FO4_DX11_API *fn_create_sh_t)(void*, const void*, uint64_t, void*, void**);
        typedef int32_t (FO4_DX11_API *fn_create_samp_t)(void*, const void*, void**);
        typedef void (FO4_DX11_API *fn_set_res_t)(void*, uint32_t, uint32_t, void* const*);
        typedef void (FO4_DX11_API *fn_set_sh_t)(void*, void*, void* const*, uint32_t);
        typedef void (FO4_DX11_API *fn_draw_t)(void*, uint32_t, uint32_t);
        typedef void (FO4_DX11_API *fn_draw_idx_t)(void*, uint32_t, uint32_t, int32_t);
        typedef void (FO4_DX11_API *fn_set_ptr_t)(void*, void*);
        typedef void (FO4_DX11_API *fn_set_vbs_t)(void*, uint32_t, uint32_t, void* const*, const uint32_t*, const uint32_t*);
        typedef void (FO4_DX11_API *fn_set_ib_t)(void*, void*, uint32_t, uint32_t);
        typedef void (FO4_DX11_API *fn_set_u32_t)(void*, uint32_t);
        typedef void (FO4_DX11_API *fn_om_rts_t)(void*, uint32_t, void* const*, void*);
        typedef void (FO4_DX11_API *fn_clear_rtv_t)(void*, void*, const float[4]);
        typedef void (FO4_DX11_API *fn_clear_dsv_t)(void*, void*, uint32_t, float, uint8_t);
        typedef int32_t (FO4_DX11_API *fn_present_t)(void*, uint32_t, uint32_t);

        fn_create_res_t f_cb = NULL, f_ct = NULL;
        fn_create_view_t f_srv = NULL, f_rtv = NULL, f_dsv = NULL;
        fn_create_il_t f_il = NULL;
        fn_create_sh_t f_cvs = NULL, f_cps = NULL;
        fn_create_samp_t f_cs = NULL;
        assert(get_vtable_slot(device, 3u, &f_cb, sizeof(f_cb)) == 0);
        assert(get_vtable_slot(device, 5u, &f_ct, sizeof(f_ct)) == 0);
        assert(get_vtable_slot(device, 7u, &f_srv, sizeof(f_srv)) == 0);
        assert(get_vtable_slot(device, 9u, &f_rtv, sizeof(f_rtv)) == 0);
        assert(get_vtable_slot(device, 10u, &f_dsv, sizeof(f_dsv)) == 0);
        assert(get_vtable_slot(device, 11u, &f_il, sizeof(f_il)) == 0);
        assert(get_vtable_slot(device, 12u, &f_cvs, sizeof(f_cvs)) == 0);
        assert(get_vtable_slot(device, 15u, &f_cps, sizeof(f_cps)) == 0);
        assert(get_vtable_slot(device, 23u, &f_cs, sizeof(f_cs)) == 0);

        uint32_t vb_desc[6] = { 96u, 0u, 0u, 0u, 0u, 0u };
        uint32_t ib_desc[6] = { 12u, 0u, 0u, 0u, 0u, 0u };
        uint32_t tex_desc[11] = { 32u, 32u, 1u, 1u, 28u, 1u, 0u, 0u, 8u, 0u, 0u };
        uint8_t dummy_data[96]; memset(dummy_data, 0, sizeof(dummy_data));
        struct { const void* p; uint32_t pitch; uint32_t slice; } sdata = { dummy_data, 0u, 0u };
        void* vb = NULL; void* ib = NULL; void* tex = NULL;
        void* srv = NULL; void* rtv = NULL; void* dsv = NULL;
        void* il = NULL; void* vs = NULL; void* ps = NULL; void* samp = NULL;
        assert(f_cb(device, vb_desc, &sdata, &vb) == FO4_DX11_S_OK && vb != NULL);
        assert(f_cb(device, ib_desc, &sdata, &ib) == FO4_DX11_S_OK && ib != NULL);
        assert(f_ct(device, tex_desc, NULL, &tex) == FO4_DX11_S_OK && tex != NULL);
        assert(f_srv(device, tex, NULL, &srv) == FO4_DX11_S_OK && srv != NULL);
        assert(f_rtv(device, tex, NULL, &rtv) == FO4_DX11_S_OK && rtv != NULL);
        assert(f_dsv(device, tex, NULL, &dsv) == FO4_DX11_S_OK && dsv != NULL);
        uint32_t il_desc[8] = { 0 };
        uint8_t fake_bc[64]; memset(fake_bc, 0, sizeof(fake_bc));
        assert(f_il(device, il_desc, 2u, fake_bc, sizeof(fake_bc), &il) == FO4_DX11_S_OK && il != NULL);
        assert(f_il(device, il_desc, 0u, fake_bc, sizeof(fake_bc), &il) == FO4_DX11_E_INVALIDARG);
        assert(f_cvs(device, fake_bc, sizeof(fake_bc), NULL, &vs) == FO4_DX11_S_OK && vs != NULL);
        assert(f_cps(device, fake_bc, sizeof(fake_bc), NULL, &ps) == FO4_DX11_S_OK && ps != NULL);
        uint32_t samp_desc[13] = { 0 };
        assert(f_cs(device, samp_desc, &samp) == FO4_DX11_S_OK && samp != NULL);

        typedef void (FO4_DX11_API *fn_clear_state_t)(void*);
        typedef void (FO4_DX11_API *fn_flush_t)(void*);
        typedef int32_t (FO4_DX11_API *fn_get_data_t)(void*, void*, void*, uint32_t, uint32_t);
        fn_flush_t f_flush = NULL;
        fn_get_data_t f_get_data = NULL;
        fn_set_res_t f_ps_samp = NULL;
        fn_set_sh_t f_vs_sh = NULL;
        fn_draw_idx_t f_di = NULL;
        fn_draw_t f_d = NULL;
        fn_set_ptr_t f_set_il = NULL;
        fn_set_vbs_t f_set_vbs = NULL;
        fn_set_ib_t f_set_ib = NULL;
        fn_set_u32_t f_set_topo = NULL;
        fn_om_rts_t f_om_rts = NULL;
        fn_clear_rtv_t f_clear_rtv = NULL;
        fn_clear_dsv_t f_clear_dsv = NULL;
        fn_clear_state_t f_clear_state = NULL;
        fn_present_t f_present = NULL;
        /* p099: compiled Renderer::Begin/DrawTriShape ABI (minimal d3d11.h): slots 3..9. */
        assert(get_vtable_slot(context, 3u, &f_di, sizeof(f_di)) == 0);
        assert(get_vtable_slot(context, 4u, &f_d, sizeof(f_d)) == 0);
        assert(get_vtable_slot(context, 5u, &f_set_vbs, sizeof(f_set_vbs)) == 0);
        assert(get_vtable_slot(context, 6u, &f_set_ib, sizeof(f_set_ib)) == 0);
        assert(get_vtable_slot(context, 7u, &f_clear_rtv, sizeof(f_clear_rtv)) == 0);
        assert(get_vtable_slot(context, 8u, &f_clear_dsv, sizeof(f_clear_dsv)) == 0);
        assert(get_vtable_slot(context, 9u, &f_clear_state, sizeof(f_clear_state)) == 0);
        assert(get_vtable_slot(context, 10u, &f_flush, sizeof(f_flush)) == 0);
        assert(get_vtable_slot(context, 11u, &f_get_data, sizeof(f_get_data)) == 0);
        assert(get_vtable_slot(context, 22u, &f_ps_samp, sizeof(f_ps_samp)) == 0);
        assert(get_vtable_slot(context, 23u, &f_vs_sh, sizeof(f_vs_sh)) == 0);
        assert(get_vtable_slot(context, 17u, &f_set_il, sizeof(f_set_il)) == 0);
        assert(get_vtable_slot(context, 24u, &f_set_topo, sizeof(f_set_topo)) == 0);
        assert(get_vtable_slot(context, 33u, &f_om_rts, sizeof(f_om_rts)) == 0);
        assert(get_vtable_slot(swapchain, 8u, &f_present, sizeof(f_present)) == 0);

        const float clear_col[4] = { 0.0f, 0.2f, 0.1f, 1.0f };
        const uint32_t stride = 24u, offset = 0u;
        f_om_rts(context, 1u, &rtv, dsv);
        f_clear_rtv(context, rtv, clear_col);
        f_clear_dsv(context, dsv, 1u, 1.0f, 0u);
        f_set_il(context, il);
        f_set_topo(context, 4u);
        f_set_vbs(context, 0u, 1u, &vb, &stride, &offset);
        f_set_ib(context, ib, 57u, 0u);
        f_vs_sh(context, vs, NULL, 0u);
        f_ps_samp(context, 0u, 1u, &samp);
        f_d(context, 6u, 0u);
        f_di(context, 6u, 0u, 0);
        f_clear_state(context);
        f_flush(context);
        uint64_t qdata = 123u;
        assert(f_get_data(context, NULL, &qdata, 8u, 1u) == FO4_DX11_S_OK && (uint32_t)qdata == 1u);
        typedef void (FO4_DX11_API *fn_begin_end_t)(void*, void*);
        fn_begin_end_t f_begin = NULL, f_end = NULL;
        assert(get_vtable_slot(context, 27u, &f_begin, sizeof(f_begin)) == 0);
        assert(get_vtable_slot(context, 28u, &f_end, sizeof(f_end)) == 0);
        f_begin(context, NULL);
        f_end(context, NULL);
        assert(f_present(swapchain, 1u, 0u) == FO4_DX11_S_OK);

        fo4_dx11_stats ds;
        memset(&ds, 0, sizeof(ds));
        fo4_dx11_shim_get_stats_v2(&ds);
        assert(ds.buffers == 2u && ds.textures == 1u);
        assert(ds.rtvs == 1u && ds.srvs == 1u && ds.dsvs == 1u);
        assert(ds.shaders == 2u && ds.samplers == 1u && ds.input_layouts == 1u);
        assert(ds.draws == 1u && ds.draws_indexed == 1u);
        assert(ds.clears == 1u && ds.presents == 1u);

        /* p079 Stage 3: test swapchain GetBuffer/ResizeBuffers, states, queries, CBs, Map/Unmap, RS/OM */
        typedef int32_t (FO4_DX11_API *fn_get_buf_t)(void*, uint32_t, const void*, void**);
        typedef int32_t (FO4_DX11_API *fn_resize_t)(void*, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
        typedef int32_t (FO4_DX11_API *fn_create_st_t)(void*, const void*, void**);
        typedef int32_t (FO4_DX11_API *fn_map_t)(void*, void*, uint32_t, uint32_t, uint32_t, void*);
        typedef void (FO4_DX11_API *fn_unmap_t)(void*, void*, uint32_t);
        typedef void (FO4_DX11_API *fn_set_cbs_t)(void*, uint32_t, uint32_t, void* const*);
        typedef void (FO4_DX11_API *fn_set_blend_t)(void*, void*, const float[4], uint32_t);
        typedef void (FO4_DX11_API *fn_set_ds_t)(void*, void*, uint32_t);
        typedef void (FO4_DX11_API *fn_set_rs_t)(void*, void*);
        typedef void (FO4_DX11_API *fn_set_vps_t)(void*, uint32_t, const void*);
        typedef void (FO4_DX11_API *fn_copy_t)(void*, void*, void*);
        typedef void (FO4_DX11_API *fn_upd_t)(void*, void*, uint32_t, const void*, const void*, uint32_t, uint32_t);
        typedef void (FO4_DX11_API *fn_di_inst_t)(void*, uint32_t, uint32_t, uint32_t, int32_t, uint32_t);
        typedef void (FO4_DX11_API *fn_d_inst_t)(void*, uint32_t, uint32_t, uint32_t, uint32_t);

        fn_get_buf_t f_gb = NULL; fn_resize_t f_rz = NULL;
        fn_create_st_t f_bs = NULL, f_dss = NULL, f_rs = NULL, f_q = NULL;
        fn_map_t f_map = NULL; fn_unmap_t f_unmap = NULL;
        fn_set_cbs_t f_ps_cbs = NULL;
        fn_set_blend_t f_om_bs = NULL; fn_set_ds_t f_om_ds = NULL;
        fn_set_rs_t f_rs_st = NULL; fn_set_vps_t f_rs_vp = NULL, f_rs_sc = NULL;
        fn_copy_t f_cpy = NULL; fn_upd_t f_upd = NULL;
        fn_di_inst_t f_di_inst = NULL; fn_d_inst_t f_d_inst = NULL;

        assert(get_vtable_slot(swapchain, 9u, &f_gb, sizeof(f_gb)) == 0);
        assert(get_vtable_slot(swapchain, 13u, &f_rz, sizeof(f_rz)) == 0);
        assert(get_vtable_slot(device, 20u, &f_bs, sizeof(f_bs)) == 0);
        assert(get_vtable_slot(device, 21u, &f_dss, sizeof(f_dss)) == 0);
        assert(get_vtable_slot(device, 22u, &f_rs, sizeof(f_rs)) == 0);
        assert(get_vtable_slot(device, 24u, &f_q, sizeof(f_q)) == 0);
        assert(get_vtable_slot(context, 14u, &f_map, sizeof(f_map)) == 0);
        assert(get_vtable_slot(context, 15u, &f_unmap, sizeof(f_unmap)) == 0);
        assert(get_vtable_slot(context, 16u, &f_ps_cbs, sizeof(f_ps_cbs)) == 0);
        assert(get_vtable_slot(context, 20u, &f_di_inst, sizeof(f_di_inst)) == 0);
        assert(get_vtable_slot(context, 21u, &f_d_inst, sizeof(f_d_inst)) == 0);
        assert(get_vtable_slot(context, 35u, &f_om_bs, sizeof(f_om_bs)) == 0);
        assert(get_vtable_slot(context, 36u, &f_om_ds, sizeof(f_om_ds)) == 0);
        assert(get_vtable_slot(context, 43u, &f_rs_st, sizeof(f_rs_st)) == 0);
        assert(get_vtable_slot(context, 44u, &f_rs_vp, sizeof(f_rs_vp)) == 0);
        assert(get_vtable_slot(context, 45u, &f_rs_sc, sizeof(f_rs_sc)) == 0);
        assert(get_vtable_slot(context, 47u, &f_cpy, sizeof(f_cpy)) == 0);
        assert(get_vtable_slot(context, 48u, &f_upd, sizeof(f_upd)) == 0);

        void* bb = NULL; void* b_rtv = NULL;
        assert(f_gb(swapchain, 0u, NULL, &bb) == FO4_DX11_S_OK && bb != NULL);
        assert(f_gb(swapchain, 1u, NULL, &bb) == FO4_DX11_E_INVALIDARG);
        assert(f_rtv(device, bb, NULL, &b_rtv) == FO4_DX11_S_OK && b_rtv != NULL);
        assert(f_rz(swapchain, 2u, 1280u, 720u, 28u, 0u) == FO4_DX11_S_OK);
        assert(fo4_dx11_shim_get_swap_size(&w, &h) == 0 && w == 1280u && h == 720u);

        uint32_t st_desc[16] = { 0 };
        void* bs = NULL; void* dss = NULL; void* rs = NULL; void* q = NULL;
        assert(f_bs(device, st_desc, &bs) == FO4_DX11_S_OK && bs != NULL);
        assert(f_dss(device, st_desc, &dss) == FO4_DX11_S_OK && dss != NULL);
        assert(f_rs(device, st_desc, &rs) == FO4_DX11_S_OK && rs != NULL);
        assert(f_q(device, st_desc, &q) == FO4_DX11_S_OK && q != NULL);

        uint8_t mapped[32]; memset(mapped, 0, sizeof(mapped));
        assert(f_map(context, vb, 0u, 4u, 0u, mapped) == FO4_DX11_S_OK);
        f_unmap(context, vb, 0u);
        f_clear_rtv(context, b_rtv, clear_col);
        f_ps_cbs(context, 0u, 1u, &vb);
        f_om_bs(context, bs, clear_col, 0xFFFFFFFFu);
        f_om_ds(context, dss, 0u);
        f_rs_st(context, rs);
        float vp[6] = { 0.0f, 0.0f, 1280.0f, 720.0f, 0.0f, 1.0f };
        int32_t sc_rect[4] = { 0, 0, 1280, 720 };
        f_rs_vp(context, 1u, vp);
        f_rs_sc(context, 1u, sc_rect);
        f_d_inst(context, 6u, 1u, 0u, 0u);
        f_di_inst(context, 6u, 1u, 0u, 0, 0u);
        f_cpy(context, vb, ib);
        f_upd(context, vb, 0u, NULL, dummy_data, 16u, 0u);
        assert(f_present(swapchain, 1u, 0u) == FO4_DX11_S_OK);

        fo4_dx11_shim_get_stats_v2(&ds);
        assert(ds.get_buffers == 1u && ds.resizes == 1u);
        assert(ds.blend_states == 1u && ds.ds_states == 1u && ds.rast_states == 1u && ds.queries == 1u);
        assert(ds.maps == 1u && ds.cb_binds == 1u && ds.viewports == 1u && ds.scissors == 1u);
        assert(ds.draws == 2u && ds.draws_indexed == 2u && ds.presents == 2u);
    }

    fo4_rhi_stats st;
    fo4_rhi_get_stats(rhi, &st);
    assert(st.frames_presented == 2u);
    assert(fo4_dx11_shim_shutdown() == 0);
    assert(fo4_dx11_shim_get_rhi() == NULL);
    assert(fo4_dx11_shim_get_swap_size(&w, &h) < 0);

    assert(D3D11CreateDeviceAndSwapChain(NULL, 1u, NULL, 0u, NULL, 0u, 7u, NULL,
                                         NULL, NULL, NULL, NULL) == FO4_DX11_S_OK);
    assert(fo4_dx11_shim_get_swap_size(&w, &h) == 0 && w == FO4_RHI_DEFAULT_W && h == FO4_RHI_DEFAULT_H);
    assert(fo4_dx11_shim_shutdown() == 0);
}

int main(int argc, char** argv) {
    const char* pack_path = (argc > 1) ? argv[1] : "build/generated/fo4_shaders.pack";
    test_rhi_core();
    printf("RHI_CORE_TEST_OK\n");
    test_shader_pack_pair(pack_path);
    test_dx11_shim();
    printf("DX11_SHIM_TEST_OK\n");
    printf("RHI_HOST_TEST_OK\n");
    return 0;
}
