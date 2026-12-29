# Handoff — Fallout 4 Native Switch Port (`fo4-nx`)

- **Current tag**: `p020-3893-shaders-99pct` (pushed to `https://github.com/Vasin228/f4-nx.git`, zero game code/assets tracked).
- **Locked ABI**: **`clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64`**. Exact MSVC struct layout (`0` `static_assert` fails), exact `LLP64`, **`30/30` exact 1:1 MSVC symbol match**.
- **Verified on real Nintendo Switch hardware (`p007b`)**:
  - `fo4_nx_bringup.nro` (`254,008` B, `SHA256=FC2B6D1D...7D90AD`) -> **GREEN screen confirmed on Switch** (`libnx` + `libdeko3d` + `fo4_pe_load("sdmc:/Fallout 4 GOTY/Fallout4.exe")` OK). Write-buffering fix applied in `fo4_win32_io.c` (rebuilt next NRO).
- **Core Stack Verified**:
  - **Code (`p014`–`p017`)**: **`25,010 / 27,045` (`92.5%`)** real AArch64 COFF `.obj` (`259 MB`); `9.8 s` full `lld-link-18` dry-run (`0` mangled C++ undefs, `0` `import_dll` undefs, **`9,701 / 9,711` (`99.90%`)** `DAT_*` live-verified against `Fallout4.exe`).
  - **Shaders (`p020`)**: **`3,893 / 3,932` (`99.01%`, `21 MB`)** real Fallout 4 DXBC shaders -> Switch Maxwell `.dksh` via `tools/dxbc_to_dksh.py` in **`32.1 s`** (`VS=1,335/1,335 100%`, `HS=69/69 100%`, `DS=69/69 100%`, `PS=2,319/2,354 98.5%`, `CS=101/105 96.2%`; only `39` left!).
  - **Runtime (`p004`–`p020`)**: `fo4_win32_core`, `fo4_win32_io` (`64 KiB` SD read buf), `fo4_crt_bridge`, `fo4_input_time` (`XINPUT1_3` 3 ordinals + `WINMM`), `fo4_rhi` (`deko3d` pools/buffers/`BC1–BC7` textures/CBs/`.dksh`/draw calls) — all `-Wall -Wextra -Werror` clean on Switch `devkitA64`.
- **Do not repeat**:
  - Do **NOT** use `aarch64-none-elf` Itanium ABI for `f4_decomp`.
  - Do **NOT** spawn `wsl.exe` per unit — always use `tools/build_f4_obj_wsl.py` inside WSL with ext4 headers.
  - Exclude `??1BSPathingSolution@@QEAA@XZ` from `/alternatename:` (conflicts with embedded `.drectve`).
  - Always inject explicit `layout(binding = N)` and strip `GL_ARB_derivative_control` for `uam`.
  - On Switch `deko3d`, BC7 enum is `DkImageFormat_RGBA_BC7_Unorm`.
- **Exact next step (`p021`)**: Add `deko3d` image/sampler descriptor sets + real shader/texture draw test into `fo4_nx_bringup.nro` (picking up `fo4_win32_io.c` write-buffering fix!), deploy via `sys-autopilot-plus`, and verify on Switch hardware!
