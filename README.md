# fo4-nx — Native Nintendo Switch Port of Fallout 4

Experimental native AArch64 (`aarch64`) Nintendo Switch port of **Fallout 4 PC `1.10.163.0`**, built around the public-domain [f4_decomp](https://github.com/momusdigital/f4_decomp) C++ reconstruction and a custom Switch platform layer (`libnx` + `deko3d`).

> **Status: `p110-gfx-runtime` (built locally; `p106-p107` HW-verified on Switch: `begin=629`, `present=629`, `present_fail=0`, `frames_presented=629`, no crash)** — Not a playable game yet. The real Scaleform/GFx runtime (78 GFx objects, `BSScaleformManager` ctor + `LoadMovie`) is linked into the boot slice with a 0-trap call closure at depth 4 (depth 8 has 65 inline Scaleform/AS3 helper traps still to shim). The compiled game's `BSGraphics::Renderer::Begin`, `Renderer::CreateSwapChain` (+ real `CreateSwapChainRenderTarget`) and `FUN_141d0b670` (`IDXGISwapChain::Present`) run live per frame through the DX11 shim into `deko3d`; the D3D11 context uses the real vtable order, game DXBC bytecode resolves to precompiled Maxwell `.dksh` via F4SH v2 hash lookup, and compiled `Renderer::ClearColor`/`ClearDepthStencil` clear a real `Z24S8` depth target bound beside the swapchain color image. This repository holds only Switch-side compatibility headers, PE/shader loaders, Win32/CRT/D3D11 shims, build/audit scripts, and engineering docs.

## Current Highlights

- **Roadmap to the original main menu**: see [docs/ROADMAP_P106_TO_MENU.md](docs/ROADMAP_P106_TO_MENU.md) — 11 steps (`p106`→`p116`) from the live `DrawTriShape` quad to original Fallout 4 code + original `MainMenu.swf` on Switch.
- **Live game draw path (`p105`, HW-verified)**: compiled `BSGraphics::Renderer::DrawTriShape` (`0x180231550`) is called live every frame through the DX11 shim and draws a textured quad with `dkCmdBufDrawIndexed` on `deko3d` (screenshot `build/p105_game_draw_hw.jpg`, live frames `F:1180 -> F:4618`).
- **Compiled `Renderer::Begin` (`p106`)**: called every frame via the fixed-`x18` MSVC trampoline with a fake TEB/TLS, `Renderer` + `BSD3DResourceCreator` allocations, a real `0x800 B` `PerFrameConstantBuffer` (`rd+0x1b38`), and 5 trap callees overridden in the shim (`UpdatePendingBufferStatus`, `RendererShadowState::Invalidate`, `SetFrameBufferProperties`, `FlushCommands`, `ProcessDeferredTextureCopies`).
- **Real swapchain/present bridge (`p107`)**: compiled `Renderer::CreateSwapChain` calls the real compiled `CreateSwapChainRenderTarget` (`f4blk_141d10000_7_o2.cpp.obj`) over a DXGI device/adapter/factory + swapchain shim (fullscreen state, `GetDesc`, `ResizeTarget`, `GetBuffer`, `Present`, `CreateUnorderedAccessView`, `Texture2D::GetDesc`), and every frame ends with compiled `FUN_141d0b670` → `IDXGISwapChain::Present` → `fo4_rhi_end_frame` (direct call kept as fallback).
- **Real D3D11 context ABI + DXBC hash shader binding (`p108`, built locally)**: `ID3D11DeviceContext` rewritten to the real D3D11 vtable order (slots 0..114); F4SH pack v2 stores FNV-1a 32 of the source DXBC so shim `CreateVertexShader`/`CreatePixelShader` resolve game bytecode (`Shaders011.fxp` from `Fallout4 - Shaders.ba2`) to precompiled `.dksh` (3,893 entries, `P108_DXBC_MATCH_OK`); compiled `DrawTriShape`/`SetDirtyStates` now call the real slots (VS/PS shader, CB, layout, topology, SRV, sampler) and `main.c` binds the game draw pair through them.
- **Real render targets, clears + depth (`p109`, built locally)**: `deko3d` `Z24S8` depth image bound with the swapchain color target (depth test/write on); `ClearRenderTargetView`/`ClearDepthStencilView` clear the active targets; `RSSetViewports`/`RSSetScissorRects` drive the deko3d viewport/scissor; compiled `Renderer::ClearColor` and `Renderer::ClearDepthStencil` are called every frame with `RenderTargetManager::QCurrentPlatform*Target` overrides returning target 0; TLS offsets for `DAT_146a8cb18/20` are exported from the link map (`FO4_BOOT_TLS_146A8CB18_OFF=0x17b780`, `FO4_BOOT_TLS_146A8CB20_OFF=0x17b880`) so `main.c` never uses stale hardcoded offsets.
- **Win32/CRT/D3D11 -> `deko3d` runtime**: `Fallout4.exe` mapped (`59.13 MiB`, `260,313 / 260,313` `DIR64` relocations), live `DAT_<va>` population, `XINPUT1_3` menu, real Maxwell `.dksh` shaders from `fo4_shaders.pack`, and `deko3d` presentation on physical Tegra X1 hardware.

- **Scaleform/GFx runtime linked (`p110`, built locally)**: 78 real GFx objects linked (loader, renderer 2D/HAL-D3D1x, font/glyph caches, AS3 VM, MovieRoot, MsgFormat, context), 126+22 auto-resolved overrides, 3 anon-namespace alias fixes, CRT/math shims (`modf` for `FUN_14293764e`, `fmod`/`powf`/`strtod`/`snprintf`/`isspace`/`localeconv` in `fo4_crt_abi.c`); closure from `BSScaleformManager` ctor + `LoadMovie`: depth 4 = 0 traps, depth 8 = 65 inline Scaleform/AS3 helpers (declared-in-decomp without bodies).

## Current Engineering Metrics (`p110`)

| Area | Verified Metric |
|---|---|
| **Locked ABI** | `clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64` (`0` `static_assert` fails, exact `LLP64`, `30/30` MSVC symbol match) |
| **Game C++ COFF compilation** | **`25,555 / 27,045` (`94.5%`)** units compiled (`1,490` remaining) |
| **Boot PE slice (`fo4_boot_slice.dll`)** | **`6,712,320` B**, `0` undef, **`1,866`** linked real game objs, **`175`** IAT trampolines, **`6,229`** canonical `DAT_<va>` slots (**`6,080 / 6,229 = 97.61%`** live from `Fallout4.exe`), `DIR64=5,324`, SHA-256 `428136c71d184dfb95e36b08f7a3b4eb91c2ee106077ae64a98e41e3ab47793e` |
| **Switch NRO (`fo4-nx.nro`)** | **`864,312` B**, SHA-256 `cb3155fa9b35b5ebc6917aea53bf30dc5b411fe9d92fc70666ed21dbe0d99597` |
| **L1 boot-chain audit** | **100%** — all 9 groups `0` L1 traps (`WinMain 3/3`, `GameInit 129/129`, `FUN_140d3ee20 2/2`, `SpecifyMemoryLayout 5/5`, `BSResource::InitSDM 8/8`, `Main_InitRenderer 5/5`, `Main_InitGameData 25/25`, `Main_InitStartCell 21/21`, `MainLoop 11/11`) |
| **L2 trap surface** | **`74`** remaining, all `no_definition` (no definition in `f4_decomp` units) |
| **GFx closure (`p110`)** | `??0BSScaleformManager@@` + `?LoadMovie@BSScaleformManager@@`: **depth 4 = `0` traps**; depth 8 = `65` inline Scaleform/AS3 helpers (decomp partial classes without bodies; shims next) |
| **Host tests** | `RHI_CORE_TEST_OK`, `P109_CLEAR_OK color_clears=1 depth_clears=1`, `P108_DXBC_MATCH_OK` (`vs_hash=0xad21af0f`, `ps_hash=0xed864f52`), `PAIR_OK`, `DX11_SHIM_TEST_OK`, `RHI_HOST_TEST_OK` |
| **Offline Maxwell `.dksh` shaders** | **`3,893 / 3,932` (`99.01%`)** compiled (`DXBC -> vkd3d -> spirv-cross -> uam`), packed into **`12.27 MiB`** `fo4_shaders.pack` (**v2**, `reserved` = FNV-1a 32 of source DXBC, 3,893 hashed, 1,866 identical duplicates, 15 benign 1–2-byte dksh variants; SHA-256 `8805b4a15383c3a0e0a575eb2f572d683b61a92a7f4fc5a2ff82ee5a09d3943e`) |
| **Canonical data verification (full game)** | **`60,176 / 60,236` (`99.90%`)** `DAT_<va>` addresses verified live inside `Fallout4.exe` |

## Roadmap `p106 -> p116` (to original Fallout 4 main menu)

| Step | Goal | Status |
|---|---|---|
| `p106` | Compiled `Renderer::Begin` + `SetPerFrameConstants` CB | HW-verified |
| `p107` | Real `CreateSwapChain` / backbuffer / `Present` bridge | HW-verified (629 frames, `present_fail=0`) |
| `p108` | Shaders / input layouts / constant buffers | Built locally (real D3D11 ABI + DXBC hash) |
| `p109` | Real render targets / clear / depth | Built locally (Z24S8 depth + compiled clears) |
| `p110` | Scaleform / GFx initialization | Built locally (78 GFx objs linked, depth-4 closure 0 traps; depth-8 inline helpers next) |
| `p111` | `OpenMenu("MainMenu")` | Next |
| `p112` | Original `MainMenu.swf` GFx -> shim -> `deko3d` | Planned |
| `p113` | Input path | Planned |
| `p114` | `Main::OnIdle` | Planned |
| `p115` | Full `WinMain -> GameInit -> MainLoop` | Planned |
| `p116` | Final original main menu on Switch | Planned |

## Legal & Hygiene Rules

- **Zero copyrighted code or assets** are committed here. `vendor/`, `private/`, `build/`, `.exe`, `.dll`, `.ba2`, `.esm`, `.esp`, `.fos`, `.nro`, `.elf`, `.o`, `.obj`, `.lib`, `.pdb`, and generated objects/shaders are gitignored.
- Supply your own legally owned copy of **Fallout 4 GOTY PC `1.10.163.0`** (`Fallout4.exe` SHA-256 `5B2A58004F1856E51235132AB304B20C1434017067703E4282E8B0D5BC539623`).
- Pinned upstream references are recorded in [deps.lock.json](deps.lock.json).

## Architecture & Repository Layout

- `platform/include/` — ARM64/MSVC compatibility headers (`fo4_nx_compat.h`, `windows.h`, `d3d11.h`, `dxgi.h`, `new.h`, `excpt.h`, `intrin.h`, `fo4_sse2neon.h`, `xmmintrin.h`..`nmmintrin.h`, `directxmath.h`, `sal.h`).
- `platform/pe_loader/` — PE32+ data loader (`fo4_pe_loader.{h,c}`), W^X executable image mapper & dual-base `DIR64` relocator (`fo4_pe_exec.{h,c}`), IAT/DAT binders, SWF/BA2 readers and live verification tests.
- `platform/win32_compat/` — Switch `libnx` implementations of Win32 core (`CRITICAL_SECTION`, `SRWLOCK`, `TLS`, `QPC`/`QPF`, `VirtualAlloc`), buffered SD I/O & threads, FS enumeration/sync, `XINPUT1_3` + `WINMM`, COFF shim, and disabled optional PC middleware (`Bink2`, `GFSDK`, `SteamAPI`, `WinHttp`, `NvFlex`, `WSA`, `X3DAudio`).
- `platform/crt_compat/` — `MSVCR110` CRT bridge and AArch64 COFF CRT ABI exports (`fo4_crt_bridge.{h,c}`, `fo4_crt_abi.c`).
- `platform/rhi_deko3d/` — Native `deko3d` RHI (linear GPU pool, `RGBA8`/`BC1–BC7` textures, image/sampler descriptor sets, draw pipeline), `F4SH` shader pack loader (`fo4_shader_pack.{h,c}`), synthetic menu UI (`fo4_menu_ui.{h,c}`), and D3D11/DXGI shim (`fo4_dx11_shim.{h,c}`).
- `platform/switch_app/` — Homebrew bringup NRO (`main.c`, `build_nro.sh`) producing `fo4-nx.nro` for `hbmenu`/Title Override.
- `tools/` — Parallel WSL COFF builder (`build_f4_obj_wsl.py`), lexer-safe source normalizer (`prepare_f4_src.py`), `DXBC -> .dksh` shader pipeline (`dxbc_to_dksh.py`, `pack_dksh_shaders.py`), link/alias/override generators (`dry_run_full_link.py`, `gen_alias_overrides.py`, `gen_data_aliases.py`), and boot-PE builder/binders (`build_boot_pe.py`, `gen_boot_iat_header.py`, `gen_boot_dat_loader.py`).
- `docs/` — [ROADMAP_P106_TO_MENU.md](docs/ROADMAP_P106_TO_MENU.md), [ROADMAP.md](docs/ROADMAP.md), [ARCHITECTURE.md](docs/ARCHITECTURE.md), [FULL_LINK_AUDIT.md](docs/FULL_LINK_AUDIT.md), [BOOT_PE_PROTOTYPE.md](docs/BOOT_PE_PROTOTYPE.md), [BOOT_CHAIN_MAP.md](docs/BOOT_CHAIN_MAP.md), [SHADERS_AUDIT.md](docs/SHADERS_AUDIT.md), [IMPORT_DISPATCH_PLAN.md](docs/IMPORT_DISPATCH_PLAN.md).

## Next Steps

1. **HW-verify `p106` + `p107` on Switch**: upload `fo4-nx.nro` + `fo4_boot_slice.dll`, launch via Title Override (Isaac `010021c000b6a000` + held `R` -> `hbmenu` -> `fo4-nx`), check `bringup.log` for `setup ok ... sc=... rt=... ready=1`, `present ok=1`, and `summary ... begin=N present=N presents=N swap=1` with no crash.
2. **`p108`**: real shaders / input layouts / constant buffers on top of the game swapchain render target.
3. **`p109`–`p116`**: real RT/clear/depth -> Scaleform/GFx init -> `OpenMenu("MainMenu")` -> original `MainMenu.swf` -> input -> `Main::OnIdle` -> full `WinMain -> GameInit -> MainLoop` -> final original main menu on Switch.
