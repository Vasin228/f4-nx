# Handoff — Fallout 4 Native Switch Port (`fo4-nx`)

- **Current tag**: `p023-win32-extra-and-audit` (pushed to `https://github.com/Vasin228/f4-nx.git`, zero game code/assets tracked).
- **Locked ABI**: **`clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64`**. Exact MSVC struct layout (`0` `static_assert` fails), exact `LLP64`, **`30/30` exact 1:1 MSVC symbol match**.
- **Ready Switch Artifacts (NOT auto-deployed — user deploys via autopilot)**:
  - **`build/switch_app/fo4_nx_bringup.nro`**: **`573,496` B**, `SHA256=18C2C873338BB883951A1CE37B9992D79DB65C3321EEEC827B2940DDBB4438B3` (links all 8 modules: `libnx` + `libdeko3d` + `fo4_pe_loader` + `fo4_dat_bridge` + `fo4_win32_core` + `fo4_win32_io` + `fo4_input_time` + `fo4_crt_bridge` + `fo4_rhi` with `BC7` + VB + flushed `bringup.log`).
  - **`build/generated/fo4_shaders.pack`**: **`12.27 MiB`** (`3,893` real Fallout 4 Maxwell `.dksh` shaders in single 256-byte-aligned `F4SH` archive; loader `fo4_shader_pack.{h,c}` **`ARM64_SHADER_PACK_CC=OK`**).
- **Whole-Game Progress Summary**:
  - **Code**: **`25,010 / 27,045` (`92.5%`)** real AArch64 COFF `.obj` (`259 MB`, `/home/vasin/.cache/fo4-nx-obj`); `9.8 s` full `lld-link-18` dry-run (`0` mangled C++ undefs, `0` `import_dll` undefs, **`9,701 / 9,711` (`99.90%`)** `DAT_*` live-verified).
  - **Shaders**: **`3,893 / 3,932` (`99.01%`)** real Fallout 4 DXBC shaders -> Switch Maxwell `.dksh` (`VS=100%`, `HS=100%`, `DS=100%`, `PS=98.5%`, `CS=96.2%`).
  - **Runtime (`-Wall -Wextra -Werror` on host + Switch `devkitA64`)**: `fo4_pe_loader`, `fo4_win32_core`, `fo4_win32_io`, `fo4_win32_extra`, `fo4_input_time` (`XINPUT1_3` + `WINMM`), `fo4_crt_bridge`, `fo4_rhi` (`deko3d` + `BC1–BC7` + CBs + `.dksh` + draw calls), `fo4_shader_pack`.
- **Exact next step (`p024`)**: User deploys `fo4_nx_bringup.nro` (+ `fo4_shaders.pack` optionally) via autopilot and checks `bringup.log` (`[DAT] ok=9701 missing=10`, `[RHI] buf_rc=0 bc7_rc=0`), then wire `D3D11CreateDeviceAndSwapChain` + `CreateDXGIFactory` + `fo4_win32_extra` into the linked `f4_decomp` `P2` target!
