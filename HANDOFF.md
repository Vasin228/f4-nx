# Handoff — Fallout 4 Native Switch Port (`fo4-nx`)

- **Current tag**: `p027-boot-chain-link` (pushed to `https://github.com/Vasin228/f4-nx.git`, zero game code/assets tracked).
- **Locked ABI**: **`clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64`**. Exact MSVC struct layout (`0` `static_assert` fails), exact `LLP64`, **`30/30` exact 1:1 MSVC symbol match**.
- **CONFIRMED ON REAL NINTENDO SWITCH HARDWARE (`p024`)**:
  - `qpf=19200000 ram_mb=3285 cores=4 tls_ok=1 crt_ok=1`, `PE OK mapped=59.13 MiB dir64=260313 unresolved=0`, **`[DAT] ok=9701 missing=10 total=9711`**, **`[RHI] init rc=0 buf_rc=0 bc7_rc=0 tex_bytes=65536 gpu_used=66048`**, `shutdown frames=58`.
- **100% of Boot Chain Compiled & Win32 Imports Closed (`p026`–`p027`)**:
  - All 6 boot units (`WinMain` `FUN_140d35930` -> `GameInit` `FUN_140d360a0` -> `InitRenderer` `FUN_140d42310` -> `InitGameData` `FUN_140d3eff0` -> `InitStartCell` `FUN_140d3f5c0` -> `MainLoop` `FUN_140d36d50` -> `Shutdown` `FUN_140d36e50`) linked via `tools/check_boot_link.py`; **all 10 Win32 boot imports implemented** (`fo4_win32_extra.{h,c}` **`ARM64_SWITCH_EXTRA_CC=OK`**).
- **Latest Switch Build (`p025`, `hbmenu` grid-ready)**: `build/switch_app/fo4-nx.nro` (`573,496` B, `SHA256=C6CBCAB9...2FA80`).
- **Shaders (`p022`)**: **`3,893 / 3,932` (`99.01%`)** Maxwell `.dksh` shaders packed in `build/generated/fo4_shaders.pack` (`12.27 MiB`).
- **Exact next step (`p028`)**: Emit an AArch64 COFF shim (`clang -target aarch64-pc-windows-msvc`) exposing `CoInitialize`, `FindWindowA`, `GetActiveWindow`, `PeekMessageA`, `SetUnhandledExceptionFilter`, `Sleep`, etc. mapped to `fo4_win32_*`, and link the **first real `WinMain` PE32+ ARM64 binary**!
