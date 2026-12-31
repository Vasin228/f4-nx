#pragma once
/*
 * Minimal DXGI header for compiling f4_decomp rendering units on Switch
 * without the Windows SDK. Real swapchain/device routes through
 * platform/rhi_deko3d/fo4_dx11_shim.{h,c} -> deko3d.
 */
#include "windows.h"
#include "dxgiformat.h"

#ifndef FO4_NX_DXGI_H
#define FO4_NX_DXGI_H

typedef UINT DXGI_USAGE;
#define DXGI_USAGE_SHADER_INPUT         0x00000010u
#define DXGI_USAGE_RENDER_TARGET_OUTPUT 0x00000020u
#define DXGI_USAGE_BACK_BUFFER          0x00000040u
#define DXGI_USAGE_SHARED               0x00000080u
#define DXGI_USAGE_READ_ONLY            0x00000100u
#define DXGI_USAGE_DISCARD_ON_PRESENT   0x00000200u
#define DXGI_USAGE_UNORDERED_ACCESS     0x00000400u

#define DXGI_SWAP_CHAIN_FLAG_NONPREROTATED   1u
#define DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH 2u
#define DXGI_SWAP_CHAIN_FLAG_GDI_COMPATIBLE  4u

#define DXGI_MWA_NO_WINDOW_CHANGES 0x1u
#define DXGI_MWA_NO_ALT_ENTER      0x2u
#define DXGI_MWA_NO_PRINT_SCREEN   0x4u

typedef enum DXGI_MODE_SCANLINE_ORDER {
    DXGI_MODE_SCANLINE_ORDER_UNSPECIFIED        = 0,
    DXGI_MODE_SCANLINE_ORDER_PROGRESSIVE        = 1,
    DXGI_MODE_SCANLINE_ORDER_UPPER_FIELD_FIRST  = 2,
    DXGI_MODE_SCANLINE_ORDER_LOWER_FIELD_FIRST  = 3
} DXGI_MODE_SCANLINE_ORDER;

typedef enum DXGI_MODE_SCALING {
    DXGI_MODE_SCALING_UNSPECIFIED = 0,
    DXGI_MODE_SCALING_CENTERED    = 1,
    DXGI_MODE_SCALING_STRETCHED   = 2
} DXGI_MODE_SCALING;

typedef enum DXGI_SWAP_EFFECT {
    DXGI_SWAP_EFFECT_DISCARD         = 0,
    DXGI_SWAP_EFFECT_SEQUENTIAL      = 1,
    DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL = 3,
    DXGI_SWAP_EFFECT_FLIP_DISCARD    = 4
} DXGI_SWAP_EFFECT;

typedef struct DXGI_RATIONAL {
    UINT Numerator;
    UINT Denominator;
} DXGI_RATIONAL;

typedef struct DXGI_SAMPLE_DESC {
    UINT Count;
    UINT Quality;
} DXGI_SAMPLE_DESC;

typedef struct DXGI_MODE_DESC {
    UINT Width;
    UINT Height;
    DXGI_RATIONAL RefreshRate;
    DXGI_FORMAT Format;
    DXGI_MODE_SCANLINE_ORDER ScanlineOrdering;
    DXGI_MODE_SCALING Scaling;
} DXGI_MODE_DESC;

typedef struct DXGI_SWAP_CHAIN_DESC {
    DXGI_MODE_DESC BufferDesc;
    DXGI_SAMPLE_DESC SampleDesc;
    DXGI_USAGE BufferUsage;
    UINT BufferCount;
    HWND OutputWindow;
    BOOL Windowed;
    DXGI_SWAP_EFFECT SwapEffect;
    UINT Flags;
} DXGI_SWAP_CHAIN_DESC;

#ifdef __cplusplus
typedef const GUID& FO4_REFIID;
struct IDXGIObject {
    virtual HRESULT QueryInterface(FO4_REFIID riid, void** ppv) = 0;
    virtual ULONG AddRef() = 0;
    virtual ULONG Release() = 0;
    virtual HRESULT SetPrivateData(FO4_REFIID name, UINT sz, const void* data) = 0;
    virtual HRESULT SetPrivateDataInterface(FO4_REFIID name, const void* unk) = 0;
    virtual HRESULT GetPrivateData(FO4_REFIID name, UINT* sz, void* data) = 0;
    virtual HRESULT GetParent(FO4_REFIID riid, void** ppParent) = 0;
};
struct IDXGIDevice : public IDXGIObject {
    virtual HRESULT GetAdapter(struct IDXGIAdapter** pAdapter) = 0;
};
struct IDXGIAdapter : public IDXGIObject {
    virtual HRESULT EnumOutputs(UINT output, struct IDXGIOutput** ppOutput) = 0;
};
struct IDXGIOutput : public IDXGIObject {
    virtual HRESULT GetDisplayModeList(DXGI_FORMAT fmt, UINT flags, UINT* pNum, DXGI_MODE_DESC* pDesc) = 0;
};
struct IDXGIFactory : public IDXGIObject {
    virtual HRESULT EnumAdapters(UINT adapter, IDXGIAdapter** ppAdapter) = 0;
    virtual HRESULT MakeWindowAssociation(HWND hwnd, UINT flags) = 0;
    virtual HRESULT GetWindowAssociation(HWND* pHwnd) = 0;
    virtual HRESULT CreateSwapChain(void* pDevice, DXGI_SWAP_CHAIN_DESC* pDesc, struct IDXGISwapChain** ppSwapChain) = 0;
};
struct IDXGISwapChain : public IDXGIObject {
    virtual HRESULT GetDevice(struct IDXGIDevice** ppDevice) = 0;
    virtual HRESULT Present(UINT sync, UINT flags) = 0;
    virtual HRESULT GetBuffer(UINT buf, FO4_REFIID riid, void** ppSurface) = 0;
    virtual HRESULT SetFullscreenState(BOOL full, IDXGIOutput* target) = 0;
    virtual HRESULT GetFullscreenState(BOOL* pFull, IDXGIOutput** ppTarget) = 0;
    virtual HRESULT GetDesc(DXGI_SWAP_CHAIN_DESC* pDesc) = 0;
    virtual HRESULT ResizeBuffers(UINT count, UINT w, UINT h, DXGI_FORMAT fmt, UINT flags) = 0;
    virtual HRESULT ResizeTarget(const DXGI_MODE_DESC* pDesc) = 0;
};
#endif

#endif /* FO4_NX_DXGI_H */
