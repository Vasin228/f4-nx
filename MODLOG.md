# Fallout 4 Switch Port (`fo4-nx`) — MODLOG

## Milestone Summary

| Part | Tag | Status | Key Metrics |
|---|---|---|---|
| Part 110 | `p110-gfx-runtime` | Built Locally | **Real Scaleform/GFx runtime linked; closure from `BSScaleformManager` ctor + `LoadMovie` = 0 traps at depth 4.** Linked **78** GFx objects in batches 1–8 (`BSScaleformManager` ctor/`LoadMovie`; GFx Loader/LoaderImpl/ResourceLib/Renderer2D/HAL-D3D1x/DrawTextManager/FontMap/FontManager/TextKeyMap/Clipboard/ContextImpl/Renderer2DImpl/UIMessage; AS3 VM/MovieRoot/GlyphCache/MeshCache/MeshGenerator/Value/DisplayObject/NumberUtil/MsgFormat; FontMap HashSet nodes/SlotInfo/BufferStream) + auto-resolved overrides (126 alias/shape `?FUN_*@f4m_*`→real GFx symbols, 22 shape overrides to linked symbols, 3 anon-namespace mismatches `FUN_141b1d380`→`??0Source@fo4_anon_...`, `FUN_141b42ef0`→`GetBucketTable@fo4_anon_...`, `FUN_141b43c80`→`FindEntry@fo4_anon_...`, CRT tail `_mm_prefetch`→`fo4_mm_prefetch`, `FUN_14293764e`→`modf`). New `build/tmp_p110_*` tooling: `tmp_p110_objidx.py` (pure-Python COFF symbol index: **446,772** defined external symbols from **25,658** cached objs → `build/tmp_p110_objidx.pkl`), `tmp_p110_resolve2.py` (exact→alias→shape match with `f4m_*`/`fo4_anon_*`/`?A0x`/backref normalization), `tmp_p110_{closure,trapdefs,addobjs,round,blgraph,trace2}.py`. Platform: new `platform/win32_compat/fo4_scaleform_shims.c` (GFx `RectF`/`Color`/`Viewport`/`EntryData` ctors, `StreamParser::GetStream`), `fo4_crt_abi.c` `_WIN32` implementations (`__chkstk`, `vsnprintf`, `wcslen`, `wcscmp`, `towlower`, `snprintf`, `isspace`, `localeconv`, `strtod`, `fmod`, `fmodf`, `modf`, `powf`), `fo4_nx_compat.h` (`errno_t`, `<new>`, `_itoa_s`, `_abs64`, `__stosd`, `WriteNoFence`/`ReadPointerNoFence`/`WritePointerNoFence`, `fo4_perm_temp<T>`), `d3d11.h` (`D3D11_PRIMITIVE_TOPOLOGY` alias), new `d3d11_1.h`/`pshpack1.h`/`poppack.h`, `windows.h` sync/thread decls; `prepare_f4_src.py` rewriter fixes (Scaleform fwd-decls, template-spec hoist, missing `template<>`, multi-line `HashNode<...>::...` specs, `&Temporary()`→`fo4_perm_temp<T>()`, `&::get()`, lambda temporary binding, `this->ptr > 0`, `extern (RET)(__stdcall* ...)` IAT decls, local `CRITICAL_SECTION`/`dllimport` drop, `Stat_Default_Mem` enum injection, `<new>` placement new/delete dedupe, unary `operator delete` injection, multi-word functional casts, `ConstIterator` base, `Array<T>` fwd-decl, `__forceinline` call prefix, `extern "C"` block/def handling, `M128_SIMPLE_CALL_RE`). Depth-8 closure: **65** traps left, all inline Scaleform/AS3 helpers that the decomp partial classes declare without bodies (`Traits::GetParent/IsDynamic/GetClass`, `Class::GetPrototype`, `ASString`/`Value` conversions, `ArrayDataBase`/`HashSetBase`/`SPtr`/`ArrayPagedBase` templates, `SlotInfo::SetSlotValue`, `MsgFormat::Reserve`) — no symbol exists in any compiled object; needs source-level inline bodies or hand shims (next). **`fo4_boot_slice.dll` `6,712,320` B** (`SHA-256 428136c71d184dfb95e36b08f7a3b4eb91c2ee106077ae64a98e41e3ab47793e`, **`1,866`** real game objs, `175` IAT, `22` key entries, `DIR64=5,324`, `BOOT_DAT_LIVE: 6,080/6,229 = 97.61%`); **`fo4-nx.nro` `864,312` B** (`SHA-256 cb3155fa9b35b5ebc6917aea53bf30dc5b411fe9d92fc70666ed21dbe0d99597`); host tests `P108_DXBC_MATCH_OK`, `PAIR_OK`, `DX11_SHIM_TEST_OK`, `RHI_HOST_TEST_OK`; L1 100% 9/9, L2 `74` `no_definition`. HW verification pending (Switch offline); SD `fo4_shaders.pack` must be the v2 pack |
| Part 110b | `p110-gfx-runtime` (closure rounds 16–18) | Built Locally | **Closure rounds 16–18 applied: +60 GFx/AS3 objs (now 1,926), +89 overrides (now 774), class-scope placement-new rewriter fix.** Depth-8 closure went 234→98→88→68→65→102→76 traps (full-symbol closure fix revealed tail-`b` callees; remaining traps are inline Scaleform/AS3 helper families with no COFF symbol). `prepare_f4_src.py`: `rewrite_namespace_placement_new` now tracks class/struct bodies (`cls_stack`) so class-scope placement `operator new/delete(size_t, Heap*)` stays legal C++; only namespace-scope ones become `fo4_placement_new/delete`. New units compiled: `f4blk_142170000_f_f4`, `f4blk_142430000_3_f4`, `f4blk_142130000_9_f4`, `f4blk_142120000_c_f4`, `f4blk_142190000_c_o2`, `f4g_1422ce0b0` + batch-7 GFx units. **`fo4_boot_slice.dll` `6,870,016` B** (`SHA-256 649a0784c4dfc7946733be487f47c03b88051000a24f013d3980f5116637ef2d`, `DIR64=5,400`, `code_traps=12,866`, `data_placeholders=6,715`, `BOOT_DAT_LIVE: 6,151/6,300 = 97.63%`); **`fo4-nx.nro` `864,312` B** (`SHA-256 ea8d5ee971f5aabbf2eaa4e72045b86942beeb85700d2f51e738516cbe13efc5`). Next: implement missing Scaleform/AS3 inline-helper bodies/shims |
| Part 109 | `p109-rt-clear-depth` | Built Locally | **Real deko3d depth target + compiled clears + dynamic TLS offsets.** RHI: 1280x720 `Z24S8` depth image (`DkImageFormat_Z24S8`, `DkImageFlags_UsageRender`) bound with the swapchain color image in `fo4_rhi_begin_frame`; depth test+write enabled (`DkCompareOp_Less`), deterministic depth auto-clear to 1.0; new `fo4_rhi_clear_color()`, `fo4_rhi_clear_depth_stencil(flags, depth, stencil)`, `fo4_rhi_set_viewport()`, `fo4_rhi_set_scissor()`; stats fields `color_clears`, `depth_clears`, `depth_target_ready`. Shim: `ClearRenderTargetView` calls `fo4_rhi_clear_color` inside an open frame (auto-opens if outside), `ClearDepthStencilView` calls `fo4_rhi_clear_depth_stencil`, `RSSetViewports`/`RSSetScissorRects` pass D3D11 viewport/rect through to deko3d, new counters `dsv_clears`, `rt_sets`; new overrides `f4nx_current_render_target` / `f4nx_current_depth_target` (return 0) for the L2 trap `RenderTargetManager::QCurrentPlatformRenderTarget` (`@f4m_141d0b8b0`) and `QCurrentPlatformDepthStencilTarget` (`@f4m_141d0b970`). Compiled `Renderer::ClearColor` (`0x180230ed0`, RVA `0x230ed0`, disasm: state `ClearColor` at `game_rd+0x2450`, `rtView` at `game_renderer+0xa78`, ctx slot 50 `0x190`) and `Renderer::ClearDepthStencil` (`0x180230f50`, RVA `0x230f50`, read-only flag `+0x1b98`, `ClearStencil` `+0x2470`, `iDepthStencilSlice` `+0x1bc0`, `dsView[slice]` at `game_renderer + index*0x98 + slice*8 + 0x1d60`, ctx slot 53 `0x1a8`) are called every frame after `Renderer::Begin`; `main.c` stores the shim DSV at `game_renderer+0x1d60` and shadow clear values (0.05, 0.09, 0.16, 1.0). **p108b TLS fix**: compiled `__declspec(thread)` `DAT_146a8cb18/20` access uses `TLS_block + <placeholder offset in .data>`, which shifts on every relink (p107 `0x17b740/0x17b840`, after p108 `0x17b760/0x17b860`, now `0x17b780/0x17b880`) — `tools/build_boot_pe.py` exports `tls_offsets` from the map into `fo4_boot_iat.json` and `tools/gen_boot_iat_header.py` emits `FO4_BOOT_TLS_146A8CB18_OFF`/`FO4_BOOT_TLS_146A8CB20_OFF`; `main.c` uses them and grows the TLS block to `0x200000` B (70 TLS symbols in linked units exported, disasm verified to match). `main.c` keeps the F4SH v2 pack alive until after the frame-loop summary (detach + free before `fo4_rhi_shutdown`). **`fo4_boot_slice.dll` `5,446,144` B** (`SHA-256 43d2fd5c...c94f2`, `175` IAT, `DIR64=4839`, `code_traps=11,026`, `data_placeholders=5,895`, `BOOT_DAT_LIVE: 5,382/5,525 = 97.41%`); **`fo4-nx.nro` `852,024` B** (`SHA-256 40daf372...4d9d`); host tests `RHI_CORE_TEST_OK`, `P109_CLEAR_OK color_clears=1 depth_clears=1`, `P108_DXBC_MATCH_OK vs_hash=0xad21af0f ps_hash=0xed864f52`, `PAIR_OK`, `DX11_SHIM_TEST_OK`, `RHI_HOST_TEST_OK`; L1 100% 9/9, L2 95 `no_definition`. HW verification pending (Switch offline); SD `fo4_shaders.pack` must be the v2 pack (`8805b4a1...d3943e`) |
| Part 108 | `p108-real-dx11-abi-shader-hash` | Built Locally | **Real D3D11 device-context ABI + DXBC hash shader binding.** `platform/include/d3d11.h` `ID3D11DeviceContext` rewritten to the real D3D11 vtable order (slots `0..114`, verified against mingw-w64 `d3d11.h`: `VSSetConstantBuffers=7`, `PSSetShaderResources=8`, `PSSetShader=9`, `PSSetSamplers=10`, `VSSetShader=11`, `DrawIndexed=12`, `Draw=13`, `Map=14`, `Unmap=15`, `PSSetConstantBuffers=16`, `IASetInputLayout=17`, `IASetVertexBuffers=18`, `IASetIndexBuffer=19`, `IASetPrimitiveTopology=24`, `OMSetRenderTargets=33`, `ClearRenderTargetView=50`, `ClearDepthStencilView=53`, `ClearState=110`, `Flush=111`); shim context vtable maps slot `N -> stubs[N-3]` with real `VSSetShader`/`PSSetShader`/`VSSetConstantBuffers`/`IASetInputLayout`/`IASetPrimitiveTopology`/SRV/sampler handlers + counters (`shader_pack_attached, shader_matches, shader_misses, vs_sets, ps_sets, layout_sets, topology_sets, vs_cb_binds, srv_sets, sampler_sets`); `fo4_shader_pack.{h,c}` + `tools/pack_dksh_shaders.py` pack **v2** (`reserved` = FNV-1a 32 of the source DXBC, `fo4_shader_pack_find_by_hash()`): **3,893** entries, 3,893 hashed, 1,866 identical duplicates, 15 benign 1-2-byte dksh variants -> `fo4_shaders.pack` `12,865,280` B (`SHA-256 8805B4A1...D3943E`); `main.c` reads `Shaders011.fxp` from `Fallout4 - Shaders.ba2` (VS `0xBBED40`, PS `0xBC0D44`), creates game shaders + input layout + real context bindings; `SetDirtyStates` real path (`useLayout=0`, `dirty=0x40`); recompiled cached units `f4blk_141d00000_b_o2` / `141d10000_6_o2` / `141d10000_8_o2` / `141d10000_1_o2` against the real header. **`fo4_boot_slice.dll` `5,445,632` B** (`SHA-256 cc654996...4ea0`, `171` IAT, `DIR64=4835`, `BOOT_DAT_LIVE: 5,382/5,525 = 97.41%`); **`fo4-nx.nro` `852,024` B** (`SHA-256 83d7d3a9...8da9`); L1 100% 9/9, L2 95 `no_definition`; host tests `P108_DXBC_MATCH_OK vs_hash=0xad21af0f ps_hash=0xed864f52`, `RHI_CORE_TEST_OK`, `PAIR_OK`, `DX11_SHIM_TEST_OK`, `RHI_HOST_TEST_OK` | Verified Locally | Repo scaffolded, `f4_decomp` (`c02bbe96`) audited (`27,169` files, `15.09M` lines), `Fallout4.exe` `1.10.163.0` `16/16` probes matched, AArch64 slice **18/30** compiling (`7/12` fails = `operator new` `LLP64`/`LP64`) |
| Part 1 | `p001-msvc-arm64` | Verified Locally | Indexed `27,045` units / `269,826` unique funcs (`0` dups, `168` unresolved code VAs) in `3.85 s`; fixed `hkPlanarPrelude.h` `.m128*`/`operator new`/`register` -> **`28/30` (`93.3%`)** on `aarch64-none-elf`; caught real Itanium tail-padding ABI break (`ReferenceEffect`, `NavMeshSearchClosePoint`); locked **`aarch64-pc-windows-msvc` + `lld-link-18`** -> **`180/200` (`90.0%`)**, **`0` `static_assert` fails**, **`30/30` exact 1:1 MSVC symbol match** |
| Part 2 | `p002-link-proof` | Verified & Pushed | Added `DirectXMath` (MIT, NEON), `xapo.h`, `FILE_FLAG_BACKUP_SEMANTICS`, `ReadDirectoryChangesW`, `__time64_t`, paren-safe `extern "C"` isolation -> **`182/200` (`91.0%`)**; generated **`385,018` `/alternatename:` aliases** (`1.98 s`, `build/link/aliases_all.rsp`); proved real **5-unit cross-file `lld-link-18 /machine:arm64` link resolving `15/15` cross-unit edges (`158 -> 143`)** |
| Part 3 | `p003-pe-loader` | Verified & Pushed | Built portable C11 PE32+ data loader + `DIR64` relocation patcher (`platform/pe_loader/fo4_pe_loader.{h,c}`): `-Wall -Wextra -Werror` on host Clang and Switch `devkitA64` `aarch64-none-elf-gcc`; verified on real `Fallout4.exe` (`1.10.163.0`): **`59.13 MiB`** mapped, **`260,313/260,313` `DIR64` relocs (`88,899` data rebased + `171,414` code patched, `0` skipped/`0` other/`0` unsupported)**, `DAT_142c489e8[0]` vtable slot verified |
| Part 4 | `p004-win32-core` | Verified & Pushed | Built portable C11 Win32 runtime core (`platform/win32_compat/fo4_win32_core.{h,c}`, `test_win32_core.c`): recursive `CRITICAL_SECTION`, lazy `SRWLOCK`, 128-slot `TLS`, `QPC`/`QPF` (`armGetSystemTick()` `19.2 MHz` on Switch), `GetTickCount64`, `Sleep`, `VirtualAlloc`/`Free`/`Protect`, `GetLastError`; `-Wall -Wextra -Werror` multithreaded host test **PASS (`counter=4000, tls_ok=4/4`)** + Switch `libnx` cross-compile **`ARM64_CC=OK`** |
| Part 5 | `p005-win32-io-sync` | Verified & Pushed | Added unified Win32 `HANDLE` table, `64 KiB`-buffered SD file I/O (`CreateFile`, `ReadFile`, `WriteFile`, `SetFilePointerEx`, `GetFileSizeEx`, `\`->`/` path norm), manual/auto-reset `Event`, `CreateThread`, and timed `WaitForSingleObject` (`platform/win32_compat/fo4_win32_io.{h,c}`, `test_win32_io.c`); `-Wall -Wextra -Werror` host test **PASS (`bytes=26, result=1234`)** + Switch `libnx` **`ARM64_SWITCH_IO_CC=OK`** |
| Part 6 | `p006-rhi-and-imports` | Verified & Pushed | Built `f4rhi` `deko3d` backbone (`platform/rhi_deko3d/fo4_rhi.{h,c}`: device/queue/cmd+256 MiB GPU pool/double-buffered swapchain/begin+clear+present/shutdown) compiled `-Wall -Wextra -Werror` on host & Switch `libdeko3d` (**`ARM64_DEKO3D_CC=OK`**); classified all **`692` imports** (`tools/gen_import_table.py` -> `docs/IMPORT_DISPATCH_PLAN.md`): `CRT_MAP=338`, `WIN32_TODO=180`, `DISABLED_OPTIONAL=113`, `WIN32_CORE_READY=38`, `AUDIO_INPUT=21`, `RHI_DEKO3D=2` |
| Part 7 | `p007-switch-nro-bringup` | **Verified on HW** | Built & deployed **`fo4_nx_bringup.nro`** (`254,008` B, SHA-256 `FC2B6D1D...7D90AD`, `100%` remote hash match); **REAL SWITCH GREEN SCREEN CONFIRMED** (live `deko3d` frame + `Fallout4.exe` `1.10.163.0` loaded & `DIR64` relocs patched on hardware!) |
| Part 8 | `p008-crt-and-data-bridge` | Verified & Pushed | Audited all **`324,183`** non-code data symbol refs (`tools/gen_data_sym_table.py`, `1.28 s`): **`323,154` (`99.68%`)** live inside `fo4_pe_loader`'s `59.13 MiB` sections (`38,327` `.rdata` + `50,512` `.data` unique VAs; `outside` = only `2` unique VAs like `__ImageBase` `0x140000000`!); built portable `MSVCR110` CRT bridge (`platform/crt_compat/fo4_crt_bridge.{h,c}`, `-Wall -Wextra -Werror` host **PASS** + Switch `libnx` **`ARM64_SWITCH_CRT_CC=OK`**) |
| Part 9 | `p009-full-builder` | Verified & Pushed | Fixed `newlib` `<sys/cdefs.h>:252` `#undef __alignof` inside `fo4_nx_compat.h` (eliminated **all** `shared_ptr_base.h:327` `4x` + `hkPlanarPrelude.h:7020` `2x` errors!); added incremental parallel COFF builder `tools/build_all_f4_obj.py` (WSL ext4 cache `/home/vasin/.cache/fo4-nx-obj`); 501-unit stratified build: **`441/501` (`88.0%`) in `102.5 s`** |
| Part 10 | `p010-compat-fixes` | Verified & Pushed | Fixed `DirectXMath.h`/`DirectXPackedVector.h` NTFS/drvfs self-include + added `sal.h` (NEON `f4g_1402058d0.cpp` **PASS**!), `dxgiformat.h`, `LLP64` `long`/`unsigned long` `DWORD`/`LONG`/`ULONG` under `_MSC_VER`, `LONG64`, `ERROR_NOT_SUPPORTED`, `HRESULT_FROM_WIN32`, `GetCurrentDirectoryA/W`, `strtok_s`, `InterlockedExchangeAdd`, `std::_Xbad_alloc`, and namespace placement `operator new/delete` filter; 501-unit stratified build: **`453/501` (`90.4%`) in `86.7 s`** (`-12` fails!) |
| Part 11 | `p011-scaleform-and-templates` | Verified & Pushed | Added Scaleform forward decls (`FixedSizeHash`, `AllocatorGH`, `HashsetCachedEntry`, `HashsetCachedNodeEntry` — **all `6x` gone!**), `E_POINTER` (`windows.h`), and out-of-line `template<> ` normalizer (`prepare_f4_src.py`); 501-unit stratified build: **`459/501` (`91.6%`) in `85.6 s`** (`-6` more fails!) |
| Part 12 | `p012-template-ctor-fix` | Verified & Pushed | Tightened `rewrite_missing_template_spec` (`tools/prepare_f4_src.py`) to handle template constructors and skip members of explicitly specialized classes (`DoCreate` **`2x` gone!**); verified `Fallout4 - Shaders.ba2` (`12 MB`, single `ShadersFX\Shaders011.fxp` entry) + WSL `uam`/`glslangValidator` present; 501-unit stratified build: **`462/501` (`92.2%`) in `86.7 s`** |
| Part 13 | `p013-full-24787-obj` | Verified & Pushed | Built native-WSL runner `tools/build_f4_obj_wsl.py` (ext4 headers, zero `wsl.exe` spawn overhead, peaked **`9.3 units/s`**); **FULL `27,045`-unit Fallout 4 AArch64 COFF build finished**: **`24,787 / 27,045` (`91.7%`)** cached on WSL ext4 (`/home/vasin/.cache/fo4-nx-obj`), only `2,258` fails left across all 15M lines! |
| Part 14 | `p014-25010-obj` | Verified & Pushed | Added `std::_Xlength_error`/`_Xout_of_range`/`_Xinvalid_argument` (`49x` gone!), minimal `d3d11.h` (`45x` gone!), multi-line namespace `operator new/delete` (`124x` gone!), `_Interlocked*` builtin filter (`29x` gone!), and `M128_CALL_RE` (`29x` gone!); re-ran `2,258` fails in **`4m 30s`** -> **`+223` ok** = **`25,010 / 27,045` (`92.5%`)** real AArch64 COFF `.obj`! |
| Part 15 | `p015-full-link-audit` | Verified & Pushed (audit corrected in p030: **252,174 mangled undefs**, not 0) | **First FULL-GAME `lld-link-18 /machine:arm64` dry-run** (`25,010` `.obj` + `385,017` `/alternatename:` rules) finished in **`9.8 s`**! Only **`60` duplicates**, **`0` mangled C++ undefs**, **`11,481` unique undefs** (`9,711` `DAT_*` -> `fo4_pe_loader`, `1,372` `FUN_*`, `328` `other_c_or_win32`, `70` `crt_or_intrinsic`) -> [FULL_LINK_AUDIT.md](docs/FULL_LINK_AUDIT.md) |
| Part 16 | `p016-dat-bridge-and-fxp` | Verified & Pushed | Generated & Switch-compiled **`9,711 / 9,711` (`100.0%`)** `DAT_*` link bridge (`tools/gen_dat_link_bridge.py` -> gitignored `build/generated/fo4_dat_bridge.c`, **`ARM64_DAT_BRIDGE_CC=OK`** `-Wall -Wextra -Werror`); extracted & audited `Fallout4 - Shaders.ba2` (`tools/inspect_fxp_shaders.py` -> [SHADERS_AUDIT.md](docs/SHADERS_AUDIT.md)): **`3,932` valid `DXBC` shaders (`12.01 MiB`)** (`PS=2,354, VS=1,335, CS=105, HS=69, DS=69`) |
| Part 17 | `p017-dat-verified-and-input` | Verified & Pushed | **Verified `9,701 / 9,711` (`99.90%`)** live `DAT_*` pointers against real `Fallout4.exe` (`platform/pe_loader/test_dat_bridge.c`; only `10` outside: `DAT_140000000` `__ImageBase` + `9` `.text`-adjacent consts/thunks); added Switch `libnx` `XINPUT1_3` (3 ordinals) + `WINMM` timers (`platform/win32_compat/fo4_input_time.{h,c}`, host **PASS** + **`ARM64_SWITCH_INPUT_CC=OK`**) |
| Part 18 | `p018-rhi-draws-and-uam` | Verified & Pushed | Expanded `f4rhi` `deko3d` (`platform/rhi_deko3d/fo4_rhi.{h,c}`) with linear `256 MiB` GPU pool allocator (`DkMemBlockFlags_Code`), buffers, `.dksh` shaders (`_Static_assert` `DkShader`), vertex-buffer bind & `dkCmdBufDraw` (`HOST_RHI_CC=OK` + **`ARM64_DEKO3D_RHI_CC=OK`** `-Wall -Wextra -Werror`); verified `uam` Maxwell `.dksh` output (`pass_vs.dksh`/`pass_ps.dksh`, `512` B each) + confirmed Ubuntu 24.04 apt has `libvkd3d-shader1` & `spirv-cross` for `DXBC -> SPIR-V -> GLSL -> uam` |
| Part 19 | `p019-3601-switch-shaders` | Verified & Pushed | Installed `libvkd3d-dev`/`vkd3d-compiler` + `spirv-cross`; built `tools/dxbc_to_dksh.py` (`DXBC -> SPIR-V -> GLSL 430 -> layout(binding=N) -> uam`); **compiled `3,601 / 3,932` (`91.6%`, `17 MB`) REAL Fallout 4 shaders to Nintendo Switch Maxwell `.dksh` in `28.1 s`!** (`VS=1,335/1,335 100%`, `HS=69/69 100%`, `DS=69/69 100%`, `CS=101/105 96.2%`, `PS=2,027/2,354 86.1%`) |
| Part 20 | `p020-3893-shaders-99pct` | Verified & Pushed | Stripped `GL_ARB_derivative_control` (`dFdxCoarse`/`dFdyCoarse` -> `dFdx`/`dFdy`) in `tools/dxbc_to_dksh.py` -> **`3,893 / 3,932` (`99.01%`, `21 MB`) REAL Fallout 4 shaders compiled to Switch Maxwell `.dksh` in `32.1 s`!** (`VS=1,335/1,335 100%`, `HS=69/69 100%`, `DS=69/69 100%`, `PS=2,319/2,354 98.5%`, `CS=101/105 96.2%`); added `RGBA8`/`BC1/3/4/5/7` textures + constant buffers to `platform/rhi_deko3d/fo4_rhi.{h,c}` (**`ARM64_DEKO3D_RHI_CC=OK`**) |
| Part 21 | `p021-switch-bringup-full-stack` | Verified & Pushed | Linked full Switch runtime stack into **`fo4_nx_bringup.nro`** (`573,496` B, `SHA256=18C2C873...B4438B3`, `-Wall -Wextra -Werror`, `exit 0`): `libnx` + `libdeko3d` + `fo4_pe_loader` + `fo4_dat_bridge` (`9,711` `DAT_*` live check) + `fo4_win32_core` + `fo4_win32_io` (flushed logs) + `fo4_input_time` (`XINPUT1_3` + `WINMM`) + `fo4_crt_bridge` + `fo4_rhi` (test VB + `256x256` `BC7` texture) |
| Part 22 | `p022-shader-pack-12mb` | Verified & Pushed | Packed all **`3,893` Switch Maxwell `.dksh` shaders** into **ONE 256-byte-aligned `F4SH` archive** (`build/generated/fo4_shaders.pack`, **`12.27 MiB`**); added portable C11 loader `platform/rhi_deko3d/fo4_shader_pack.{h,c}` (**`SHADER_PACK_VERIFY: OK`**, **`ARM64_SHADER_PACK_CC=OK`** `-Wall -Wextra -Werror`) |
| Part 23 | `p023-win32-extra-and-audit` | Verified & Pushed | Audited all `328` `other_c_or_win32` link symbols (`41` already implemented, `55` disabled optional, `2` RHI, `3` `*_FUN_*`, `227` core Win32/MSVC); implemented `platform/win32_compat/fo4_win32_extra.{h,c}` (`_Init_thread_*`, `HeapAlloc`/`Free`, `CoTaskMem*`, `Encode`/`DecodePointer`, `GetSystemInfo`, FS ops, `WideCharToMultiByte`) -> host **PASS** + **`ARM64_SWITCH_EXTRA_CC=OK`** (`-Wall -Wextra -Werror`) |
| Part 24 | `p024-hw-log-verified` | **Verified on HW** | **LIVE SWITCH `bringup.log` CONFIRMED!** `qpf=19200000 ram_mb=3285 cores=4 tls_ok=1 crt_ok=1`, `PE OK mapped=59.13 MiB dir64=260313 unresolved=0`, **`[DAT] ok=9701 missing=10 total=9711`**, **`[RHI] init rc=0 buf_rc=0 bc7_rc=0 tex_bytes=65536 gpu_used=66048`**, `shutdown frames=58` (clean `XINPUT1_3` exit + flushed log!) |
| Part 25 | `p025-diamondnx-recon-and-grid` | Verified & Pushed | Cloned `jose-guilherme93/diamondnx` (`5cd6f379`, `CC0-1.0`, untracked in `vendor/diamondnx`); captured full `WinMain` boot chain in [BOOT_CHAIN_MAP.md](docs/BOOT_CHAIN_MAP.md) (`WinMain=FUN_140d35930`, `GameInit=FUN_140d360a0`, `InitRenderer=FUN_140d42310`, `InitGameData=FUN_140d3eff0`); renamed Switch output to **`fo4-nx.nro`** (`573,496` B, `SHA256=C6CBCAB9...2FA80`) for `hbmenu` main-grid visibility |
| Part 26 | `p026-winmain-chain-compiled` | Verified & Pushed | Added `_time64` (`fo4_nx_compat.h`), `GetActiveWindow`/`FindWindowA`/`SetForegroundWindow` (`windows.h`), and minimal `excpt.h`; **compiled `f4blk_140d30000_6_o2.cpp` (`GameInit` `FUN_140d360a0` + `MainLoop` `FUN_140d36d50`) -> `RC=0`!** **100% of Fallout 4's real boot chain (`WinMain` -> `GameInit` -> `InitRenderer` -> `InitGameData` -> `InitStartCell` -> `MainLoop` -> `Shutdown`) is now compiled to AArch64 COFF `.obj` with exact MSVC ABI!** |
| Part 27 | `p027-boot-chain-link` | Verified & Pushed | Verified 6-unit Fallout 4 boot-chain link via `tools/check_boot_link.py` (`lld-link-18 /machine:arm64`): only `24` `DAT_*`, `20` `FUN_*`, `5` CRT, and **`10` real Win32 imports**; implemented all remaining boot-chain Win32 helpers (`CoInitialize`, `CoUninitialize`, `FindWindowA`, `GetActiveWindow`, `SetForegroundWindow`, `SetUnhandledExceptionFilter`, `PeekMessageA`, `TranslateMessage`, `DispatchMessageA`) in `fo4_win32_extra.{h,c}` (**PASS** + **`ARM64_SWITCH_EXTRA_CC=OK`**) |
| Part 28 | `p028-win32-coff-shim` | Verified & Pushed | Built AArch64 COFF shim `platform/win32_compat/fo4_win32_coff_shim.c` (`SHIM_COFF_CC=OK`, `1,383` B, `-Wall -Wextra -Werror`) and verified with `tools/verify_boot_shim_link.py`: **`win32_boot_remaining = 0` (`10/10` Win32 boot imports routed cleanly to `fo4_*` runtime!)** |
| Part 29 | `p029-full-coff-shims` | Verified & Pushed | Expanded `fo4_win32_coff_shim.c` (`7.7 KB`) + added `fo4_disabled_middleware.c` (`3.3 KB`, `55` disabled `Bink2`/`GFSDK`/`SteamAPI`/`WinHttp`/`Flex` symbols), both `-Wall -Wextra -Werror` AArch64 COFF **OK**; full `25,013`-object `lld-link-18` dry-run (`10.8 s`): real unresolved `other_c_or_win32` dropped **`328 -> 214` (`-114` symbols in one shot!)** (`77` `fo4_*` refs ready to link) |
| Part 30 | `p030-win32-crt-batch` | Verified & Pushed | **Audit correction**: `/demangle:no` real surface = **264,206 undef** (**252,174 mangled C++**, 9,711 DAT, 1,372 FUN, 623 `__imp_*`, 152 `fo4_*`, 106 newlib, 42 third-party, 13 game/optional, **11 MSVC CRT + 2 RHI actionable**; 165 inherent dups); added `fo4_win32_abi.h` + `fo4_win32_fs_sync.{h,c}` (FS enum/info/attributes/drives/user/module/FILETIME/TZ), mutex/semaphore/threads in `io.c`, misc in `extra.c`, WSA/X3DAudio/HID/NVTX in middleware, new **`fo4_crt_abi.c`** (39 exports); host tests all PASS; boot-chain honestly **679 mangled / 746 undef** with `win32_boot_remaining=0` |
| Part 31 | `p031-rhi-descriptors` | **Verified on HW (`p031b`)** | Image/sampler descriptor sets + RGBA8 upload + vertex attribs/draw pair in `fo4_rhi`; `fo4_dx11_shim.{h,c}` (D3D11/DXGI -> fo4_rhi, COFF-compilable); `main.c` draws real VS idx 3642 + PS idx 3647 from F4SH on a 32x32 RGBA8 texture; **CONFIRMED ON REAL SWITCH SCREENSHOT (`p031b`)**: crisp 4-color RGBY quad + white border over deep green PE-OK clear! NRO **630,840 B** SHA256 `D2AF96E4...37F8` |
| Part 32a | `p032a-alias-overrides` | Verified & Pushed | Added reproducible generator `tools/gen_alias_overrides.py` (`llvm-nm-18 --defined-only` same-stem RHS drift fix + `atexit=?atexit@@YAHP6AXXZ@Z`), integrated replace-in-place into `tools/dry_run_full_link.py`; **264,206 -> 253,214 unique undefs (`-10,992` exact!)** in `8.5 s` (`mangled_cpp` `252,174 -> 241,218`, `f4_code_FUN` `1,372 -> 1,337`, `crt_newlib` `106 -> 105`, `plain_actionable=11`) |
| Part 32b | `p032b-boot-pe-linked` | Verified & Pushed | Built **first 0-undef AArch64 PE32+ link prototype** of Fallout 4's 6-unit boot chain via `tools/build_boot_pe.py`: **`build/p032/fo4_boot_slice.dll` (`101,376` B, `machine=0xaa64`, `SizeOfImage=118,784` B, `relocs=[DIR64=8]`, `exit 0`, `undef=0`)**; caught & fixed `misaligned ldr/str offset` via `.p2align 4` on ARM64 code/data placeholders -> [BOOT_PE_PROTOTYPE.md](docs/BOOT_PE_PROTOTYPE.md) |
| Part 31b | `p031b-hw-verified` | **Verified on HW** | Deployed `fo4-nx.nro` (`630,840` B, SHA256 `D2AF96E4...37F8`, 100% remote match) + confirmed `fo4_shaders.pack` (`E6CC893B...0515`) on Switch; **captured live Switch screenshot (`build/p031_hw_screen.jpg`, `71,666` B)** proving real Fallout 4 **VS idx 3642 + PS idx 3647 Maxwell `.dksh`** shaders, `deko3d` descriptor sets, linear sampler, and `32x32` RGBA8 texture upload render cleanly on physical Tegra X1 hardware! |
| Part 33 | `p033-pe-exec-loader` | Verified & Pushed | Added minimal AArch64 PE32+ image mapper & `DIR64` relocator `platform/pe_loader/fo4_pe_exec.{h,c}` + `test_pe_exec.c`; verified on real `build/p032/fo4_boot_slice.dll`: **`PE_EXEC_VERIFY: OK size=118784 secs=5 dir64=8 pad=0`**, Switch `devkitA64` **`ARM64_SWITCH_PE_EXEC_CC=OK`** (`-Wall -Wextra -Werror`) |
| Part 34 | `p034-pe-exec-jit-rx` | Verified & Pushed | Added strict W^X `fo4_pe_exec_make_executable()` (`libnx` `jitCreate`/`jitTransitionToWritable`/`jitTransitionToExecutable` + `armDCacheFlush`/`armICacheInvalidate` on Switch, `mprotect(PROT_READ|PROT_EXEC)` on POSIX); verified on real `fo4_boot_slice.dll`: **`text_rva=0x1000 text_sz=25480 rx=1 dir64=8`**, Switch **`ARM64_SWITCH_PE_EXEC_CC=OK`** |
| Part 35 | `p035-dual-base-reloc` | Verified & Pushed | Added dual-base `DIR64` rebasing helper (`apply_dir64_pass`) so Switch `jitCreate` re-targets `.text` `DIR64` slots to live `jit_rx_base` while keeping data slots on `base`; linked `fo4_pe_exec.c` into `build_nro.sh` -> **`fo4-nx.nro` (`630,840` B, `SHA256=CBF67542...9FF2`, `exit 0`)** |
| Part 36 | `p036-boot-pe-iat-trampolines` | Verified & Pushed | Linked **all 4 real COFF shims** (`win32`, `disabled_middleware`, `crt_abi`, `dx11_shim`) into `fo4_boot_slice.dll` (`105,472` B, `undef=0`, `exit 0`); replaced **`154`** `fo4_*` runtime traps with **real `adrp/ldr/br x16` IAT trampolines** (`code_traps` dropped **`576 -> 453`**!); verified via `test_pe_exec`: **`PE_EXEC_VERIFY: OK size=126976 rx=1 dir64=11 pad=1`** |
| Part 37 | `p037-iat-resolver` | Verified & Pushed | Exported exact `/map` RVAs for all **`154` `__fo4_iat_*` slots** + key entries (**`WinMain=0x16a0`**, `CoInitialize=0x4700`, `FindWindowA=0x4720`, `GetActiveWindow=0x4730`) via `tools/gen_boot_iat_header.py` -> gitignored `build/generated/fo4_boot_iat_bind.h` |
| Part 38 | `p038-live-pe-roundtrip` | **Verified on HW (`p038b`)** | Switched all `154` IAT trampolines in `tools/build_boot_pe.py` to **distance-independent `ldr x16, 1f; ldr x16, [x16]; br x16; .quad __fo4_iat_*`** (`relocs=[ABSOLUTE=1, DIR64=165]`, `fo4_boot_slice.dll` `108,032` B); patched `.text`-local `DIR64` slots inside `jit_rw_base` in `fo4_pe_exec.c`; wired live `CoInitialize`/`FindWindowA`/`GetActiveWindow` round-trip test into `platform/switch_app/main.c` -> **`fo4-nx.nro` (`639,032` B, `SHA256=1D4C46E3...FEDF14`, `exit 0`)** |
| Part 38b | `p038b-hw-verified` | **Verified on HW** | **LIVE SWITCH `bringup.log` CONFIRMED BOTH `[PE-EXEC]` AND `2,647` REAL SHADER DRAWS!** **`[PE-EXEC] OK dir64=165 text_rel=8 bound=3 co_init=0 find_win=0x0 active_hwnd=0x6aba37d01c`**; **`[RHI-DRAW] frames_presented=2647 draw_ok_frames=2647 draw_fail_frames=0 ready=1`**; `shutdown frames=2647` |
| Part 39 | `p039-full-154-iat-binder` | **Verified on HW (`p039b`)** | Added `platform/pe_loader/fo4_boot_iat.h` + extended `tools/gen_boot_iat_header.py` to generate **`fo4_boot_iat_bind_all()` binding ALL `154 / 154` live `fo4_*` slots**; linked `fo4_win32_fs_sync.c` + `fo4_boot_iat_bind.c` into `build_nro.sh` -> **`fo4-nx.nro` (`684,088` B, `SHA256=7A48282F...A19FA`, `exit 0` `-Wall -Wextra -Werror`)** |
| Part 39b | `p039b-hw-verified` | **Verified on HW** | **LIVE SWITCH `bringup.log` CONFIRMED `bound=154/154`!** `[PE-EXEC] OK dir64=165 text_rel=8 bound=154/154 co_init=0 find_win=0x0 active_hwnd=0x56c9b6a01c`, `[RHI-DRAW] frames_presented=142 draw_ok_frames=142 draw_fail_frames=0 ready=1`, `[RHI] shutdown frames=142` |
| Part 40 | `p040-data-aliases-185k` | Verified & Pushed | Added **`tools/gen_data_aliases.py`** (`2.8 s`): collapsed **`185,385` mangled per-unit data refs** onto **`56,012` unique canonical `DAT_<va>` symbols** (`60,236` total w/ plain `DAT_*`!), shrinking non-data `mangled_cpp` across ALL 15M lines from **`241,218 -> 55,833` (`-76.9%`!)** |
| Part 41 | `p041-verify-60k-dat-live` | Verified & Pushed | **Verified ALL `60,236` canonical `DAT_<va>` addresses** (covering **`195,096`** total plain+mangled data refs!) against live `Fallout4.exe` via `tools/gen_all_dat_verify.py` + `test_all_dat_bridge.c`: **`ok=60,176 / missing=60 / total=60,236 (99.90%)`**, Switch `devkitA64` **`ARM64_ALL_DAT_BRIDGE_CC=OK`** (`-Wall -Wextra -Werror`) |
| Part 42 | `p042-full-link-58k` | Verified & Pushed | Integrated `data_aliases.rsp` (`185,385` rules) into `tools/dry_run_full_link.py` (`570,409` total aliases); **measured full `25,015`-object `lld-link-18 /demangle:no` with `60,236` canonical `DAT_<va>` definitions: `264,206 -> 253,214 -> 58,115` (`-206,091` / `-78.0%`!!)** (`pe_data_DAT = 0`, `mangled_cpp = 55,833`, `f4_code_FUN = 1,337`, `dllimport_imp = 620`, `other = 171`, `fo4_* = 154`); deployed **`fo4-nx.nro` (`684,088` B, `p039`)** to Switch (100% SHA-256 match) |
| Part 43 | `p043-plus115-obj-25126` | Verified & Pushed | Added `platform/include/new.h` (`-25`), `std::_Xbad_function_call` (`-20`), `__RTDynamicCast` decl (`-19`), and `[...]` indexing in `M128_FIELD_RE` (`-45`); **rebuilt `2,034` failing units in `224.9 s` -> `+115` new `.obj` (`25,126 / 27,045 = 92.9%`!)**; `f4_code_FUN` dropped **`1,337 -> 1,278 (-59)`**; all 4 errors gone from top-10! |
| Part 44 | `p044-plus110-obj-25236` | Verified & Pushed | Fixed split return-type `template<>` rewrite (`155x -> 114x`), `BSTArrayBase::AddUninitialized` const `IAllocatorFunctor&` (`55x -> 0`), and staging `TlsGetValue(unsigned long)` (`19x -> 0`); **rebuilt `1,919` failing units in `195.3 s` -> `+110` new `.obj` (`25,236 / 27,045 = 93.3%`, `+225` in 2 passes!)**; `f4_code_FUN` **`1,278 -> 1,219` (`-118` total!)**, `WITH_DAT_BRIDGE_UNDEF_TOTAL` **`58,686 -> 58,380`**! |
| Part 45 | `p045-asm-label-fix-25271` | Verified & Pushed | Kept top-level `extern "C"` intact before first `namespace f4m_*` in `prepare_f4_src.py` (`asm label after first use` **`42x -> 0`**!); **rebuilt `1,809` failing units in `186.5 s` -> `+35` new `.obj` (`25,271 / 27,045 = 93.4%`, `+260` in 3 passes!)**; `f4_code_FUN` **`1,219 -> 1,216` (`-121` total!)**, `WITH_DAT_BRIDGE_UNDEF_TOTAL` **`58,380 -> 58,340`**, `pe_data_DAT` **`15 -> 7`**! |
| Part 46 | `p046-boot-dat-bridge-179` | Verified & Pushed | Collapsed `fo4_boot_slice.dll` data placeholders **`276 -> 185` (`-91` dupes)** via canonical `DAT_<va>` replace-in-place aliases -> **`84,992` B (`-23 KB`, `rc=0 undef=0`)**; added `tools/gen_boot_dat_loader.py` + `test_boot_dat_bind.c` -> live `Fallout4.exe` **`BOOT_DAT_LIVE: ok=179 missing=4 total=183 (97.81%)`**, Switch **`ARM64_BOOT_DAT_BIND_CC=OK`**! |
| Part 47 | `p047-boot-dat-switch-nro` | Built & Pushed (Switch asleep) | Linked `fo4_boot_dat_bind.c` into `build_nro.sh` + called `fo4_boot_dat_populate_from_pe()` in `main.c` (logs `[BOOT-DAT] ok=...`); rebuilt **`fo4-nx.nro` (`684,088` B, `SHA256=91E9B4A8...6099E`, `exit 0` `-Wall -Wextra -Werror`)**; one-shot deploy skipped (Switch asleep). |
| Part 48 | `p048-crt-primitives-and-winmain-trace` | Verified & Pushed | Added real AArch64 `cntvct_el0` `__rdtsc`, fail-fast `__std_terminate`, and Switch `__chkstk` in `fo4_crt_abi.c` (host/COFF/devkitA64 all OK); traced `WinMain` (`0x1800016a0`, 64 B) -> `GameInit` (`0x180001880`, 167 branches / 129 unique): first 4 calls already live (`CoInitialize`, `FUN_140d3ec60`, `FindWindowA`, `SetForegroundWindow`), first trap = `FUN_1401cea50`! |
| Part 49 | `p049-inline-anon-ns-25403` | Verified & Pushed | Added `rewrite_anon_namespaces` (`inline namespace fo4_anon_<stem>_N`) in `tools/prepare_f4_src.py` -> **eliminated ALL `145x` anon-ns linkage errors (`104x` fn + `41x` var -> `0`)** + compiled **`BSResource::InitSDM` (`f4g_141b7cf20.cpp`)** (**`5/6`** first `GameInit` callees compiled!); **`+132` new `.obj` in `172.2 s` -> `25,403 / 27,045` (`93.9%`, `+392` total in `p043`–`p049`!)**; `f4_code_FUN`: **`1,216 -> 1,167` (`-170` total!)** |
| Part 50 | `p050-94pct-6of6-gameinit` | Verified & Pushed | Added `_strtoui64` decl (`18x -> 0`) + `const_cast` on `f4blk_141b10000_a_o2.cpp:945`; **rebuilt `1,642` failing units in `167.6 s` -> `+19` new `.obj` (`25,422 / 27,045 = 94.0%`, `+411` total in `p043`–`p050`!)**; **ALL `6/6` first `GameInit` callees compiled**; `f4_code_FUN`: **`1,167 -> 1,165` (`-172` total!)**, `pe_data_DAT`: **`17 -> 9`**! |
| Part 51 | `p051-gameinit-12obj-pe` | **Verified on HW (`p051b`)** | Expanded `fo4_boot_slice.dll` **`6 -> 12` real game `.obj`s** (added all 6 first `GameInit` callees incl. `BSResource::InitSDM`): **`125,952` B, `rc=0 undef=0`, `DIR64=180`, `154` IAT**; live `Fallout4.exe` **`BOOT_DAT_LIVE: ok=250/257 (97.28%)`**; `test_pe_exec` **OK**; rebuilt **`fo4-nx.nro` (`688,184` B, `SHA256=764105C6...F2F2`, `exit 0`)**! |
| Part 51b | `p051b-hw-verified` | **Verified on HW** | **LIVE SWITCH `bringup.log` CONFIRMED!** **`[BOOT-DAT] ok=250 missing=7 total=257`**, **`[PE-EXEC] OK dir64=180 text_rel=15 bound=154/154 co_init=0 find_win=0x0 active_hwnd=0xbfadc901c`**, **`[RHI-DRAW] frames_presented=293 draw_ok_frames=293 draw_fail_frames=0 ready=1`**, `shutdown frames=293`! |
| Part 52 | `p052-gameinit-live-step` | **Verified on HW (`p052b`)** | Added `fo4_sh_get_folder_path_a()` (`SHGetFolderPathA` -> `sdmc:/switch/fo4-nx`) + `sprintf_s` in `fo4_crt_abi.c` -> **`155` IAT slots** (`126,464` B `fo4_boot_slice.dll`, `rc=0 undef=0`, `DIR64=182`); wired live `FUN_141b41a60()` call in `main.c`; rebuilt **`fo4-nx.nro` (`688,184` B, `SHA256=481E26E9...8AFA`)**! |
| Part 52b | `p052b-hw-verified` | **Verified on HW** | **LIVE SWITCH `bringup.log` CONFIRMED!** **`[GAMEINIT-LIVE] fun_141b41a60_ok=1`**, **`[BOOT-DAT] ok=250/257`**, **`[PE-EXEC] OK dir64=182 text_rel=16 bound=155/155 co_init=0 find_win=0x0 active_hwnd=0x78291b01c`**, **`[RHI-DRAW] frames_presented=65 draw_ok_frames=65 draw_fail_frames=0 ready=1`**, `shutdown frames=65`! |
| Part 53 | `p053-big-nro-dx11-gameinit` | **Verified on HW (`p053b`)** | Wired `FormatTextBuffer` -> `sprintf_s` + COFF `sprintf` (`0` traps in `FUN_1401cea50` & `FUN_140d3ec60`!) -> **`156` IAT slots** (`132,096` B 13-obj `fo4_boot_slice.dll`); split `fo4_dx11_shim` COM vtables with live **`Present` / `CreateBuffer` / `ClearRenderTargetView`** -> `fo4_rhi` |
| Part 53b | `p053b-hw-verified` | **Verified on HW** | **MAJOR HW MILESTONE!** Fixed unified `svcMapProcessCodeMemory` (`Perm_Rx` + `Perm_Rw` + `unified + rva` `DIR64`) + COFF `fo4_coff_format()` (`va_list` MSVC↔GCC isolation) + added `FUN_141c952f0` (13th obj); **LIVE SWITCH `bringup.log`**: **`[GAMEINIT-LIVE] fun_141b41a60_ok=1 fun_1401cea50_ok=1 fun_140d3ec60_ok=1 save_path="sdmc:/switch/fo4-nx\My Games\Fallout4\Fallout4.INI"`**, **`[BOOT-DAT] ok=257/264`**, **`bound=156/156`**, **`[DX11-LIVE] dev_rc=0 buf_rc=0 buffers=1`**, **`frames_presented=313/313`**! |
| Part 54 | `p054-dx11-tex2d-draw-and-trace` | **Verified on HW (`p054b`)** | Added live `CreateTexture2D` (`32`-slot pool), `IASetVertexBuffers`, and `Draw` -> `fo4_rhi` (**`159` IAT slots**, `132,608` B `fo4_boot_slice.dll`); moved `[DX11-LIVE]` after `upload_texture_rgba8`; traced `FUN_140d3ee20` -> `BSResource::InitSDM` |
| Part 54b | `p054b-hw-verified` | **Verified on HW** | **LIVE SWITCH `bringup.log` CONFIRMED!** **`[DX11-LIVE] dev_rc=0 fl=0xb000 buf_rc=0 tex_rc=0 buffers=1 textures=1`**, **`bound=159/159`**, **`[BOOT-DAT] ok=257/264`**, **`[GAMEINIT-LIVE] ... save_path="sdmc:/switch/fo4-nx\My Games\Fallout4\Fallout4.INI"`**, **`frames_presented=139/139`**! |
| Part 55 | `p055-bsresource-22obj-pe` | **Verified on HW (`p055b`)** | Expanded `fo4_boot_slice.dll` **`13 -> 22` real game `.obj`s** (+9 `FUN_140d3ee20` & `BSResource::InitSDM` callees!): **`204,800` B, `rc=0 undef=0`, `DIR64=245`, `159` IAT**; live `Fallout4.exe` **`BOOT_DAT_LIVE: ok=375/383 (97.91%)`** (`+118` live globals!) |
| Part 55b | `p055b-hw-verified` | **Verified on HW** | **LIVE SWITCH `bringup.log` CONFIRMED!** **`[BOOT-DAT] ok=375/383`**, **`[PE-EXEC] OK dir64=245 text_rel=44 bound=159/159`**, **`[GAMEINIT-LIVE] ... save_path="sdmc:/switch/fo4-nx\My Games\Fallout4\Fallout4.INI"`**, **`[DX11-LIVE] dev_rc=0 buf_rc=0 tex_rc=0 buffers=1 textures=1`**, **`frames_presented=82/82`**! |
| Part 56 | `p056-devnull-23obj-pe` | Built & Pushed | Fixed `BSResource::DevNull` anon-ns cast (`f4blk_141b80000_0_o2.cpp` -> `DEVNULL_OBJ_CC=OK`, **`25,423 / 27,045`**!); expanded `fo4_boot_slice.dll` **`22 -> 23` real game `.obj`s** (`207,360` B, `rc=0 undef=0`, `DIR64=245`, `159` IAT); **`BOOT_DAT_LIVE: ok=379/387 (97.93%)`**; rebuilt **`fo4-nx.nro` (`688,184` B, `SHA256=6F5753B3...8B90`)**! |
| Part 57 | `p057-38obj-boot-pe` | Built & Pushed | Added 15 curated `MemoryManager`/`BSTArrayBase`/`BSResource` `.obj`s -> **`38` real game `.obj`s** (`268,800` B, `rc=0 undef=0`, **`code_traps` `824 -> 768` (`-56`!)**, `DIR64=295`, **`159` IAT**); **`BOOT_DAT_LIVE: ok=445/454 (98.02%)`**; `test_pe_exec` **OK**; rebuilt **`fo4-nx.nro` (`692,280` B, `SHA256=773EB061...47EE`)**! |
| Part 58 | `p058-bsresource-82obj-pe` | **Verified on HW (`p058b`)** | Added remaining 44 curated `0x141b*` `BSResource`/`MemoryManager` `.obj`s -> **`82` real game `.obj`s** (`407,040` B, `rc=0 undef=0`, `DIR64=389`, **`159` IAT**, **`213 KB`** live AArch64 MSVC `.text`!); **`BOOT_DAT_LIVE: ok=560/571 (98.07%)`** |
| Part 58b | `p058b-hw-verified` | **Verified on HW** | **LIVE SWITCH `bringup.log` CONFIRMED!** **`[BOOT-DAT] ok=560/571`**, **`[PE-EXEC] OK dir64=389 text_rel=126 bound=159/159`**, **`[GAMEINIT-LIVE] ... save_path="sdmc:/switch/fo4-nx\My Games\Fallout4\Fallout4.INI"`**, **`[DX11-LIVE] dev_rc=0 buf_rc=0 tex_rc=0 buffers=1 textures=1`**, **`frames_presented=86/86`**! |
| Part 59 | `p059-127obj-boot-pe` | **Verified on HW (`p059b`)** | Added 45 curated `0x140d*`/`Settings`/`BSResource` `.obj`s -> **`127` real game `.obj`s** (`618,496` B, `rc=0 undef=0`, **`316 KiB`** `.text`!, `DIR64=428`, **`159` IAT**); **`BOOT_DAT_LIVE: ok=871/885 (98.42%)`** (`+311` live globals!); `test_pe_exec` **OK**; rebuilt **`fo4-nx.nro` (`696,376` B, `SHA256=89B2FA32...C9C2`)**! |
| Part 59b | `p059b-hw-verified` | **Verified on HW** | **LIVE SWITCH `bringup.log` CONFIRMED!** **`[BOOT-DAT] ok=871/885`**, **`[PE-EXEC] OK dir64=428 text_rel=143 bound=159/159`**, **`[GAMEINIT-LIVE] ... save_path="sdmc:/switch/fo4-nx\My Games\Fallout4\Fallout4.INI"`**, **`[DX11-LIVE] dev_rc=0 buf_rc=0 tex_rc=0 buffers=1 textures=1`**, **`frames_presented=386/386`**! |
| Part 60 | `p060-dx11-views-shaders-drawindexed` | Verified & Built | Expanded `fo4_rhi` (`bind_index_buffer`, `draw_indexed`) and `fo4_dx11_shim` (COM vtable impls for `CreateSRV`, `CreateRTV`, `CreateDSV`, `CreateInputLayout`, `CreateVS`, `CreatePS`, `CreateSamplerState`, `PSSetSRVs`, `PSSetShader`, `PSSetSamplers`, `VSSetShader`, `DrawIndexed`, `IASetInputLayout`, `IASetIndexBuffer`, `IASetPrimitiveTopology`, `OMSetRenderTargets`, `ClearDSV`, `get_stats_v2`); host `test_rhi_descriptors` + COFF + `devkitA64` all PASS (`-Wall -Wextra -Werror`) |
| Part 61 | `p061-coff-25490-obj` | Verified & Built | Added `std::_Align_type`, `atexit`, `__nop`, `XM_PERMUTE_PS`, cached `directxmath.h` path fix, and `typedef`-alias `template<>` rewrite (`tools/prepare_f4_src.py`): **`+67` new `.obj` (`25,423 -> 25,490 / 27,045 = 94.2%`)**, `27x` DirectXMath header errors -> `0`, `template<>` `114x -> 99x` |
| Part 62 | `p062-271obj-boot-pe` | Built & Deployed | Expanded `fo4_boot_slice.dll` **`127 -> 271` real game `.obj`s** (`1,165,824` B = **`1.11 MiB`**, **`665 KiB`** live AArch64 MSVC `.text`, `rc=0 undef=0`, `DIR64=808`, **`166` IAT**); **`BOOT_DAT_LIVE: ok=1333/1356 (98.30%)`** (`+462` live globals!); `test_pe_exec` **OK**; upgraded `[DX11-LIVE]` in `main.c`; rebuilt **`fo4-nx.nro` (`712,760` B, `SHA256=41968359...AF42B`)** |
| Part 63 | `p063-521obj-boot-pe` | Built & Deployed | Added `std::_Wrap_alloc` (`fo4_nx_compat.h`) + **250 more real game `.obj`s** (`tools/build_boot_pe.py`): **`521` real game `.obj`s** (`1,964,544` B = **`1.87 MiB`**, **`1.18 MiB`** live AArch64 MSVC `.text`, `rc=0 undef=0`, `DIR64=1,478`, **`166` IAT**); **`BOOT_DAT_LIVE: ok=1857/1883 (98.62%)`** (`+986` live globals vs `p059`!); `test_pe_exec` **OK** (`secs=7`); rebuilt **`fo4-nx.nro` (`720,952` B, `SHA256=992F182E...F012`)** |
| Part 64 | `p064-coff-25494-and-dksh-dx11` | Verified | COFF rebuild with `std::_Wrap_alloc`: **`+4` new `.obj` (`25,490 -> 25,494 / 27,045 = 94.3%`)**, `_Wrap_alloc` gone from top-20; added real Fallout 4 `DKSH` (`VS 3642` + `PS 3647`) end-to-end test through `CreateVS/CreatePS/VSSetShader/PSSetShader/Present` in `test_rhi_descriptors.c` (host + COFF + `devkitA64` all PASS `-Wall -Wextra -Werror`) |
| Part 65 | `p065-1021obj-boot-pe` | **Verified on HW (`p065b`)** | **BROKE 1,000+ REAL `.obj`s!** Added **500 more real game `.obj`s** (`tools/build_boot_pe.py`): **`1,021` real game `.obj`s** (`3,493,888` B = **`3.33 MiB`**, **`2.18 MiB`** live AArch64 MSVC `.text`, `rc=0 undef=0`, `DIR64=2,908`, **`166` IAT**); **`BOOT_DAT_LIVE: ok=2905/2940 (98.81%)`** (**`+2,034` live globals vs `p059`!**); `test_pe_exec` **OK**; rebuilt **`fo4-nx.nro` (`737,336` B, `SHA256=DA4F2679...CAEF`)** |
| Part 65b | `p065b-hw-verified` | **Verified on HW** | **LIVE SWITCH `bringup.log` CONFIRMED!** **`[BOOT-DAT] ok=2905/2940`**, **`[PE-EXEC] OK dir64=2908 text_rel=1239 bound=166/166`**, **`[GAMEINIT-LIVE] ... save_path="sdmc:/switch/fo4-nx\My Games\Fallout4\Fallout4.INI"`**, **`[DX11-LIVE] dev_rc=0 fl=0xb000 buf=0/1 tex=0/1 rtv=0/1 srv=0/1 dsv=0/1 il=0/1 sh=0,0/2 samp=0/1`**, **`frames_presented=68/68`**! |
| Part 66 | `p066-atexit-86traps` | Verified & Pushed | Added `src_f4global_f4g_142936bcc.cpp.obj` (`atexit`) + `DevNull::DevNull` override (`tools/build_boot_pe.py`): **`-87` code traps (`7,947 -> 7,860`)**, `BSResource::InitSDM` **`18` real / `2` traps** |
| Part 67 | `p067-splitpath-140d3ee20-0trap` | Built & Deployed | Added bounds-checked `_splitpath_s` (`fo4_nx_compat.h`), compiled `f4blk_140110000_8_f4.cpp` (`AddDownloadedContentToFileList` / `FUN_1401189d0`): **`FUN_140d3ee20` IS NOW `real_calls=8 traps=0` (100% trap-free!)**; `fo4_boot_slice.dll` **`3,493,888` B** (`1,023` real objs, `2,905/2,940` live `DAT_<va>`, `166` IAT, `rc=0 undef=0`), `fo4-nx.nro` **`737,336` B** (`SHA256=8BE4DDDC...851F`) |
| Part 68 | `p068-coff-string-mem-primitives` | Verified & Pushed | Added self-contained COFF `memcpy`, `memmove`, `memset`, `memcmp`, `strlen`, `strnlen`, `strcmp`, `strncmp`, `strchr`, `strrchr`, `strcpy`, `strncpy`, `strcat` (`fo4_crt_abi.c`): `code_traps` `7,861 -> 7,851`, `AddDLC` `12 -> 4` traps, `BSSystemUtility::Init` `8 -> 5` traps |
| Part 69 | `p069-strcasecmp-and-boot-live` | **Verified on HW (`p069b`)** | Added COFF `strcasecmp`/`strncasecmp` (`code_traps` `7,851 -> 7,849`), exported **15 key entry RVAs** (`build_boot_pe.py` + `gen_boot_iat_header.py`), wired live 0-trap **`[BOOT-LIVE] fun_140d69990_ok=... kill_arc2_ok=...`** in `main.c`; `fo4-nx.nro` **`737,336` B** (`SHA256=5C4F53BF...E149`), `fo4_boot_slice.dll` **`3,495,424` B** |
| Part 69b | `p069b-hw-verified` | **Verified on HW** | **LIVE SWITCH `bringup.log` CONFIRMED!** **`[BOOT-LIVE] fun_140d69990_ok=1 kill_arc2_ok=1`**, **`[GAMEINIT-LIVE] ... save_path="sdmc:/switch/fo4-nx\My Games\Fallout4\Fallout4.INI"`**, **`[BOOT-DAT] ok=2905/2940`**, **`bound=166/166`**, **`[DX11-LIVE] dev_rc=0 ...`**, **`frames_presented=82/82`**! |
| Part 70 | `p070-bssystemutility-0trap` | **Verified on HW (`p070b`)** | Added `_strlwr_s` + `__stosq` (`fo4_nx_compat.h`), compiled `f4blk_142920000_b_o2.cpp` (`12,359` B) + `f4blk_142920000_d_o2.cpp` (`29,129` B): **`BSSystemUtility::Init` (`13/13`) AND `FUN_14292ca40` (`2/2`) HIT `0` TRAPS!** `AddDLC` down to `3` traps (`18` real); **`1,025` real objs** (`3,512,320` B, **`2,933/2,968` live `DAT_<va>`**, `DIR64=2,920`, `code_traps` `7,849 -> 7,846`); `fo4-nx.nro` **`741,432` B** (`SHA256=8CFD14F3...B057`) |
| Part 73 | `p073-initsdm-0trap` | Verified Locally | Recompiled `f4blk_141b80000_2_o2.cpp` + `f4blk_141b80000_3_f4.cpp` with scope-aware anon-ns fix (emits real `GlobalPaths::MakeName` + `GlobalLocations::Unregister`), overrode anon RHS to `fo4_anon_f4blk_141b80000_2_o2_0` / `_3_f4_0`: **`BSResource::InitSDM` `real=20 traps=0`!** (`FUN_140d3ee20` still `8/0`), `code_traps` `7865 -> 7861`; `fo4_boot_slice.dll` `3,522,560` B, `fo4-nx.nro` `741,432` B (`SHA256=706865E4...C63F`) |
| Part 74 | `p074-live-141b82500` | Built & Pushed | Recursive disassembly audit proved `FUN_141b82500` (`0x18000cf90`) is **0-trap at all depths** (2 funcs total, 0 IAT); caught depth 3–4 traps in `FUN_140d3ee20` (`6` traps incl. `FUN_142936d38`, `FUN_142936b1c`) and `FUN_141b880c0` (`11` traps); wired live `FUN_141b82500()` into `[BOOT-LIVE]` in `main.c`; `fo4-nx.nro` `741,432` B (`SHA256=3B6B6F34...D296`), `fo4_boot_slice.dll` `3,522,560` B |
| Part 75 | `p075-140d3ee20-d3-0trap` | Verified Locally | Added `src_f4staging_f4blk_142930000_6_o2.cpp.obj` (`_onexit`) + 3 overrides (`FUN_142936d38 -> memset`, `FUN_142936b1c -> _onexit`): **`FUN_140d3ee20` now has `0` traps at depth 1–3!** (Only 4 `d=4` traps left: `__dllonexit`, `FUN_141b0ecc0`, `FUN_140172f50`, `FUN_141b0ed40`); `fo4_boot_slice.dll` `3,527,680` B (`2,952/2,988` live `DAT_<va>`, `DIR64=2,921`, `166` IAT), `fo4-nx.nro` `741,432` B (`SHA256=9FDEA0DE...C56C`) |
| Part 76 | `p076-140d3ee20-d4-0trap` | Verified Locally | Added `_msize` decl (`fo4_nx_compat.h`), real fixed-capacity `__dllonexit` (`fo4_crt_abi.c`), compiled `f4blk_141b00000_e_o2.cpp` (`8,321` B, `AutoScrapBuffer`), added `f4blk_140170000_2_f4.cpp.obj` (`FUN_140172f50`): **`FUN_140d3ee20` IS NOW `0` TRAPS ACROSS ALL 26 FUNCTIONS (DEPTH <= 4)!** `code_traps` `7,870 -> 7,820` (`-50`!), `BOOT_DAT_LIVE 2957/2993 (98.80%)`, `fo4_boot_slice.dll` `3,531,776` B, `fo4-nx.nro` `741,432` B (`SHA256=934599F6...7ED0`) |
| Part 77 | `p077-stage1-startup-core` | **Verified on HW (`p077b`)** | **STAGE 1 BIG BATCH**: added `windows.h` (`MB_*`, `WIN32_FILE_ATTRIBUTE_DATA`, `GetFileExInfoStandard`, `GetFileAttributesExA/W`, `MessageBoxA`), `winsock2.h`, `ws2tcpip.h`, `fo4_nx_compat.h` (`rsize_t`, `_wcsicmp`), COFF `tolower`/`strtok_r` (`fo4_crt_abi.c`); compiled **5 new `.obj`s** (`141b00000_e_f4`, `141b40000_{2,3}_o2`, `141b50000_9_o2`, `141b80000_f_o2`) + added **21 cached `.obj`s** -> **`1,054` real objs** (`3,618,816` B = **`3.45 MiB`**, **`2.26 MiB`** `.text`, `DIR64=2,926`, `166` IAT, **`3,017/3,058` (`98.66%`) live `DAT_<va>`!**); `FUN_140d3ee20`: **`188` real funcs, `0` traps at depth 1–5**, `unique_traps` `51->34`; `BSResource::InitSDM`: **`148` real funcs**, `unique_traps` `52->36`; `fo4-nx.nro` `741,432` B (`SHA256=600E7215...8763`) |
| Part 77b | `p077b-hw-verified` | **Verified on HW** | **LIVE SWITCH `bringup.log` CONFIRMED!** **`[BOOT-DAT] ok=3017/3058`**, **`[BOOT-LIVE] fun_140d69990_ok=1 kill_arc2_ok=1 fun_141b82500_ok=1`**, **`[GAMEINIT-LIVE] ... save_path="sdmc:/switch/fo4-nx\My Games\Fallout4\Fallout4.INI"`**, **`[PE-EXEC] OK dir64=2926 text_rel=1246 bound=166/166`**, **`[DX11-LIVE] dev_rc=0 ...`**, **`frames_presented=185/185`**! |
| Part 78 | `p078-stage2-25551-obj` | Verified & Pushed | **STAGE 2 COFF BATCH**: Pass 1 (`+42` new `.obj` from Stage-1 headers/CRT/anon-ns fixes) + Pass 2 (`std::_Nonscalar_ptr_iterator_tag` / `_Scalar_ptr_iterator_tag` + indented `MISSING_TMPL_SPEC_RE`, `+6` new `.obj`) = **`+48` new `.obj` (`25,503 -> 25,551 / 27,045 = 94.5%`, broke under 1,500 failing files!)** |
| Part 79 | `p079-stage3-dx11-renderer` | **Verified on HW (`p079b`)** | **STAGE 3 DX11 -> `deko3d` PIPELINE**: added **18 new COM methods** to `fo4_dx11_shim` (`GetBuffer`, `ResizeBuffers`, `CreateBlendState`, `CreateDepthStencilState`, `CreateRasterizerState`, `CreateQuery`, `VSSetConstantBuffers`, `PSSetConstantBuffers`, `Map`/`Unmap`, `UpdateSubresource`, `CopyResource`, `OMSetBlendState`, `OMSetDepthStencilState`, `RSSetState`, `RSSetViewports`, `RSSetScissorRects`, `DrawInstanced`, `DrawIndexedInstanced`); host (`test_rhi_descriptors` + real `DKSH`), COFF, and `devkitA64` all PASS (`-Wall -Wextra -Werror`); `fo4_iat` `166 -> 167`; expanded `[DX11-LIVE]` in `main.c`; `fo4-nx.nro` **`745,528` B** (`SHA256=67144096...99ED`), `fo4_boot_slice.dll` **`3,620,352` B** |
| Part 79b | `p079b-hw-verified` | **Verified on HW** | **LIVE SWITCH `bringup.log` CONFIRMED!** **`[DX11-LIVE] dev_rc=0 fl=0xb000 buf=0/1 tex=0/1 rtv=0/1 srv=0/1 dsv=0/1 il=0/1 sh=0,0/2 samp=0/1 bb=1 bs=1 ds=1 rs=1 q=1`**, **`bound=167/167`**, **`[BOOT-DAT] ok=3017/3058`**, **`[BOOT-LIVE] fun_140d69990_ok=1 kill_arc2_ok=1 fun_141b82500_ok=1`**, **`frames_presented=126/126`**! |
| Part 80 | `p080-stage4-ba2-esm-reader` | **Verified on HW (`p080b`)** | **STAGE 4 BA2/ESM SD READER**: added portable C11 `platform/pe_loader/fo4_ba2.{h,c}` (`BTDX` GNRL/DX10 header + entry/name table streaming + `TES4` `ESM` probe + explicit `2 GiB` RAM budget + case-insensitive slash-normalized `fo4_ba2_find_name`), host `test_ba2` **PASS** (`-Wall -Wextra -Werror`), linked into `build_nro.sh`, wired **`[BA2-LIVE]`** in `main.c` (probes `Fallout4.esm`, `Fallout4 - Interface.ba2` -> `Interface\MainMenu.swf`, and `Fallout4 - Shaders.ba2` -> `ShadersFX\Shaders011.fxp`); `fo4-nx.nro` **`745,528` B** (`SHA256=1131BB98...BF83`) |
| Part 80b | `p080b-hw-verified` | **Verified on HW** | **LIVE SWITCH `bringup.log` CONFIRMED!** **`[BA2-LIVE] esm_rc=0 esm_mb=315 fver=131 iface_rc=0 iface_files=904 mainmenu_idx=24 mainmenu_sz=58905 shaders_rc=0 shaders_files=1 fxp_idx=0 idx_ram_kb=94`**, **`[BOOT-DAT] ok=3017/3058`**, **`bound=167/167`**, **`[DX11-LIVE] dev_rc=0 ... bb=1 bs=1 ds=1 rs=1 q=1`**, **`frames_presented=278/278`**! |
| Part 81 | `p081-stage5-mainmenu-swf-read` | **Verified on HW (`p081b`)** | **STAGE 5 `MainMenu.swf` STREAM READ**: added `fo4_ba2_read_entry()` (`platform/pe_loader/fo4_ba2.{h,c}`, 256 MiB cap, packed/unpacked size selection) + synthetic payload test in `test_ba2.c` (`BA2_SYNTH_TEST_OK`), wired **`[SWF-LIVE]`** in `main.c` to read `Interface\MainMenu.swf` (`idx=24`, `58,905` B) and log `rc`, `packed`, `read`, `magic`, `ver`, `fnv`; added `#include <stdlib.h>` fix; `fo4-nx.nro` **`749,624` B** (`SHA256=1659CF61...1AAC`) |
| Part 81b | `p081b-hw-verified` | **Verified on HW** | **LIVE SWITCH `bringup.log` CONFIRMED!** **`[SWF-LIVE] rc=0 packed=0 read=58905 magic=4357530f tag=CWS ver=15 fnv=0x2e325d32`**, **`[BA2-LIVE] ... mainmenu_idx=24 mainmenu_sz=58905 ...`**, **`[BOOT-DAT] ok=3017/3058`**, **`bound=167/167`**, **`[DX11-LIVE] dev_rc=0 ... bb=1 bs=1 ds=1 rs=1 q=1`**, **`frames_presented=399/399`**! |
| Part 82 | `p082-stage5-swf-inflate-parse` | **Verified on HW (`p082b`)** | **STAGE 5 `CWS` -> `FWS` INFLATE + TAG PARSER**: added portable C11 `platform/pe_loader/fo4_swf.{h,c}` (`zlib` `uncompress`, 64 MiB cap, bit-packed `RECT`, FPS/frames, tag walk for `DoABC`/`SymbolClass`/`Sprite`/`Shape`/`Font`/`Text`/`End`) + `test_swf.c` (`SWF_SYNTH_TEST_OK`, `-Wall -Wextra -Werror`); linked devkitA64 `-lz` in `build_nro.sh`; wired **`[SWF-INFLATE]`** in `main.c`; `fo4-nx.nro` **`782,392` B** (`SHA256=DA9C1704...A5F6`) |
| Part 82b | `p082b-hw-verified` | **Verified on HW** | **LIVE SWITCH `bringup.log` CONFIRMED!** **`[SWF-INFLATE] rc=0 parse_rc=0 ver=15 fws_len=127844 size=1280x720 fps=30.0 frames=1 tags=189 abc=1 sym=1 spr=82 shp=27 fnt=0 txt=34 end=1`**, **`[SWF-LIVE] rc=0 packed=0 read=58905 magic=4357530f tag=CWS ver=15 fnv=0x2e325d32`**, **`[BOOT-DAT] ok=3017/3058`**, **`bound=167/167`**, **`[DX11-LIVE] dev_rc=0 ... bb=1 bs=1 ds=1 rs=1 q=1`**, **`frames_presented=515/515`**! |
| Part 83 | `p083-stage5-100pct` | **Verified on HW (`p083b`)** | **STAGE 5 100% (`SymbolClass` + `DoABC` + `FileAttributes` + `ImportAssets` + Font Libs)**: extended `fo4_swf.{h,c}` + `test_swf.c` (`SWF_SYNTH_TEST_OK`, `-Wall -Wextra -Werror`) to extract `FileAttributes`, `DoABC` name/bytes, `SymbolClass` entries, `ImportAssets`/`ExportAssets`; wired **`[SWF-META]`** and **`[SWF-FONTS]`** (scans `Interface.ba2` for `*font*`, reads + inflates + parses first font SWF) in `main.c`; audited `FUN_141b880c0` (7 traps left, blocked on `MemoryManager` ctor); `fo4-nx.nro` **`782,392` B** (`SHA256=71B2CE1F...3734`) |
| Part 83b | `p083b-hw-verified` | **Verified on HW** | **ALL 5 STAGES HW-VERIFIED ON SWITCH (`bringup.log`)!** **`[SWF-META] attrs=0x8 as3=1 abc_name="" abc_bytes=105743 syms=37 sym0=149:"MainMenu" imports=1 import_url="fonts_en.swf" exports=0`**, **`[SWF-FONTS] hits=4 first_idx=17 rc=0 inf_rc=0 parse_rc=0 fws_len=37014 tags=20 fnt=2 names=Interface\FontConfig.txt,Interface\fonts_console.swf,Interface\fonts_en.swf,Programs\fonts_programs.swf`**, **`[SWF-INFLATE] ... size=1280x720 fps=30.0 tags=189 ... end=1`**, **`frames_presented=553/553`**! |
| Part 84 | `p084-stage6-memmgr-buckettable` | **Verified on HW (`p084b`)** | **STAGE 6 (`MemoryManager` + `GetBucketTable`)**: added exact MSVC ARM64 `fo4_memory_status_ex` (`GlobalMemoryStatusEx` reporting Switch 2 GiB game budget), `MessageBoxA` (`fo4_output_debug_string` + `IDOK`), COFF fail-fast `exit()`, and replaced `FUN_141b42ef0` (+4 mangled variants) with real `GetBucketTable@fo4_anon_f4blk_141b40000_2_o2_0` in `tools/build_boot_pe.py`; **`fo4_iat` `167 -> 169`**, `code_traps` `7846 -> 7841`, **`FUN_140d3ee20` jumped `64 -> 125` visited funcs with `0` traps at depth 1–6**; `fo4_boot_slice.dll` **`3,620,352` B**, `fo4-nx.nro` **`782,392` B** (`SHA256=577CD59E...14CDA`) |
| Part 84b | `p084b-hw-verified` | **Verified on HW** | **LIVE SWITCH `bringup.log` CONFIRMED!** **`[PE-EXEC] OK dir64=2929 text_rel=1246 bound=169/169 co_init=0 find_win=0x0 active_hwnd=0x6ee3ead01c`**, **`[BOOT-DAT] ok=3017/3058`**, **`[BOOT-LIVE] fun_140d69990_ok=1 kill_arc2_ok=1 fun_141b82500_ok=1`**, **`[DX11-LIVE] dev_rc=0 ... bb=1 bs=1 ds=1 rs=1 q=1`**, **`[SWF-META] ... syms=37 sym0=149:"MainMenu" import_url="fonts_en.swf"`**, **`frames_presented=280/280`**! |
| Part 86 | `p086-stage7-gameinit-83pct` | Built & Verified | **STAGE 6+7 BIG BATCH (+29 REAL `.obj`s + `SpecifyMemoryLayout` + `GenerateCRC` + `Main_InitStartCell`)**: added `f4g_140d0c160.cpp.obj` (`SpecifyMemoryLayout`: **`5/5` L1 0-trap!**) + 28 real cached `GameInit`/`MainLoop` `.obj`s -> **`1,083` real `.obj`s** (`fo4_boot_slice.dll` **`3,821,568` B**, **`2.32 MiB`** `.text`, `DIR64=3,022`, `169` IAT, **`BOOT_DAT_LIVE: 3,427/3,515` (`+410` live globals!)**); **`GameInit` jumped `78/129 (60.5%) -> 107/129 (82.9%)`!** `WinMain=3/3`, `FUN_140d3ee20=2/2`, `SpecifyMemoryLayout=5/5`, `BSResource::InitSDM=8/8`, `Main_InitStartCell=5/21`, `MainLoop=4/11`; `fo4-nx.nro` **`790,584` B** (`SHA256=8FB8FF6E...DC92`) |
| Part 87 | `p087-stage89-renderer-gamedata` | **Verified on HW (`p087b`)** | **STAGES 8 & 9 (`Main_InitRenderer` + `Main_InitGameData` + `Main_PostInitTES`)**: recompiled `f4blk_140d40000_2_o2.cpp` + `f4blk_140d30000_e_o2.cpp` with scope-aware `rewrite_anon_namespaces` (`RC=0`, emitting real `Main_InitRenderer`, `Main_InitGameData`, `Main_PostInitTES`) and wired all 3 overrides in `tools/build_boot_pe.py`; **`GameInit` hit `109/129 (84.5%)`!** Full chain linked in **`fo4_boot_slice.dll` (`3,828,224` B, `rc=0 undef=0`, `DIR64=3,022`, `169` IAT, `BOOT_DAT_LIVE: 3,445/3,533` = `97.51%`)**; `fo4-nx.nro` **`790,584` B** (`SHA256=69EC7A91...7E80`) |
| Part 87b | `p087b-hw-verified` | **Verified on HW** | **STAGES 6–9 HW-VERIFIED ON SWITCH (`bringup.log`)!** **`[BOOT-DAT] ok=3445 missing=88 total=3533`**, **`[PE-EXEC] OK dir64=3022 text_rel=1277 bound=169/169`**, **`[BOOT-LIVE] fun_140d69990_ok=1 kill_arc2_ok=1 fun_141b82500_ok=1`**, **`[DX11-LIVE] dev_rc=0 ... bb=1 bs=1 ds=1 rs=1 q=1`**, **`[SWF-META] ... syms=37 sym0=149:"MainMenu" import_url="fonts_en.swf"`**, **`[SWF-FONTS] hits=4 ... fnt=2`**, **`frames_presented=497/497`**! |
| Part 88 | `p088-stage10-renderer-init-mainloop` | Built & Deployed | **STAGE 10 (`dxgi.h` + `BSGraphics::Renderer::Init` + `Main::PerformGameReset`)**: added `platform/include/dxgi.h` + enriched `d3d11.h` (`D3D_PRIMITIVE_TOPOLOGY`, `ID3D11Device` COM iface, `FO4_REFIID`) + `windows.h` (`GetClientRect`, `GetWindowRect`); compiled **`f4g_141d09da0.cpp` (`BSGraphics::Renderer::Init`, `RC=0`!)** + linked cached `f4blk_140d30000_b_f4.cpp.obj` (`Main::PerformGameReset`) into `tools/build_boot_pe.py`; **`Main_InitRenderer` `0/5 -> 1/5` (`20%`)**, **`MainLoop` `4/11 -> 5/11` (`45.5%`)**, **`GameInit` `109/129` (`84.5%`)**; **`fo4_boot_slice.dll` `3,838,464` B** (`rc=0 undef=0`, `DIR64=3,037`, `169` IAT, **`BOOT_DAT_LIVE: 3,455/3,543` = `97.52%`**), `fo4-nx.nro` **`790,584` B** (`SHA256=305F2CFD...99AD`), both deployed & hash-verified on Switch |
| Part 89 | `p089-renderer-100pct` | Built & Deployed | **STAGE 10 (`Main_InitRenderer` `5/5 = 100.0%, 0 TRAPS` + `GameInit` `111/129 = 86.0%`!)**: added `UINT8`, `ID3D11DeviceContext`, `D3D11_PRIMITIVE_TOPOLOGY_*` (`d3d11.h`) + `GetForegroundWindow` (`windows.h`); compiled **`f4blk_141d00000_b_o2.cpp` (`Renderer::Begin`, `DrawTriShape`, `FUN_141d0b390`, `FUN_141d0b3b0`, `RC=0`!)** and wired 3 overrides in `tools/build_boot_pe.py`; **`code_traps` `8,262 -> 8,254`**, **`fo4_boot_slice.dll` `3,847,680` B** (`DIR64=3,037`, `169` IAT, **`BOOT_DAT_LIVE: 3,478/3,566` = `97.53%`**), `fo4-nx.nro` **`790,584` B** (`SHA256=D2A441D3...91AA`), both deployed & hash-verified on Switch |
| Part 90 | `p090-live-menu-ui-1280x720` | **Verified on HW (`p090b`)** | **INTERACTIVE `1280×720` MENU OVER REAL `deko3d` + `F4SH` SHADERS**: added portable C11 `platform/rhi_deko3d/fo4_menu_ui.{h,c}` + `test_menu_ui.c` (`MENU_UI_TEST_OK`, `-Wall -Wextra -Werror`) rendering Fallout 4-styled interactive menu (`CONTINUE`, `NEW`, `LOAD`, `SETTINGS`, `SWF / ENGINE INFO`, `QUIT`) driven by live `MainMenu.swf`/`fonts_en.swf`/`fo4_boot_slice.dll`/`Fallout4.exe` telemetry + `XINPUT1_3` D-Pad/Stick/A/B/`+`; added zero-leak reusable staging helper `fo4_rhi_update_texture_rgba8()` (`fo4_rhi.{h,c}`); flipped fullscreen quad UV (`1.0->0.0` top-to-bottom); **`fo4-nx.nro` `806,968` B (`SHA256=3EDDC5E5...8461`)** |
| Part 90b | `p090b-hw-verified` | **Verified on HW** | **LIVE SWITCH SCREENSHOT CONFIRMED (`build/p090_launched.jpg` + `build/p090_info_hw.jpg`)!** Launched autonomously via Title Override + `hbmenu` touch! Razor-sharp right-side-up **`1280×720`** animated Fallout 4 menu rendered via real Maxwell `VS 3642` + `PS 3647` shaders on `deko3d`: **`F:1023+` live frames, ZERO leaks/artifacts!** Live SD telemetry on screen: `MAINMENU.SWF: 127844 B FWS (189 TAGS, 37 SYMS)`, `FONT IMPORT: FONTS_EN.SWF (4 LIBS, 2 FNT)`, `SHADERS PACK: 3893 REAL MAXWELL DKSH`, `BOOT PE: IAT 169/169 DAT 3478/3566`, `FALLOUT4.EXE: PE OK DAT 9701/9711`, real symbols `149: MAINMENU`, `137: MAINMENU_FLA.MAINLISTPANEL_45`, `129: MAINMENU_FLA.SAVELOADPANELHOLD`, `128: MAINMENU_FLA.OPTIONSLISTPANEL_`! |
| Part 91 | `p091-coff-25555-obj` | Verified & Pushed | **COFF REBUILD WITH `dxgi.h` / `d3d11.h` / `windows.h`**: `167.2 s` incremental sweep (`build_f4_obj_wsl.py --resume --reprepare --jobs 10`) -> **`25,555 / 27,045` (`94.5%`, only `1,490` fails left!)** (incl. `Renderer::Init` + `Renderer::Begin`/`DrawTriShape`) |
| Part 92 | `p092-gameinit-93pct-3508dat` | Built & Deployed | **`GameInit` `111/129 -> 121/129 (93.8%!)` + `BOOT_DAT_LIVE` BROKE `3,500+`!** Added `WaitForSingleObjectEx`, `IsDebuggerPresent`, `GetExitCodeThread`, `HWND__`, `HINSTANCE__`, `STILL_ACTIVE` (`windows.h`) + `IPPROTO_IPV6`/`IPV6_V6ONLY`/`SO_REUSEADDR` (`ws2tcpip.h`); compiled **`7` new/refreshed `GameInit` `.obj`s** (`Main::Main`, `Main_InitPlayerStart`, `InitializeStaticServices`, `JobSystem`, `FUN_141b48000`, `FUN_141b4ec90`, `FUN_1412a1cb0`, all `RC=0`!) -> **`fo4_boot_slice.dll` `3,873,792` B** (`2.35 MiB` `.text`, `DIR64=3,056`, `169` IAT, **`BOOT_DAT_LIVE: 3,508/3,596 = 97.55%`**); `fo4-nx.nro` **`811,064` B** (`SHA256=85008C30...56FB`) |
| Part 93 | `p093-gameinit-97pct` | Built & Deployed | **`GameInit` `121/129 -> 126/129 (97.7%!!)` — ONLY `3` TRAPS LEFT!** Added `THREAD_PRIORITY_*` + `SetThreadPriority` (`windows.h`), `SOL_SOCKET` + `setsockopt` (`ws2tcpip.h`), `_itow_s` (`fo4_nx_compat.h`), and 4 MSVC-quirk normalizers in `tools/prepare_f4_src.py` (`typedef ... throw()`, member `extern "C"`, `#undef SEEK_END`, `CompareExchange`); compiled **`5` more `GameInit` `.obj`s** (`f4blk_1406a0000_2_o2`, `140130000_7_o2`, `141b60000_2_o2`, `142860000_0_o2`, `142480000_5_o2`, all `RC=0`!) -> **`fo4_boot_slice.dll` `3,899,392` B** (`2.36 MiB` `.text`, `DIR64=3,067`, `169` IAT, **`BOOT_DAT_LIVE: 3,541/3,629 = 97.58%`**); `fo4-nx.nro` **`811,064` B** (`SHA256=271BF2D0...DBCD`), both deployed & SHA-256 verified on Switch |
| Part 94 | `p094-gamedata-84pct-3668dat` | Built & Deployed | **`Main_InitGameData` `9/25 (36%) -> 21/25 (84.0%!!)` + `BOOT_DAT_LIVE` `3,668/3,756`!** Added COFF `atoi()` (`fo4_crt_abi.c`), **`12` real cached `.obj`s** + `?FUN_140d3e910@f4m_140d3eff0@@YAXXZ -> Main_PostInitTES` override in `tools/build_boot_pe.py` -> **`fo4_boot_slice.dll` `3,974,656` B** (`2.39 MiB` `.text`, `DIR64=3,126`, `169` IAT, **`BOOT_DAT_LIVE: 3,668/3,756 = 97.66%`**); `Main_InitStartCell` `6/21 -> 7/21 (33.3%)`; `fo4-nx.nro` **`811,064` B** (`SHA256=9F435C0C...4C8E`), both deployed & SHA-256 verified on Switch |
| Part 95 | `p095-gamedata-92pct` | Built & Deployed | **`Main_InitGameData` `21/25 -> 23/25 (92.0%!!)` - ONLY `2` TRAPS LEFT!** Added cached `src_f4global_f4g_1424d6990.cpp.obj` (`??0DynamicNavmesh@@QEAA@XZ`) + `?FUN_140d3f290@f4m_140d3eff0@@YAXXZ -> Main_RegisterResourceArchives` override in `tools/build_boot_pe.py`; **`code_traps` `8,435 -> 8,432`**, **`fo4_boot_slice.dll` `3,974,656` B** (`DIR64=3,126`, `169` IAT, **`BOOT_DAT_LIVE: 3,668/3,756 = 97.66%`**); `fo4-nx.nro` **`811,064` B** (`SHA256=426878FA...3BF4`), both deployed & SHA-256 verified on Switch |
| Part 96 | `p096-gamedata-100pct` | Built Locally | **`Main_InitGameData` `23/25 -> 25/25 (100.0%, 0 TRAPS)`!** Added `rewrite_explicit_spec_before_use` in `tools/prepare_f4_src.py` (emits forward `template <>` declarations for out-of-line member specializations after the in-file primary template, fixing clang `explicit specialization of 'BSTSingletonSDM' after instantiation`); compiled `src_f4staging_f4blk_140f20000_4_o2.cpp.obj` (`CharacterCollisionHandler` + `MovementAvoidanceManager` ctors) and wired 2 overrides in `tools/build_boot_pe.py`; **`code_traps` `8,432 -> 8,433`** (new unit's own stubs outweigh the 2 cleared caller traps), **`fo4_boot_slice.dll` `3,979,776` B** (`2.39 MiB` `.text`, `DIR64=3,139`, `169` IAT, **`BOOT_DAT_LIVE: 3,672/3,760 = 97.66%`**, SHA-256 `BE8DEA4E...662E`); on-screen boot telemetry updated (`GAMEINIT 126/129  GAMEDATA 25/25  STARTCELL 7/21  MAINLOOP 5/11`); `fo4-nx.nro` **`811,064` B** (SHA-256 `03758A15...BE5D`) |
| Part 97 | `p097-mainloop-100pct` | Built Locally | **`MainLoop` `5/11 -> 11/11 (100.0%, 0 TRAPS)`!** Added `ClientToScreen`/`SetCursorPos`/`GetClipCursor`/`ClipCursor` decls (`windows.h`) + no-op shim implementations (`fo4_win32_coff_shim.c`); compiled `f4blk_142920000_6_o2.cpp` (`StartTimer`/`StopTimer`) + `f4blk_140d30000_8_f2.cpp` (`Main::Run_WindowsMessageLoop`), wired 3 cached objs (`f4blk_1409e0000_6_o2`, `f4blk_142850000_7_o2`, `f4blk_142820000_e_o2`) + 6 overrides in `tools/build_boot_pe.py`; **`fo4_boot_slice.dll` `4,013,568` B** (`2.41 MiB` `.text`, `DIR64=3,139`, `169` IAT, **`BOOT_DAT_LIVE: 3,756/3,844 = 97.71%`**, `code_traps=8,474`, `data_placeholders=4,112`, SHA-256 `D308F9B3...4B75`); menu telemetry updated to `MAINLOOP 11/11`; `fo4-nx.nro` **`815,160` B** (SHA-256 `13F670B4...901E`) |
| Part 98 | `p098-startcell-100pct` | Built & Deployed | **`Main_InitStartCell` `7/21 -> 21/21 (100.0%, 0 TRAPS)`!** Added `tagRECT`/`tagPOINT` aliases (`windows.h`); compiled `f4blk_1400f0000_7_o2.cpp` (`TES::FUN_1400f7a90`) + refreshed `f4blk_140d40000_3_f4.cpp` (`ForEachFormOfType<FindStartingWorld>`); wired 12 cached objs + 14 overrides in `tools/build_boot_pe.py`; **`fo4_boot_slice.dll` `4,042,752` B** (`2.42 MiB` `.text`, `DIR64=3,140`, `169` IAT, **`BOOT_DAT_LIVE: 3,778/3,866 = 97.72%`**, `code_traps=8,623`, `data_placeholders=4,143`, SHA-256 `5DD2027F...4278`); menu telemetry updated to `STARTCELL 21/21`; `fo4-nx.nro` **`815,160` B** (SHA-256 `92DD5CE2...C31F`); both uploaded to Switch (`written: 4042752` / `written: 815160`) |
| Part 98b | `p098b-hw-verified` | **Verified on HW** | **p098 launched on physical Switch by Vasya**: live `1280x720` `deko3d` menu screenshot with **`F:14665`** frames presented, `CONTINUE`/`NEW`/`LOAD`/`SETTINGS`/`SWF / ENGINE INFO`/`QUIT` rendered, zero leaks/artifacts; SD listing confirms `fo4-nx.nro` `815,160` B and `fo4_boot_slice.dll` `4,042,752` B; `bringup.log` on SD is 0 bytes (log flushed nowhere), telemetry observed from live screen |
| Part 107 | `p106-p107-begin-swapchain` | **Verified on HW** | **p106**: compiled `BSGraphics::Renderer::Begin` (`0x180230b00`) called live per frame via `fo4_call_msvc_x18`; `main.c` allocs `Renderer` (0x10000) + `BSD3DResourceCreator` (0x99200), patches `DAT_1461ddc60/68`, creates 0x800 B `game_perframe_cb` and stores at `rd+0x1b38` (root cause of first HW crash: `SetPerFrameConstants` mapped NULL `PerFrameConstantBuffer` and wrote ~0x2f0 B through garbage stack ptr -> `svcBreak 0x367`); 5 L2 trap callees overridden in `fo4_dx11_shim.c` via `/alternatename` (`UpdatePendingBufferStatus`, `RendererShadowState::Invalidate`, `SetFrameBufferProperties`, `FlushCommands`, `ProcessDeferredTextureCopies`). **p107**: compiled and linked real `CreateSwapChainRenderTarget` (`src_f4staging_f4blk_141d10000_7_o2.cpp.obj`, `0x180231720`, overrides 2 old trap mangles + `f4m_141d17be0::SetFrameBufferProperties`); `platform/include/d3d11.h` real device slots 8..23 (`CreateUnorderedAccessView`..`CreateSamplerState`) + `ID3D11Texture2D::GetDesc`; `fo4_dx11_shim.c` adds `IDXGIDevice/IDXGIAdapter/IDXGIFactory` (`GetParent`, `CreateSwapChain`, `MakeWindowAssociation`), swapchain `SetFullscreenState/GetFullscreenState/GetDesc/ResizeTarget`, `CreateUnorderedAccessView`, `GetDesc`, device `QueryInterface` -> DXGI device; `main.c` wires `Renderer.Data` (`DAT_14609bf80`), `DAT_14609bf88/90`, `presentInterval/device/context`, calls compiled `Renderer::CreateSwapChain` once, and closes every frame via compiled `FUN_141d0b670` (Present) -> shim `IDXGISwapChain::Present` -> `fo4_rhi_end_frame` (direct `end_frame` kept as fallback); fixed `main.c` `GetBuffer` call slot 9 -> 8. Host tests ok; L1 100% 9/9; L2 95 `no_definition`. `fo4_boot_slice.dll` 5,443,072 B (SHA-256 `9CD6FAD9CA375B61B499AB2665C8A56815A8A798E86510AEA34DC76E7F159E70`); `fo4-nx.nro` 843,832 B (SHA-256 `D78BC3EA1B9F002852455DFFA31789120CE353C38622684E5493166CFC401110`); both uploaded to Switch. **HW run 1 crashed in `Renderer::Begin` (`ClearState` at `0x230be4`, Data Abort addr `0x48`): TLS slots were swapped — compiled code reads `ID3D11DeviceContext*` from TLS `+0x17b740` (`DAT_146a8cb18`) and `RenderContext*` from TLS `+0x17b840` (`DAT_146a8cb20`; `SetPerFrameConstants` dereferences it before any `DAT_1461ddc68` fallback); fixed `main.c` (context at `+0x17b740`, `game_rd` at `+0x17b840`, removed bogus `+0x17b640` write); rebuilt dll SHA-256 `A48BB6E71C09DFCE1860F6403BD677C0A33539F62ADEA02FCE92010FECADAD32` / nro SHA-256 `232B18256849DDE12EFAD3AAED6837A8E4378F40EC117A664FD471F9D97CDB32`, re-uploaded. **HW run 2 (black screen, no crash)**: `begin ok=1`, `drawtrishape_ok=1`, `present ok=1` but `presents=0`, `frames_presented=0` — compiled `FUN_141d0b670` calls `Present` at real DXGI slot 8 (`0x40`), while minimal `dxgi.h` missed inherited `GetDevice` (slot 7) so shim had Present at slot 7 and `GetBuffer` at slot 8; the game called `GetBuffer(sync=1)` -> `E_INVALIDARG` -> `fo4_rhi_end_frame` never ran; fixed `dxgi.h` (added `IDXGISwapChain::GetDevice`; real ABI `GetDevice=7, Present=8, GetBuffer=9, SetFullscreenState=10, GetFullscreenState=11, GetDesc=12, ResizeBuffers=13, ResizeTarget=14`), shifted shim swapchain slots + added `fo4_dx11_swapchain_get_device`, recompiled cached objs `f4blk_141d00000_b_o2` + `f4blk_141d10000_7_o2`, updated `main.c` `GetBuffer` raw slot 9 and host test slots; rebuilt dll SHA-256 `315EEB762FF5AC64DF4CAEBB03602E0C2C90C8E17DFE4061462210F3E093E211` / nro SHA-256 `55472B7F278FE7B3C4580796C982E943C4114242FA96F660C5ABCB7FC2EC8D91`, re-uploaded. **HW run 3 confirmed**: `[RHI-GAME] begin ok=1`, `frame0 drawtrishape_ok=1 draws_indexed=1 buffers=4`, `present ok=1`, `[RHI-DRAW] frames_presented=629 draw_ok_frames=629 draw_fail_frames=0`, `[RHI-GAME] summary frames=629 fail=0 begin=629 present=629 present_fail=0 presents=629 ready=1 swap=1 draws_indexed=629`, `[RHI] shutdown frames=629`, no crash reports. |
| Part 106 | `p105-real-draw-path` | **Verified on HW** | **Live compiled game draw path on Switch: `BSGraphics::Renderer::DrawTriShape` -> DX11 shim -> deko3d!** Screenshot `build/p105_game_draw_hw.jpg` (`F:1180 -> F:4618` live frames): the bottom-right inset quad (NDC `0.1..0.9` x `-0.9..-0.1`) is drawn by the real compiled game function while the synthetic p090 menu renders behind it (`bringup.log` 0 B while running, same as p098). `main.c`: kept `boot_img` mapped across frames (freed at exit); added fixed-x18 MSVC trampoline `fo4_call_msvc_x18` (x0=this=NULL, x1=TriShape*, w2=startIndex=0, w3=numTriangles=2, x4=NULL), fake TEB/TLS (`[x18,#0x58]` -> `g_game_tls_array` -> block; `DAT_146a8cb20`/`DAT_146a8cb18` at TLS+`0x17b740`/`+0x17b640`), calloc'd `RendererData` (`useLayout=1` @ `0x1b9a`, `topology=4` @ `0x2218`, `vertexDesc=0` @ `0x21f0`, `dirty=0` @ `0x1b70`, `shadow.dirty=0xffffffff` @ `0x2480`), patched `DAT_14609bf80->unk08` to empty Queue; VB/IB created via shim `CreateBuffer`; `fo4_dx11_shim.c`: `f4nx_wait_buffer_ready` no-op target for `BSGraphics::WaitBufferUntilReady`; `tools/build_boot_pe.py`: override `WaitBufferUntilReady -> f4nx_wait_buffer_ready` + export `DrawTriShape` RVA (`0x231550`) and `DAT_14609bf80` RVA (`0x4c4240`) via `tools/gen_boot_iat_header.py`; `build_nro.sh`: `-ffixed-x18`; `fo4_win32_io.c`: `fflush` in `fo4_write_file`. **`fo4_boot_slice.dll` `5,441,536` B** (SHA-256 `0FDCF31A...B5C80`, `DIR64=4,832`, `168` IAT, `BOOT_DAT_LIVE: 5,381/5,524 = 97.41%`, `code_traps=11,036`); `fo4-nx.nro` `839,736` B (SHA-256 `6A5CD447...E7D02`); L1 100% all 9 groups; L2 98 `no_definition`; `RHI_CORE_TEST_OK` + `PAIR_OK` + `DX11_SHIM_TEST_OK` + `RHI_HOST_TEST_OK`. |
| Part 105 | `p104b-l2-final` | Built Locally | **L2 traps `138 -> 98`**, L1 still 100% (`GameInit 129/129`). Compiled the last 20 blocked source units (`f4blk_140060000_b_o2`, `140f00000_d_o2`, `141d10000_6_o2`/`_8_o2`, `141d30000_7_o2`, `141d40000_9_o2`, `140c80000_c_f4`, `140e00000_0_o2`, `141ca0000_3_f4`, `1403b0000_d_...`, `140190000_1_f4`, `140c00000_5_o2`, `1407f0000_8_o2`, `140040000_6_f4`, etc.), refreshed 8 stale cached objs (now carry `fo4_anon_*` symbols), retargeted 10 overrides to real defined symbols, wired 20 objs + 25 overrides into `tools/build_boot_pe.py`. Normalizer (`tools/prepare_f4_src.py`): `hoist_class_template_specializations` (class template specializations inside `f4m_*` -> global scope + `using namespace` + reopen), `rewrite_duplicate_ns_types` (rename duplicate type names across `f4m_*` namespaces when referenced in a specialization), `rewrite_const_reinterpret_casts` (`fo4_reinterpret_cast<T>` helper), `rewrite_member_template_stubs` (no-op `ForEach_FUN_*` template bodies), two-line `extern "C"` decl joining + C-linkage preservation for symbols with `extern "C"` definitions, scoped `_strip_shadowing_fwd_decls`, `Sleep(uint32_t)` fix, placement `operator delete(void*, size_t)` injection, member-init stripping for explicit-spec forward decls. Platform: `d3d11.h` real DX11 `ID3D11DeviceContext` slots 12..70 (`PSSetShaderResources`, `PSSetSamplers`, `IASetInputLayout`, `IASetPrimitiveTopology`, `VSSetShaderResources`, `VSSetSamplers`, `OMSetRenderTargets`, `OMSetBlendState`, `OMSetDepthStencilState`, `RSSetState`, `RSSetViewports`, `DSSet*`, `CSSet*`), `ID3D11Device::CreateShaderResourceView`, `D3D11_TEXTURE3D_DESC`, `D3D11_SHADER_RESOURCE_VIEW_DESC`, `D3D11_CLEAR_FLAG`, `D3D11_SRV_DIMENSION`; `fo4_dx11_shim.c`: `CreateTexture3D` state stub (stubs[3]), context slots 12/13 -> no-op, `GetData` reports completion (`1`), `Begin`/`End`/`GetData` at slots 27/28/29, updated `test_rhi_descriptors.c` (`RHI_HOST_TEST_OK`, `DX11_SHIM_TEST_OK`); `fo4_nx_compat.h`: `fopen_s`, `_isnan`, `_countof`, `fo4_reinterpret_cast`; `windows.h` + shim: `RtlCaptureStackBackTrace`. **`fo4_boot_slice.dll` `5,441,536` B** (`DIR64=4,832`, `168` IAT, `BOOT_DAT_LIVE: 5,381/5,524 = 97.41%`); `fo4-nx.nro` `839,736` B (SHA-256 `24853861...318981E3`). Remaining L2 traps: 98, all `no_definition` (no definition in `units/*.json`). Next: p105 real draw path (`Renderer::Begin`/`DrawTriShape` -> deko3d), then deploy + HW-verify on Switch. |
| Part 104 | `p104-l2-closure` | Built Locally | **L2 traps `383 -> 138`**, L1 still 100% (`GameInit 129/129`). Added depth-2 classifier `build/tmp_p104_dem_classify.py` + `build/tmp_p104_funva.py` (`llvm-undname-18` demangled signature matching ignoring `f4m_<va>` namespaces + `FUN_<va>` address lookup via `units/*.json`). Wired 171 cached `.obj` + 2 compiled units (`f4g_140cbcc90`, `f4blk_141b40000_a_f4`) + 231 overrides into `tools/build_boot_pe.py`; platform: `printf` + `__RTDynamicCast` in `fo4_crt_abi.c`, `GetForegroundWindow`/`GetClientRect`/`GetWindowRect` in `fo4_win32_coff_shim.c`. **`fo4_boot_slice.dll` `5,336,576` B** (`DIR64=4,770`, `168` IAT, `BOOT_DAT_LIVE: 5,307/5,448 = 97.41%`, `code_traps=11,048`, `data_placeholders=5,811`); `fo4-nx.nro` `839,736` B (SHA-256 `BA1264C8...19E179`). Remaining 138 = 103 unmatched (missing decomp definitions) + 25 need_compile (20 units blocked on platform/compile fixes) + 10 overrides pointing at renamed anon-namespace/signature-mismatch symbols. |
| Part 103 | `p103-l2-compile-units` | Built Locally | **L2 traps `404 → 383` (`source_uncompiled` 10 → 0, `cached_not_linked` = 0)**, L1 still 100%. Compiled 8 source units (`f4g_141d48a90`, `f4blk_140130000_1_o2`, `f4blk_1407c0000_1_f5_mnipoint3ops-nipoint3`, `f4blk_141b20000_a_f4_mbsfixedstring-bstarray`, `f4blk_141b50000_4_f4`, `f4blk_141b60000_3_o2`, `f4blk_141d00000_a_o2`, `f4blk_141d10000_1_o2`) + 9 overrides; platform: `d3d11.h` device-child interfaces + `ID3D11Device::CreateBuffer` + `ID3D11DeviceContext::Flush`/`GetData` + `D3D11_ASYNC_GETDATA_DONOTFLUSH`; shim `fo4_dx11_ctx_flush`/`fo4_dx11_ctx_get_data` at slots 10/11 (ps_set_samplers/vs_set_shader moved to slots 22/23), test updated; `windows.h` `tagRECT`/`tagPOINT` as real struct tags; `fo4_nx_compat.h` `_errno()`/`sscanf_s`; new `platform/include/io.h`; `prepare_f4_src.py` extern "C" block brace-depth fix; **`fo4_boot_slice.dll` `4,763,648` B** (`DIR64=3,981`, `168` IAT, `BOOT_DAT_LIVE: 4,716/4,847 = 97.30%`, `code_traps=9,671`, `data_placeholders=5,165`); `fo4-nx.nro` `827,448` B (SHA-256 `15C19FAF...A418`) |
| Part 102 | `p102-l2-batch2` | Built Locally | **L2 traps `539 → 404` (`cached_not_linked` 110 → 0!)**, L1 still 100% (`GameInit 129/129`). Wired remaining 110 cached `.obj` + 107 overrides into `tools/build_boot_pe.py`; **`fo4_boot_slice.dll` `4,737,536` B** (`2.74 MiB` `.text`, `DIR64=3,968`, `168` IAT, `BOOT_DAT_LIVE: 4,693/4,824 = 97.28%`, `code_traps=9,728`, `data_placeholders=5,142`); `fo4-nx.nro` `827,448` B (SHA-256 `78E8F5AD...D9D49`) |
| Part 101 | `p101-l2-batch1` | Built Locally | **L2 trap closure started: 616 → 539 unique L2 traps** (L1 still 100%, `GameInit 129/129`). Wired 25 cached `.obj` with ≥2 L2 traps + 56 overrides (`?AttachToWorld`/`?AttachModels`/`?GetTerrainManager`/`?GetSkyCell`/`?RegisterProcedure*Factory`/`?ForceUpdateAllObstacles`/`?ChangeProcessLevelTempList`/`?ProcessInitPackageLocationsQueue`/`?SetPortalGraph`/`?CancelCurrentPathsAndPause`/`?Resume`/`?Open@BSFile` etc.) in `tools/build_boot_pe.py`; **`fo4_boot_slice.dll` `4,228,608` B** (`2.50 MiB` `.text`, `DIR64=3,258`, `168` IAT, `BOOT_DAT_LIVE: 4,111/4,213 = 97.58%`, `code_traps=8,838`, `data_placeholders=4,493`); `fo4-nx.nro` `819,256` B (SHA-256 `5EB4AC6A...62E4DF`) |
| Part 100b | `p100b-hw-verified` | **Verified on HW** | **p100 launched on physical Switch by Vasya**: live `1280x720` menu screenshots (`F:273`, `F:509`) show `BOOT PE: IAT 168/168  DAT 3791/3879`, `FALLOUT4.EXE: PE OK  DAT 9701/9711`, `SHADERS PACK: 3893 REAL MAXWELL DKSH`; fresh `bringup.log` confirms `[BOOT-DAT] ok=3791 missing=88 total=3879`, `[PE-EXEC] OK dir64=3139 text_rel=1319 bound=168/168`, `[RHI-DRAW] frames_presented=989 draw_ok_frames=989 draw_fail_frames=0 ready=1`, `[RHI] shutdown frames=989` (clean shutdown) |
| Part 100 | `p100-gameinit-100pct` | Built Locally | **`GameInit` `126/129 -> 129/129 (100.0%, 0 TRAPS)` — ENTIRE L1 BOOT CHAIN NOW 100%!** Compiled 3 cached units (`f4blk_141ce0000_0_o2` -> `RegisterBethesdaSceneObjectFactories@f4m_141ce04b0`, `f4blk_142860000_e_f4` -> `FUN_14286e580@f4m_14286e580`, `f4blk_141b60000_7_o2` -> `FUN_141b670b0@f4m_141b670b0`), wired 3 overrides in `tools/build_boot_pe.py`; extended `tools/prepare_f4_src.py` (`rewrite_namespace_placement_new` now renames 2+-arg placement `operator new/delete` inside `f4m_*` namespaces to `fo4_placement_new/delete` and rewrites their explicit call sites instead of commenting them out); `platform/include/windows.h` `FindFirstFileA` 2nd param widened to `void*` + added `GetPrivateProfileStringA` decl; added `GetPrivateProfileStringA` stub in `platform/win32_compat/fo4_win32_coff_shim.c`; menu telemetry updated to `GAMEINIT 129/129`; **`fo4_boot_slice.dll` `4,055,552` B** (`2.43 MiB` `.text`, `DIR64=3,139`, `168` IAT, **`BOOT_DAT_LIVE: 3,791/3,879 = 97.73%`**, `code_traps=8,650`, `data_placeholders=4,157`, SHA-256 `85FB63A84F1A8DA5E7E9E0F9418D0626B43A489C0F14B1D8EBFB616D3DF2B42A`); `fo4-nx.nro` **`815,160` B** (SHA-256 `65ECE5ABD567FADF6052DE1BFD150E4421F39A2190D9D9E9268FFE44506B7468`); `RHI_HOST_TEST_OK` + `MENU_UI_TEST_OK` PASS; not yet deployed/launched on Switch |
| Part 99 | `p099-dx11-context-vtable-abi` | Built Locally | Aligned `ID3D11DeviceContext`/`IDXGISwapChain` vtable slots in `platform/rhi_deko3d/fo4_dx11_shim.c` to the minimal `platform/include/d3d11.h` ABI that compiled Renderer units (`Renderer::Begin`, `DrawTriShape`) actually call: context slots `3..9` = `DrawIndexed`/`Draw`/`IASetVertexBuffers`/`IASetIndexBuffer`/`ClearRenderTargetView`/`ClearDepthStencilView`/`ClearState` (added `fo4_dx11_ctx_clear_state`, removed unreachable real-D3D `PSSetShaderResources`/`PSSetShader`/`VSSetConstantBuffers` slot fns), swapchain slots `7/8/12` = `Present`/`GetBuffer`/`ResizeBuffers`; updated `test_rhi_descriptors.c` (`RHI_HOST_TEST_OK`, `DX11_SHIM_TEST_OK`, `-Wall -Wextra -Werror`); audit unchanged (`GameInit 126/129`, all other 100%); **`fo4_boot_slice.dll` `4,042,240` B** (`DIR64=3,139`, `168` IAT, `BOOT_DAT_LIVE 3,778/3,866 = 97.72%`, `code_traps=8,623`, SHA-256 `0FEE6B501B146F3A1BB2182D25C2827B59BEE75FD6832401CB42A116E2778BD2`); `fo4-nx.nro` **`815,160` B** (SHA-256 `A8637A9B...8015`) |
| Part 72 | `p072-tesfile-adddlc-0trap` | Verified Locally | Added cached `f4blk_140120000_d_f4.cpp.obj` (real `TESFile::TESFile` ctor) + `f4blk_140120000_e_f4.cpp.obj` (real `TESFile::CloseTES`) to `tools/build_boot_pe.py` (aliases already mapped): **`AddDLC` (`AddDownloadedContentToFileList`) `real=21 traps=0`!** `fo4_boot_slice.dll` `3,521,024` B (`DIR64=2920`, `code_traps=7865`), `fo4-nx.nro` `741,432` B (`SHA256=5E7B9E84...72CD`) |
| Part 71 | `p071-registername-0trap` | Verified Locally | `prepare_f4_src.py` maps anonymous namespaces per enclosing scope (two `namespace AppResourceCaching { namespace { ... } }` blocks now share `fo4_anon_..._0`) and handles Allman `namespace\\n{`; recompiled `f4blk_140d10000_0_o2.cpp` (emits real `Manager::RegisterName`), aliased `FUN_140d10100 -> RegisterName`: **`FUN_140d0cc80` `real=2 traps=0`!** `fo4_boot_slice.dll` `3,513,856` B, `fo4-nx.nro` `741,432` B (`SHA256=CE2F9EBA...76C5`) |
| Part 70b | `p070b-hw-verified` | **Verified on HW** | **LIVE SWITCH `bringup.log` CONFIRMED!** **`[BOOT-DAT] ok=2933/2968`**, **`[PE-EXEC] OK dir64=2920 text_rel=1243 bound=166/166`**, **`[GAMEINIT-LIVE] ... save_path="sdmc:/switch/fo4-nx\My Games\Fallout4\Fallout4.INI"`**, **`[BOOT-LIVE] fun_140d69990_ok=1 kill_arc2_ok=1`**, **`[DX11-LIVE] dev_rc=0 ...`**, **`frames_presented=105/105`**! |

---

## `2026-12-30` — Part 70 (`p070-bssystemutility-0trap`): **`BSSystemUtility::Init` (`13/13`) & `FUN_14292ca40` (`2/2`) Hit `0` Traps!**

- **Added `_strlwr_s` + `__stosq`** to `platform/include/fo4_nx_compat.h` -> compiled `f4blk_142920000_b_o2.cpp` (`12,359` B) and `f4blk_142920000_d_o2.cpp` (`29,129` B) `RC=0` first try!
- **2-level callee audit of `FUN_140d3ee20`**:
  - **`BSSystemUtility::Init`**: `real=13 traps=0` (down from `8` traps!)
  - **`FUN_14292ca40`**: `real=2 traps=0`
  - **`FUN_1414813f0`**: `real=2 traps=0`, **`FUN_140d69990`**: `real=0 traps=0`, **`FUN_140d0cc00`**: `real=6 traps=0`
  - **`KillArchive2ResourceManager`**: `real=1 traps=0`, **`FUN_141b82500`**: `real=1 traps=0`, **`FUN_141b880c0`**: `real=3 traps=0`
  - **`AddDownloadedContentToFileList`**: `real=18 traps=3` (down from `12` traps!)
- **`[BUILD PROOF]`**: `fo4_boot_slice.dll` **`3,512,320` B** (`1,025` real objs, `2,933/2,968` live `DAT_<va>`, `DIR64=2,920`, `166` IAT, `rc=0 undef=0`); `fo4-nx.nro` **`741,432` B**, `SHA256=8CFD14F3195C56B220EC1C388D0EF6D2500E649094A81D391982289C2EFFB057`.

---

## `2026-12-30` — Part 67 (`p067-splitpath-140d3ee20-0trap`): **`FUN_140d3ee20` Hits `0` Traps (`8/8` Real Calls!)**

- **Added `_splitpath_s`** to `platform/include/fo4_nx_compat.h` -> compiled `src_f4staging_f4blk_140110000_8_f4.cpp.obj` (`3,577` B, `AddDownloadedContentToFileList`).
- **Verified inside `build/p032/fo4_boot_slice.dll` (`1,023` real objs, `3,493,888` B, `rc=0 undef=0`, `2,905/2,940` live `DAT_<va>`)**:
  - **`FUN_140d3ee20`**: **`real_calls=8 traps=0`** (every branch targets real compiled AArch64 MSVC code!).
  - **`BSResource::InitSDM`**: **`real_calls=18 traps=2`** (`atexit` + `DevNull::DevNull` both live!).
- **`[BUILD PROOF]` `build_nro.sh` `exit 0`**: `build/switch_app/fo4-nx.nro` **`737,336` B**, `SHA256=8BE4DDDCABB24DCDBE968BBB2909555A1F68B7529D4580E16425E185358A851F`.

---

## `2026-12-30` — Part 65b (`p065b-hw-verified`): **1,021-Obj** Boot PE (`2.18 MiB` Live Code, `2,905 / 2,940` `DAT_<va>`, `bound=166/166`) + Full `[DX11-LIVE]` Confirmed on Switch

- **Live Switch `bringup.log` (`fo4-nx.nro` `737,336` B `da4f2679...caef` + `fo4_boot_slice.dll` `3,493,888` B `a60abf6e...28b2`)**:
  - **`[BOOT-DAT] ok=2905 missing=35 total=2940`**
  - **`[GAMEINIT-LIVE] fun_141b41a60_ok=1 fun_1401cea50_ok=1 fun_140d3ec60_ok=1 save_path="sdmc:/switch/fo4-nx\My Games\Fallout4\Fallout4.INI"`**
  - **`[PE-EXEC] OK dir64=2908 text_rel=1239 bound=166/166 co_init=0 find_win=0x0 active_hwnd=0x10b4d2a01c`**
  - **`[DX11-LIVE] dev_rc=0 fl=0xb000 buf=0/1 tex=0/1 rtv=0/1 srv=0/1 dsv=0/1 il=0/1 sh=0,0/2 samp=0/1`**
  - **`[RHI-DRAW] frames_presented=68 draw_ok_frames=68 draw_fail_frames=0 ready=1`**
  - **`[RHI] shutdown frames=68`**

---

## `2026-12-30` — Part 65 (`p065-1021obj-boot-pe`): **1,021-Obj** Boot PE (`3.33 MiB`, **`2.18 MiB`** Live Code, **`2,905 / 2,940`** Live `DAT_<va>`)

- **COFF Compilation (`p064`)**: **`25,494 / 27,045` (`94.3%`)**; `std::_Wrap_alloc` cleared from top-20 errors.
- **Real `DKSH` DX11 Test (`p064`)**: `platform/rhi_deko3d/test_rhi_descriptors.c` verified real Fallout 4 `VS idx 3642` + `PS idx 3647` `.dksh` blobs through `ID3D11Device::CreateVertexShader`/`CreatePixelShader` -> `VSSetShader`/`PSSetShader` -> `Present` (`-Wall -Wextra -Werror` PASS on host, COFF, and `devkitA64`).
- **Expanded `tools/build_boot_pe.py` (`521 -> 1,021` real game `.obj`s, `+500` curated objects resolving 521-obj boot PE traps)**:
  - `build/p032/fo4_boot_slice.dll`: **`3,493,888` B** (`SHA256=A60ABF6E...28B2`), **`rc=0 undef=0`**, **`relocs=[ABSOLUTE=24, DIR64=2908]`**, **`166` IAT slots**, **`3,198` data placeholders**.
  - `BOOT_DAT_LIVE`: **`ok=2905 missing=35 total=2940 (98.81%)`**.
  - `test_pe_exec`: **`PE_EXEC_VERIFY: OK size=3530752 text_rva=0x1000 text_sz=2282712 rx=1 secs=7 dir64=2908 pad=24`**.
- **`[BUILD PROOF]` `build_nro.sh` `exit 0` (`-Wall -Wextra -Werror`)**: **`build/switch_app/fo4-nx.nro` `737,336` B**, `SHA256=DA4F2679CED9B1DB1DD7903BAB747CB5B02AEBBF879ABB97D6C72A8942D0CAEF`.

---

## `2026-12-30` — Part 63 (`p063-521obj-boot-pe`): **521-Obj** Boot PE (`1.87 MiB`, **`1.18 MiB`** Live Code, **`1,857 / 1,883`** Live `DAT_<va>`)

- **Expanded `tools/build_boot_pe.py` (`271 -> 521` real game `.obj`s, `+250` curated objects resolving 271-obj boot PE traps)**:
  - Added `std::_Wrap_alloc` in `platform/include/fo4_nx_compat.h` (`13x` blocker fixed for next COFF pass).
  - `build/p032/fo4_boot_slice.dll`: **`1,964,544` B** (`SHA256=CCDAF2F4...9761`), **`rc=0 undef=0`**, **`relocs=[ABSOLUTE=16, DIR64=1478]`**, **`166` IAT slots**, **`2,026` data placeholders**.
  - `BOOT_DAT_LIVE`: **`ok=1857 missing=26 total=1883 (98.62%)`**.
  - `test_pe_exec`: **`PE_EXEC_VERIFY: OK size=2002944 text_rva=0x1000 text_sz=1241816 rx=1 secs=7 dir64=1478 pad=16`**.
- **`[BUILD PROOF]` `build_nro.sh` `exit 0` (`-Wall -Wextra -Werror`)**: **`build/switch_app/fo4-nx.nro` `720,952` B**, `SHA256=992F182E2233DC9F608FA46D6C94B738E02EE9BB7F000EF20106FB215873F012`.

---

## `2026-12-30` — Part 62 (`p062-271obj-boot-pe`): **271-Obj** Boot PE (`1.11 MiB`, `665 KiB` Live Code, `1,333 / 1,356` Live `DAT_<va>`) + Expanded DX11 Vtables

- **Expanded `tools/build_boot_pe.py` (`127 -> 271` real game `.obj`s, `+144` curated `0x140c*`/`0x140d*`/`0x140e*`/`0x141b*`/`0x141c*`/`0x141d*` units)**:
  - `build/p032/fo4_boot_slice.dll`: **`1,165,824` B** (`SHA256=81B6F57B...E074`), **`rc=0 undef=0`**, **`relocs=[ABSOLUTE=6, DIR64=808]`**, **`166` IAT slots**, **`1,449` data placeholders**.
  - `BOOT_DAT_LIVE`: **`ok=1333 missing=23 total=1356 (98.30%)`**.
  - `test_pe_exec`: **`PE_EXEC_VERIFY: OK size=1200128 text_rva=0x1000 text_sz=680856 rx=1 secs=5 dir64=808 pad=6`**.
- **Upgraded `[DX11-LIVE]` in `platform/switch_app/main.c`**: now exercises live `CreateBuffer`, `CreateTexture2D`, `CreateSRV`, `CreateRTV`, `CreateDSV`, `CreateInputLayout`, `CreateVertexShader`, `CreatePixelShader`, and `CreateSamplerState` through `ID3D11Device` COM vtables and logs `fo4_dx11_stats`.
- **`[BUILD PROOF]` `build_nro.sh` `exit 0` (`-Wall -Wextra -Werror`)**: **`build/switch_app/fo4-nx.nro` `712,760` B**, `SHA256=41968359B86E6A23EEA9505B8F7AB518BDB86EE41880CBDAE4A23C412FCAF42B`.

---

## `2026-12-30` — Part 59b (`p059b-hw-verified`): **127-Obj** Boot PE (`316 KiB` Live Code, `871 / 885` `DAT_<va>`, `bound=159/159`) Confirmed on Switch

- **Live Switch `bringup.log` (`fo4-nx.nro` `696,376` B `89b2fa32...c9c2` + `fo4_boot_slice.dll` `618,496` B `cfeb232c...7634`)**:
  - **`[BOOT-DAT] ok=871 missing=14 total=885`**
  - **`[GAMEINIT-LIVE] fun_141b41a60_ok=1 fun_1401cea50_ok=1 fun_140d3ec60_ok=1 save_path="sdmc:/switch/fo4-nx\My Games\Fallout4\Fallout4.INI"`**
  - **`[PE-EXEC] OK dir64=428 text_rel=143 bound=159/159 co_init=0 find_win=0x0 active_hwnd=0x361460f01c`**
  - **`[DX11-LIVE] dev_rc=0 fl=0xb000 buf_rc=0 tex_rc=0 buffers=1 textures=1 draws=0`**
  - **`[RHI-DRAW] frames_presented=386 draw_ok_frames=386 draw_fail_frames=0 ready=1`**
  - **`[RHI] shutdown frames=386`**
- **Next Step (`p060`)**: Batch larger milestone before next HW test — wire live `BSResource::InitSDM` / `Settings` execution in `fo4_boot_slice.dll` and expand `fo4_dx11_shim` with `CreateRenderTargetView` / `CreateShaderResourceView` / `CreateDepthStencilView` / `VSSetShader` / `PSSetShader` / `DrawIndexed` -> `fo4_rhi` (`deko3d`).

---

## `2026-12-30` — Part 59 (`p059-127obj-boot-pe`): **127-Obj** Boot PE (`316 KiB` Live Code, **`871 / 885`** Live `DAT_<va>`)

- **Expanded `tools/build_boot_pe.py` (`82 -> 127` real game `.obj`s)**:
  - Added 45 curated `0x140d*`/`Settings`/`BSResource` objects.
  - `build/p032/fo4_boot_slice.dll`: **`618,496` B**, **`rc=0 undef=0`**, **`DIR64=428`**, **`159` IAT slots**.
- **Verified**:
  - `BOOT_DAT_LIVE`: **`ok=871 missing=14 total=885 (98.42%)`** (`+311` live globals!).
  - `test_pe_exec`: **`PE_EXEC_VERIFY: OK size=638976 text_rva=0x1000 text_sz=323560 rx=1 secs=5 dir64=428 pad=2`**.
  - `[BUILD PROOF]` `build_nro.sh` `exit 0`: **`build/switch_app/fo4-nx.nro` `696,376` B**, `SHA256=89B2FA32000A68948CD5557015865C1CB44A5C6EFFA0B6460D95EB29C5D9C9C2`.

---

## `2026-12-30` — Part 58b (`p058b-hw-verified`): **82-Obj** Boot PE (`213 KiB` Live Code, `560 / 571` `DAT_<va>`, `bound=159/159`) Confirmed on Switch

- **Live Switch `bringup.log` (`fo4-nx.nro` `692,280` B `5764e74b...3e52` + `fo4_boot_slice.dll` `407,040` B `38750eef...dda1`)**:
  - **`[BOOT-DAT] ok=560 missing=11 total=571`**
  - `[GAMEINIT-LIVE] fun_141b41a60_ok=1 fun_1401cea50_ok=1 fun_140d3ec60_ok=1 save_path="sdmc:/switch/fo4-nx\My Games\Fallout4\Fallout4.INI"`
  - **`[PE-EXEC] OK dir64=389 text_rel=126 bound=159/159 co_init=0 find_win=0x0 active_hwnd=0x266c93b01c`**
  - `[DX11-LIVE] dev_rc=0 fl=0xb000 buf_rc=0 tex_rc=0 buffers=1 textures=1 draws=0`
  - `[RHI-DRAW] frames_presented=86 draw_ok_frames=86 draw_fail_frames=0 ready=1`
  - `[RHI] shutdown frames=86`

---

## `2026-12-30` — Part 58 (`p058-bsresource-82obj-pe`): **82-Obj** Boot PE (`213 KB` Live Code, **`560 / 571`** Live `DAT_<va>`)

- **Expanded `tools/build_boot_pe.py` (`38 -> 82` real game `.obj`s)**:
  - Added all 44 remaining curated `0x141b*` `BSResource`/`MemoryManager` objects.
  - `build/p032/fo4_boot_slice.dll`: **`407,040` B**, **`rc=0 undef=0`**, **`DIR64=389`**, **`159` IAT slots**.
- **Verified**:
  - `BOOT_DAT_LIVE`: **`ok=560 missing=11 total=571 (98.07%)`** (`+115` live globals!).
  - `test_pe_exec`: **`PE_EXEC_VERIFY: OK size=434176 text_rva=0x1000 text_sz=218200 rx=1 secs=5 dir64=389 pad=1`**.
  - `[BUILD PROOF]` `build_nro.sh` `exit 0`: **`build/switch_app/fo4-nx.nro` `692,280` B**, `SHA256=5764E74BBBC4DF3B975CBB388DD87D1AF9D977148E2D89195D0759E97EB03E52`.

---

## `2026-12-30` — Part 57 (`p057-38obj-boot-pe`): **38-Obj** Boot PE (`code_traps` **`824 -> 768`**, **`445 / 454`** Live `DAT_<va>`)

- **Expanded `tools/build_boot_pe.py` (`23 -> 38` real game `.obj`s)**:
  - Added 15 curated `MemoryManager`/`BSTArrayBase`/`BSResource` objects (`f4g_141b0e470/0efd0/10e10/43db0`, `f4blk_141b00000_{9,f}`, `f4blk_141b10000_{0..5,b,d,f}`).
  - `code_traps` dropped **`824 -> 768` (`-56` real `brk #0xf04` traps closed!)**.
  - `build/p032/fo4_boot_slice.dll`: **`268,800` B**, **`rc=0 undef=0`**, `DIR64=295`, **`159` IAT slots**.
- **Verified**:
  - `BOOT_DAT_LIVE`: **`ok=445 missing=9 total=454 (98.02%)`**.
  - `test_pe_exec`: **`PE_EXEC_VERIFY: OK size=294912 text_rva=0x1000 text_sz=125384 rx=1 secs=5 dir64=295 pad=3`**.
  - `[BUILD PROOF]` `build_nro.sh` `exit 0`: **`build/switch_app/fo4-nx.nro` `692,280` B**, `SHA256=773EB0612F95B98A8CE29F837DE14C6BC0BF92CDBAF57CD1E7CC0DE0F11C47EE`.

---

## `2026-12-30` — Part 56 (`p056-devnull-23obj-pe`): `BSResource::DevNull` Compiled + **23-Obj** Boot PE (`379 / 387` Live `DAT_<va>`)

- **Compiled `src/f4staging/f4blk_141b80000_0_o2.cpp`** (`BSResource::DevNull` ctor + `FUN_141b803d0` + `FUN_141b80520`): 1-line `reinterpret_cast<decltype(DAT_145c07ec8)>(this)` fix in `tools/prepare_f4_src.py` (`DEVNULL_OBJ_CC=OK`, `25,423 / 27,045`).
- **Expanded `tools/build_boot_pe.py` (`22 -> 23` real game `.obj`s)**:
  - `build/p032/fo4_boot_slice.dll`: **`207,360` B**, **`rc=0 undef=0`**, `DIR64=245`, **`159` IAT slots**.
  - `BOOT_DAT_LIVE`: **`ok=379 missing=8 total=387 (97.93%)`**.
  - `test_pe_exec`: **`PE_EXEC_VERIFY: OK size=229376 text_rva=0x1000 text_sz=88520 rx=1 secs=5 dir64=245 pad=3`**.
  - `[BUILD PROOF]` `build_nro.sh` `exit 0`: **`build/switch_app/fo4-nx.nro` `688,184` B**, `SHA256=6F5753B3C6141C7D21591548BC4025579E57529639F3E48A84445221AC678B90`.

---

## `2026-12-30` — Part 55b (`p055b-hw-verified`): **22-Obj** Boot PE (`375 / 383` Live `DAT_<va>`, `bound=159/159`) Confirmed on Switch

- **Live Switch `bringup.log` (`fo4-nx.nro` `688,184` B `b469166f...3456` + `fo4_boot_slice.dll` `204,800` B `38b87ff0...61d4`)**:
  - **`[BOOT-DAT] ok=375 missing=8 total=383`**
  - `[GAMEINIT-LIVE] fun_141b41a60_ok=1 fun_1401cea50_ok=1 fun_140d3ec60_ok=1 save_path="sdmc:/switch/fo4-nx\My Games\Fallout4\Fallout4.INI"`
  - **`[PE-EXEC] OK dir64=245 text_rel=44 bound=159/159 co_init=0 find_win=0x0 active_hwnd=0x5c0338501c`**
  - `[DX11-LIVE] dev_rc=0 fl=0xb000 buf_rc=0 tex_rc=0 buffers=1 textures=1 draws=0`
  - `[RHI-DRAW] frames_presented=82 draw_ok_frames=82 draw_fail_frames=0 ready=1`
  - `[RHI] shutdown frames=82`

---

## `2026-12-30` — Part 55 (`p055-bsresource-22obj-pe`): **22-Object** Boot PE (`375 / 383` Live `DAT_<va>`) + Switch NRO

- **Expanded `tools/build_boot_pe.py` (`13 -> 22` real game `.obj`s)**:
  - Added `FUN_140d3ee20` & `BSResource::InitSDM` callee units (`FUN_140d0cc00/80`, `FUN_140d69990`, `FUN_1414813f0`, `KillArchive2ResourceManager`, `FUN_141b716d0`, `FUN_141b82500`, `FUN_141b88110`, `FUN_141b8eea0`, `FUN_14292ca40`).
  - `build/p032/fo4_boot_slice.dll`: **`204,800` B**, **`rc=0 undef=0`**, `DIR64=245`, **`159` IAT slots**, `394` data placeholders (`383` canonical `DAT_<va>`).
- **Verified**:
  - `BOOT_DAT_LIVE`: **`ok=375 missing=8 total=383 (97.91%)`** (`+118` live globals from `Fallout4.exe`!).
  - `test_pe_exec`: **`PE_EXEC_VERIFY: OK size=229376 text_rva=0x1000 text_sz=86536 rx=1 secs=5 dir64=245 pad=3`**.
  - `[BUILD PROOF]` `build_nro.sh` `exit 0` (`-Wall -Wextra -Werror`): **`build/switch_app/fo4-nx.nro` `688,184` B**, `SHA256=B469166F68CC86CB9914BE8A55E0454BFC6C926CD96B07967BCC2A79E8183456`.

---

## `2026-12-30` — Part 54b (`p054b-hw-verified`): **`bound=159/159`** + Live `CreateBuffer` & `CreateTexture2D` Confirmed on Switch

- **Live Switch `bringup.log` (`fo4-nx.nro` `688,184` B `c77e5568...7f1f` + `fo4_boot_slice.dll` `132,608` B `20cb4a5e...8043`)**:
  - `[BOOT-DAT] ok=257 missing=7 total=264`
  - `[GAMEINIT-LIVE] fun_141b41a60_ok=1 fun_1401cea50_ok=1 fun_140d3ec60_ok=1 save_path="sdmc:/switch/fo4-nx\My Games\Fallout4\Fallout4.INI"`
  - `[PE-EXEC] OK dir64=186 text_rel=16 bound=159/159 co_init=0 find_win=0x0 active_hwnd=0x3fb3a3101c`
  - **`[DX11-LIVE] dev_rc=0 fl=0xb000 buf_rc=0 tex_rc=0 buffers=1 textures=1 draws=0`**
  - `[RHI-DRAW] frames_presented=139 draw_ok_frames=139 draw_fail_frames=0 ready=1`
  - `[RHI] shutdown frames=139`

---

## `2026-12-30` — Part 54 (`p054-dx11-tex2d-draw-and-trace`): `CreateTexture2D` / `IASetVertexBuffers` / `Draw` (`159` IAT) + `BSResource::InitSDM` Trace

- **D3D11→`deko3d` (`platform/rhi_deko3d/fo4_dx11_shim.{h,c}`)**:
  - Added live `ID3D11Device::CreateTexture2D` (`32`-slot pool -> `fo4_rhi_create_texture_2d`), `ID3D11DeviceContext::IASetVertexBuffers` (-> `fo4_rhi_bind_vertex_buffer`), `ID3D11DeviceContext::Draw` (-> `fo4_rhi_draw`), and `fo4_dx11_shim_get_stats_ex()`.
- **`main.c`**: moved `[DX11-LIVE]` (`CreateBuffer` + `CreateTexture2D`) after `upload_texture_rgba8` to clear the tiny red pixel artifact in the quad texture.
- **Traced next `GameInit` layer (`build/tmp_p054_trace.py`)**: `FUN_140d3ee20` -> `BSResource::InitSDM` -> `RegisterDefaultLocations`, `ReadBuffer::InitSDM`, `Archive2::InitSDM`, `SDirectory2::InitSDM`.
- **Build Proof (`exit 0`, `-Wall -Wextra -Werror`)**:
  - `build/p032/fo4_boot_slice.dll`: **`132,608` B**, **`rc=0 undef=0`**, **`159` IAT slots**, `DIR64=186`.
  - `build/switch_app/fo4-nx.nro`: **`688,184` B**, `SHA256=C77E5568B4C60613177F9D5D796E7DD8692D33ACCAD4485C7E81F8C5A8107F1F`.

---

## `2026-12-30` — Part 53b (`p053b-hw-verified`): **LIVE `Fallout4.INI` Path Generated by Real `GameInit` + `[DX11-LIVE]` on Switch!**

- **3 Root-Cause Fixes Discovered & Solved**:
  1. `platform/pe_loader/fo4_pe_exec.{h,c}`: replaced split `jitCreate` with unified single-base `svcMapProcessCodeMemory` (one-way `.text` -> `Perm_Rx`, `.rdata/.data` -> `Perm_Rw`), fixing AArch64 `ADRP` hitting RX/unmapped memory.
  2. `platform/pe_loader/fo4_pe_exec.c:302`: fixed `apply_dir64_pass` `new_text_base` from `unified` -> `unified + rva` (eliminated `-0x1000` shift on all `183` `.text` pointers).
  3. `platform/crt_compat/fo4_crt_abi.c`: added self-contained `fo4_coff_format()` so MSVC-ARM64 flat-`char*` `va_list` never crosses into GCC AAPCS64 struct `va_list`.
  4. `tools/build_boot_pe.py`: added 13th real game `.obj` (`src_f4staging_f4blk_141c90000_5_o2.cpp.obj` -> `FUN_141c952f0`/`FUN_141c95310`, **`132,096` B**, `rc=0 undef=0`).
- **Live Switch `bringup.log` (`fo4-nx.nro` `688,184` B `c3e67ee8...44c5a`)**:
  - `[BOOT-DAT] ok=257 missing=7 total=264`
  - **`[GAMEINIT-LIVE] fun_141b41a60_ok=1 fun_1401cea50_ok=1 fun_140d3ec60_ok=1 save_path="sdmc:/switch/fo4-nx\My Games\Fallout4\Fallout4.INI"`**
  - **`[PE-EXEC] OK dir64=183 text_rel=16 bound=156/156 co_init=0 find_win=0x0 active_hwnd=0x5f3331c01c`**
  - **`[DX11-LIVE] dev_rc=0 fl=0xb000 buf_rc=0 buf=0x5f33320430 buffers=1 clears=0 presents=0`**
  - `[RHI-DRAW] frames_presented=313 draw_ok_frames=313 draw_fail_frames=0 ready=1`
- **Next Step (`p054`)**: Move `CreateBuffer` test after texture upload (fixes tiny red pixel artifact), step deeper into `GameInit` (`FUN_140d3ee20` / `BSResource::InitSDM`), and expand `fo4_dx11_shim` (`CreateTexture2D`, `CreateRenderTargetView`, `DrawIndexed`).

---

## `2026-12-30` — Part 53 (`p053-big-nro-dx11-gameinit`): Combined Switch NRO — `FUN_1401cea50` + `FUN_140d3ec60` + Live D3D11→`deko3d`

- **Boot PE (`tools/build_boot_pe.py`, `platform/crt_compat/fo4_crt_abi.c`)**:
  - Replace-in-place override `?FormatTextBuffer@f4m_140d3ec60@@YAHPEAD_KPEBDZZ=sprintf_s` + COFF `sprintf` -> `fo4_vsnprintf_s`.
  - Disassembly verified **`0` `brk #0xf04` traps** inside both `FUN_1401cea50` and `FUN_140d3ec60`.
  - `build/p032/fo4_boot_slice.dll`: **`127,488` B**, **`rc=0 undef=0`**, **`158` IAT slots**, `DIR64=185`.
- **D3D11→`deko3d` Live COM Vtables (`platform/rhi_deko3d/fo4_dx11_shim.{h,c}`)**:
  - Split into distinct `swapchain` / `device` / `context` / `factory` vtables with real **`IDXGISwapChain::Present` (`fo4_rhi_end_frame`)**, **`ID3D11Device::CreateBuffer` (`fo4_rhi_create_buffer`, `64`-slot pool)**, and **`ID3D11DeviceContext::ClearRenderTargetView` (`fo4_rhi_begin_frame`)**, plus `fo4_dx11_shim_attach_rhi()` & `fo4_dx11_shim_get_stats()`.
- **Combined `main.c` Run**: tests `FUN_141b41a60()` + `FUN_1401cea50()` + `FUN_140d3ec60(save_path)` (`[GAMEINIT-LIVE]`), `D3D11CreateDeviceAndSwapChain` -> `CreateBuffer` (`[DX11-LIVE]`), `[BOOT-DAT] ok=250/257`, `bound=158/158`, and real Maxwell `.dksh` shader draws.
- **Build Proof (`exit 0`, `-Wall -Wextra -Werror`)**: `build/switch_app/fo4-nx.nro` **`692,280` B**, `SHA256=F1AE29470DE026F3FF601703CE1495835343C1DDB77FCAE3DA76451A9991D430`.

---

## `2026-12-30` — Part 52b (`p052b-hw-verified`): **`[GAMEINIT-LIVE] fun_141b41a60_ok=1`** + **`bound=155/155`** Confirmed on Real Switch Hardware

- **Live Switch `bringup.log` (`fo4-nx.nro` `688,184` B `481e26e9...8afa` + `fo4_boot_slice.dll` `126,464` B `34c7bd36...d5e9`, both 100% SHA-256 matched)**:
  - `[BOOT-DAT] ok=250 missing=7 total=257`
  - **`[GAMEINIT-LIVE] fun_141b41a60_ok=1`**
  - **`[PE-EXEC] OK dir64=182 text_rel=16 bound=155/155 co_init=0 find_win=0x0 active_hwnd=0x78291b01c`**
  - `[RHI-DRAW] frames_presented=65 draw_ok_frames=65 draw_fail_frames=0 ready=1`
  - `[RHI] shutdown frames=65`
- **Next Step (`p053`)**: Wire `FormatTextBuffer` -> `sprintf_s` and `sprintf` -> `fo4_sprintf` in `fo4_boot_slice.dll`, then execute real `FUN_140d3ec60(save_path)` & `FUN_1401cea50()` live on Switch!

---

## `2026-12-30` — Part 52 (`p052-gameinit-live-step`): `SHGetFolderPathA` (`155` IAT) + `sprintf_s` + Live `FUN_141b41a60` Call

- **Changes**:
  - `platform/win32_compat/fo4_win32_fs_sync.{h,c}` + `fo4_win32_coff_shim.c`: added `fo4_sh_get_folder_path_a()` / `SHGetFolderPathA` (`sdmc:/switch/fo4-nx` on Switch, `S_OK=0`).
  - `platform/crt_compat/fo4_crt_abi.c`: added `sprintf_s()` backed by `fo4_vsprintf_s()`.
  - `tools/build_boot_pe.py` + `tools/gen_boot_iat_header.py`: exported `FUN_141b41a60`/`FUN_140d3ec60`/`FUN_1401cea50` RVAs.
  - `platform/switch_app/main.c`: invokes real compiled `GameInit` function `FUN_141b41a60()` and logs `[GAMEINIT-LIVE] fun_141b41a60_ok=1`.
- **Build Proof (`exit 0`, `-Wall -Wextra -Werror`)**:
  - `build/p032/fo4_boot_slice.dll`: **`126,464` B**, **`rc=0 undef=0`**, **`155` IAT slots**, `DIR64=182`, `257` canonical `DAT_<va>`.
  - `build/switch_app/fo4-nx.nro`: **`688,184` B**, `SHA256=481E26E9D4B413026778BB28A283C36C08C39649D04C3CE4EC66A26D0FB98AFA`.
- **Next Step (`p053`)**: Verify `bound=155/155` + `[GAMEINIT-LIVE] fun_141b41a60_ok=1` on Switch, then override `FormatTextBuffer` -> `sprintf_s` to execute real `FUN_140d3ec60(save_path)` & `FUN_1401cea50()`!

---

## `2026-12-30` — Part 51b (`p051b-hw-verified`): **`[BOOT-DAT] ok=250/257`** + 12-Obj `bound=154/154` Confirmed on Real Switch Hardware

- **Live Switch `bringup.log` (`fo4-nx.nro` `688,184` B `764105c6...f2f2` + `fo4_boot_slice.dll` `125,952` B `80094c3e...4b8e`, both 100% SHA-256 matched)**:
  - `[fo4-nx p021] qpf=19200000 ram_mb=3285 cores=4 tls_ok=1 crt_ok=1`
  - `[PE] OK path=sdmc:/Fallout 4 GOTY/Fallout4.exe mapped=59.13 MiB dir64=260313 data_rebased=88899 code_patched=171414 unresolved=0`
  - `[DAT] ok=9701 missing=10 total=9711`
  - **`[BOOT-DAT] ok=250 missing=7 total=257`**
  - **`[PE-EXEC] OK dir64=180 text_rel=15 bound=154/154 co_init=0 find_win=0x0 active_hwnd=0xbfadc901c`**
  - `[RHI] init rc=0 buf_rc=0 bc7_rc=0 tex_bytes=65536 gpu_used=66048`
  - **`[RHI-DRAW] frames_presented=293 draw_ok_frames=293 draw_fail_frames=0 ready=1`**
  - `[RHI] shutdown frames=293`
- **Next Step (`p052`)**: Live step-in into `GameInit` callees (`FUN_141b41a60`, `FUN_140d3ec60`) on Switch toward headless `WinMain` (`P2`).

---

## `2026-12-30` — Part 51 (`p051-gameinit-12obj-pe`): **12-Object** `WinMain`+`GameInit` Boot PE (`250 / 257` Live `DAT_<va>`) + Switch NRO

- **Expanded `tools/build_boot_pe.py` (`6 -> 12` real game `.obj`s)**:
  - Added all 6 first `GameInit` callee units (`FUN_1401cea50`, `FUN_141b1afc0`, `FUN_141b41a60`, `FUN_140d246c0`, `BSResource::InitSDM`, `FUN_141b7d230`).
  - `build/p032/fo4_boot_slice.dll`: **`125,952` B**, **`rc=0 undef=0`**, `relocs=[ABSOLUTE=4, DIR64=180]`, `154` IAT trampolines, `615` remaining code traps, `259` data placeholders (`257` canonical `DAT_<va>`).
- **Verified**:
  - `BOOT_DAT_LIVE`: **`ok=250 missing=7 total=257 (97.28%)`** against real `Fallout4.exe`.
  - `test_pe_exec`: **`PE_EXEC_VERIFY: OK size=143360 text_rva=0x1000 text_sz=50760 rx=1 secs=5 dir64=180 pad=4`**.
  - `[BUILD PROOF]` `build_nro.sh` `exit 0` (`-Wall -Wextra -Werror`): **`build/switch_app/fo4-nx.nro` `688,184` B**, `SHA256=764105C680B4C6523D4AE000DEB9629656F8C5AA1AE1F347BB83D7378E65F2F2`.
- **Next Step (`p052`)**: Deploy `fo4-nx.nro` (`688,184` B) + `fo4_boot_slice.dll` (`125,952` B) to Switch, verify `[BOOT-DAT] ok=250/257` and `bound=154/154`, then begin live `GameInit` step-in (`P2`).

---

## `2026-12-30` — Part 50 (`p050-94pct-6of6-gameinit`): **`94.0%`** COFF (`25,422 / 27,045`) + **`6/6`** First `GameInit` Callees Compiled

- **Changes (`platform/include/fo4_nx_compat.h`, `tools/prepare_f4_src.py`)**:
  - Declared `uint64_t _strtoui64(const char*, char**, int)` in `fo4_nx_compat.h` (eliminated **`18x`** from top-10).
  - Added `rewrite_const_fn_cast()` for `f4blk_141b10000_a_o2.cpp:945` (`const_cast<void*>(methods[7])`), completing **`6/6` first `GameInit` callees** in AArch64 MSVC COFF.
- **Incremental Rebuild (`167.6 s`)**: **`ok=19 fail=1623 skipped=25403 total_obj=25,422 / 27,045 (94.0%)`**.
  - Combined `p043`–`p050` overnight push: **`+411` new compiled game units** (`25,011 -> 25,422`).
- **Full-Link Measurement (`lld-link-18 /demangle:no` + `60,307` `DAT_<va>`)**:
  - **`f4_code_FUN`: `1,165` (`-172` total since `p042`!)**.
  - Total: `59,130` (`mangled_cpp=56,951`, `dllimport_imp=677`, `other=174`, `fo4_*=154`, `pe_data_DAT=9`).
- **Next Step (`p051`)**: Deploy `p047` `fo4-nx.nro` + `84,992` B `fo4_boot_slice.dll` when Switch wakes (`[BOOT-DAT] ok=179/183`), and link the 6 newly verified `GameInit` callee `.obj`s into `fo4_boot_slice.dll` (`P2`).

---

## `2026-12-30` — Part 49 (`p049-inline-anon-ns-25403`): **`+132`** New Units (`25,403 / 27,045 = 93.9%`!), `f4_code_FUN` **`1,167`** (`-170` total!), `BSResource::InitSDM` Compiled

- **`rewrite_anon_namespaces` (`tools/prepare_f4_src.py`)**:
  - Converts anonymous `namespace {` into unique `inline namespace fo4_anon_<stem>_N {` matching MSVC's external-linkage behavior while keeping names visible in enclosing scope and collision-free across TUs.
  - **Completely wiped out `145x` errors from top-10** (`104x` fn + `41x` var linkage errors -> **`0`**!).
  - **Compiled `BSResource::InitSDM` (`f4g_141b7cf20.cpp`)** — **`5/6`** first `GameInit` callees now exist as AArch64 COFF `.obj`!
- **Incremental Rebuild (`172.2 s`)**: **`ok=132 fail=1642 skipped=25271 total_obj=25,403 / 27,045 (93.9%)`**.
- **Full-Link Measurement (`lld-link-18 /demangle:no` + `60,292` `DAT_<va>`)**:
  - **`f4_code_FUN`: `1,216 -> 1,167` (`-49` this pass, `-170` total since `p042`!)**.
  - Total: `59,044` (`mangled_cpp=56,855`, `dllimport_imp=677`, `other=174`, `fo4_*=154`, `pe_data_DAT=17`).
- **Next Step (`p050`)**: Add `_strtoui64` decl (`18x` in top-10!) in `fo4_nx_compat.h` + handle `reinterpret_cast` const-drop on `f4blk_141b10000_a_o2.cpp:945` (`6/6` first `GameInit` callees!).

---

## `2026-12-30` — Part 48 (`p048-crt-primitives-and-winmain-trace`): AArch64 CRT Primitives + Exact `WinMain`/`GameInit` Call Trace

- **CRT Primitives (`platform/crt_compat/fo4_crt_abi.c`, 3 targets `-Wall -Wextra -Werror` OK)**:
  - `fo4_rdtsc()` / `__rdtsc()` reading AArch64 hardware `cntvct_el0` (`19.2 MHz` on Switch), `__std_terminate()` fail-fast `__builtin_trap()`, and Switch `__chkstk()`.
  - `HOST_CRT_ABI_CC=OK`, `COFF_CRT_ABI_CC=OK`, `ARM64_SWITCH_CRT_ABI_CC=OK`.
- **Disassembled `fo4_boot_slice.dll` (`build/tmp_p048.sh`)**:
  - `WinMain` (`?FUN_140d35930@f4m_140d35930@@YAHPEAX00@Z` @ `0x1800016a0`, `64` B): calls `GameInit` (`0x180001880`), `MainLoop` (`0x180002670`), `Shutdown` (`0x180002780`).
  - `GameInit` (`0x180001880..0x180002670`, `3,568` B, `167` external branches / `129` unique):
    - First 4 calls already LIVE: `CoInitialize` (`0x180004700`), `FUN_140d3ec60` (`0x180003ec0`), `FindWindowA` (`0x180004720`), `SetForegroundWindow` (`0x180004740`).
    - First unlinked `brk #0xF04` traps: `FUN_1401cea50`, `FUN_141b1afc0`, `FUN_141b41a60`, `FUN_140d246c0`, `FUN_141b7cf20`, `FUN_141b7d230`.
- **Next Step (`p049`)**: Inspect those first 6 `GameInit` functions in `vendor/f4_decomp` and link/implement them to push `GameInit` deeper toward headless `WinMain` (`P2`).

---

## `2026-12-30` — Part 47 (`p047-boot-dat-switch-nro`): `fo4_boot_dat_bind.c` Linked Into `fo4-nx.nro`

- **Changes (`platform/switch_app/build_nro.sh`, `platform/switch_app/main.c`)**:
  - Linked `build/generated/fo4_boot_dat_bind.c` into `fo4-nx.nro`.
  - Calls `fo4_boot_dat_populate_from_pe(&boot_img, &pe, &bdat_miss)` right after `fo4_pe_exec_load()` when `Fallout4.exe` is mapped, logging `[BOOT-DAT] ok=%zu missing=%zu total=%zu`.
- **Build Proof (`exit 0`, `-Wall -Wextra -Werror`)**:
  - `build/switch_app/fo4-nx.nro`: **`684,088` B**, `SHA256=91E9B4A8C16986758DA9BEDA526522E45B1C8997BF75A0505716DD1B2356099E`.
- **Deploy**: one-shot `discover.py` returned unreachable (Switch asleep); ready to upload both `fo4-nx.nro` and `84,992` B `fo4_boot_slice.dll` when awake.

---

## `2026-12-30` — Part 46 (`p046-boot-dat-bridge-179`): Live `fo4_pe_loader` Data Bridge **`179 / 183` (`97.81%`)** for Boot PE

- **Canonical `DAT_<va>` Collapse (`tools/build_boot_pe.py`)**:
  - Loaded `build/link/data_aliases.rsp` + replace-in-place `?DAT_<va>@...=DAT_<va>` overrides in `boot_aliases.rsp`.
  - `data_placeholders` dropped **`276 -> 185` (`-91` duplicate per-unit slots eliminated!)**.
  - `build/p032/fo4_boot_slice.dll` shrunk **`108,032 -> 84,992` B (`-23 KB`)**, **`rc=0 undef=0`**, `relocs=[ABSOLUTE=1, DIR64=165]`.
  - Exported exact `/map` RVAs for **`183` canonical `DAT_<va>` slots** -> `build/p032/fo4_boot_dat.json`.
- **Live Data Binder (`tools/gen_boot_dat_loader.py`, `platform/pe_loader/test_boot_dat_bind.c`)**:
  - Generated `build/generated/fo4_boot_dat_bind.c` (`fo4_boot_dat_populate_from_pe()`).
  - Live host check against real `Fallout4.exe` (`1.10.163.0`) + `fo4_boot_slice.dll` (`-Wall -Wextra -Werror`):
    - **`BOOT_DAT_LIVE: ok=179 missing=4 total=183 (97.81%)`**.
  - Switch `devkitA64` (`-D__SWITCH__ -Wall -Wextra -Werror`): **`ARM64_BOOT_DAT_BIND_CC=OK`**.
- **Next Step (`p047`)**: Wire `fo4_boot_dat_bind.c` into `build_nro.sh` + `main.c`, rebuild `fo4-nx.nro`, deploy both `fo4-nx.nro` + `84,992` B `fo4_boot_slice.dll`, and verify `[BOOT-DAT] ok=179/183` on live Switch hardware!

---

## `2026-12-30` — Part 45 (`p045-asm-label-fix-25271`): **`+35`** New AArch64 COFF Units (`25,271 / 27,045 = 93.4%`!), `asm label` **`42x -> 0`**

- **Targeted Top-Error Fix (`tools/prepare_f4_src.py`)**:
  - `rewrite_extern_c_f4_syms`: keeps top-level `extern "C"` declarations intact before the first `namespace f4m_*` so Clang never rejects `__asm__("DAT_*")` after header use (eliminated **`42x`** `cannot apply asm label to variable after its first use` from top-10!).
- **Incremental Rebuild (`build_f4_obj_wsl.py --resume --reprepare --jobs 10`, `186.5 s`)**:
  - **`ok=35 fail=1774 skipped=25236 total_obj=25,271 / 27,045 (93.4%)`**.
  - Combined `p043`–`p045`: **`+260` new compiled AArch64 COFF game units**.
- **Full-Link Measurement (`build/tmp_p042_proof.sh`, `lld-link-18 /demangle:no` + `60,285` `DAT_<va>`)**:
  - **`WITH_DAT_BRIDGE_UNDEF_TOTAL = 58,340`** (down from `58,380`).
  - **`f4_code_FUN`: `1,216`** (`-121` total vs `p042`!).
  - `mangled_cpp=56,111`, `pe_data_DAT=7`, `dllimport_imp=677`, `other_c_win32_crt=175`, `fo4_runtime_refs=154`.
- **Next Step (`p046`)**: Wire live `fo4_pe_loader` data bridge into `fo4_boot_slice.dll` (replace `boot_stubs.s`'s `276` data placeholders with real `Fallout4.exe` `DAT_<va>` pointers) to step into real `WinMain` (`FUN_140d35930`) on Switch.

---

## `2026-12-30` — Part 44 (`p044-plus110-obj-25236`): **`+110`** New AArch64 COFF Units (`25,236 / 27,045 = 93.3%`!), `f4_code_FUN` **`1,219`** (`-118` total!)

- **Targeted Top-Error Fixes (`tools/prepare_f4_src.py`, reproducible in ext4 cache)**:
  - `rewrite_missing_template_spec`: handles split return-type lines (`std::_Func_impl<...>*\nstd::_Func_impl<...>::_Move(...)`), prepending `template<> ` before the return type (`155x -> 114x`, `-41`).
  - `rewrite_bstarray_const_alloc`: guards `BSTArray.h:71` with `#if !defined(BSTARRAY_SPECIAL_MEMBERS)` and uses `const IAllocatorFunctor&` matching the game's own spelling (eliminated **`55x`** `IAllocatorFunctor` temp-lvalue errors!).
  - `rewrite_staging_win32_types`: aligns staging `TlsGetValue(uint32_t` -> `TlsGetValue(unsigned long` with LLP64 `windows.h` (eliminated **`19x`** `TlsGetValue` conflicts!).
- **Incremental Rebuild (`build_f4_obj_wsl.py --resume --reprepare --jobs 10`, `195.3 s`)**:
  - **`ok=110 fail=1809 skipped=25126 total_obj=25,236 / 27,045 (93.3%)`**.
  - Combined `p043` + `p044`: **`+225` new compiled AArch64 COFF game units**.
- **Full-Link Measurement (`build/tmp_p042_proof.sh`, `lld-link-18 /demangle:no` + `60,272` `DAT_<va>`)**:
  - **`WITH_DAT_BRIDGE_UNDEF_TOTAL = 58,380`** (down from `58,686`, `-306`).
  - **`f4_code_FUN`: `1,337 -> 1,278 -> 1,219` (`-118` real game functions closed!)**.
  - `mangled_cpp=56,140` (`-263`), `pe_data_DAT=15` (`-21`), `dllimport_imp=677`, `other_c_win32_crt=175`, `fo4_runtime_refs=154`.
- **Next Step (`p045`)**: Attack `template<>` (`114x`), `inline undef FUN_*` (`104x`), `expected unqualified-id` (`51x`), `asm label after first use` (`42x`), and re-run `gen_data_aliases.py`.

---

## `2026-12-30` — Part 43 (`p043-plus115-obj-25126`): **`+115`** New AArch64 COFF Units (`25,126 / 27,045 = 92.9%`!), `f4_code_FUN` **`-59`**

- **Targeted Top-Error Fixes (`platform/include/new.h`, `platform/include/fo4_nx_compat.h`, `tools/prepare_f4_src.py`)**:
  - `platform/include/new.h`: forwarding header to `<new>` (cleared **`25x`** `'new.h' file not found`).
  - `fo4_nx_compat.h`: added `std::_Xbad_function_call()` (cleared **`20x`**) and `extern "C" void* __RTDynamicCast(...)` decl (cleared **`19x`**).
  - `prepare_f4_src.py`: extended `M128_FIELD_RE` to allow optional `[...]` subscripting so `src.rotation.row[0].m128_f32` rewrites to `fo4_m128_ptr<float>(src.rotation.row[0])` (cleared **`45x`**).
- **Incremental Rebuild (`build_f4_obj_wsl.py --resume --reprepare --jobs 10`, `224.9 s`)**:
  - **`ok=115 fail=1919 skipped=25011 total_obj=25,126 / 27,045 (92.9%)`**.
  - All 4 targeted error buckets disappeared from the top-10 list.
- **Full-Link Measurement (`build/tmp_p042_proof.sh`, `lld-link-18 /demangle:no` + `60,236` `DAT_<va>`)**:
  - `f4_code_FUN`: **`1,337 -> 1,278` (`-59` real game functions resolved!)**.
  - Total: `58,686` (`mangled_cpp=56,403`, `f4_code_FUN=1,278`, `dllimport_imp=643`, `other_c_win32_crt=172`, `fo4_runtime_refs=154`, `pe_data_DAT=36` — new units exposed `+36` `DAT_*` & per-unit `@f4m_*` refs not yet in `data_aliases.rsp`).
- **Remaining Top Compile Errors**: `template<>` (`155x`), inline undefined `FUN_*` (`103x`), `expected unqualified-id` (`51x`), `asm label after first use` (`42x`), inline undefined `DAT_*` (`40x`), `IAllocatorFunctor` temp lvalue ref (`28+27=55x`).
- **Next Step (`p044`)**: Fix `template<>` (`155x`) / `IAllocatorFunctor` (`55x`) / `TlsGetValue` (`19x`), re-run `gen_data_aliases.py` for newly exposed `DAT_*`, and replace `boot_stubs.s` data placeholders with live `fo4_pe_loader` bindings.

---

## `2026-12-30` — Part 39b (`p039b-hw-verified`): **`bound=154/154`** Confirmed on Real Switch Hardware

- **Live Switch `bringup.log` (`fo4-nx.nro` `684,088` B, SHA-256 `7a48282f0c20229203a3e55b33a1087f2c1d73e3a85eb1686f3f0865bfda19fa` verified remotely)**:
  - `[fo4-nx p021] qpf=19200000 ram_mb=3285 cores=4 tls_ok=1 crt_ok=1`
  - `[PE] OK path=sdmc:/Fallout 4 GOTY/Fallout4.exe mapped=59.13 MiB dir64=260313 data_rebased=88899 code_patched=171414 unresolved=0`
  - `[DAT] ok=9701 missing=10 total=9711`
  - **`[PE-EXEC] OK dir64=165 text_rel=8 bound=154/154 co_init=0 find_win=0x0 active_hwnd=0x56c9b6a01c`**
  - `[RHI] init rc=0 buf_rc=0 bc7_rc=0 tex_bytes=65536 gpu_used=66048`
  - **`[RHI-DRAW] frames_presented=142 draw_ok_frames=142 draw_fail_frames=0 ready=1`**
  - `[RHI] shutdown frames=142`
- **What it confirms**: Every single one of the `154` `fo4_*` Win32/CRT/middleware/RHI IAT trampolines in `fo4_boot_slice.dll` binds cleanly and executes live on physical Tegra X1 hardware alongside real Fallout 4 Maxwell `.dksh` shader rendering and clean exit.

---

## `2026-12-30` — Part 42 (`p042-full-link-58k`): Full-Game Undefs Collapsed **`264,206 -> 58,115` (`-78.0%`!)**

- **Integrated `build/link/data_aliases.rsp` into `tools/dry_run_full_link.py`**:
  - `570,409` deduplicated `/alternatename:` rules (`385,017` base + `890` overrides + `185,385` canonical data aliases + `6` builtin aliases).
- **Verified `lld-link-18 /demangle:no` With `60,236` Canonical `DAT_<va>` Definitions (`build/tmp_p042_proof.sh`)**:
  - **`WITH_DAT_BRIDGE_UNDEF_TOTAL = 58,115`** (down from `264,206` in `p030` = **`-206,091` / `-78.0%`**!):
    - `mangled_cpp`: **`55,833`** (down from `252,174`)
    - `f4_code_FUN`: **`1,337`**
    - `dllimport_imp`: **`620`**
    - `other_c_win32_crt`: **`171`**
    - `fo4_runtime_refs`: **`154`**
    - `pe_data_DAT`: **`0`**!
- **Switch Deploy (`p039` `fo4-nx.nro`, `684,088` B)**: uploaded & SHA-256 matched (`7a48282f0c20229203a3e55b33a1087f2c1d73e3a85eb1686f3f0865bfda19fa`); awaiting user run to confirm `bound=154/154`.
- **Next Step (`p043`)**: Build the real Switch-side `DAT_<va>` bridge (`fo4_pe_loader` mapping the `60,176` live PE data addresses), and start shrinking the remaining **`55,833`** non-data mangled C++ + **`1,337`** `FUN_*` (most live in the `2,034` uncompiled units)!

---

## `2026-12-30` — Part 41 (`p041-verify-60k-dat-live`): **`60,176 / 60,236` (`99.90%`)** Whole-Game `DAT_<va>` Verified Live on `Fallout4.exe`

- **Tool & Test (`tools/gen_all_dat_verify.py`, `platform/pe_loader/test_all_dat_bridge.c`)**:
  - Aggregates every canonical `DAT_<va>` across both plain `pe_data_DAT` (`9,711`) and all `185,385` collapsed mangled data refs (`build/link/data_aliases.rsp`) -> **`60,236` unique VAs** (`build/generated/fo4_all_dat_bridge.c`, gitignored).
  - Live host check against real `Fallout4.exe` (`1.10.163.0`, `-Wall -Wextra -Werror`):
    - **`ALL_DAT_VERIFY: ok=60176 missing=60 total=60236 (99.90%)`**.
  - Switch `devkitA64` (`-D__SWITCH__ -Wall -Wextra -Werror`): **`ARM64_ALL_DAT_BRIDGE_CC=OK`**.
- **Next Step (`p042`)**: Use `tools/build_boot_pe.py` + `data_aliases.rsp` to confirm canonical data-bridge collapse on the boot slice, AND verify `bound=154/154` on Switch when convenient (`fo4-nx.nro` `684,088` B)!

---

## `2026-12-30` — Part 40 (`p040-data-aliases-185k`): Collapsed `185,385` Mangled Data Refs onto Canonical `DAT_<va>` (`2.8 s`)

- **Tool (`tools/gen_data_aliases.py` -> gitignored `build/link/data_aliases.rsp`, `build/link/data_aliases_stats.json`)**:
  - Scans `vendor/f4_decomp/build/units/*.json` (`symbols` map is `sym -> "0x..."`, excluding `functions[]` VAs).
  - Emits **`185,385`** `/alternatename:?...=DAT_<9-hex-va>` rules in **`2.8 s`**.
  - **Result**:
    - `mangled_undef_total`: `241,218`
    - `data_aliases_generated`: **`185,385`** (`76.9%` of all remaining mangled undefs!)
    - `unique_mangled_data_vas`: **`56,012`** (`total_with_plain = 60,236`)
    - **`unmapped_mangled_remaining`**: **`55,833`** (the real remaining non-data C++ code/template/failed-unit gap across the entire game!).
- **Next Step (`p041`)**: Verify how many of the `60,236` canonical `DAT_<va>` addresses map cleanly into live `Fallout4.exe` via `fo4_pe_loader` (expect `~99.9%`!), and generate a clean `data_aliases` integration for `tools/build_boot_pe.py` + `tools/dry_run_full_link.py`!

---

## `2026-12-30` — Part 39 (`p039-full-154-iat-binder`): All `154 / 154` Live `fo4_*` IAT Slots Linked & Auto-Bound

- **Generated Binder (`platform/pe_loader/fo4_boot_iat.h`, `tools/gen_boot_iat_header.py` -> gitignored `build/generated/fo4_boot_iat_bind.c`)**:
  - Replaced the manual 3-slot bind in `platform/switch_app/main.c` with `fo4_boot_iat_bind_all(&boot_img)`, binding **all `154 / 154` live `fo4_*` runtime functions** (`fo4_win32_core`, `io`, `extra`, `fs_sync`, `input_time`, `crt_bridge`, `crt_abi`, `rhi`).
- **Build Proof (`exit 0`, `-Wall -Wextra -Werror`)**:
  - `build/switch_app/fo4-nx.elf`: `2026-12-30 04:32`, `4,576,528` B.
  - `build/switch_app/fo4-nx.nro`: `2026-12-30 04:32`, **`684,088` B**, **`SHA256=7A48282F0C20229203A3E55B33A1087F2C1D73E3A85EB1686F3F0865BFDA19FA`**.
  - Notice: **zero** unresolved `fo4_*` symbols across the entire 154-slot table on Switch `devkitA64`!
- **Next Step (`p040`)**: Deploy `fo4-nx.nro` (`684,088` B) to confirm `bound=154/154` on Switch, then start extending `tools/gen_link_aliases.py` to cover data-ref aliases (the dominant remaining block in the `253,214` full-link audit)!

---

## `2026-12-30` — Part 38b (`p038b-hw-verified`): First Live AArch64 MSVC PE32+ Round-Trip Call + `2,647` Shader Frames Confirmed on Switch!

- **Real Hardware `bringup.log` (`fo4-nx.nro` `639,032` B + `fo4_boot_slice.dll` `108,032` B + `fo4_shaders.pack` `12.27 MiB`, all SHA-256 matched)**:
  - `[fo4-nx p021] qpf=19200000 ram_mb=3285 cores=4 tls_ok=1 crt_ok=1`
  - `[PE] OK path=sdmc:/Fallout 4 GOTY/Fallout4.exe mapped=59.13 MiB dir64=260313 data_rebased=88899 code_patched=171414 unresolved=0`
  - `[DAT] ok=9701 missing=10 total=9711`
  - **`[PE-EXEC] OK dir64=165 text_rel=8 bound=3 co_init=0 find_win=0x0 active_hwnd=0x6aba37d01c`**
  - `[RHI] init rc=0 buf_rc=0 bc7_rc=0 tex_bytes=65536 gpu_used=66048`
  - `[RHI-DRAW] pack_rc=0 count=3893 vs{idx=3642,row=3608,off=12315968,stage=0,sz=512,rc=0} ps{idx=3647,row=3613,off=12324164,stage=1,sz=512,rc=0} vbuf_rc=0 tex_rc=0 tex_bytes=4096 upload_rc=0 imgdesc_rc=0 sampdesc_rc=0 ready=1`
  - `[RHI-DRAW] frame bind_desc_rc=0 tex_slot_rc=0 attrib_rc=0 vbuf_bind_rc=0 draw_rc=0`
  - **`[RHI-DRAW] frames_presented=2647 draw_ok_frames=2647 draw_fail_frames=0 ready=1`**
  - `[RHI] shutdown frames=2647`
- **Architecture Fully Proven End-to-End on Physical Tegra X1 Hardware**:
  - `NRO -> libnx jitCreate() W^X RX -> MSVC ARM64 PE32+ .text -> distance-independent DIR64 IAT trampoline -> Switch C runtime -> clean return`.
  - `Fallout4 - Shaders.ba2 -> DXBC -> vkd3d-compiler -> spirv-cross -> uam -> F4SH pack -> deko3d -> 2,647 consecutive error-free frames on hardware`.
- **Next Step (`p039`)**: Bind all `154 / 154` live IAT slots in `fo4-nx.nro`, fix `gen_link_aliases.py` to cover data-ref aliases for the full `25,015`-object graph, and prepare the real `WinMain` (`FUN_140d35930`) entry!

---

## `2026-12-30` — Part 38 (`p038-live-pe-roundtrip`): Distance-Independent `DIR64` IAT Trampolines & Live Round-Trip Test

- **Critical Fix Before Hardware Jump (`tools/build_boot_pe.py`, `platform/pe_loader/fo4_pe_exec.c`)**:
  - Replaced ±4 GB-limited `adrp/ldr/br x16` with distance-independent `ldr x16, 1f; ldr x16, [x16]; br x16; .quad __fo4_iat_*` (`relocs=[ABSOLUTE=1, DIR64=165]`, `11 + 154 = 165` exact!).
  - Updated `fo4_pe_exec_make_executable()` to patch `.text`-local `DIR64` literal-pool slots directly inside `jit_rw_base` before `jitTransitionToExecutable()`.
- **Live Round-Trip Hook (`platform/switch_app/main.c`)**:
  - Loads `sdmc:/switch/fo4-nx/fo4_boot_slice.dll`, calls `fo4_pe_exec_make_executable()`, binds `fo4_co_initialize`, `fo4_find_window`, `fo4_get_active_window`, executes all 3 inside PE32+ `.text`, and logs `[PE-EXEC] OK dir64=... bound=3 co_init=0 find_win=0x0 active_hwnd=0x...`.
- **Build Proof (`exit 0`, `-Wall -Wextra -Werror`)**:
  - `build/switch_app/fo4-nx.nro`: `2026-12-30 04:27`, **`639,032` B**, **`SHA256=1D4C46E3415E8E460CCD521CF57B7616D7CB9253B84CF1934CAC574375FEDF14`**.
  - `build/p032/fo4_boot_slice.dll`: **`108,032` B**, `undef=0`, `relocs=[ABSOLUTE=1, DIR64=165]`.
  - *Hardware deploy skipped*: Switch asleep (`discover.py` returned `not found`).
- **Next Step (`p038b`)**: Wake Switch, deploy `fo4-nx.nro` + `fo4_boot_slice.dll`, run via Title Override, verify `[PE-EXEC] OK ... co_init=0` in `bringup.log`!

---

## `2026-12-30` — Part 37 (`p037-iat-resolver`): Exact `154`-Slot IAT RVA Map & `WinMain` Entry (`0x16a0`)

- **Updated `tools/build_boot_pe.py`**:
  - Passes `/map:build/p032/fo4_boot_slice.map` to `lld-link-18` and exports exact RVAs into gitignored `build/p032/fo4_boot_iat.json`:
    - **`WinMain` (`?FUN_140d35930@f4m_140d35930@@YAHPEAX00@Z`)**: **`0x16A0`**
    - `CoInitialize`: **`0x4700`** (`fo4_co_initialize` IAT slot: `0xA090`)
    - `FindWindowA`: **`0x4720`**
    - `GetActiveWindow`: **`0x4730`**
    - **`154 / 154` `__fo4_iat_*` slots** exported cleanly.
- **Generator (`tools/gen_boot_iat_header.py`)**:
  - Emits gitignored `build/generated/fo4_boot_iat_bind.h` (`FO4_BOOT_WINMAIN_RVA`, `FO4_BOOT_IAT_SLOT_COUNT=154`, `fo4_boot_iat_slots[]`) ready for Switch `.nro` runtime binding.
- **Next Step (`p038`)**: Bind the live `fo4_co_initialize`/`fo4_find_window`/`fo4_get_active_window` slots inside `platform/switch_app/main.c`, deploy `fo4_boot_slice.dll` + `fo4-nx.nro` to Switch, and execute the **first live AArch64 round-trip call** (`fo4-nx.nro` -> `fo4_boot_slice.dll` `.text` -> IAT trampoline -> Switch C runtime -> return)!

---

## `2026-12-30` — Part 36 (`p036-boot-pe-iat-trampolines`): All 4 COFF Shims + `154` Real `fo4_*` IAT Trampolines

- **Updated `tools/build_boot_pe.py` -> `docs/BOOT_PE_PROTOTYPE.md`**:
  - Compiles and links all 4 real COFF shims (`fo4_win32_coff_shim.c`, `fo4_disabled_middleware.c`, `fo4_crt_abi.c`, `fo4_dx11_shim.c`) alongside the 6 boot-chain objects.
  - Emits real 3-instruction AArch64 tail-call IAT trampolines (`adrp x16, "__fo4_iat_<sym>"` / `ldr x16, [x16, :lo12:...]` / `br x16`) backed by `.quad 0` slots in `.data` for all **`154`** `fo4_*` runtime imports.
  - **`code_traps` dropped `576 -> 453` (`-123`!)**, `data_placeholders = 276`.
  - `lld-link-18`: **`exit 0`, `undef = 0`**, `build/p032/fo4_boot_slice.dll` = **`105,472` B** (`relocs=[ABSOLUTE=1, DIR64=11]`).
- **Verified with `test_pe_exec`**: **`PE_EXEC_VERIFY: OK size=126976 text_rva=0x1000 text_sz=29032 rx=1 secs=5 dir64=11 pad=1`**.
- **Next Step (`p037`)**: Export the `__fo4_iat_*` table RVA list (`build/p032/fo4_boot_iat.json` / C header) so `fo4_pe_exec` inside `fo4-nx.nro` fills every one of the `154` IAT slots with live Switch function pointers at load time!

---

## `2026-12-30` — Part 35 (`p035-dual-base-reloc`): Dual-Base `DIR64` Rebasing & Linked into `fo4-nx.nro`

- **Updated `platform/pe_loader/fo4_pe_exec.{h,c}`**:
  - Extracted `apply_dir64_pass()` supporting separate `new_data_base` and `new_text_base`.
  - On Switch `fo4_pe_exec_make_executable()`, after `jitCreate()` maps `.text` at `jit_rx_base`, re-patches `.text`-pointing `DIR64` slots to `jit_rx_base + (tgt_rva - text_rva)` and tracks `relocs_text_rebased`.
- **Integrated into `platform/switch_app/build_nro.sh`** (`-Wall -Wextra -Werror`, `exit 0`):
  - Host `test_pe_exec`: **`PE_EXEC_VERIFY: OK size=118784 text_rva=0x1000 text_sz=25480 rx=1 secs=5 dir64=8 pad=0`**.
  - `build/switch_app/fo4-nx.elf`: `4,515,496` B (`2026-12-30 04:22`).
  - `build/switch_app/fo4-nx.nro`: **`630,840` B**, **`SHA256=CBF6754220B6710D9F4422425D203BA85F5D42736434DE84F3D668951D3E9FF2`**.
- **Next Step (`p036`)**: Start replacing `boot_stubs.s` trap stubs in `tools/build_boot_pe.py` with real `fo4_win32_*` / `fo4_crt_abi` / `fo4_dx11_shim` / `fo4_dat_bridge` bindings so the first live `WinMain` call runs real platform code!

---

## `2026-12-30` — Part 34 (`p034-pe-exec-jit-rx`): W^X `libnx` `jitCreate` RX Execution Path for `fo4_boot_slice.dll`

- **Updated `platform/pe_loader/fo4_pe_exec.{h,c}` & `test_pe_exec.c`**:
  - Tracks `.text` `text_rva` / `text_size` from section table.
  - Added `fo4_pe_exec_make_executable()`:
    - Switch (`__SWITCH__`): `jitCreate` -> `jitTransitionToWritable` -> copy `.text` -> `jitTransitionToExecutable` -> `armDCacheFlush` + `armICacheInvalidate`; `fo4_pe_exec_rva()` returns `jit_rx_base + offset` for `.text` RVAs.
    - POSIX host: `mprotect(base + text_rva, aligned_sz, PROT_READ | PROT_EXEC)` (strict W^X).
  - Verified `-Wall -Wextra -Werror`:
    - Host: **`PE_EXEC_VERIFY: OK base=0x774382d57000 pref=0x180000000 size=118784 text_rva=0x1000 text_sz=25480 rx=1 secs=5 dir64=8 pad=0`**.
    - Switch `devkitA64`: **`ARM64_SWITCH_PE_EXEC_CC=OK`**.
- **Important Note for Live Execution (`p035`)**: On Switch `jitCreate` maps `.text` at a separate virtual address (`jit_rx_base`) from `.data` (`base`). Before calling real `WinMain` (`FUN_140d35930`) on Switch, update `DIR64` relocation patching to rebase targets inside `.text` by `jit_rx_base - preferred_base` and targets outside `.text` by `base - preferred_base` (and remember ADRP/BL range across `jit_rx_base` vs `base`!).
- **Next Step (`p035`)**: Add dual-base `DIR64` rebasing (`.text` -> `jit_rx_base`, data -> `base`) + `fo4_boot_slice.dll` load/reloc test inside `fo4-nx.nro` on Switch, then start replacing `boot_stubs.s` traps with real `fo4_win32_*` / `fo4_crt_abi` / `fo4_dx11_shim` / `fo4_dat_bridge`.

---

## `2026-12-30` — Part 33 (`p033-pe-exec-loader`): AArch64 PE32+ Image Mapper & `DIR64` Relocator

- **Module (`platform/pe_loader/fo4_pe_exec.{h,c}`, `test_pe_exec.c`)**:
  - Validates `MZ`/`PE\0\0`, `machine=0xAA64` (ARM64), `magic=0x020B` (PE32+), maps all sections into contiguous page-aligned memory (`mmap` on POSIX host, `memalign` + `armDCacheFlush` + `armICacheInvalidate` on Switch), applies `IMAGE_REL_BASED_DIR64` (`type=10`) relocations, rejects unsupported reloc types cleanly.
  - Host (`clang -std=c11 -O2 -Wall -Wextra -Werror`): **`PE_EXEC_VERIFY: OK base=0x7d6ce7ebd000 pref=0x180000000 size=118784 secs=5 dir64=8 pad=0`**.
  - Switch (`devkitA64` `-D__SWITCH__ -I/opt/devkitpro/libnx/include -Wall -Wextra -Werror`): **`ARM64_SWITCH_PE_EXEC_CC=OK`**.
- **Next Step (`p034`)**: Wire `fo4_pe_exec_load()` + `jitCreate`/RX execution of `.text` on Switch to branch into real `WinMain` (`FUN_140d35930`) inside `fo4_boot_slice.dll`, and begin replacing the first runtime traps (`boot_stubs.s`) with real `fo4_win32_*` / `fo4_crt_abi` / `fo4_dx11_shim` / `fo4_dat_bridge` implementations.

---

## `2026-12-30` — Part 31b (`p031b-hw-verified`): First Real Fallout 4 VS/PS Maxwell `.dksh` Draw Confirmed on Switch Hardware!

- **Deployed & SHA-256 Verified**:
  - `/switch/fo4-nx/fo4-nx.nro`: **`630,840` B**, `d2af96e4a0dc8b953ad4c7a092f5f01fdd83e61104aaf8586b8b9f474b0537f8` (exact match).
  - `/switch/fo4-nx/fo4_shaders.pack`: **`12,865,280` B**, `e6cc893b3a6e035c14b3a3e9fc3c632a931c1c12102b719dda8670de907d0515` (exact match).
- **Live Hardware Visual Proof (`build/p031_hw_screen.jpg`, `71,666` B, gitignored)**:
  - Deep green clear (`Fallout4.exe` PE load + `260,313/260,313` `DIR64` relocs verified).
  - Centered crisp NDC quad (`±0.8`) with white border and **blue / yellow / red / green quadrants** smoothly bilinearly filtered from the `32x32` RGBA8 texture uploaded via `deko3d` 2D engine.
  - **Rendered on real Tegra X1 Maxwell GPU using REAL translated Fallout 4 shaders (`VS idx 3642` + `PS idx 3647` from `fo4_shaders.pack`)** — zero visual artifacts!
  - *(Note: `bringup.log` was not readable while the handle was open; fetch after pressing `+` if needed.)*
- **What This Proves End-to-End**: `Fallout4 - Shaders.ba2` -> `DXBC` -> `vkd3d-compiler` -> `spirv-cross` -> `uam` -> `F4SH` pack -> `deko3d` descriptor sets -> **REAL pixels on Nintendo Switch hardware!**

---

## `2026-12-30` — Part 32b (`p032b-boot-pe-linked`): First 0-Undef AArch64 PE32+ Boot-Chain Image (`DIR64=8`)

- **Tool (`tools/build_boot_pe.py` -> `docs/BOOT_PE_PROTOTYPE.md`, gitignored `build/p032/fo4_boot_slice.dll`)**:
  - Links all 6 real boot-chain COFF objects (`WinMain`, `GameInit`+`MainLoop`, `Main::Shutdown`, `Main_InitRenderer`, `Main_InitGameData`, `Main_InitStartCell`) + `fo4_win32_coff_shim.obj` + `385,018` deduplicated aliases (`890` overrides) + generated ARM64 assembly placeholders (`576` `brk #0xF04` code traps + `280` 256-byte zeroed `.data` placeholders; link-proof ONLY).
  - First run caught a real ARM64 alignment issue (`3x` `misaligned ldr/str offset` in `lld-link-18`); adding `.p2align 4` before every code/data symbol resolved it cleanly.
  - **Result**: `lld-link-18 /machine:arm64` **`exit 0`, `undef=0`**, **`101,376` B** PE32+ (`machine=0xaa64`, `magic=0x20b`, `ImageBase=0x180000000`, `SizeOfImage=118,784` B):
    - `.text` `25,480` B, `.rdata` `968` B, `.data` `72,980` B, `.pdata` `624` B, `.reloc` `32` B (**`DIR64=8` only — zero unsupported ARM64 reloc types!**).
- **Next Step (`p033`)**: Verify `p031` quad draw on Switch hardware once the console wakes up, and build the minimal AArch64 PE32+ code-section mapper (`fo4_pe_loader` + `jitCreate`/I-cache flush plan) to execute real `WinMain` (`FUN_140d35930`) from Switch ELF NRO!

---

## `2026-12-30` — Part 32a (`p032a-alias-overrides`): Reproducible Alias Override Generator (`-10,992` Undefs)

- **Generator (`tools/gen_alias_overrides.py`)**:
  - Zero hardcoded drift lists: reads `vendor/f4_decomp/build/units/*.json`, `build/link/aliases_all.rsp`, `build/full_link_undefs.json`, and runs `llvm-nm-18 --defined-only` on cached `.obj` files (`662` unique `.obj` scanned in `17.5 s`).
  - Outputs gitignored `build/link/aliases_overrides.rsp`: `1` static rule (`atexit=?atexit@@YAHP6AXXZ@Z`) + **`889`** unambiguous same-stem RHS overrides (`855` `mangled_cpp` + `34` `plainFUN`).
- **Dry-Run Integration (`tools/dry_run_full_link.py` -> `docs/FULL_LINK_AUDIT.md`)**:
  - Overrides **replace** existing LHS rules in place (never append duplicate LHS) and add `atexit`.
  - **`25,015` objects, `385,024` aliases, `8.5 s` (`lld-link-18 /demangle:no`)**:
    - `unique_undefined`: **`264,206 -> 253,214` (`-10,992` exact!)**
    - `mangled_cpp`: `252,174 -> 241,218` (`-10,956`)
    - `f4_code_FUN`: `1,372 -> 1,337` (`-35`)
    - `crt_newlib`: `106 -> 105` (`-1`)
    - `unique_duplicates`: `165` (unchanged); `plain_actionable_remaining`: `11` (MSVC CRT only, `rhi_dx11_pending = 0`).
- **Next Step (`p032b`)**: Finish the 6-unit `WinMain` boot-chain PE32+ link prototype in `build/p032/` (stub/data placeholders for the 679 mangled boot undefs -> 0-undef PE32+ ARM64 image + host relocation check), while `p031b` HW verification waits for the Switch to wake up.

---

---

## `2026-12-30` — Part 31 (`p031-rhi-descriptors`): Image/Sampler Descriptor Sets, D3D11/DXGI Entry Shim, Real F4SH VS/PS Draw (local + build verified; HW pending)

- **RHI (`platform/rhi_deko3d/fo4_rhi.{h,c}`)**:
  - 4 KB descriptor `DkMemBlock`: 8 x 32 B `DkImageDescriptor` @0, 8 x 32 B `DkSamplerDescriptor` @256-aligned; `_Static_assert` sizes 32/32.
  - `fo4_rhi_create_texture_2d_ex` + `FO4_RHI_TEX_USAGE_SAMPLED` (maps to `DkImageFlags_Usage2DEngine`) / `RENDER` / `LOAD_STORE`; `fo4_rhi_upload_texture_rgba8` (GPU-pool staging buffer -> `dkCmdBufCopyBufferToImage` -> barrier, standalone or inside an open frame); `fo4_rhi_image_descriptor_initialize`, `fo4_rhi_sampler_desc_defaults`, `fo4_rhi_sampler_descriptor_initialize`, `fo4_rhi_bind_descriptor_sets` (`dkCmdBufPushData` + `DkInvalidateFlags_Descriptors` + `dkCmdBufBindImageDescriptorSet`/`SamplerDescriptorSet`), `fo4_rhi_bind_texture_slot` (`dkMakeTextureHandle`), `fo4_rhi_bind_image_slot`, `fo4_rhi_bind_vertex_attribs` (float32 1..4 components, per-buffer stride), `fo4_rhi_draw_shader_pair`.
  - `fo4_rhi_begin_frame` sets default viewport/scissor + rasterizer (cull none) / color state / color write / depth-stencil (depth test+write off).
- **D3D11/DXGI entry shim (`platform/rhi_deko3d/fo4_dx11_shim.{h,c}`, new)**:
  - Plain-C `D3D11CreateDeviceAndSwapChain` reads Width/Height from `DXGI_SWAP_CHAIN_DESC`, lazily calls `fo4_rhi_init` (64 MiB GPU pool, 4 MiB cmd mem), returns COM-like device/context/swapchain stubs and feature level `0xB000`.
  - `CreateDXGIFactory` returns a COM-like factory stub (IUnknown slots real, 125 stub slots return `E_NOTIMPL`). Helpers: `fo4_dx11_shim_get_rhi`, `fo4_dx11_shim_get_swap_size`, `fo4_dx11_shim_shutdown`.
  - No `<string.h>` (local copy/zero helpers) so it compiles as the 4th AArch64 COFF shim: dry-run now **25,015 objs, 264,206 undef, `rhi_dx11_pending = 0`, `fo4_runtime_refs = 154`, plain actionable remaining = 11 (MSVC CRT only)**.
- **Switch bring-up (`platform/switch_app/main.c`, `build_nro.sh`)**:
  - Loads `sdmc:/switch/fo4-nx/fo4_shaders.pack`; real VS index 3642 (row 3608, fxp offset `0xBBED40`, 512 B) + PS index 3647 (row 3613, offset `0xBC0D44`, 512 B); 6-vertex NDC quad (±0.8), stride 24 B (vec4 @0, vec2 @16); 32x32 RGBA8 texture (white border + red/green/blue/yellow quadrants) uploaded; image slot 0 + linear/clamp sampler slot 0; per-frame binding + `fo4_rhi_draw_shader_pair`; logs `[RHI-DRAW] ...`.
  - Without the pack the app logs `pack_rc=-2 count=0 ... ready=0` and keeps presenting clear-only frames; PE/DAT/BC7 logs and `+` exit unchanged.
  - `build_nro.sh` SRCS adds `fo4_shader_pack.c`, `fo4_dx11_shim.c` (plus p030 `fo4_win32_extra.c`, `fo4_crt_abi.c`).
- **Local verification**: host `test_rhi_descriptors.c` PASS (`RHI_CORE_TEST_OK`, `PAIR_OK count=3893 vs{idx=3642,row=3608,off=12315968,sz=512} ps{idx=3647,row=3613,off=12324164,sz=512}`, `DX11_SHIM_TEST_OK`); p030 host tests all PASS; devkitA64 `-Wall -Wextra -Werror` sweep (11 files) clean; `build_nro.sh` exit 0 -> `fo4-nx.nro` **630,840 B**, **`SHA256=D2AF96E4A0DC8B953AD4C7A092F5F01FDD83E61104AAF8586B8B9F474B0537F8`**. SD pack `fo4_shaders.pack` = 12,865,280 B, `SHA256=E6CC893B3A6E035C14B3A3E9FC3C632A931C1C12102B719DDA8670DE907D0515` (must be copied manually to `sdmc:/switch/fo4-nx/fo4_shaders.pack`).
- **Hardware verification pending**: console TCP 4150 accepted but HTTP returned empty replies; `discover.py --json` reported not found (likely asleep). Planned proof: `[RHI-DRAW] pack_rc=0 ... ready=1`, `frame ... draw_rc=0`, `frames_presented=N draw_ok_frames=N draw_fail_frames=0 ready=1`, `[RHI] shutdown frames=N`, plus screenshot of the 4-color quad.
- **Next step (`p031b`)**: wake console; deploy NRO (+ pack if hash differs) via `discover.py --json` + REST `curl.exe -T`; launch via Title Override (`POST /process/launch_nro`); read `sdmc:/switch/fo4-nx/bringup.log`; capture screenshot; record results here/HANDOFF.

---

## `2026-12-30` — Part 30 (`p030-win32-crt-batch`): Honest Link Audit (`/demangle:no`), Win32 FS/Sync/Time Batch, MSVC CRT ABI Shim

- **Audit correction (`tools/dry_run_full_link.py`)**: `lld-link-18` demangles MSVC symbols by default; the old `undefined symbol:\s*(\S+)` regex captured only the first word (`bool`/`void`/`class`/`int`...), collapsing 252,174 distinct mangled C++ symbols into 19 tokens and making the "cpp_mangled = 0" claim in Parts 15/29 FALSE. The script now links with `/demangle:no`, parses full names, compiles/links 3 COFF shims (Win32, disabled middleware, MSVC CRT ABI), records duplicates, and classifies every bucket. **Dead end: never parse demangled lld-link output.**
- **Real full-game link surface (25,014 objs = 25,011 game + 3 shims, 385,023 aliases, 9.4 s)** — `docs/FULL_LINK_AUDIT.md`:
  - **264,206 unique undefined symbols**: `mangled_cpp` 252,174; `pe_data_DAT` 9,711; `f4_code_FUN` 1,372; `dllimport_imp` 623; `fo4_runtime_refs` 152; `crt_newlib` 106; `third_party_static` 42; `game_or_optional_mw` 13; `msvc_crt_remaining` 11; `rhi_dx11_pending` 2; **plain actionable remaining = 13** (11 CRT + 2 RHI).
  - **165 unique duplicate symbols** are inherent duplicate definitions among compiled game units (Scaleform/hk/png/pcre inline+COMDAT copies), tolerated via `/force:multiple`; none are shim collisions.
  - Mangled-undef recon (teammate `mangled-recon`): 220,204 of the 252,174 mangled undefs exist as keys in `vendor/f4_decomp/build/units/*.json` `symbols` maps (35 as `functions[].symbol`), 31,965 neither — they are template/inline copies whose aliases were never generated.
- **Win32 batch (`platform/win32_compat/`)**
  - `fo4_win32_abi.h`: exact MSVC ARM64 layouts with compile-time `sizeof` asserts: FILETIME 8, SYSTEMTIME 16, WIN32_FIND_DATA A 320 / W 592, BY_HANDLE_FILE_INFORMATION 52, FILE_BASIC_INFO 40, FILE_STANDARD_INFO 24, TIME_ZONE_INFORMATION 172, `__timeb64` 16, `_stat64` 56 (field names `atime`/`mtime`/`ctime` to dodge `<sys/stat.h>` macros).
  - `fo4_win32_fs_sync.{h,c}`: `FindFirstFileA/W`, `FindNextFileA/W`, `FindClose` (case-insensitive `*`/`?` over `opendir`/`readdir`), `GetFileAttributesW`, `SetFileAttributesA`, `CreateFileW` (UTF-16 to UTF-8), `GetFileInformationByHandle(Ex)`, `GetCurrentDirectoryW`, `GetModuleFileNameA/W` + `fo4_set_module_file_name_a` (Switch default `sdmc:/Fallout 4 GOTY/Fallout4.exe`), `GetDriveTypeA` (`sdmc` removable, `nand`/`sata` fixed), `GetLogicalDriveStringsA` (`sdmc:\0nand:\0`, returns 14), `GetUserNameA`, UTF-8/UTF-16 conversion, all FILETIME/SYSTEMTIME/TIME_ZONE_INFORMATION conversions.
  - `fo4_win32_io.{h,c}`: `fo4_file_fileno`, named mutex (`CreateMutexA`/`ReleaseMutex`, owner-recursive), named semaphore (`CreateSemaphoreA/W`/`ReleaseSemaphore`), `WaitForSingleObjectEx`, `ExitThread`, `GetExitCodeThread`, `SetThreadPriority`, `ResumeThread`, `TerminateThread` (cooperative: sets done/exit code; self calls `pthread_exit`).
  - `fo4_win32_extra.{h,c}`: `DebugBreak`, `FormatMessageA`, `lstrlenW`, `LoadLibraryA/W`, `GetProcAddress`, `FreeLibrary`, `GetDC`, `GetDeviceCaps`, `GetAsyncKeyState`, `CoCreateInstance`, `CoSetProxyBlanket`; `_Init_thread_epoch` moved to `fo4_crt_abi.c`.
  - `fo4_disabled_middleware.c`: `WSAStartup`/`WSACleanup` (v2.2, networking disabled), `X3DAudioInitialize`/`X3DAudioCalculate` (silent zero tokens), `HidD_GetPreparsedData`/`FreePreparsedData`/`GetFeature`, `HidP_GetCaps`, `nvtxRangePushA`/`nvtxRangePop`.
- **MSVC CRT ABI shim (`platform/crt_compat/fo4_crt_abi.c`, compiled COFF + devkitA64 + host)**:
  - `_Init_thread_epoch`, `_tls_index`, `_stricmp`, `_strnicmp`, `_strdup`, `memcpy_s`/`memmove_s`/`strcpy_s`/`strncpy_s`/`strcat_s`, `strerror_s`, `strtok_s`, `_vsnprintf_s`/`_snprintf_s`/`vsprintf_s`, `_time64`/`_ftime64`/`_gmtime64`/`_Xtime_get_ticks`, `_strtoui64`, `_wcsicoll`/`_wcsnicmp`/`_wstat64`/`_access`/`_calloc_crt`/`_configthreadlocale`/`_errno`/`_lock`/`_unlock`/`_finite`/`_isnan`/`_wassert`/`_purecall`/`_CxxThrowException`.
  - Switch ELF: real `_Interlocked{Increment,Decrement,Exchange,ExchangeAdd,CompareExchange}` (`int32_t`, `__atomic_*`) + `_mm_prefetch`. COFF target (clang forbids defining builtins): `fo4_interlocked_*` + `fo4_mm_prefetch` with 6 `/alternatename` rules in `dry_run_full_link.py`.
  - `fo4_crt_bridge.{h,c}` gained the helpers (`fo4_strtoui64`, `fo4_wcsicoll`, `fo4_wstat64`, 64 recursive pthread `_lock` slots, etc.).
- **Verification**: new `test_win32_fs_sync.c` PASS (`drives=14`, `module=sdmc:/Fallout 4 GOTY/Fallout4.exe`, `user=root`), new `test_crt_abi.c` PASS (`tm_year=70`), existing `test_win32_core`/`io`/`extra`/`input_time` PASS. Host sweep (7 .c), COFF shim/middleware/crt_abi and devkitA64 sweep (9 files) all `-Wall -Wextra -Werror` clean.
- **Boot-chain tools fixed (`tools/check_boot_link.py`, `tools/verify_boot_shim_link.py`)**: `/demangle:no` + full-name parse. 6-unit boot chain with aliases = **746 unique undef** (679 `mangled_cpp`, 24 `DAT_*`, 20 `FUN_*`, 14 win32/CRT, 6 `__imp_*`, 3 `_*`); with Win32 COFF shim = **856** (679 mangled, 122 `fo4_*` runtime refs, **`win32_boot_remaining = 0`**).
- **Dead ends (do not repeat)**: parsing demangled lld-link output; LP64 `long` (8 B) for `_Interlocked*` (must be `int32_t`); defining `_Interlocked*` on the COFF target (clang builtin error); `st_atime`/`st_mtime`/`st_ctime` field names in `<sys/stat.h>`.
- **Next step (`p031`)**: Integrate/review RHI image+sampler descriptors and the D3D11/DXGI entry shim (`platform/rhi_deko3d/fo4_dx11_shim.{h,c}`), draw a real VS/PS pair from `fo4_shaders.pack` on hardware via `discover.py` + REST, verify `bringup.log`; commit and push. Then `p032`: real WinMain boot binary — must face the 679 boot-chain mangled undefs and the COFF-to-ELF link boundary.

---

## `2026-12-30` — Part 29 (`p029-full-coff-shims`): Full Win32/Input/Middleware COFF Shims (`328 -> 214`)

- **Shims (`platform/win32_compat/`)**:
  - `fo4_disabled_middleware.c` (`3.3 KB`, `-Wall -Wextra -Werror`): cleanly disables `55` optional PC-only DLL imports (`Bink2`, `GFSDK_SSAO`, `SteamAPI`, `WinHttp`, `NvFlex`/`flexExt`).
  - `fo4_win32_coff_shim.c` (`7.7 KB`, `-Wall -Wextra -Werror`): routes all ready `fo4_win32_core`, `fo4_win32_io`, `fo4_win32_extra`, `fo4_input_time` (`XINPUT1_3`, `WINMM`), and boot-chain Win32 imports to `fo4_*`.
- **Full-Game Link Dry-Run (`tools/dry_run_full_link.py`, `25,013` `.obj` + `385,017` aliases, `10.8 s`)**:
  - Real unresolved `other_c_or_win32` dropped **`328 -> 214` (`-114` symbols!)** (`291` raw minus `77` `fo4_*` runtime refs awaiting `libfo4_platform`).
  - `cpp_mangled = 0`, `import_dll = 0`, `pe_data_DAT = 9,711` (`9,701/9,711` live-verified on Switch HW!).
- **Next Step (`p030`)**: Add the remaining high-value Win32 file/sync/info helpers (`FindFirstFileA/Next/Close`, `CreateMutexA`, `CreateSemaphoreA/W`, `GetModuleFileNameA`, `GetLocalTime`, `GetUserNameA`, `GetDriveTypeA`, `GetLogicalDriveStringsA`, `DebugBreak`) into `fo4_win32_extra` + `fo4_win32_coff_shim.c`, driving `real_remaining` well under `150`!

---

---

## `2026-12-30` — Part 28 (`p028-win32-coff-shim`): `10/10` Boot-Chain Win32 Imports Routed via AArch64 COFF Shim

- **Shim (`platform/win32_compat/fo4_win32_coff_shim.c`)**:
  - Compiled with `clang -target aarch64-pc-windows-msvc -std=c11 -O2 -mcpu=cortex-a57 -ffixed-x18 -Wall -Wextra -Werror` -> **`SHIM_COFF_CC=OK` (`1,383` B)**.
  - Routes `CoInitialize`, `CoUninitialize`, `FindWindowA`, `GetActiveWindow`, `SetForegroundWindow`, `SetUnhandledExceptionFilter`, `PeekMessageA`, `TranslateMessage`, `DispatchMessageA`, and `Sleep` to `fo4_*` implementations.
- **Link Verification (`tools/verify_boot_shim_link.py`)**:
  - Linked 6-unit boot chain + `fo4_win32_coff_shim.obj` + `aliases_all.rsp` via `lld-link-18 /machine:arm64`: **`win32_boot_remaining = 0`**, `fo4_runtime_needed = 10`.
- **Next Step (`p029`)**: Build the AArch64 COFF `fo4_disabled_middleware.c` shim (`Bink*`, `GFSDK_*`, `SteamAPI_*`, `WinHttp*`, `nvTools*`, `flex*` — `55` symbols from `p023`) and `fo4_rhi_dx11_shim.c` (`D3D11CreateDeviceAndSwapChain`, `CreateDXGIFactory`), then run a full `lld-link-18` check to drive `other_c_or_win32` down!

---

---

## `2026-12-30` — Part 27 (`p027-boot-chain-link`): 6-Unit Boot-Chain Link & All Win32 Boot Imports Closed

- **Boot-Chain Link Verification (`tools/check_boot_link.py`)**:
  - Linked all 6 real boot-chain `.obj` files (`WinMain`, `GameInit`/`MainLoop`, `Main::Shutdown`, `Main_InitRenderer`, `Main_InitGameData`, `Main_InitStartCell`) with `lld-link-18 /machine:arm64 /errorlimit:0`.
  - Exact remaining surface: `24` `DAT_*` (inside `fo4_pe_loader`), `20` `FUN_*` (inside `25,011` `.obj` cache), `5` CRT (`atexit`, `memcpy`, `strlen`, `strnlen`, etc.), and **`10` Win32 APIs** (`Sleep` already implemented + 9 added below).
- **Implemented (`platform/win32_compat/fo4_win32_extra.{h,c}`)**:
  - `fo4_co_initialize`, `fo4_co_uninitialize`, `fo4_find_window` (returns `NULL` so `GameInit`'s single-instance guard passes), `fo4_get_active_window` (returns valid HWND sentinel), `fo4_set_foreground_window`, `fo4_set_unhandled_exception_filter`, `fo4_peek_message`, `fo4_translate_message`, `fo4_dispatch_message`.
  - Host Clang & Switch `devkitA64` (`-Wall -Wextra -Werror`): **`ALL WIN32 EXTRA CHECKS PASS`**, **`ARM64_SWITCH_EXTRA_CC=OK`**.
- **Next Step (`p028`)**: Wire `win32_compat` + `crt_compat` + `fo4_dat_bridge` into an AArch64 COFF shim object (`clang -target aarch64-pc-windows-msvc`) so we can produce the **first genuinely linked Fallout 4 `WinMain` PE32+ ARM64 binary** (`P2`)!

---

---

## `2026-12-30` — Part 26 (`p026-winmain-chain-compiled`): **100%** of Fallout 4's Real Boot Chain Compiled (MSVC ARM64 ABI)

- **Fixes (`platform/include/`)**:
  - `fo4_nx_compat.h`: added `_time64` declaration.
  - `windows.h`: added `GetActiveWindow`, `FindWindowA`, `SetForegroundWindow`.
  - `excpt.h`: added minimal `EXCEPTION_*` constants header.
- **Full Boot Chain Verified in `/home/vasin/.cache/fo4-nx-obj/` (`25,011` `.obj` total)**:
  - `WinMain` (`FUN_140d35930`): `src_f4staging_f4blk_140d30000_5_o2.cpp.obj` (`8,947` B)
  - **`GameInit` (`FUN_140d360a0`, all 126 calls) + `MainLoop` (`FUN_140d36d50`)**: `src_f4staging_f4blk_140d30000_6_o2.cpp.obj` (**`RC=0`**!)
  - `Main::Shutdown` (`FUN_140d36e50`): `src_f4staging_f4blk_140d30000_6_f4_mbstarray.cpp.obj` (`18,656` B)
  - `Main_InitRenderer` (`FUN_140d42310`): `src_f4staging_f4blk_140d40000_2_o2.cpp.obj` (`15,919` B)
  - `Main_InitGameData` (`FUN_140d3eff0`): `src_f4staging_f4blk_140d30000_e_o2.cpp.obj` (`12,259` B)
  - `Main_InitStartCell` (`FUN_140d3f5c0`): `src_f4staging_f4blk_140d30000_f_o2.cpp.obj` (`9,244` B)
- *Note*: `f4blk_142930000_7_{f5,o2}.cpp` (x64 Windows CRT `__cpuid`/`__readgsqword`/`EXCEPTION_POINTERS`) are intentionally skipped — Switch `main()` invokes `WinMain` directly.
- **Next Step (`p027`)**: Link the `6`-unit boot chain with `lld-link-18 /machine:arm64`, bind `fo4_win32_core`/`io`/`extra` + `fo4_crt_bridge` + `fo4_rhi` (`D3D11CreateDeviceAndSwapChain` / `CreateDXGIFactory`), and advance toward our first real `WinMain` execution (`P2`)!

---

---

## `2026-12-30` — Part 25 (`p025-diamondnx-recon-and-grid`): `diamondnx` (`CC0-1.0`) Boot-Chain Reference & `hbmenu` Grid Fix

- **Reference Repo Cloned (untracked)**: `vendor/diamondnx` (`jose-guilherme93/diamondnx`, commit `5cd6f379b772ff0c95cbdc27f0ab19d88b38dbd8`, `CC0-1.0`).
- **Documented Boot Chain (`docs/BOOT_CHAIN_MAP.md`)**:
  - PE Entry `FUN_142937000` -> `__tmainCRTStartup` `FUN_142937014` (`_initterm_e` / `_initterm`) -> `WinMain` `FUN_140d35930` -> `GameInit` `FUN_140d360a0` (`126` calls) -> `Main_InitRenderer` `FUN_140d42310` -> `Main_InitGameData` `FUN_140d3eff0` -> `Main_InitStartCell` `FUN_140d3f5c0` -> `MainLoop` `FUN_140d36d50` -> `Shutdown` `FUN_140d36e50`.
  - Retained `fo4-nx`'s stronger core: exact MSVC ARM64 ABI (`0` `static_assert` fails) + native `deko3d` + offline `12.27 MiB` `F4SH` pack (`3,893 / 3,932` `.dksh` shaders = `99.01%`).
- **`hbmenu` Grid Fix (`platform/switch_app/build_nro.sh`)**:
  - Renamed output from `fo4_nx_bringup.nro` to **`fo4-nx.nro`** (matches `sdmc:/switch/fo4-nx/` folder name so `hbmenu` lists it on the main screen).
  - Build Proof (`exit 0`, `-Wall -Wextra -Werror`): `fo4-nx.nro` `2026-12-30 02:22`, `573,496` B, `SHA256=C6CBCAB94A5220E1DF53EC8E46260F4C1D419DC886CBE0092431102AA182FA80`.
- **Next Step (`p026`)**: Begin linking real `WinMain` (`FUN_140d35930`) / `GameInit` (`FUN_140d360a0`) slice using our `25,010` MSVC-ABI `.obj` cache + `fo4_pe_loader` + `fo4_win32_*` + `fo4_rhi` (`deko3d`) + `diamondnx`'s `CC0-1.0` `SHGetFolderPathA`/FS/path notes!

---

---

## `2026-12-30` — Part 24 (`p024-hw-log-verified`): Full 8-Module Stack Confirmed on Real Switch Hardware

- **Real Hardware `bringup.log` (`fo4_nx_bringup.nro` `573,496` B + `fo4_shaders.pack` `12.27 MiB` deployed, both SHA-256 matched)**:
  - `[fo4-nx p021] qpf=19200000 ram_mb=3285 cores=4 tls_ok=1 crt_ok=1`
  - `[PE] OK path=sdmc:/Fallout 4 GOTY/Fallout4.exe mapped=59.13 MiB dir64=260313 data_rebased=88899 code_patched=171414 unresolved=0`
  - `[DAT] ok=9701 missing=10 total=9711`
  - `[RHI] init rc=0 buf_rc=0 bc7_rc=0 tex_bytes=65536 gpu_used=66048`
  - `[RHI] shutdown frames=58`
- **Every single line verified on physical Tegra X1 hardware**: immediate SD log flush, `19.2 MHz` timer, `4` cores, `3,285 MiB` pool, `TLS`, `CRT`, `260,313/260,313` `DIR64` relocs, `9,701/9,711` live `DAT_*` pointers, `deko3d` vertex buffer + `256x256` `BC7` texture allocation, `XINPUT1_3` clean exit on `+`.
- **Next Step (`p025`)**: Rename `.nro` output to `sdmc:/switch/fo4-nx/fo4-nx.nro` so `hbmenu` lists it in the main grid, and begin wiring `D3D11CreateDeviceAndSwapChain` + `CreateDXGIFactory` + `fo4_win32_extra` + `fo4_disabled_middleware` to link the real `f4_decomp` `main()` target (`P2` -> `P3` first game frame!).

---
