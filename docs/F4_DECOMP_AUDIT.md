# f4_decomp Switch / ARM64 Portability Audit

- Scan time: **114.65 s**
- Source files scanned: **27,169**
- Total source size: **435.5 MiB**
- Total source lines: **15,085,532**
- `build/units/*.json`: **19**

## `src/` Layout

| Dir | Files | Lines |
|---|---|---|
| `f4staging` | 21,346 | 13,486,987 |
| `f4global` | 4,678 | 1,313,529 |
| `vs2010` | 396 | 160,044 |
| `vs2008` | 623 | 29,022 |
| `third_party` | 2 | 261 |

## Portability Hazards

| Pattern | Total Hits | Files |
|---|---|---|
| `havok_ref` | 311,322 | 4,620 |
| `scaleform_ref` | 90,179 | 2,945 |
| `ms_int` | 88,014 | 9,113 |
| `bare_long` | 76,567 | 11,454 |
| `forceinline` | 60,503 | 6,460 |
| `sse_mm_call` | 54,362 | 3,235 |
| `interlocked_call` | 31,581 | 7,586 |
| `calling_conv` | 17,666 | 4,521 |
| `win_threads` | 11,676 | 1,646 |
| `declspec_dll` | 8,835 | 2,590 |
| `declspec_thread` | 7,216 | 3,324 |
| `declspec_align` | 6,260 | 2,996 |
| `msvc_misc_intrinsic` | 3,726 | 1,552 |
| `declspec_novtable` | 2,784 | 999 |
| `d3d11_api` | 2,359 | 121 |
| `operator_new_decl` | 1,320 | 653 |
| `pragma_pack` | 693 | 225 |
| `xaudio_api` | 212 | 21 |
| `win_io` | 197 | 49 |
| `win_virtualmem` | 109 | 27 |
| `external_dll_names` | 14 | 12 |
| `seh_try` | 11 | 5 |
| `seh_finally` | 7 | 3 |
| `xinput_api` | 6 | 1 |
| `seh_except` | 4 | 3 |

## Windows / MSVC / DirectX Headers

| Header | Includes |
|---|---|
| `intrin.h` | 8,308 |
| `xmmintrin.h` | 1,731 |
| `windows.h` | 755 |
| `emmintrin.h` | 751 |
| `directxmath.h` | 171 |
| `iosfwd` | 85 |
| `d3d11.h` | 45 |
| `xutility` | 44 |
| `iomanip` | 41 |
| `iostream` | 28 |
| `dxgiformat.h` | 23 |
| `tmmintrin.h` | 15 |
| `nmmintrin.h` | 15 |
| `xmemory` | 14 |
| `directxpackedvector.h` | 13 |
| `io.h` | 9 |
| `malloc.h` | 9 |
| `immintrin.h` | 9 |
| `xaudio2.h` | 8 |
| `smmintrin.h` | 6 |
| `xstring` | 6 |
| `d3d11_1.h` | 5 |
| `winsock2.h` | 5 |
| `xtree` | 4 |
| `xaudio2fx.h` | 3 |
| `process.h` | 3 |
| `winhttp.h` | 3 |
| `comdef.h` | 2 |
| `x3daudio.h` | 2 |
| `excpt.h` | 2 |
| `ios` | 1 |
| `dxgi.h` | 1 |
| `ws2tcpip.h` | 1 |
| `ole2.h` | 1 |
| `objbase.h` | 1 |

## External DLL / Middleware References

| Name | Hits |
|---|---|
| `xaudio2` | 9 |
| `dbghelp` | 4 |
| `gfsdk_ssao` | 1 |

## Top D3D11 / DXGI Symbols

| Symbol | Hits |
|---|---|
| `ID3D11Buffer` | 533 |
| `ID3D11ShaderResourceView` | 259 |
| `ID3D11DeviceContext` | 248 |
| `ID3D11Device` | 213 |
| `ID3D11Texture2D` | 193 |
| `ID3D11Resource` | 153 |
| `ID3D11DepthStencilView` | 101 |
| `ID3D11UnorderedAccessView` | 89 |
| `ID3D11View` | 85 |
| `ID3D11RenderTargetView` | 53 |
| `ID3D11Query` | 52 |
| `ID3D11InputLayout` | 50 |
| `ID3D11PixelShader` | 39 |
| `ID3D11SamplerState` | 31 |
| `ID3D11VertexShader` | 29 |
| `IDXGISwapChain` | 28 |
| `ID3D11ShaderReflectionConstantBuffer` | 25 |
| `ID3D11DepthStencilState` | 24 |
| `ID3D11DeviceChild` | 23 |
| `ID3D11BlendState` | 19 |
| `ID3D11ShaderReflectionVariable` | 14 |
| `ID3D11Texture3D` | 12 |
| `ID3D11ShaderReflection` | 12 |
| `ID3D11Texture1D` | 11 |
| `ID3D11ClassLinkage` | 9 |
| `IDXGIOutput` | 8 |
| `ID3D11RasterizerState` | 7 |
| `ID3D11DomainShader` | 6 |
| `ID3D11HullShader` | 5 |
| `IDXGIAdapter` | 5 |

## Top MSVC Intrinsics

| Intrinsic | Hits |
|---|---|
| `_mm_mfence` | 2,408 |
| `__rdtsc` | 742 |
| `__debugbreak` | 417 |
| `_rotl` | 63 |
| `_rotr` | 36 |
| `_BitScanForward` | 17 |
| `__cpuid` | 11 |
| `_BitScanReverse` | 9 |
| `__stosd` | 8 |
| `_ReturnAddress` | 3 |
| `__movsq` | 3 |
| `_BitScanReverse64` | 3 |
| `__stosq` | 2 |
| `_umul128` | 1 |
| `_mm_pause` | 1 |
| `__readgsqword` | 1 |
| `__cpuidex` | 1 |
