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
struct IUnknown {
    virtual HRESULT QueryInterface(FO4_REFIID riid, void** ppv) = 0;
    virtual ULONG AddRef() = 0;
    virtual ULONG Release() = 0;
};
struct ID3D11DeviceChild : IUnknown {};
struct ID3D11Resource : ID3D11DeviceChild {};
struct ID3D11Buffer : ID3D11Resource {};
struct ID3D11Texture1D : ID3D11Resource {};
struct ID3D11Texture2D : ID3D11Resource {};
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
    virtual HRESULT QueryInterface(FO4_REFIID riid, void** ppv) = 0;
    virtual ULONG AddRef() = 0;
    virtual ULONG Release() = 0;
    virtual HRESULT CreateBuffer(const D3D11_BUFFER_DESC* pDesc, const D3D11_SUBRESOURCE_DATA* pInitialData, ID3D11Buffer** ppBuffer) = 0;
};
struct ID3D11DeviceContext {
    virtual HRESULT QueryInterface(FO4_REFIID riid, void** ppv) = 0;
    virtual ULONG AddRef() = 0;
    virtual ULONG Release() = 0;
    virtual void DrawIndexed(UINT indexCount, UINT startIndex, INT baseVertex) = 0;
    virtual void Draw(UINT vertexCount, UINT startVertex) = 0;
    virtual void IASetVertexBuffers(UINT startSlot, UINT numBuffers, ID3D11Buffer* const* ppVertexBuffers, const UINT* pStrides, const UINT* pOffsets) = 0;
    virtual void IASetIndexBuffer(ID3D11Buffer* pIndexBuffer, DXGI_FORMAT format, UINT offset) = 0;
    virtual void ClearRenderTargetView(ID3D11RenderTargetView* pRTV, const FLOAT colorRGBA[4]) = 0;
    virtual void ClearDepthStencilView(ID3D11DepthStencilView* pDSV, UINT clearFlags, FLOAT depth, UINT8 stencil) = 0;
    virtual void ClearState() = 0;
    virtual void Flush() = 0;
    virtual HRESULT GetData(ID3D11Query* pAsync, void* pData, UINT DataSize, UINT GetDataFlags) = 0;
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

#endif
