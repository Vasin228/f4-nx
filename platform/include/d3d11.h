#pragma once
/*
 * Minimal D3D11 / DXGI interface forward declarations for compiling f4_decomp
 * on Switch without the Windows SDK. Real rendering routes through
 * platform/rhi_deko3d/ (f4rhi).
 */
#include "windows.h"
#include "dxgiformat.h"
#include "dxgi.h"

#ifndef FO4_NX_D3D11_H
#define FO4_NX_D3D11_H

typedef unsigned char UINT8;

#ifdef __cplusplus
struct D3D11_BUFFER_DESC;
struct D3D11_SUBRESOURCE_DATA;
struct D3D11_TEXTURE2D_DESC;
struct D3D11_TEXTURE3D_DESC;
struct D3D11_QUERY_DESC;
struct D3D11_MAPPED_SUBRESOURCE;
struct D3D11_VIEWPORT;
struct D3D11_SHADER_RESOURCE_VIEW_DESC;
struct D3D11_RENDER_TARGET_VIEW_DESC;
struct D3D11_DEPTH_STENCIL_VIEW_DESC;
struct D3D11_UNORDERED_ACCESS_VIEW_DESC;
struct D3D11_BLEND_DESC;
struct D3D11_DEPTH_STENCIL_DESC;
struct D3D11_RASTERIZER_DESC;
struct D3D11_SAMPLER_DESC;
struct D3D11_INPUT_ELEMENT_DESC;
struct ID3D11ClassLinkage;
struct IUnknown {
    virtual HRESULT QueryInterface(FO4_REFIID riid, void** ppv) = 0;
    virtual ULONG AddRef() = 0;
    virtual ULONG Release() = 0;
};
struct ID3D11DeviceChild : IUnknown {};
struct ID3D11Resource : ID3D11DeviceChild {};
struct ID3D11Buffer : ID3D11Resource {};
struct ID3D11Texture1D : ID3D11Resource {};
struct ID3D11Texture2D : ID3D11Resource {
    virtual void GetDesc(struct D3D11_TEXTURE2D_DESC* pDesc) = 0;                                         /* 3 (shim stubs[0]) */
};
struct ID3D11Texture3D : ID3D11Resource {};
struct ID3D11View : ID3D11DeviceChild {};
struct ID3D11ShaderResourceView : ID3D11View {};
struct ID3D11RenderTargetView : ID3D11View {};
struct ID3D11DepthStencilView : ID3D11View {};
struct ID3D11UnorderedAccessView : ID3D11View {};
struct ID3D11SamplerState : ID3D11DeviceChild {};
struct ID3D11BlendState : ID3D11DeviceChild {};
struct ID3D11RasterizerState : ID3D11DeviceChild {};
struct ID3D11DepthStencilState : ID3D11DeviceChild {};
struct ID3D11InputLayout : ID3D11DeviceChild {};
struct ID3D11VertexShader : ID3D11DeviceChild {};
struct ID3D11HullShader : ID3D11DeviceChild {};
struct ID3D11DomainShader : ID3D11DeviceChild {};
struct ID3D11GeometryShader : ID3D11DeviceChild {};
struct ID3D11PixelShader : ID3D11DeviceChild {};
struct ID3D11ComputeShader : ID3D11DeviceChild {};
struct ID3D11Query : ID3D11DeviceChild {};
struct ID3D11Predicate : ID3D11Query {};
struct ID3D11Counter : ID3D11DeviceChild {};
struct ID3D11Device {
    virtual HRESULT QueryInterface(FO4_REFIID riid, void** ppv) = 0;                                    /* 0 */
    virtual ULONG AddRef() = 0;                                                                          /* 1 */
    virtual ULONG Release() = 0;                                                                         /* 2 */
    virtual HRESULT CreateBuffer(const D3D11_BUFFER_DESC* pDesc, const D3D11_SUBRESOURCE_DATA* pInitialData, ID3D11Buffer** ppBuffer) = 0; /* 3 */
    virtual void fo4_dev_s04() = 0;                                                                      /* 4 */
    virtual HRESULT CreateTexture2D(const D3D11_TEXTURE2D_DESC* pDesc, const D3D11_SUBRESOURCE_DATA* pInitialData, ID3D11Texture2D** ppTexture2D) = 0; /* 5 */
    virtual HRESULT CreateTexture3D(const D3D11_TEXTURE3D_DESC* pDesc, const D3D11_SUBRESOURCE_DATA* pInitialData, ID3D11Texture3D** ppTexture3D) = 0; /* 6 */
    virtual HRESULT CreateShaderResourceView(ID3D11Resource* pResource, const D3D11_SHADER_RESOURCE_VIEW_DESC* pDesc, ID3D11ShaderResourceView** ppSRV) = 0; /* 7 (stubs[4]) */
    virtual HRESULT CreateUnorderedAccessView(ID3D11Resource* pResource, const D3D11_UNORDERED_ACCESS_VIEW_DESC* pDesc, ID3D11UnorderedAccessView** ppUAV) = 0; /* 8 (stubs[5]) */
    virtual HRESULT CreateRenderTargetView(ID3D11Resource* pResource, const D3D11_RENDER_TARGET_VIEW_DESC* pDesc, ID3D11RenderTargetView** ppRTView) = 0; /* 9 (stubs[6]) */
    virtual HRESULT CreateDepthStencilView(ID3D11Resource* pResource, const D3D11_DEPTH_STENCIL_VIEW_DESC* pDesc, ID3D11DepthStencilView** ppDSV) = 0; /* 10 (stubs[7]) */
    virtual HRESULT CreateInputLayout(const D3D11_INPUT_ELEMENT_DESC* pInputElementDescs, UINT NumElements, const void* pShaderBytecodeWithInputSignature, SIZE_T BytecodeLength, ID3D11InputLayout** ppInputLayout) = 0; /* 11 (stubs[8]) */
    virtual HRESULT CreateVertexShader(const void* pShaderBytecode, SIZE_T BytecodeLength, ID3D11ClassLinkage* pClassLinkage, ID3D11VertexShader** ppVertexShader) = 0; /* 12 (stubs[9]) */
    virtual void fo4_dev_s13() = 0; virtual void fo4_dev_s14() = 0;                                      /* 13..14 */
    virtual HRESULT CreatePixelShader(const void* pShaderBytecode, SIZE_T BytecodeLength, ID3D11ClassLinkage* pClassLinkage, ID3D11PixelShader** ppPixelShader) = 0; /* 15 (stubs[12]) */
    virtual void fo4_dev_s16() = 0; virtual void fo4_dev_s17() = 0; virtual void fo4_dev_s18() = 0;      /* 16..18 */
    virtual void fo4_dev_s19() = 0;                                                                      /* 19 */
    virtual HRESULT CreateBlendState(const D3D11_BLEND_DESC* pBlendStateDesc, ID3D11BlendState** ppBlendState) = 0; /* 20 (stubs[17]) */
    virtual HRESULT CreateDepthStencilState(const D3D11_DEPTH_STENCIL_DESC* pDepthStencilStateDesc, ID3D11DepthStencilState** ppDepthStencilState) = 0; /* 21 (stubs[18]) */
    virtual HRESULT CreateRasterizerState(const D3D11_RASTERIZER_DESC* pRasterizerDesc, ID3D11RasterizerState** ppRasterizerState) = 0; /* 22 (stubs[19]) */
    virtual HRESULT CreateSamplerState(const D3D11_SAMPLER_DESC* pSamplerDesc, ID3D11SamplerState** ppSamplerState) = 0; /* 23 (stubs[20]) */
    virtual HRESULT CreateQuery(const D3D11_QUERY_DESC* pQueryDesc, ID3D11Query** ppQuery) = 0;         /* 24 */
};
struct ID3D11DeviceContext {
    virtual HRESULT QueryInterface(FO4_REFIID riid, void** ppv) = 0;                                    /* 0 */
    virtual ULONG AddRef() = 0;                                                                          /* 1 */
    virtual ULONG Release() = 0;                                                                         /* 2 */
    virtual void DrawIndexed(UINT indexCount, UINT startIndex, INT baseVertex) = 0;                      /* 3 (minimal ABI) */
    virtual void Draw(UINT vertexCount, UINT startVertex) = 0;                                           /* 4 (minimal ABI) */
    virtual void IASetVertexBuffers(UINT startSlot, UINT numBuffers, ID3D11Buffer* const* ppVertexBuffers, const UINT* pStrides, const UINT* pOffsets) = 0; /* 5 */
    virtual void IASetIndexBuffer(ID3D11Buffer* pIndexBuffer, DXGI_FORMAT format, UINT offset) = 0;       /* 6 */
    virtual void ClearRenderTargetView(ID3D11RenderTargetView* pRTV, const FLOAT colorRGBA[4]) = 0;      /* 7 */
    virtual void ClearDepthStencilView(ID3D11DepthStencilView* pDSV, UINT clearFlags, FLOAT depth, UINT8 stencil) = 0; /* 8 */
    virtual void ClearState() = 0;                                                                       /* 9 */
    virtual void Flush() = 0;                                                                            /* 10 */
    virtual HRESULT GetData(ID3D11Query* pAsync, void* pData, UINT DataSize, UINT GetDataFlags) = 0;     /* 11 */
    /* Real DX11 slot positions for methods used by newer compiled units; the
     * shim maps slot N -> stubs[N-3] for the full layout below. Minimal-ABI
     * aliases 3..11 stay in place for older compiled units. */
    virtual void PSSetShaderResources(UINT StartSlot, UINT NumViews, ID3D11ShaderResourceView* const* ppSRVs) = 0; /* 12 */
    virtual void PSSetSamplers(UINT StartSlot, UINT NumSamplers, ID3D11SamplerState* const* ppSamplers) = 0; /* 13 */
    virtual HRESULT Map(ID3D11Resource* pResource, UINT Subresource, int MapType, UINT MapFlags, D3D11_MAPPED_SUBRESOURCE* pMappedResource) = 0; /* 14 */
    virtual void Unmap(ID3D11Resource* pResource, UINT Subresource) = 0;                                 /* 15 */
    virtual void fo4_ctx_s16() = 0;                                                                      /* 16 */
    virtual void IASetInputLayout(ID3D11InputLayout* pInputLayout) = 0;                                  /* 17 */
    virtual void fo4_ctx_s18() = 0; virtual void fo4_ctx_s19() = 0;                                      /* 18..19 */
    virtual void fo4_ctx_s20() = 0; virtual void fo4_ctx_s21() = 0;                                      /* 20..21 */
    virtual void fo4_ctx_s22() = 0; virtual void fo4_ctx_s23() = 0;                                      /* 22..23 */
    virtual void IASetPrimitiveTopology(int Topology) = 0;                                               /* 24 */
    virtual void VSSetShaderResources(UINT StartSlot, UINT NumViews, ID3D11ShaderResourceView* const* ppSRVs) = 0; /* 25 */
    virtual void VSSetSamplers(UINT StartSlot, UINT NumSamplers, ID3D11SamplerState* const* ppSamplers) = 0; /* 26 */
    virtual void Begin(ID3D11Query* pAsync) = 0;                                                         /* 27 */
    virtual void End(ID3D11Query* pAsync) = 0;                                                           /* 28 */
    virtual void fo4_ctx_s29() = 0; virtual void fo4_ctx_s30() = 0;                                      /* 29..30 */
    virtual void fo4_ctx_s31() = 0; virtual void fo4_ctx_s32() = 0;                                      /* 31..32 */
    virtual void OMSetRenderTargets(UINT NumViews, ID3D11RenderTargetView* const* ppRenderTargetViews, ID3D11DepthStencilView* pDepthStencilView) = 0; /* 33 */
    virtual void fo4_ctx_s34() = 0;                                                                      /* 34 */
    virtual void OMSetBlendState(ID3D11BlendState* pBlendState, const FLOAT BlendFactor[4], UINT SampleMask) = 0; /* 35 */
    virtual void OMSetDepthStencilState(ID3D11DepthStencilState* pDepthStencilState, UINT StencilRef) = 0; /* 36 */
    virtual void fo4_ctx_s37() = 0; virtual void fo4_ctx_s38() = 0; virtual void fo4_ctx_s39() = 0;      /* 37..39 */
    virtual void fo4_ctx_s40() = 0; virtual void fo4_ctx_s41() = 0; virtual void fo4_ctx_s42() = 0;      /* 40..42 */
    virtual void RSSetState(ID3D11RasterizerState* pRasterizerState) = 0;                                /* 43 */
    virtual void RSSetViewports(UINT NumViewports, const D3D11_VIEWPORT* pViewports) = 0;                /* 44 */
    virtual void fo4_ctx_s45() = 0; virtual void fo4_ctx_s46() = 0;                                      /* 45..46 */
    virtual void fo4_ctx_s47() = 0; virtual void fo4_ctx_s48() = 0; virtual void fo4_ctx_s49() = 0;      /* 47..49 */
    virtual void fo4_ctx_s50() = 0; virtual void fo4_ctx_s51() = 0; virtual void fo4_ctx_s52() = 0;      /* 50..52 */
    virtual void fo4_ctx_s53() = 0; virtual void fo4_ctx_s54() = 0; virtual void fo4_ctx_s55() = 0;      /* 53..55 */
    virtual void fo4_ctx_s56() = 0; virtual void fo4_ctx_s57() = 0; virtual void fo4_ctx_s58() = 0;      /* 56..58 */
    virtual void fo4_ctx_s59() = 0; virtual void fo4_ctx_s60() = 0; virtual void fo4_ctx_s61() = 0;      /* 59..61 */
    virtual void fo4_ctx_s62() = 0;                                                                      /* 62 */
    virtual void DSSetShaderResources(UINT StartSlot, UINT NumViews, ID3D11ShaderResourceView* const* ppSRVs) = 0; /* 63 */
    virtual void fo4_ctx_s64() = 0;                                                                      /* 64 */
    virtual void DSSetSamplers(UINT StartSlot, UINT NumSamplers, ID3D11SamplerState* const* ppSamplers) = 0; /* 65 */
    virtual void fo4_ctx_s66() = 0;                                                                      /* 66 */
    virtual void CSSetShaderResources(UINT StartSlot, UINT NumViews, ID3D11ShaderResourceView* const* ppSRVs) = 0; /* 67 */
    virtual void CSSetUnorderedAccessViews(UINT StartSlot, UINT NumUAVs, ID3D11UnorderedAccessView* const* ppUAVs, const UINT* pUAVInitialCounts) = 0; /* 68 */
    virtual void fo4_ctx_s69() = 0;                                                                      /* 69 */
    virtual void CSSetSamplers(UINT StartSlot, UINT NumSamplers, ID3D11SamplerState* const* ppSamplers) = 0; /* 70 */
};
struct ID3D10Blob;
typedef ID3D10Blob ID3DBlob;
#else
typedef struct ID3D11Device ID3D11Device;
typedef struct ID3D11DeviceContext ID3D11DeviceContext;
typedef struct ID3D11Resource ID3D11Resource;
typedef struct ID3D11Buffer ID3D11Buffer;
typedef struct ID3D11Texture2D ID3D11Texture2D;
typedef struct ID3D11ShaderResourceView ID3D11ShaderResourceView;
typedef struct ID3D11RenderTargetView ID3D11RenderTargetView;
typedef struct ID3D11DepthStencilView ID3D11DepthStencilView;
typedef struct ID3D11UnorderedAccessView ID3D11UnorderedAccessView;
typedef struct ID3D11SamplerState ID3D11SamplerState;
typedef struct ID3D11BlendState ID3D11BlendState;
typedef struct ID3D11RasterizerState ID3D11RasterizerState;
typedef struct ID3D11DepthStencilState ID3D11DepthStencilState;
typedef struct ID3D11InputLayout ID3D11InputLayout;
typedef struct ID3D11VertexShader ID3D11VertexShader;
typedef struct ID3D11PixelShader ID3D11PixelShader;
typedef struct ID3D11GeometryShader ID3D11GeometryShader;
typedef struct ID3D11ComputeShader ID3D11ComputeShader;
typedef struct IDXGISwapChain IDXGISwapChain;
#endif

typedef struct D3D11_VIEWPORT {
    FLOAT TopLeftX;
    FLOAT TopLeftY;
    FLOAT Width;
    FLOAT Height;
    FLOAT MinDepth;
    FLOAT MaxDepth;
} D3D11_VIEWPORT;

typedef struct D3D11_BOX {
    UINT left;
    UINT top;
    UINT front;
    UINT right;
    UINT bottom;
    UINT back;
} D3D11_BOX;

typedef struct D3D11_RECT {
    LONG left;
    LONG top;
    LONG right;
    LONG bottom;
} D3D11_RECT;

typedef struct D3D11_MAPPED_SUBRESOURCE {
    void* pData;
    UINT  RowPitch;
    UINT  DepthPitch;
} D3D11_MAPPED_SUBRESOURCE;

typedef enum D3D11_USAGE {
    D3D11_USAGE_DEFAULT   = 0,
    D3D11_USAGE_IMMUTABLE = 1,
    D3D11_USAGE_DYNAMIC   = 2,
    D3D11_USAGE_STAGING   = 3
} D3D11_USAGE;

typedef enum D3D11_MAP {
    D3D11_MAP_READ               = 1,
    D3D11_MAP_WRITE              = 2,
    D3D11_MAP_READ_WRITE         = 3,
    D3D11_MAP_WRITE_DISCARD      = 4,
    D3D11_MAP_WRITE_NO_OVERWRITE = 5
} D3D11_MAP;

typedef enum D3D11_BIND_FLAG {
    D3D11_BIND_VERTEX_BUFFER    = 0x1,
    D3D11_BIND_INDEX_BUFFER     = 0x2,
    D3D11_BIND_CONSTANT_BUFFER  = 0x4,
    D3D11_BIND_SHADER_RESOURCE  = 0x8,
    D3D11_BIND_STREAM_OUTPUT    = 0x10,
    D3D11_BIND_RENDER_TARGET    = 0x20,
    D3D11_BIND_DEPTH_STENCIL    = 0x40,
    D3D11_BIND_UNORDERED_ACCESS = 0x80
} D3D11_BIND_FLAG;

typedef enum D3D11_CPU_ACCESS_FLAG {
    D3D11_CPU_ACCESS_WRITE = 0x10000,
    D3D11_CPU_ACCESS_READ  = 0x20000
} D3D11_CPU_ACCESS_FLAG;

typedef enum D3D_PRIMITIVE_TOPOLOGY {
    D3D_PRIMITIVE_TOPOLOGY_UNDEFINED                  = 0,
    D3D_PRIMITIVE_TOPOLOGY_POINTLIST                  = 1,
    D3D_PRIMITIVE_TOPOLOGY_LINELIST                   = 2,
    D3D_PRIMITIVE_TOPOLOGY_LINESTRIP                  = 3,
    D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST               = 4,
    D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP              = 5,
    D3D_PRIMITIVE_TOPOLOGY_3_CONTROL_POINT_PATCHLIST  = 35,
    D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED                = 0,
    D3D11_PRIMITIVE_TOPOLOGY_POINTLIST                = 1,
    D3D11_PRIMITIVE_TOPOLOGY_LINELIST                 = 2,
    D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP                = 3,
    D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST             = 4,
    D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP            = 5,
    D3D11_PRIMITIVE_TOPOLOGY_3_CONTROL_POINT_PATCHLIST = 35
} D3D_PRIMITIVE_TOPOLOGY;

typedef struct D3D11_BUFFER_DESC {
    UINT        ByteWidth;
    D3D11_USAGE Usage;
    UINT        BindFlags;
    UINT        CPUAccessFlags;
    UINT        MiscFlags;
    UINT        StructureByteStride;
} D3D11_BUFFER_DESC;

typedef struct D3D11_TEXTURE2D_DESC {
    UINT             Width;
    UINT             Height;
    UINT             MipLevels;
    UINT             ArraySize;
    DXGI_FORMAT      Format;
    DXGI_SAMPLE_DESC SampleDesc;
    D3D11_USAGE      Usage;
    UINT             BindFlags;
    UINT             CPUAccessFlags;
    UINT             MiscFlags;
} D3D11_TEXTURE2D_DESC;

typedef struct D3D11_SUBRESOURCE_DATA {
    const void* pSysMem;
    UINT        SysMemPitch;
    UINT        SysMemSlicePitch;
} D3D11_SUBRESOURCE_DATA;

typedef enum D3D11_ASYNC_GETDATA_FLAG {
    D3D11_ASYNC_GETDATA_DONOTFLUSH = 0x1
} D3D11_ASYNC_GETDATA_FLAG;

typedef enum D3D11_QUERY {
    D3D11_QUERY_EVENT = 0,
    D3D11_QUERY_OCCLUSION = 1,
    D3D11_QUERY_TIMESTAMP = 2,
    D3D11_QUERY_TIMESTAMP_DISJOINT = 3,
    D3D11_QUERY_PIPELINE_STATISTICS = 4,
    D3D11_QUERY_OCCLUSION_PREDICATE = 5,
    D3D11_QUERY_SO_STATISTICS = 6,
    D3D11_QUERY_SO_OVERFLOW_PREDICATE = 7
} D3D11_QUERY;

typedef struct D3D11_QUERY_DESC {
    UINT Query;
    UINT MiscFlags;
} D3D11_QUERY_DESC;

typedef enum D3D11_CLEAR_FLAG {
    D3D11_CLEAR_DEPTH   = 0x1,
    D3D11_CLEAR_STENCIL = 0x2
} D3D11_CLEAR_FLAG;

typedef enum D3D11_SRV_DIMENSION {
    D3D11_SRV_DIMENSION_UNKNOWN = 0,
    D3D11_SRV_DIMENSION_BUFFER = 1,
    D3D11_SRV_DIMENSION_TEXTURE1D = 2,
    D3D11_SRV_DIMENSION_TEXTURE1DARRAY = 3,
    D3D11_SRV_DIMENSION_TEXTURE2D = 4,
    D3D11_SRV_DIMENSION_TEXTURE2DARRAY = 5,
    D3D11_SRV_DIMENSION_TEXTURE2DMS = 6,
    D3D11_SRV_DIMENSION_TEXTURE2DMSARRAY = 7,
    D3D11_SRV_DIMENSION_TEXTURE3D = 8,
    D3D11_SRV_DIMENSION_TEXTURECUBE = 9,
    D3D11_SRV_DIMENSION_TEXTURECUBEARRAY = 10,
    D3D11_SRV_DIMENSION_BUFFEREX = 11
} D3D11_SRV_DIMENSION;

typedef struct D3D11_TEXTURE3D_DESC {
    UINT        Width;
    UINT        Height;
    UINT        Depth;
    UINT        MipLevels;
    DXGI_FORMAT Format;
    D3D11_USAGE Usage;
    UINT        BindFlags;
    UINT        CPUAccessFlags;
    UINT        MiscFlags;
} D3D11_TEXTURE3D_DESC;

typedef struct D3D11_SHADER_RESOURCE_VIEW_DESC {
    DXGI_FORMAT Format;
    D3D11_SRV_DIMENSION ViewDimension;
    union {
        struct { UINT MostDetailedMip; UINT MipLevels; } Buffer;
        struct { UINT MostDetailedMip; UINT MipLevels; } Texture1D;
        struct { UINT MostDetailedMip; UINT MipLevels; UINT FirstArraySlice; UINT ArraySize; } Texture1DArray;
        struct { UINT MostDetailedMip; UINT MipLevels; } Texture2D;
        struct { UINT MostDetailedMip; UINT MipLevels; UINT FirstArraySlice; UINT ArraySize; } Texture2DArray;
        struct { UINT MostDetailedMip; UINT MipLevels; } Texture3D;
        struct { UINT MostDetailedMip; UINT MipLevels; UINT FirstArraySlice; UINT ArraySize; } TextureCube;
        struct { UINT MostDetailedMip; UINT MipLevels; UINT FirstArraySlice; UINT ArraySize; } TextureCubeArray;
    };
} D3D11_SHADER_RESOURCE_VIEW_DESC;

#endif
