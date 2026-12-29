# Handoff — Fallout 4 Native Switch Port (`fo4-nx`)

- **Current tag**: `p026-winmain-chain-compiled` (pushed to `https://github.com/Vasin228/f4-nx.git`, zero game code/assets tracked).
- **Locked ABI**: **`clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64`**. Exact MSVC struct layout (`0` `static_assert` fails), exact `LLP64`, **`30/30` exact 1:1 MSVC symbol match**.
- **CONFIRMED ON REAL NINTENDO SWITCH HARDWARE (`p024`)**:
  - `qpf=19200000 ram_mb=3285 cores=4 tls_ok=1 crt_ok=1`, `PE OK mapped=59.13 MiB dir64=260313 unresolved=0`, **`[DAT] ok=9701 missing=10 total=9711`**, **`[RHI] init rc=0 buf_rc=0 bc7_rc=0 tex_bytes=65536 gpu_used=66048`**, `shutdown frames=58`.
- **100% of Fallout 4's Boot Chain Compiled (`p026`, `25,011` `.obj` total)**:
  - `WinMain` (`FUN_140d35930`), **`GameInit` (`FUN_140d360a0`) + `MainLoop` (`FUN_140d36d50`)**, `Main::Shutdown` (`FUN_140d36e50`), `Main_InitRenderer` (`FUN_140d42310`), `Main_InitGameData` (`FUN_140d3eff0`), `Main_InitStartCell` (`FUN_140d3f5c0`).
- **Latest Switch Build (`p025`, `hbmenu` grid-ready)**: `build/switch_app/fo4-nx.nro` (`573,496` B, `SHA256=C6CBCAB9...2FA80`).
- **Shaders (`p022`)**: **`3,893 / 3,932` (`99.01%`)** Maxwell `.dksh` shaders packed in `build/generated/fo4_shaders.pack` (`12.27 MiB`).
- **Exact next step (`p027`)**: Link the `6`-unit boot chain with `lld-link-18 /machine:arm64` + `fo4_win32_*` + `fo4_crt_bridge` + `fo4_rhi` (`D3D11CreateDeviceAndSwapChain` / `CreateDXGIFactory`) toward real `WinMain` execution (`P2`)!
