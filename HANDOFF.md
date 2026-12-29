# Handoff — Fallout 4 Native Switch Port (`fo4-nx`)

- **Current tag**: `p001-msvc-arm64` (local repo `D:\Anti\fo4-nx`, zero game code/assets tracked).
- **Locked ABI**: **`clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64`** (`lld-link-20`, `clang++-20`, `llvm-objcopy-18/20` also installed in WSL). Exact MSVC struct layout (`0` `static_assert` fails vs Itanium `ReferenceEffect` `0x40`/`0x48` corruption), exact `LLP64`, and **`30/30` exact 1:1 MSVC symbol match** against `build/units/*.json`.
- **Verified `p001` metrics** ([F4_UNITS_INDEX.md](docs/F4_UNITS_INDEX.md), [F4_DECOMP_AUDIT.md](docs/F4_DECOMP_AUDIT.md)):
  - `27,045` units, **`269,826` unique functions (`0` dups)**, `168` unresolved code VAs (`99.80%` closed), `1,286` `__imp_*` symbols.
  - Compile tests: **`28/30` (`93.3%`)** on `aarch64-none-elf`, **`180/200` (`90.0%`)** on `aarch64-pc-windows-msvc` (`-Wno-c++11-narrowing -frtti`, `0` `static_assert` / `operator new` / `long` / `.m128*` / `_Interlocked*` errors).
- **Do not repeat**:
  - Do **NOT** use `aarch64-none-elf` Itanium C++ ABI for `f4_decomp` — it reuses base tail padding and silently corrupts `NiRefObject`/`BSTempEffect`/`ReferenceEffect`/`NavMeshSearchClosePoint` against `Fallout4.exe`'s `.data`.
  - Do **NOT** include raw `sse2neon.h` (use `fo4_sse2neon.h`); do **NOT** redefine `_Interlocked*` when `_MSC_VER` is defined.
- **Exact next step (`p002`)**: Fix remaining `20/200` error classes (`shared_ptr_base.h:327` `4x`, `hkPlanarPrelude.h:7020` `2x`, `DirectXMath` NEON, `xapo.h`, `FILE_FLAG_BACKUP_SEMANTICS`, `windows.h:357`, `template<>`), write `tools/gen_link_aliases.py` generating `lld-link-18` `/alternatename:` directives from `build/units/*.json`, and link a multi-unit AArch64 COFF image cleanly.
