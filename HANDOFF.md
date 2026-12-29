# Handoff — Fallout 4 Native Switch Port (`fo4-nx`)

- **Current tag**: `p016-dat-bridge-and-fxp` (pushed to `https://github.com/Vasin228/f4-nx.git`, zero game code/assets tracked).
- **Locked ABI**: **`clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64`**. Exact MSVC struct layout (`0` `static_assert` fails), exact `LLP64`, **`30/30` exact 1:1 MSVC symbol match**.
- **Verified on real Nintendo Switch hardware (`p007b`)**:
  - `fo4_nx_bringup.nro` (`254,008` B, `SHA256=FC2B6D1D...7D90AD`) -> **GREEN screen confirmed on Switch** (`libnx` + `libdeko3d` + `fo4_pe_load("sdmc:/Fallout 4 GOTY/Fallout4.exe")` OK). Write-buffering fix applied in `fo4_win32_io.c` (rebuilt next NRO).
- **Verified `p016` milestones**:
  - **`tools/gen_dat_link_bridge.py`**: **`9,711 / 9,711` (`skipped_non_va = 0`)** unresolved `DAT_*` symbols mapped to `fo4_pe_translate_data()` (`build/generated/fo4_dat_bridge.c`, Switch `devkitA64` `-Wall -Wextra -Werror`: **`ARM64_DAT_BRIDGE_CC=OK`**).
  - **`tools/inspect_fxp_shaders.py`** ([SHADERS_AUDIT.md](docs/SHADERS_AUDIT.md)): extracted `ShadersFX\Shaders011.fxp` (`12,794,936` B, uncompressed); **`3,932` valid `DXBC` shaders (`12.01 MiB`)**: `PS=2,354`, `VS=1,335`, `CS=105`, `HS=69`, `DS=69`.
- **Do not repeat**:
  - Do **NOT** use `aarch64-none-elf` Itanium ABI for `f4_decomp`.
  - Do **NOT** spawn `wsl.exe` per unit — always use `tools/build_f4_obj_wsl.py` inside WSL with ext4 headers.
  - Exclude `??1BSPathingSolution@@QEAA@XZ` from `/alternatename:` (conflicts with embedded `.drectve`).
- **Exact next step (`p017`)**: Verify `fo4_dat_check_all()` against live `Fallout4.exe`, add `platform/win32_compat/fo4_input_time.{h,c}` (`XINPUT1_3` 3 ordinals + `WINMM` timers), and prove offline `DXBC -> SPIR-V -> uam` on a real VS/PS shader pair.
