# Handoff — Fallout 4 Native Switch Port (`fo4-nx`)

- **Current tag**: `p017-dat-verified-and-input` (pushed to `https://github.com/Vasin228/f4-nx.git`, zero game code/assets tracked).
- **Locked ABI**: **`clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64`**. Exact MSVC struct layout (`0` `static_assert` fails), exact `LLP64`, **`30/30` exact 1:1 MSVC symbol match**.
- **Verified on real Nintendo Switch hardware (`p007b`)**:
  - `fo4_nx_bringup.nro` (`254,008` B, `SHA256=FC2B6D1D...7D90AD`) -> **GREEN screen confirmed on Switch** (`libnx` + `libdeko3d` + `fo4_pe_load("sdmc:/Fallout 4 GOTY/Fallout4.exe")` OK). Write-buffering fix applied in `fo4_win32_io.c` (rebuilt next NRO).
- **Verified `p017` milestones**:
  - **`platform/pe_loader/test_dat_bridge.c`**: live check against real `Fallout4.exe` -> **`ok=9,701 / missing=10 / total=9,711` (`99.90%`)** (`DAT_140000000` `__ImageBase` + `9` `.text`-adjacent consts/thunks).
  - **`platform/win32_compat/fo4_input_time.{h,c}`**: Switch `libnx` `PadState` -> `XINPUT1_3` (ordinals 2/3/4) + `WINMM` timers -> host **PASS**, Switch **`ARM64_SWITCH_INPUT_CC=OK`**.
  - **Shaders audited**: `ShadersFX\Shaders011.fxp` (`12 MB`) -> **`3,932` valid `DXBC` shaders** (`PS=2,354, VS=1,335, CS=105, HS=69, DS=69`).
- **Do not repeat**:
  - Do **NOT** use `aarch64-none-elf` Itanium ABI for `f4_decomp`.
  - Do **NOT** spawn `wsl.exe` per unit — always use `tools/build_f4_obj_wsl.py` inside WSL with ext4 headers.
  - Exclude `??1BSPathingSolution@@QEAA@XZ` from `/alternatename:` (conflicts with embedded `.drectve`).
- **Exact next step (`p018`)**: Prove offline **`DXBC -> SPIR-V -> uam` (`dksh`)** on a real VS/PS shader pair from `Shaders011.fxp` AND expand `platform/rhi_deko3d/` with buffer/texture/shader/draw-call primitives.
