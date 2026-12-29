# Handoff — Fallout 4 Native Switch Port (`fo4-nx`)

- **Current tag**: `p009-full-builder` (pushed to `https://github.com/Vasin228/f4-nx.git`, zero game code/assets tracked).
- **Locked ABI**: **`clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64`**. Exact MSVC struct layout (`0` `static_assert` fails), exact `LLP64`, **`30/30` exact 1:1 MSVC symbol match**.
- **Verified on real Nintendo Switch hardware (`p007b`)**:
  - `fo4_nx_bringup.nro` (`254,008` B, `SHA256=FC2B6D1D...7D90AD`) -> **GREEN screen confirmed on Switch** (`libnx` + `libdeko3d` + `fo4_pe_load("sdmc:/Fallout 4 GOTY/Fallout4.exe")` OK). Write-buffering fix applied in `fo4_win32_io.c` (rebuilt next NRO).
- **Verified `p009` milestones**:
  - Fixed `newlib` `<sys/cdefs.h>:252` `#undef __alignof` inside `platform/include/fo4_nx_compat.h` -> **all** `shared_ptr_base.h:327` (`4x`) and `hkPlanarPrelude.h:7020` (`2x`) errors gone.
  - Added incremental parallel COFF builder `tools/build_all_f4_obj.py` (WSL ext4 cache `/home/vasin/.cache/fo4-nx-obj`): **501-unit stratified build -> `441/501` (`88.0%`) in `102.5 s`**.
- **Do not repeat**:
  - Do **NOT** use `aarch64-none-elf` Itanium ABI for `f4_decomp`.
  - Do **NOT** apply `_IOFBF` `64 KiB` buffering to write/log handles on Switch.
  - `-D__alignof=alignof` alone fails because newlib `<sys/cdefs.h>:252` overwrites it; keep `#undef __alignof` inside `fo4_nx_compat.h`.
- **Exact next step (`p010`)**: Fix the top remaining buckets from `build/obj_build_report.json` (`template<>` `8x`, namespace `operator new` `4x`, `FixedSizeHash` `4x`, `hkPlanarPrelude.h:3106` `3x`, `DirectX` `2x`, `InterlockTPtr` `2x`, `dxgiformat.h`, `InterlockedExchangeAdd`, `strtok_s`, `_Xbad_alloc`, `std::map::_Mybase`) to push the 501-unit stratified pass rate to `95%+`.
