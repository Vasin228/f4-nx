# fo4-nx Roadmap (Hard-Gated)

## P0 — Scaffold & Portability Audit (`DONE`, `p000-recon`)
- Local git repo created with strict legal `.gitignore`.
- `vendor/f4_decomp` (`c02bbe96`) and `vendor/sse2neon` (`2272251c`) cloned untracked and pinned in `deps.lock.json`.
- `Fallout4.exe` `1.10.163.0` verified **16/16** probes against `f4_decomp/build/image_check.json`.
- Full audit completed (`27,169` files, `15.09M` lines): `0` inline asm, `0` AVX, `11` `__try`, `51` D3D11 includes, `260,313` `DIR64` relocs.
- First AArch64 slice compiled **18/30** (`60%`) immediately; **7/12** failures are the single `LLP64`/`LP64` `operator new(unsigned __int64)` mismatch.

## P1 — Build Graph, ABI Lock & Full Object Compile (`IN PROGRESS`, `p001-msvc-arm64`)
- [x] Parsed all `19` `build/units/*.json` files in `3.85 s` (`27,045` units, `269,826` unique functions, `0` dups, `168` unresolved code VAs, `1,286` `__imp_*` symbols).
- [x] Built lexer-safe `tools/prepare_f4_src.py`, `platform/include/windows.h`, STL shims (`xmemory`/`xutility`/`xstring`/`xtree`), `fo4_sse2neon.h` + `fo4_m128_ptr`.
- [x] Hit **`28/30` (`93.3%`)** on `aarch64-none-elf`, caught real Itanium tail-padding ABI mismatch on `ReferenceEffect`/`NavMeshSearchClosePoint`, pivoted to **`aarch64-pc-windows-msvc` + `lld-link-18 /machine:arm64`** -> **`180/200` (`90.0%`)**, **`0` `static_assert` failures**, exact MSVC symbol mangling!
- [ ] Next: close the final 20/200 error classes (`shared_ptr_base.h:327` `4x`, `hkPlanarPrelude.h:7020` `2x`, `DirectXMath` NEON, `xapo.h`, `template<>`, `-fexceptions` on `/EHsc` units), generate `/alternatename:` alias table from `build/units/*.json`, and run full 27,045-unit COFF ARM64 build.

## P2 — Headless Switch Boot & RAM Gate (`<= 2.0 GB`)
- Build PE data loader + `.reloc` `260,313` `DIR64` patcher + `0x14xxxxxxx -> native` table.
- Wire `libnx` implementations for the `151` `KERNEL32` + `243` `MSVCR110` + `95` `MSVCP110` + `42` `USER32` imports; cleanly disable GameWorks (`45`), Bethesda.net (`46`), and `steam_api64` (`10`).
- **Hard Gate**: Boot headless to engine init + load `Save1_Vault111Cryo` / `Commonwealth` metadata on Switch. If RAM exceeds `~2.0 GB` before rendering, tighten cell/allocator budgets before starting `P3`.

## P3 — `f4rhi` Minimal D3D11 -> `deko3d` + Offline Shader Pipeline
- Implement `f4rhi` COM surface covering the core subset used by Fallout 4 (studied alongside `theSchizz92/Fallout4-RT`).
- Offline DXBC -> SPIR-V -> `uam` (`DKSH`) shader cache (zero runtime `uam` stalls).
- Target Main Menu -> Vault 111 rendering at `480p–540p`, shadows/grass/SSR/SSS/Godrays/Flex off.

## P4 — Audio, Input & Playable Vertical Slice
- Wire `XINPUT1_3` -> `libnx` `Pad`, `XAudio2`/`X3DAudio` -> `audout`/`audren`, `SHELL32` save paths, buffered SD reads for `Fallout4-Lite MAX` BA2s.
- Verify Vault 111 exit -> Concord gameplay and `.fos` save round-trip.

## P5 — Performance Tuning (Boston & 4th Core)
- NSP forwarder (4th CPU core), targeted PGO (proven `+7.2 p10 FPS` on `jc2-nx`), PreVis/draw-call culling cuts, optional `LSFG 2X` (`lsfg-deko3d`).
