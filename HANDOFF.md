# Handoff — Fallout 4 Native Switch Port (`fo4-nx`)

- **Current tag**: `p012-template-ctor-fix` (pushed to `https://github.com/Vasin228/f4-nx.git`, zero game code/assets tracked).
- **Locked ABI**: **`clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64`**. Exact MSVC struct layout (`0` `static_assert` fails), exact `LLP64`, **`30/30` exact 1:1 MSVC symbol match**.
- **Verified on real Nintendo Switch hardware (`p007b`)**:
  - `fo4_nx_bringup.nro` (`254,008` B, `SHA256=FC2B6D1D...7D90AD`) -> **GREEN screen confirmed on Switch** (`libnx` + `libdeko3d` + `fo4_pe_load("sdmc:/Fallout 4 GOTY/Fallout4.exe")` OK). Write-buffering fix applied in `fo4_win32_io.c` (rebuilt next NRO).
- **Verified `p012` milestones**:
  - Tightened `rewrite_missing_template_spec` (template ctors + skip explicitly specialized classes -> `DoCreate` **`2x` gone**).
  - **501-unit stratified COFF build (`--every 54 --jobs 10 --reprepare`) -> `462/501` (`92.2%`) in `86.7 s`** (`441 -> 453 -> 459 -> 462`).
  - Shader recon: `Fallout4 - Shaders.ba2` (`12 MB`, `BTDX` `GNRL`) holds **1 file** (`ShadersFX\Shaders011.fxp`); WSL has `/opt/devkitpro/tools/bin/uam` + `/usr/bin/glslangValidator`.
- **Do not repeat**:
  - Do **NOT** use `aarch64-none-elf` Itanium ABI for `f4_decomp`.
  - Do **NOT** apply `_IOFBF` `64 KiB` buffering to write/log handles on Switch.
  - Do **NOT** use bare `#include "DirectXMath.h"` inside `platform/include/directxmath.h` (self-includes on case-insensitive NTFS/drvfs).
  - `-fms-compatibility` / `-fdelayed-template-parsing` alone do NOT bypass Clang's missing `template<>` error on explicit member specializations.
- **Exact next step (`p013`)**: Run resumable full `27,045`-unit COFF build (`tools/build_all_f4_obj.py --jobs 10 --resume`, `~78 min` est.) in background while wiring `P2` runtime imports (`fo4_win32_core`/`fo4_win32_io`/`fo4_crt_bridge`) and planning `P3` `FXP -> DXBC -> SPIR-V -> uam`.
