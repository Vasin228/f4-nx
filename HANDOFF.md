# Handoff — Fallout 4 Native Switch Port (`fo4-nx`)

- **Current tag**: `p002-link-proof` (pushed to `https://github.com/Vasin228/f4-nx.git`, zero game code/assets tracked).
- **Locked ABI**: **`clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64`** (`lld-link-20`, `clang++-20`, `llvm-objcopy-18/20` also installed in WSL). Exact MSVC struct layout (`0` `static_assert` fails), exact `LLP64`, and **`30/30` exact 1:1 MSVC symbol match**.
- **Verified `p002` metrics**:
  - `DirectXMath` (`d9639569`, MIT, NEON) + `xapo.h` + `windows.h` updates -> **`182/200` (`91.0%`)** in `40.5 s` (`xapo.h` `UINT32` & `ReadDirectoryChangesW` fixed right after run).
  - `tools/gen_link_aliases.py` (`1.98 s`): **`385,018` `/alternatename:` aliases** for `269,826` defs, `267,480` data syms, `1,286` `__imp_*` syms.
  - `tools/test_multi_link.py`: **5 real `f4staging` units linked via `lld-link-18 /machine:arm64`**, resolving **`15/15` cross-unit edges (`158 -> 143`)** into `PE32+ executable (DLL) Aarch64` (`17,408` B).
- **Do not repeat**:
  - Do **NOT** use `aarch64-none-elf` Itanium ABI for `f4_decomp` (breaks `ReferenceEffect` / `NavMeshSearchClosePoint` layouts).
  - Always pass `/errorlimit:0` to `lld-link-18` when counting unresolved symbols (default cap is `20`).
  - Always include `sse2neon.h` via `fo4_sse2neon.h`; guard `_Interlocked*` with `#if !defined(_MSC_VER)`.
- **Exact next step (`p003`)**: Fix remaining ~`16/200` error classes (`shared_ptr_base.h:327` `4x`, `hkPlanarPrelude.h:7020` `2x`, `DirectX` namespace, `template<>`, `/EHsc` units), then stand up incremental full-repo builder `tools/build_all_f4_obj.py` and start `P2` PE data loader + `libnx` runtime bridge.
