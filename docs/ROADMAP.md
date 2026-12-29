# fo4-nx Roadmap (Hard-Gated)

## P0 — Scaffold & Portability Audit (`DONE`, `p000-recon`)
- Local git repo created with strict legal `.gitignore`.
- `vendor/f4_decomp` (`c02bbe96`) and `vendor/sse2neon` (`2272251c`) cloned untracked and pinned in `deps.lock.json`.
- `Fallout4.exe` `1.10.163.0` verified **16/16** probes against `f4_decomp/build/image_check.json`.
- Full audit completed (`27,169` files, `15.09M` lines): `0` inline asm, `0` AVX, `11` `__try`, `51` D3D11 includes, `260,313` `DIR64` relocs.
- First AArch64 slice compiled **18/30** (`60%`) immediately; **7/12** failures are the single `LLP64`/`LP64` `operator new(unsigned __int64)` mismatch.

## P1 — Build Graph, ABI Lock & Full Object Compile (`IN PROGRESS`, `p002-link-proof`)
- [x] Parsed all `19` `build/units/*.json` files in `3.85 s` (`27,045` units, `269,826` unique functions, `0` dups, `168` unresolved code VAs, `1,286` `__imp_*` symbols).
- [x] Locked **`aarch64-pc-windows-msvc -ffixed-x18` + `lld-link-18 /machine:arm64`** (`0` `static_assert` fails, **`30/30`** exact 1:1 MSVC symbol match).
- [x] Added `DirectXMath` NEON (`d9639569`, MIT) + `xapo.h` + `windows.h` updates -> **`182/200` (`91.0%`)** compiling (`xapo.h` `UINT32` & `ReadDirectoryChangesW` fixed after run).
- [x] Built `tools/gen_link_aliases.py` (**`385,018` `/alternatename:` aliases** in `1.98 s`) and proved real **5-unit cross-file `lld-link-18` link (`15/15` edges resolved, `158 -> 143`)**.
- [ ] Next (`p003`): close remaining ~`16/200` error classes (`shared_ptr_base.h:327`, `hkPlanarPrelude.h:7020`, `DirectX` namespace, `template<>`, `/EHsc`), then run full incremental `27,045`-unit COFF ARM64 build.

## P2 — Headless Switch Boot & RAM Gate (`IN PROGRESS`, `p008-crt-and-data-bridge`)
- [x] Built portable C11 PE32+ data loader + `DIR64` relocation patcher (`fo4_pe_loader.{h,c}`): **`59.13 MiB`** mapped, **`260,313/260,313` `DIR64` relocs (`88,899` data + `171,414` code)**.
- [x] Built portable C11 Win32 core (`fo4_win32_core.{h,c}`), `HANDLE` table / `64 KiB` read-buffered SD I/O / events / threads (`fo4_win32_io.{h,c}`), and `MSVCR110` CRT bridge (`fo4_crt_bridge.{h,c}`).
- [x] Built & **verified on physical Switch** (`p007b`): `fo4_nx_bringup.nro` (`254,008` B, green screen confirming `deko3d` + `Fallout4.exe` PE load on hardware).
- [x] Audited all `324,183` data-symbol refs (`DATA_BRIDGE_PLAN.md`): **`99.68%`** inside `fo4_pe_loader` (`outside` = only `2` unique VAs like `__ImageBase`).
- [ ] Stand up incremental full-repo builder (`build_all_f4_obj.py`), close remaining compile errors, and wire `692`-entry import dispatch table.
- [ ] **Hard Gate**: Boot headless to engine init + load `Save1_Vault111Cryo` / `Commonwealth` metadata on Switch. If RAM exceeds `~2.0 GB` before rendering, tighten cell/allocator budgets before starting `P3`.

## P3 — `f4rhi` Minimal D3D11 -> `deko3d` + Offline Shader Pipeline (`STARTED`, `p006-rhi-and-imports`)
- [x] Created `platform/rhi_deko3d/fo4_rhi.{h,c}` backbone (`4 MiB` cmd + `256 MiB` GPU pool, `2`-slot `RGBA8` swapchain) verified `-Wall -Wextra -Werror` against real Switch `libdeko3d` (**`ARM64_DEKO3D_CC=OK`**).
- [x] Classified all `692` imports (`tools/gen_import_table.py` -> `docs/IMPORT_DISPATCH_PLAN.md`).
- [ ] Implement `f4rhi` COM surface covering the core subset used by Fallout 4 (studied alongside `theSchizz92/Fallout4-RT`).
- [ ] Offline DXBC -> SPIR-V -> `uam` (`DKSH`) shader cache (zero runtime `uam` stalls).
- [ ] Target Main Menu -> Vault 111 rendering at `480p–540p`, shadows/grass/SSR/SSS/Godrays/Flex off.

## P4 — Audio, Input & Playable Vertical Slice
- Wire `XINPUT1_3` -> `libnx` `Pad`, `XAudio2`/`X3DAudio` -> `audout`/`audren`, `SHELL32` save paths, buffered SD reads for `Fallout4-Lite MAX` BA2s.
- Verify Vault 111 exit -> Concord gameplay and `.fos` save round-trip.

## P5 — Performance Tuning (Boston & 4th Core)
- NSP forwarder (4th CPU core), targeted PGO (proven `+7.2 p10 FPS` on `jc2-nx`), PreVis/draw-call culling cuts, optional `LSFG 2X` (`lsfg-deko3d`).
