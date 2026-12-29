# Handoff — Fallout 4 Native Switch Port (`fo4-nx`)

- **Current tag**: `p029-full-coff-shims` (pushed to `https://github.com/Vasin228/f4-nx.git`, zero game code/assets tracked).
- **Locked ABI**: **`clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64`**. Exact MSVC struct layout (`0` `static_assert` fails), exact `LLP64`, **`30/30` exact 1:1 MSVC symbol match**.
- **CONFIRMED ON REAL NINTENDO SWITCH HARDWARE (`p024`)**:
  - `qpf=19200000 ram_mb=3285 cores=4 tls_ok=1 crt_ok=1`, `PE OK mapped=59.13 MiB dir64=260313 unresolved=0`, **`[DAT] ok=9701 missing=10 total=9711`**, **`[RHI] init rc=0 buf_rc=0 bc7_rc=0 tex_bytes=65536 gpu_used=66048`**, `shutdown frames=58`.
- **Full-Game Link Progress (`p026`–`p029`, `25,013` `.obj` in `10.8 s`)**:
  - `fo4_win32_coff_shim.c` (`7.7 KB`) + `fo4_disabled_middleware.c` (`3.3 KB`, `55` optional DLL imports disabled) -> **`other_c_or_win32` dropped `328 -> 214` (`-114` real symbols!)** (`77` `fo4_*` refs ready to link).
  - **`win32_boot_remaining = 0`** across all 6 boot-chain units (`WinMain` -> `GameInit` -> `InitRenderer` -> `InitGameData` -> `InitStartCell` -> `MainLoop` -> `Shutdown`).
- **Latest Switch Build (`p025`, `hbmenu` grid-ready)**: `build/switch_app/fo4-nx.nro` (`573,496` B, `SHA256=C6CBCAB9...2FA80`).
- **Shaders (`p022`)**: **`3,893 / 3,932` (`99.01%`)** Maxwell `.dksh` shaders packed in `build/generated/fo4_shaders.pack` (`12.27 MiB`).
- **Exact next step (`p030`)**: Knock down the remaining `214` real Win32 symbols (`FindFirstFileA/Next/Close`, `CreateMutexA`, `CreateSemaphoreA/W`, `GetModuleFileNameA`, `GetLocalTime`, `GetUserNameA`, `GetDriveTypeA`, `GetLogicalDriveStringsA`, `DebugBreak`) + `D3D11CreateDeviceAndSwapChain` / `CreateDXGIFactory` toward a real linked `P2` game binary!
