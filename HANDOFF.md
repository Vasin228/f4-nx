# Handoff — Fallout 4 Native Switch Port (`fo4-nx`)

- **Current tag**: `p025-diamondnx-recon-and-grid` (pushed to `https://github.com/Vasin228/f4-nx.git`, zero game code/assets tracked).
- **Locked ABI**: **`clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64`**. Exact MSVC struct layout (`0` `static_assert` fails), exact `LLP64`, **`30/30` exact 1:1 MSVC symbol match**.
- **Reference repo (untracked)**: `vendor/diamondnx` (`jose-guilherme93/diamondnx`, `5cd6f379`, `CC0-1.0`) — see [BOOT_CHAIN_MAP.md](docs/BOOT_CHAIN_MAP.md) for exact `WinMain`/`GameInit`/`InitRenderer`/`InitGameData` addresses.
- **Confirmed on real Nintendo Switch hardware (`p024`)**:
  - `qpf=19200000 ram_mb=3285 cores=4 tls_ok=1 crt_ok=1`, `PE OK mapped=59.13 MiB dir64=260313 unresolved=0`, **`[DAT] ok=9701 missing=10 total=9711`**, **`[RHI] init rc=0 buf_rc=0 bc7_rc=0 tex_bytes=65536 gpu_used=66048`**, `shutdown frames=58`.
- **Latest Switch Build (`p025`, `hbmenu` grid-ready)**:
  - `build/switch_app/fo4-nx.nro` (`573,496` B, `SHA256=C6CBCAB9...2FA80`, matches `sdmc:/switch/fo4-nx/` folder name!).
- **Code & Shaders**: **`25,010 / 27,045` (`92.5%`)** real AArch64 COFF `.obj` (`259 MB`); **`3,893 / 3,932` (`99.01%`)** Maxwell `.dksh` shaders packed in `build/generated/fo4_shaders.pack` (`12.27 MiB`).
- **Exact next step (`p026`)**: Start wiring & linking real `WinMain` (`FUN_140d35930`) / `GameInit` (`FUN_140d360a0`) slice using our `MSVC ABI` `.obj` cache + `fo4_pe_loader` + `fo4_win32_*` + `fo4_rhi` (`deko3d`).
