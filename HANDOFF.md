# Handoff — Fallout 4 Native Switch Port (`fo4-nx`)

- **Current tag**: `p010-compat-fixes` (pushed to `https://github.com/Vasin228/f4-nx.git`, zero game code/assets tracked).
- **Locked ABI**: **`clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64`**. Exact MSVC struct layout (`0` `static_assert` fails), exact `LLP64`, **`30/30` exact 1:1 MSVC symbol match**.
- **Verified on real Nintendo Switch hardware (`p007b`)**:
  - `fo4_nx_bringup.nro` (`254,008` B, `SHA256=FC2B6D1D...7D90AD`) -> **GREEN screen confirmed on Switch** (`libnx` + `libdeko3d` + `fo4_pe_load("sdmc:/Fallout 4 GOTY/Fallout4.exe")` OK). Write-buffering fix applied in `fo4_win32_io.c` (rebuilt next NRO).
- **Verified `p010` milestones**:
  - Fixed `DirectXMath.h`/`DirectXPackedVector.h` NTFS/drvfs self-include + added `sal.h` (ARM64 NEON `f4g_1402058d0.cpp` **PASS**!), `dxgiformat.h`, `LLP64` `DWORD`/`LONG`/`ULONG` (`unsigned long`/`long`), `LONG64`, `ERROR_NOT_SUPPORTED`, `HRESULT_FROM_WIN32`, `GetCurrentDirectoryA/W`, `strtok_s`, `InterlockedExchangeAdd`, `std::_Xbad_alloc`, and namespace placement `operator new/delete` filter.
  - **501-unit stratified COFF build (`--every 54 --jobs 10 --reprepare`) -> `453/501` (`90.4%`) in `86.7 s`** (up from `441/501`, `88.0%`).
- **Do not repeat**:
  - Do **NOT** use `aarch64-none-elf` Itanium ABI for `f4_decomp`.
  - Do **NOT** apply `_IOFBF` `64 KiB` buffering to write/log handles on Switch.
  - Do **NOT** use bare `#include "DirectXMath.h"` inside `platform/include/directxmath.h` (self-includes on case-insensitive NTFS/drvfs).
- **Exact next step (`p011`)**: Fix the `8x` missing `template<>` and `6x` Scaleform `FixedSizeHash` buckets + add `E_POINTER`, then scale `tools/build_all_f4_obj.py` toward the full `27,045`-unit build.
