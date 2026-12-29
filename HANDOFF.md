# Handoff — Fallout 4 Native Switch Port (`fo4-nx`)

- **Current tag**: `p019-3601-switch-shaders` (pushed to `https://github.com/Vasin228/f4-nx.git`, zero game code/assets tracked).
- **Locked ABI**: **`clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64`**. Exact MSVC struct layout (`0` `static_assert` fails), exact `LLP64`, **`30/30` exact 1:1 MSVC symbol match**.
- **Verified on real Nintendo Switch hardware (`p007b`)**:
  - `fo4_nx_bringup.nro` (`254,008` B, `SHA256=FC2B6D1D...7D90AD`) -> **GREEN screen confirmed on Switch** (`libnx` + `libdeko3d` + `fo4_pe_load("sdmc:/Fallout 4 GOTY/Fallout4.exe")` OK). Write-buffering fix applied in `fo4_win32_io.c` (rebuilt next NRO).
- **Three Giant Milestones Already Verified**:
  - **Code (`p014`–`p015`)**: **`25,010 / 27,045` (`92.5%`)** real AArch64 COFF `.obj` (`259 MB`); full `lld-link-18` dry-run in **`9.8 s`** (`0` mangled C++ undefs, `0` `import_dll` undefs, **`9,701 / 9,711` (`99.90%`)** `DAT_*` live-verified against `Fallout4.exe`).
  - **Shaders (`p019`)**: **`3,601 / 3,932` (`91.6%`, `17 MB`)** real Fallout 4 DXBC shaders -> Switch Maxwell `.dksh` via `tools/dxbc_to_dksh.py` in **`28.1 s`**: **`VS=1,335/1,335 (100%)`**, **`HS=69/69 (100%)`**, **`DS=69/69 (100%)`**, `CS=101/105 (96.2%)`, `PS=2,027/2,354 (86.1%)`.
  - **Runtime (`p004`–`p018`)**: `fo4_win32_core`, `fo4_win32_io` (`64 KiB` SD read buf), `fo4_crt_bridge`, `fo4_input_time` (`XINPUT1_3` 3 ordinals + `WINMM`), `fo4_rhi` (`deko3d` pools/buffers/dksh/draw calls) — all `-Wall -Wextra -Werror` clean on Switch `devkitA64`.
- **Do not repeat**:
  - Do **NOT** use `aarch64-none-elf` Itanium ABI for `f4_decomp`.
  - Do **NOT** spawn `wsl.exe` per unit — always use `tools/build_f4_obj_wsl.py` inside WSL with ext4 headers.
  - Exclude `??1BSPathingSolution@@QEAA@XZ` from `/alternatename:` (conflicts with embedded `.drectve`).
  - Always inject explicit `layout(binding = N)` before `spirv-cross` combined samplers for `uam`.
- **Exact next step (`p020`)**: Diagnose the last `328` `PS` `uam` compile errors (push toward `99%+`), add `deko3d` texture/sampler descriptor pools (`BC1–BC7`, `RGBA8`) + constant buffers in `platform/rhi_deko3d/`, and start wiring a real `fo4_rhi` textured quad test on Switch hardware!
