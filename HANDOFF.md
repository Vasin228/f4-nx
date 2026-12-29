# Handoff — Fallout 4 Native Switch Port (`fo4-nx`)

- **Current tag**: `p024-hw-log-verified` (pushed to `https://github.com/Vasin228/f4-nx.git`, zero game code/assets tracked).
- **Locked ABI**: **`clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64`**. Exact MSVC struct layout (`0` `static_assert` fails), exact `LLP64`, **`30/30` exact 1:1 MSVC symbol match**.
- **CONFIRMED ON REAL NINTENDO SWITCH HARDWARE (`p024`, live `bringup.log`)**:
  - `qpf=19200000 ram_mb=3285 cores=4 tls_ok=1 crt_ok=1`
  - `PE OK mapped=59.13 MiB dir64=260313 data_rebased=88899 code_patched=171414 unresolved=0`
  - **`[DAT] ok=9701 missing=10 total=9711`** (`99.90%` live on Switch RAM!)
  - **`[RHI] init rc=0 buf_rc=0 bc7_rc=0 tex_bytes=65536 gpu_used=66048`**
  - `shutdown frames=58` (clean `XINPUT1_3` `+` exit + flushed SD log!)
- **Staged on Switch SD (`100%` SHA-256 matched)**:
  - `/switch/fo4-nx/fo4_nx_bringup.nro` (`573,496` B) + `/switch/fo4-nx/fo4_shaders.pack` (`12.27 MiB`, `3,893` real Maxwell `.dksh` shaders = **`99.01%`** of Fallout 4!).
- **Code Status**: **`25,010 / 27,045` (`92.5%`)** real AArch64 COFF `.obj` (`259 MB`); `9.8 s` full `lld-link-18` dry-run (`0` mangled C++ undefs, `0` `import_dll` undefs).
- **Exact next step (`p025`)**: Rename `.nro` to `fo4-nx.nro` (shows in `hbmenu` main grid!), wire `D3D11CreateDeviceAndSwapChain` + `CreateDXGIFactory` + `fo4_win32_extra` + `fo4_disabled_middleware`, and start linking the real `f4_decomp` `main()` executable (`P2` -> `P3` first game frame!).
