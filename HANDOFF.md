# Handoff — Fallout 4 Native Switch Port (`fo4-nx`)

- **Current tag**: `p015-full-link-audit` (pushed to `https://github.com/Vasin228/f4-nx.git`, zero game code/assets tracked).
- **Locked ABI**: **`clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64`**. Exact MSVC struct layout (`0` `static_assert` fails), exact `LLP64`, **`30/30` exact 1:1 MSVC symbol match**.
- **Verified on real Nintendo Switch hardware (`p007b`)**:
  - `fo4_nx_bringup.nro` (`254,008` B, `SHA256=FC2B6D1D...7D90AD`) -> **GREEN screen confirmed on Switch** (`libnx` + `libdeko3d` + `fo4_pe_load("sdmc:/Fallout 4 GOTY/Fallout4.exe")` OK). Write-buffering fix applied in `fo4_win32_io.c` (rebuilt next NRO).
- **Verified `p015` milestone (FULL-GAME LINK DRY-RUN)**:
  - `tools/dry_run_full_link.py` linked **`25,010` `.obj`** (`92.5%` of Fallout 4) + **`385,017` `/alternatename:` rules** in **`9.8 s`**!
  - **`unique_duplicates = 60`**, **`cpp_mangled = 0`**, **`import_dll = 0`**.
  - **`unique_undefined = 11,481`**: `pe_data_DAT = 9,711` (`84.6%`), `f4_code_FUN = 1,372` (`12.0%`), `other_c_or_win32 = 328` (`2.9%`), `crt_or_intrinsic = 70` (`0.6%`) — see [FULL_LINK_AUDIT.md](docs/FULL_LINK_AUDIT.md).
- **Do not repeat**:
  - Do **NOT** use `aarch64-none-elf` Itanium ABI for `f4_decomp`.
  - Do **NOT** spawn `wsl.exe` per unit — always run `tools/build_f4_obj_wsl.py` inside WSL with ext4 headers.
  - Exclude `??1BSPathingSolution@@QEAA@XZ` from `/alternatename:` (conflicts with embedded `.drectve` in `.obj`).
- **Exact next step (`p016`)**: Write `tools/gen_dat_link_bridge.py` to resolve all `9,711` `DAT_*` symbols against `fo4_pe_loader`, wire the `70` CRT + core Win32 symbols, and knock out `other_c_or_win32` toward the first linked `P2` ARM64 executable (`<= 2.0 GB` RAM gate)!
