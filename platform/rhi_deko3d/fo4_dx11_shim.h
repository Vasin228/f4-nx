#pragma once
/*
 * D3D11/DXGI entry shim for fo4-nx (p031).
 *
 * Plain-C Win32-ABI definitions of the two DLL exports the Fallout 4 PC
 * 1.10.163.0 renderer links against:
 *   - CreateDXGIFactory              (dxgi.dll)
 *   - D3D11CreateDeviceAndSwapChain  (d3d11.dll)
 * Both route into platform/rhi_deko3d/fo4_rhi. No Windows headers are
 * included; do not include this alongside <d3d11.h>/<dxgi.h> in one TU.
 */
#include <stdint.h>
#include "fo4_rhi.h"

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32) && !defined(_WIN64)
#define FO4_DX11_API __stdcall
#else
#define FO4_DX11_API
#endif

/* HRESULT values used by the shim. */
#define FO4_DX11_S_OK          ((int32_t)0)
#define FO4_DX11_E_NOTIMPL     ((int32_t)0x80004001u)
#define FO4_DX11_E_NOINTERFACE ((int32_t)0x80004002u)
#define FO4_DX11_E_POINTER     ((int32_t)0x80004003u)
#define FO4_DX11_E_FAIL        ((int32_t)0x80004005u)
#define FO4_DX11_E_INVALIDARG  ((int32_t)0x80070057u)

/* Exact Win32 export: D3D11CreateDeviceAndSwapChain.
 * Pointer/uint32 parameters match the Windows ABI; swap_chain_desc points to
 * a DXGI_SWAP_CHAIN_DESC whose first two uint32 fields are BufferDesc
 * Width/Height. Initializes fo4_rhi and returns COM-like stub objects. */
int32_t FO4_DX11_API D3D11CreateDeviceAndSwapChain(
    void* adapter, uint32_t driver_type, void* software, uint32_t flags,
    const void* feature_levels, uint32_t feature_level_count,
    uint32_t sdk_version, const void* swap_chain_desc,
    void** out_swap_chain, void** out_device,
    void* out_feature_level, void** out_immediate_context);

/* Exact Win32 export: CreateDXGIFactory(REFIID riid, void** ppFactory).
 * riid is a pointer to a GUID in C ABI and is currently ignored. Returns a
 * minimal COM-like factory object whose IUnknown methods work and whose
 * remaining vtable slots return E_NOTIMPL. */
int32_t FO4_DX11_API CreateDXGIFactory(const void* riid, void** out_factory);

/* Shim-owned helpers (not Win32 exports). */
fo4_rhi_context* fo4_dx11_shim_get_rhi(void);
void fo4_dx11_shim_attach_rhi(fo4_rhi_context* ctx, uint32_t width, uint32_t height);
int fo4_dx11_shim_get_swap_size(uint32_t* out_width, uint32_t* out_height);
/* p108: attach the loaded F4SH pack (v2) so CreateVertexShader/CreatePixelShader
 * resolve game DXBC bytecode to compiled Maxwell .dksh shaders by hash. The
 * pack must stay alive while attached; pass NULL to detach. */
struct fo4_shader_pack;
void fo4_dx11_shim_set_shader_pack(const struct fo4_shader_pack* pack);
typedef struct fo4_dx11_stats {
    uint32_t buffers;
    uint32_t textures;
    uint32_t rtvs;
    uint32_t srvs;
    uint32_t dsvs;
    uint32_t shaders;
    uint32_t samplers;
    uint32_t input_layouts;
    uint32_t blend_states;
    uint32_t ds_states;
    uint32_t rast_states;
    uint32_t queries;
    uint32_t maps;
    uint32_t updates;
    uint32_t cb_binds;
    uint32_t viewports;
    uint32_t scissors;
    uint32_t get_buffers;
    uint32_t resizes;
    uint32_t draws;
    uint32_t draws_indexed;
    uint32_t clears;
    uint32_t presents;
    /* p109: real depth-stencil clears + OMSetRenderTargets calls */
    uint32_t dsv_clears;
    uint32_t rt_sets;
    /* p108: real shader/CB/input-layout binding counters */
    uint32_t shader_pack_attached;
    uint32_t shader_matches;
    uint32_t shader_misses;
    uint32_t vs_sets;
    uint32_t ps_sets;
    uint32_t layout_sets;
    uint32_t topology_sets;
    uint32_t vs_cb_binds;
    uint32_t srv_sets;
    uint32_t sampler_sets;
} fo4_dx11_stats;

void fo4_dx11_shim_get_stats(uint32_t* out_buffers, uint32_t* out_clears, uint32_t* out_presents);
void fo4_dx11_shim_get_stats_ex(uint32_t* out_buffers, uint32_t* out_textures, uint32_t* out_draws, uint32_t* out_clears, uint32_t* out_presents);
void fo4_dx11_shim_get_stats_v2(fo4_dx11_stats* out_stats);
int fo4_dx11_shim_shutdown(void);

#ifdef __cplusplus
}
#endif
