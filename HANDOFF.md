# Handoff — Fallout 4 Native Switch Port (`fo4-nx`)

- **Current tag**: `p022-shader-pack-12mb` (pushed to `https://github.com/Vasin228/f4-nx.git`, zero game code/assets tracked).
- **Locked ABI**: **`clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64`**. Exact MSVC struct layout (`0` `static_assert` fails), exact `LLP64`, **`30/30` exact 1:1 MSVC symbol match**.
- **Verified Switch Binary Ready for User Autopilot Deploy (`p021`)**:
  - `build/switch_app/fo4_nx_bringup.nro`: **`573,496` B**, `SHA256=18C2C873338BB883951A1CE37B9992D79DB65C3321EEEC827B2940DDBB4438B3` (links all 8 modules: `libnx` + `libdeko3d` + `fo4_pe_loader` + `fo4_dat_bridge` + `fo4_win32_core` + `fo4_win32_io` + `fo4_input_time` + `fo4_crt_bridge` + `fo4_rhi`).
- **Core Stack Verified**:
  - **Code (`p014`–`p017`)**: **`25,010 / 27,045` (`92.5%`)** AArch64 COFF `.obj` (`259 MB`); `9.8 s` full `lld-link-18` dry-run (`0` mangled C++ undefs, **`9,701 / 9,711` (`99.90%`)** `DAT_*` live-verified).
  - **Shaders (`p020`–`p022`)**: **`3,893 / 3,932` (`99.01%`)** real Fallout 4 shaders -> Switch Maxwell `.dksh` packed into **ONE `12.27 MiB` `F4SH` file** (`build/generated/fo4_shaders.pack`, loader `fo4_shader_pack.{h,c}` **`ARM64_SHADER_PACK_CC=OK`**).
- **Exact next step (`p023`)**: Audit the remaining `other_c_or_win32` (`328`) list into clean buckets (disabled optional vs real Win32 vs `FUN_*`-named helpers) and wire `platform/win32_compat/fo4_link_shim.c` toward linking the real game!
