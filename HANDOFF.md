# Handoff — Fallout 4 Native Switch Port (`fo4-nx`)

- **Current tag**: `p011-scaleform-and-templates` (pushed to `https://github.com/Vasin228/f4-nx.git`, zero game code/assets tracked).
- **Locked ABI**: **`clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64`**. Exact MSVC struct layout (`0` `static_assert` fails), exact `LLP64`, **`30/30` exact 1:1 MSVC symbol match**.
- **Verified on real Nintendo Switch hardware (`p007b`)**:
  - `fo4_nx_bringup.nro` (`254,008` B, `SHA256=FC2B6D1D...7D90AD`) -> **GREEN screen confirmed on Switch** (`libnx` + `libdeko3d` + `fo4_pe_load("sdmc:/Fallout 4 GOTY/Fallout4.exe")` OK). Write-buffering fix applied in `fo4_win32_io.c` (rebuilt next NRO).
- **Verified `p011` milestones**:
  - Added Scaleform forward decls (`FixedSizeHash`, `AllocatorGH`, `HashsetCachedEntry`, `HashsetCachedNodeEntry` — **all `6x` gone**), `E_POINTER`, and `rewrite_missing_template_spec` (`tools/prepare_f4_src.py`).
  - **501-unit stratified COFF build (`--every 54 --jobs 10 --reprepare`) -> `459/501` (`91.6%`) in `85.6 s`** (progression: `441 -> 453 -> 459`).
- **Do not repeat**:
  - Do **NOT** use `aarch64-none-elf` Itanium ABI for `f4_decomp`.
  - Do **NOT** apply `_IOFBF` `64 KiB` buffering to write/log handles on Switch.
  - Do **NOT** use bare `#include "DirectXMath.h"` inside `platform/include/directxmath.h` (self-includes on case-insensitive NTFS/drvfs).
  - `-fms-compatibility` / `-fdelayed-template-parsing` alone do NOT bypass Clang's missing `template<>` error on explicit member specializations.
- **Exact next step (`p012`)**: Inspect `f4blk_141200000_b_o2.cpp:264` (`6x` remaining `template<>`) and `f4blk_1402e0000_1_o2.cpp:92` (`2x` `DoCreate`), tighten `rewrite_missing_template_spec`, then scale `tools/build_all_f4_obj.py` to `2,000+` / full `27,045` units.
