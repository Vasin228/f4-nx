# Handoff — Fallout 4 Native Switch Port (`fo4-nx`)

- **Current tag**: `p018-rhi-draws-and-uam` (pushed to `https://github.com/Vasin228/f4-nx.git`, zero game code/assets tracked).
- **Locked ABI**: **`clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64`**. Exact MSVC struct layout (`0` `static_assert` fails), exact `LLP64`, **`30/30` exact 1:1 MSVC symbol match**.
- **Verified on real Nintendo Switch hardware (`p007b`)**:
  - `fo4_nx_bringup.nro` (`254,008` B, `SHA256=FC2B6D1D...7D90AD`) -> **GREEN screen confirmed on Switch** (`libnx` + `libdeko3d` + `fo4_pe_load("sdmc:/Fallout 4 GOTY/Fallout4.exe")` OK). Write-buffering fix applied in `fo4_win32_io.c` (rebuilt next NRO).
- **Verified `p018` milestones**:
  - **`platform/rhi_deko3d/fo4_rhi.{h,c}`**: GPU pool allocator (`DkMemBlockFlags_Code`), buffers, `.dksh` shaders (`_Static_assert` `DkShader`), shader/VB bind & `dkCmdBufDraw` -> **`HOST_RHI_CC=OK`**, **`ARM64_DEKO3D_RHI_CC=OK`** (`-Wall -Wextra -Werror`).
  - **Shader toolchain**: `uam` verified end-to-end (`pass_vs.dksh` + `pass_ps.dksh`, `512` B each). Ubuntu 24.04 apt has `libvkd3d-dev`/`libvkd3d-shader1` and `spirv-cross` (not installed yet).
- **Do not repeat**:
  - Do **NOT** use `aarch64-none-elf` Itanium ABI for `f4_decomp`.
  - Do **NOT** spawn `wsl.exe` per unit — always use `tools/build_f4_obj_wsl.py` inside WSL with ext4 headers.
  - Exclude `??1BSPathingSolution@@QEAA@XZ` from `/alternatename:` (conflicts with embedded `.drectve`).
- **Exact next step (`p019`)**: Install `libvkd3d-dev` + `spirv-cross` in WSL, write `tools/dxbc_to_dksh.py`, and convert real Fallout 4 VS/PS shaders from `build/shaders_raw/Shaders011.fxp` (`3,932` DXBC blobs) -> Maxwell `.dksh`!
