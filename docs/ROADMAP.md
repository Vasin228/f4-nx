# fo4-nx Roadmap (Hard-Gated)

## P0 — Scaffold & Portability Audit (`DONE`, `p000-recon`)
- Local git repo created with strict legal `.gitignore`.
- `vendor/f4_decomp` (`c02bbe96`) and `vendor/sse2neon` (`2272251c`) cloned untracked and pinned in `deps.lock.json`.
- `Fallout4.exe` `1.10.163.0` verified **16/16** probes against `f4_decomp/build/image_check.json`.
- Full audit completed (`27,169` files, `15.09M` lines): `0` inline asm, `0` AVX, `11` `__try`, `51` D3D11 includes, `260,313` `DIR64` relocs.
- First AArch64 slice compiled **18/30** (`60%`) immediately; **7/12** failures are the single `LLP64`/`LP64` `operator new(unsigned __int64)` mismatch.

## P1 — Build Graph, LLP64 Normalization & Symbol Linker (`NEXT`)
- Parse all `19` `build/units/*.json` files into a single fast index (`269,826` functions, `symbols` -> `0x14xxxxxxx`).
- Solve the `LLP64` (`sizeof(long) == 4`, `size_t`) rule + `bits/atomic_base.h` + `68` MSVC internal STL header shims + `DirectXMath` NEON header.
- Generate an untracked build-cache transform + linker symbol alias table and push the 30-file sample to **30/30**, then scale to **100%** of `f4_decomp` compiling to AArch64 `.o` objects (zero unresolved game-code compiler errors).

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
