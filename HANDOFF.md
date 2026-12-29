# Handoff — Fallout 4 Native Switch Port (`fo4-nx`)

- **Current tag**: `p013-full-24787-obj` (pushed to `https://github.com/Vasin228/f4-nx.git`, zero game code/assets tracked).
- **Locked ABI**: **`clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64`**. Exact MSVC struct layout (`0` `static_assert` fails), exact `LLP64`, **`30/30` exact 1:1 MSVC symbol match**.
- **Verified on real Nintendo Switch hardware (`p007b`)**:
  - `fo4_nx_bringup.nro` (`254,008` B, `SHA256=FC2B6D1D...7D90AD`) -> **GREEN screen confirmed on Switch** (`libnx` + `libdeko3d` + `fo4_pe_load("sdmc:/Fallout 4 GOTY/Fallout4.exe")` OK). Write-buffering fix applied in `fo4_win32_io.c` (rebuilt next NRO).
- **Verified `p013` milestone (FULL GAME COMPILE)**:
  - Native-WSL builder `tools/build_f4_obj_wsl.py` (ext4 headers `/home/vasin/.cache/fo4-nx-inc`, peaked **`9.3 units/s`**).
  - **`24,787 / 27,045` (`91.7%`)** of ALL Fallout 4 `f4_decomp` units compiled to real AArch64 COFF `.obj` in `/home/vasin/.cache/fo4-nx-obj`! Only **`2,258`** fails remain.
  - Top easy buckets: `template<>` (`154x`), namespace `operator delete/new` (`70+54x`), `std::_Xlength_error` (`49x`), `d3d11.h` (`45x`), `fo4_m128_ptr` (`29x`).
- **Do not repeat**:
  - Do **NOT** use `aarch64-none-elf` Itanium ABI for `f4_decomp`.
  - Do **NOT** spawn `wsl.exe` per unit from Windows Python — always use `tools/build_f4_obj_wsl.py` inside WSL with ext4 headers.
  - Do **NOT** apply `_IOFBF` `64 KiB` buffering to write/log handles on Switch.
  - Do **NOT** use bare `#include "DirectXMath.h"` inside `platform/include/directxmath.h`.
- **Exact next step (`p014`)**: Fix `std::_Xlength_error` (`49x`), multi-line namespace `operator new/delete` (`124x`), minimal `d3d11.h` (`45x`), and `fo4_m128_ptr` (`29x`), then re-run `build_f4_obj_wsl.py --jobs 10 --resume` (`~4 min` for only the `2,258` fails) toward **`95%+`** and start `lld-link-18` full-game link!
