# Handoff — Fallout 4 Native Switch Port (`fo4-nx`)

- **Current tag**: `p014-25010-obj` (pushed to `https://github.com/Vasin228/f4-nx.git`, zero game code/assets tracked).
- **Locked ABI**: **`clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64`**. Exact MSVC struct layout (`0` `static_assert` fails), exact `LLP64`, **`30/30` exact 1:1 MSVC symbol match**.
- **Verified on real Nintendo Switch hardware (`p007b`)**:
  - `fo4_nx_bringup.nro` (`254,008` B, `SHA256=FC2B6D1D...7D90AD`) -> **GREEN screen confirmed on Switch** (`libnx` + `libdeko3d` + `fo4_pe_load("sdmc:/Fallout 4 GOTY/Fallout4.exe")` OK). Write-buffering fix applied in `fo4_win32_io.c` (rebuilt next NRO).
- **Verified `p014` milestone**:
  - **25,010 / 27,045 (`92.5%`)** real Fallout 4 AArch64 COFF `.obj` files cached in `/home/vasin/.cache/fo4-nx-obj` (`~260 MB`), **`+223` ok** in `4m 30s` retry pass!
  - Eliminated: namespace `operator new/delete` (`124x`), `std::_Xlength_error` (`49x`), `d3d11.h` (`45x`), `_Interlocked*` (`29x`), `fo4_m128_ptr` (`29x`).
- **Do not repeat**:
  - Do **NOT** use `aarch64-none-elf` Itanium ABI for `f4_decomp`.
  - Do **NOT** spawn `wsl.exe` per unit from Windows Python — always use `tools/build_f4_obj_wsl.py` inside WSL with ext4 headers.
  - Do **NOT** apply `_IOFBF` `64 KiB` buffering to write/log handles on Switch.
  - Do **NOT** use bare `#include "DirectXMath.h"` inside `platform/include/directxmath.h`.
- **Exact next step (`p015`)**: Fix multi-line `template<>` (`154x`) + `BSTArrayAllocatorFunctor` lvalue-ref (`54x`) OR start the **`lld-link-18 /machine:arm64` full-game link dry-run** over the `25,010` compiled `.obj` files + `build/link/aliases_all.rsp` (`385,018` aliases) while planning `P3` `FXP -> DXBC -> uam` shaders!
