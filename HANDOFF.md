# Handoff — Fallout 4 Native Switch Port (`fo4-nx`)

- **Current tag**: `p028-win32-coff-shim` (pushed to `https://github.com/Vasin228/f4-nx.git`, zero game code/assets tracked).
- **Locked ABI**: **`clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64`**. Exact MSVC struct layout (`0` `static_assert` fails), exact `LLP64`, **`30/30` exact 1:1 MSVC symbol match**.
- **CONFIRMED ON REAL NINTENDO SWITCH HARDWARE (`p024`)**:
  - `qpf=19200000 ram_mb=3285 cores=4 tls_ok=1 crt_ok=1`, `PE OK mapped=59.13 MiB dir64=260313 unresolved=0`, **`[DAT] ok=9701 missing=10 total=9711`**, **`[RHI] init rc=0 buf_rc=0 bc7_rc=0 tex_bytes=65536 gpu_used=66048`**, `shutdown frames=58`.
- **Boot Chain Link Progress (`p026`–`p028`)**:
  - All 6 boot units compiled (`WinMain`, `GameInit`/`MainLoop`, `Shutdown`, `InitRenderer`, `InitGameData`, `InitStartCell`).
  - `fo4_win32_coff_shim.c` (`SHIM_COFF_CC=OK`, `1,383` B) routes **`10/10` Win32 boot imports (`win32_boot_remaining = 0`)** cleanly to `fo4_*` runtime!
- **Latest Switch Build (`p025`, `hbmenu` grid-ready)**: `build/switch_app/fo4-nx.nro` (`573,496` B, `SHA256=C6CBCAB9...2FA80`).
- **Shaders (`p022`)**: **`3,893 / 3,932` (`99.01%`)** Maxwell `.dksh` shaders packed in `build/generated/fo4_shaders.pack` (`12.27 MiB`).
- **Exact next step (`p029`)**: Build `platform/win32_compat/fo4_disabled_middleware.c` (`55` disabled optional imports: `Bink*`, `GFSDK_*`, `SteamAPI_*`, `WinHttp*`, `nvTools*`, `flex*`) + expand `fo4_win32_coff_shim.c` for all ready `fo4_win32_*` / `fo4_crt_bridge` / `fo4_input_time` symbols, and re-run `dry_run_full_link.py`!
