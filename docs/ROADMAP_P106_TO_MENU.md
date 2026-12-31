# Roadmap `p106 -> p116`: from `DrawTriShape` quad to the original Fallout 4 main menu on Switch

Baseline (`p105`, commit `6b2e6bd`): the compiled game function `BSGraphics::Renderer::DrawTriShape`
(`0x180231550`) is called live from `main.c` through the DX11 shim and draws a textured quad with
`dkCmdBufDrawIndexed` on deko3d. The synthetic p090 menu still owns the fullscreen quad; the game
quad is only an overlay. This roadmap removes the synthetic layer step by step and ends with the
original Fallout 4 code and its original `MainMenu.swf` running on hardware.

Rules for every step:
- `[BUILD PROOF]`: build exit 0, artifact size + SHA-256, L1 audit stays 100%, no new L2 regressions
  outside the declared budget.
- Host tests (`RHI_CORE_TEST_OK`, `PAIR_OK`, `DX11_SHIM_TEST_OK`, `RHI_HOST_TEST_OK`) stay green.
- HW step = upload NRO + `fo4_boot_slice.dll`, Title Override launch, live screenshot and/or
  `bringup.log` evidence, then commit/push + MODLOG/HANDOFF update.

---

## 0. Baseline (done, `p105`)

- `Renderer::DrawTriShape` -> shim `IASetVertexBuffers` / `IASetIndexBuffer` / `DrawIndexed` -> deko3d.
- Fake TEB/TLS (`x18`), fake `RendererData` with fixed `useLayout=1`/`topology=4`/`dirty=0`, empty
  Queue patched into `DAT_14609bf80->unk08`, `WaitBufferUntilReady` overridden to `f4nx_wait_buffer_ready`.
- Proof: `build/p105_game_draw_hw.jpg` (`F:1180 -> F:4618`), L1 100% (9/9), L2 98 `no_definition`.

---

## 1. `p106` — Real `Renderer::Begin` frame open/close

Goal: replace the hand-built fake render state with the real `Renderer::Begin` call and its state
validation path.

Work:
- Call `?Begin@Renderer@BSGraphics@f4m_141d0b420@@QEAAXI@Z` (`0x180230b00`) once per frame from the
  Switch frame loop before the game draw, and identify/export the matching frame-close function
  (`Renderer::FUN_141d0a8f0` `0x180296b40` is the `End`/present-side candidate; verify against
  `Main::DrawWorld_And_UI` / `OnIdle` call sites).
- Resolve `Begin`'s trap callees in `tools/build_boot_pe.py`:
  - `?UpdatePendingBufferStatus@Renderer@BSGraphics@f4m_141d0b420@@QEAAXXZ` (stub `0x18031ccb0`):
    compile/link the defining unit or override to a no-op while shim buffers are CPU-mapped.
  - `?Invalidate@RendererShadowState@BSGraphics@f4m_141d0b420@@QEAAXXZ` (stub `0x180317030`, called
    twice): compile the defining unit or override to a reset of the fake shadow state.
  - `?SetFrameBufferProperties@RenderTargetManager@BSGraphics@f4m_141d0b420@@QEAAXAEBURenderTargetProperties@23@@Z`
    (stub `0x18031b450`): point at the real `RenderTargetManager` unit
    (`f4blk_141d30000_2_o2.cpp`) or a shim stub that keeps the 1280x720 backbuffer.
- Real `DAT_14609bf80` owner: allocate a real-shaped `RendererOwner` (D3DResourceCreator + Queue
  head 0) instead of the 16-byte placeholder; keep the `DAT_1461ddc68` global fallback valid.
- `Begin` already calls real code in the slice: `FrameUpdate@BSD3DResourceCreator` (`0x1802f07c0`),
  `GetForegroundWindow` (`0x1802f1780`), `WindowSizeChanged` (`0x180296e80`), `ResetWindow`
  (`0x18029a190`), `SetPerFrameConstants` (`0x1802851d0`) — confirm each returns cleanly under the
  fake window.
- Expand the fake `RendererData` from the 5 patched fields to the real `RenderState`/`ShadowState`
  layout so `Begin` can write viewport/clear/state fields without corrupting memory.

Proof: `[RHI-GAME] begin ok=1` log line, `[RHI-DRAW]` still increments, `DrawTriShape` still draws
the quad, L1 100%.

Risk: `Begin` writes more `RendererData` fields than the 0x4000 scratch block currently holds —
size it from `Begin`'s disassembly before enabling.

---

## 2. `p107` — Real swapchain / backbuffer / present bridge

Goal: make the game's swapchain calls land on the existing deko3d swapchain instead of being
ignored by `IDXGISwapChain` stubs.

Work:
- Implement shim `IDXGISwapChain::GetBuffer` / `Present` / `ResizeBuffers` so the returned
  backbuffer is the deko3d swapchain image; `ResizeBuffers` maps to a deko3d surface rebuild.
- Resolve `CreateSwapChainRenderTarget@BSGraphics` (stubs `0x1802fcc00`/`0x1802fcc10`) and
  `Renderer::CreateSwapChain` (`0x1802308d0`) so the game can request the RT used by `Begin`.
- Make `WindowSizeChanged` / `ResetWindow` / `GetFullscreenState` / `GetForegroundWindow` /
  `GetActiveWindow` return stable 1280x720 / foreground values so `Begin`'s early-out branches are
  not taken.
- Present path: game `Present`/`End` -> deko3d `dkQueuePresent` (remove the direct call from the
  harness only after the game path presents).

Proof: run 1000+ frames with `Begin`/`End`/present all driven by game code; no
`dkQueueAcquireImage` failure; `bringup.log` counters stable.

---

## 3. `p108` — Real device objects: shaders, input layouts, constant buffers (DONE locally)

Status: implemented + built (`fo4-nx (p108-real-dx11-abi-shader-hash)`), HW verification pending
until the Switch is online. `ID3D11DeviceContext` now uses the real D3D11 vtable order (slots
0..114; verified against mingw-w64). F4SH pack v2 stores FNV-1a 32 of the source DXBC in
`reserved`; shim `CreateVertexShader` / `CreatePixelShader` hash the game bytecode and resolve it
to the precompiled `.dksh` via `fo4_shader_pack_find_by_hash()` (3,893 entries, 15 benign 1-2-byte
dksh variants where identical DXBC picks the first match). `main.c` extracts the draw-pair DXBC
from `Shaders011.fxp` and binds it through the real context slots (`VSSetConstantBuffers=7`,
`PSSetShader=9`, `PSSetSamplers=10`, `VSSetShader=11`, `PSSetShaderResources=8`,
`IASetInputLayout=17`, `IASetPrimitiveTopology=24`); compiled `DrawTriShape` / `SetDirtyStates`
call the real slots (disasm: `#0x60`/`#0x90`/`#0x98` and `#0x88`/`#0xc0`; `Renderer::Begin` clears
via `#0x370` = slot 110). `useLayout` stays 0 because the layout cache helpers
(`FUN_141d15e90`/`FUN_141d1c580`) are still trap stubs; `dirty=0x40` makes `DrawTriShape` set
topology itself. Remaining p108 follow-up: `OMSetDepthStencilState`/`OMSetBlendState`/`RSSetState`/
`RSSetViewports` deko3d pipeline state is deferred to p109 together with real RTs.

Original p108 goal: stop reusing the p090 menu shaders for the game draw; make game `Create*`/`Set*` calls real.

Work:
- Turn shim `ID3D11Device::CreateVertexShader` / `CreatePixelShader` / `CreateInputLayout` from
  stubs into real objects: hash the incoming game shader blob and resolve it to the matching
  `DkShader` in `build/generated/fo4_shaders.pack` (or compile the blob offline once and store the
  mapping) so `SetDirtyStates` can bind game-selected shaders.
- Wire `VSSetShader` / `PSSetShader` / `IASetInputLayout` / `IASetPrimitiveTopology` /
  `OMSetDepthStencilState` / `OMSetBlendState` / `RSSetState` / `RSSetViewports` to real deko3d
  pipeline state (the header slots already exist; the shim handlers must store and apply them).
- Keep `VSSetConstantBuffers` / `PSSetConstantBuffers` -> `fo4_rhi_bind_constant_buffer`
  (`SetPerFrameConstants` already fills game CB data in the slice).
- Re-enable real `SetDirtyStates` flags (`0x20` layout lookup `FUN_141d15e90` currently a stub,
  `0x40` topology, `0x1` targets) and remove the `useLayout=1` / `dirty=0` shortcuts from the fake
  `RendererData`.

Proof: game-created VB/IB + game shader + game CB draw a triangle/quad without p090 shaders; log
shows non-zero `VSSetShader`/`PSSetShader`/`CreateInputLayout` counters; L1 100%.

Risk: shader blob -> dksh mapping is the biggest unknown in this phase; budget one recon step to
dump the game shader objects that `Main::DrawWorld_And_UI` actually asks for.

---

## 4. `p109` — Real render targets, clears, depth (DONE locally)

Status: implemented + built (`fo4-nx (p109-rt-clear-depth)`), HW verification pending until the
Switch is online.
- RHI: 1280x720 `DkImageFormat_Z24S8` depth image (`DkImageFlags_UsageRender`), bound with the
  swapchain color image in `fo4_rhi_begin_frame`; depth test+write enabled (`DkCompareOp_Less`),
  depth auto-cleared to 1.0 in `begin_frame`; `fo4_rhi_clear_color`,
  `fo4_rhi_clear_depth_stencil(flags, depth, stencil)`, `fo4_rhi_set_viewport`,
  `fo4_rhi_set_scissor`; stats `color_clears`, `depth_clears`, `depth_target_ready`.
- Shim: `ClearRenderTargetView` -> `fo4_rhi_clear_color` (opens a frame if called outside one),
  `ClearDepthStencilView` -> `fo4_rhi_clear_depth_stencil`, `RSSetViewports`/`RSSetScissorRects`
  -> deko3d viewport/scissor, counters `dsv_clears`/`rt_sets`; overrides
  `f4nx_current_render_target`/`f4nx_current_depth_target` (return 0) for the L2 traps
  `RenderTargetManager::QCurrentPlatformRenderTarget` (`@f4m_141d0b8b0`) and
  `QCurrentPlatformDepthStencilTarget` (`@f4m_141d0b970`).
- Compiled `Renderer::ClearColor` (`RVA 0x230ed0`) and `Renderer::ClearDepthStencil`
  (`RVA 0x230f50`) are called every frame after `Renderer::Begin`: `ClearColor` reads shadow
  `ClearColor[4]` at `game_rd+0x2450` and `rtView` at `game_renderer+0xa78`; `ClearDepthStencil`
  reads `bReadOnlyDepth` `+0x1b98`, `ClearStencil` `+0x2470`, `iDepthStencilSlice` `+0x1bc0`
  and `dsView[slice]` at `game_renderer + index*0x98 + slice*8 + 0x1d60` (main.c stores the
  shim DSV there; flags 3 = DEPTH|STENCIL).
- TLS fix: compiled `__declspec(thread)` `DAT_146a8cb18/20` access uses `TLS_block + <placeholder
  offset in .data>`, which shifts on every relink (`0x17b740/0x17b840` -> `0x17b760/0x17b860` ->
  `0x17b780/0x17b880`); exported from the map as `FO4_BOOT_TLS_146A8CB18_OFF` /
  `FO4_BOOT_TLS_146A8CB20_OFF` (70 TLS symbols `DAT_146a8c*` in `tls_offsets` JSON).
- Remaining follow-up (p109b/p110): `OMSetDepthStencilState`/`OMSetBlendState`/`RSSetState`
  still only store the object (deko3d depth/blend/rast states stay defaults); synthetic fallback
  quad still used when game shaders are unavailable.

Original p109 goal: `Renderer::ClearColor` / `ClearDepthStencil` (`0x180230ed0` / `0x180230f50`) and
`RenderTargetManager` bindings work on real deko3d targets.

Work:
- Implement `ID3D11Device::CreateRenderTargetView` / `CreateDepthStencilView` and
  `OMSetRenderTargets` / `ClearRenderTargetView` / `ClearDepthStencilView` against the deko3d
  swapchain + depth image.
- Link `RenderTargetManager::InitializeTargets` (`0x1801b6160`) and `AcquireTarget` units
  (`f4blk_141d30000_3_o2.cpp`) or shim the 1280x720 backbuffer as the single target.
- Clear `Begin`'s render-target state on the real targets; check `RSSetViewports` from
  `UpdateViewPort` (`0x180230790`).

Proof: clear color visible behind a game-drawn quad, depth test occludes a farther quad.

---

## 5. `p110` — Scaleform/GFx runtime init (DONE locally)

Status: implemented + built (`fo4-nx (p110-gfx-runtime)`), HW verification pending until the
Switch is back. Linked 78 real GFx objects (loader/renderer2D/HAL-D3D1x/fonts/AS3 VM/MovieRoot/
MsgFormat) into the boot slice; closure from `BSScaleformManager` ctor + `LoadMovie` is **0 traps
at depth 4** (depth 8 still has 65 inline Scaleform/AS3 helpers the decomp partial classes declare
without bodies — `Traits::GetParent/IsDynamic`, `Class::GetPrototype`, `ASString`/`Value`
conversions, `ArrayDataBase`/`HashSetBase` templates, `SlotInfo::SetSlotValue` — these need
source-level inline bodies or hand shims before AS3 runs in p112).

Goal: bring up the engine-side Scaleform manager (not our SWF parser — the real GFx runtime).

Work:
- Link/compile `f4g_142110430.cpp` (all `BSScaleformManager` methods; ctor `0x18029a320` is already
  in the slice) and `f4g_142110ad0.cpp` (`BSScaleformManager::LoadMovie`).
- Fill the currently stubbed pieces with real code or minimal shims:
  - `BSScaleformRenderer` ctor / `Initialize` / `SetCurrentRenderTarget` / `ClearRenderTargets`
    (bridge into our D3D11 shim so GFx renders through deko3d),
  - `BSScaleformAllocatorPaged` ctor (`SysAllocMalloc` / heap engine `initHeapEngine` in slice),
  - `BSScaleformTranslator::AddTranslations` / `Translate` (`BSScaleformTranslator` vtable),
  - `BSScaleformFileOpener::InitSDM` (`0x1802d8400`, already real) + file opener over our BA2/SD
    path, `ZlibSupport`, `ParseFontConfig`, `BSScaleformImageLoader` (`LoadPNG` `0x1802d8280` real).
- Hook `SFRendererInitializedEvent` so the manager finishes init after the renderer is created.

Proof: `[GFX] manager init ok` and a `GFxLoader`/`GFxMovie` pointer created in the log; GFx
allocator reports non-zero heap; SWF open through the real GFx path (not `fo4_swf.c`).

Risk: GFx allocator/threading needs real `SysAlloc*`/`Mutex`/`Thread` implementations; check
`SysAllocMalloc` (`0x1801f28f0`) and the heap engine first.

---

## 6. `p111` — Game UI layer and `OpenMenu("MainMenu")`

Goal: get the real `MenuManager`/`UI` to construct and open the `MainMenu` menu object.

Work:
- Compile/link `f4blk_1412a0000_6_f4.cpp` (`TMenuFactory<MainMenu>::CreateMenu` `0x1412a6bc0`),
  `MainMenu` methods (`InitMainList` `0x1412a2150`, `ProcessMessage` `0x1412a07e0`,
  `AdvanceMovie` `0x1412a0e20`, `HandleEvent` `0x1412a1b20`).
- Link `UI`/`MenuManager` path (`f4blk_142040000_*`, `f4blk_142043a80` `FUN_142043a80`), override the
  remaining stubs on the path (`OpenMenu`, `ProcessMessage@IMenu`, `SetCaptureThreadID`,
  `CacheShaderFXQuadsForRenderer`, `GetMenuOpen`).
- Registration: `FUN_141b41d40(DAT_1465779d0, "MainMenu")` (`f4blk_142040000_b_o2.cpp:551`) -> resolve
  the real definition/override; ensure message `BSUIMessageData::SendUIStringMessage(..., kUserEvent)`
  and `MenuMode` transition fire.
- Game init ordering: `Main_InitGameData`/`Main_InitStartCell` already 100% L1; make sure the UI
  singleton exists before `LoadMovie("MainMenu")`.

Proof: `[UI] OpenMenu MainMenu ok=1` and `MainMenu` menu object exists; no trap on the path.

---

## 7. `p112` — Render the original `MainMenu.swf` through GFx -> shim -> deko3d

Goal: the original menu movie (`Interface/MAINMENU.swf` from `Interface.ba2`, already extracted by
our SWF probe) is loaded by GFx and rendered to the Switch framebuffer.

Work:
- Drive `MainMenu::AdvanceMovie` with real frame delta time.
- Complete `BSScaleformRenderer` rendering: GFx draw callbacks -> our DX11 shim draw path -> deko3d
  (texture atlas upload, text/shapes, 1280x720 viewport).
- Verify `fonts_en.swf`/`Interface/MAINMENU.swf` open via the real GFx file opener (BA2/SD); tune
  `MainMenu::InitMainList` data (symbol strings already parsed by p090: `149: MAINMENU`,
  `137: MAINMENU_FLA.MAINLISTPANEL_45`, ...).
- Keep `g_draw_quad`/synthetic menu only as fallback behind a compile flag; disable it for the test.

Proof: HW screenshot `build/p112_original_menu_hw.jpg` showing the original Fallout 4 main menu
(logo, CONTINUE/NEW/LOAD/SETTINGS/QUIT from `MainMenu.swf`), 1280x720, zero artifacts beyond known
texture gaps; frames advancing (`F:` counter from real GFx, not p090).

Risk: GFx renderer assumes a full D3D11 state set (blend/depth/sampler/vertex formats); the shim
must grow those before this step closes.

---

## 8. `p113` — Real input path

Goal: navigate the original menu with the Switch controller.

Work:
- Map `fo4_xinput_get_state` + window messages into the game's input path (`ButtonEvent`,
  `MenuManager::ProcessEvent`, `Main::Run_WindowsMessageLoop` message pump) instead of direct
  `fo4_menu_update`.
- Cursor/mouse position (right stick / touch) -> GFx mouse event for menu highlighting.
- Confirm `MainMenu::HandleEvent` (`0x1412a1b20`) and `ProcessMessage` react to A/B/Up/Down.

Proof: HW screenshots showing highlight moving and `CONTINUE`/`NEW` selection changing in the
original SWF menu; `bringup.log` logs `[UI] button ...`.

---

## 9. `p114` — Real `Main::OnIdle` frame pipeline

Goal: run `Main::FUN_140d36d50` (`0x180002670`, already compiled real) as the frame loop:
`Run_WindowsMessageLoop -> OnIdle -> DrawWorld_PreRender -> DrawWorld_And_UI -> Renderer::Begin ->
DrawTriShape/GFx -> Renderer::End -> Present`.

Work:
- Keep the real `MainLoop` symbols (`Run_WindowsMessageLoop` `0x180240a60`, `OnIdle` `0x180158a70`,
  `StartOfFrameUpdate` `0x180159ff0`, `DrawWorld_And_UI` `0x18027e6e0`) and close the traps they hit
  (`DrawWorld_PreRender` `0x1802fe410` first; then whatever `OnIdle`/`DrawWorld_And_UI` pull in).
- Remove the p105 direct `DrawTriShape` call from `main.c`; the game loop must issue it.
- Window messages: `Run_WindowsMessageLoop` must drain our shim queue and keep `GetActiveWindow`
  matching `Main::hwnd` so `OnIdle` runs instead of the pause path.

Proof: `bringup.log` `[MAINLOOP] frame=...` produced inside the real loop; game-drawn frame
presented; no trap executed (`code_traps` hit counter stays 0 on this path).

---

## 10. `p115` — Full original startup chain (`WinMain` -> `GameInit` -> `MainLoop`)

Goal: boot from the original `WinMain`/`GameInit` chain instead of our hand-written harness.

Work:
- `WinMain` (`0x1800016a0`), `GameInit` (`0x180001880`, 129/129 L1), `Main_InitRenderer`,
  `Main_InitGameData`, `Main_InitStartCell` are already real. Replace the step-by-step harness calls
  in `main.c` with the real `WinMain` entry (keep `main.c` only as the Switch platform shim:
  filesystem, window, deko3d, input).
- Close remaining trap callees hit during real boot (budget them in `tmp_p101_deep2` and track
  `code_traps` hits separately from L1/L2 audits).
- Validate shutdown/reset path (`Main::Shutdown`), no leaks over repeated runs.

Proof: `[BOOT] WinMain -> GameInit -> MainLoop` log chain on Switch without traps; L1 100% kept.

---

## 11. `p116` (FINAL) — Launch the original Fallout 4 code and main menu on Switch

Goal: **the original Fallout 4 code and its original main menu run on the Switch**: original
`MainMenu.swf` rendered by GFx through the game `Renderer` over deko3d, navigable by the Switch
controller, no synthetic UI, no harness shortcuts.

Acceptance criteria:
- Video + screenshots: original menu at 1280x720, live frames, input navigation works.
- `bringup.log`: real `WinMain -> GameInit -> ... -> MainLoop`, `[GFX]`, `[UI] OpenMenu MainMenu`,
  `[RENDERER] Begin/End`, zero trap hits on the boot/menu path.
- Audits: L1 100% (9/9 groups), L2 regression budget documented; host tests green.
- Artifacts: `fo4_boot_slice.dll` + `fo4-nx.nro` with `[BUILD PROOF]`, deployed and HW-verified,
  commit pushed, MODLOG + HANDOFF updated.
