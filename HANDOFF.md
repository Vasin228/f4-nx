# Handoff — Fallout 4 Native Switch Port (`fo4-nx`)

- **Current tag**: `p007b-hw-verified` (pushed to `https://github.com/Vasin228/f4-nx.git`, zero game code/assets tracked).
- **Locked ABI**: **`clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64`**. Exact MSVC struct layout (`0` `static_assert` fails), exact `LLP64`, **`30/30` exact 1:1 MSVC symbol match**.
- **Verified on real Nintendo Switch hardware (`p007b`)**:
  - `fo4_nx_bringup.nro` (`254,008` B, `SHA256=FC2B6D1D6A20422FE8338665018C7CA6AF4663D9F6AFC56B06F271445F7D90AD`) deployed via `sys-autopilot-plus` (`100%` remote hash match).
  - **GREEN screen confirmed on Switch**: `libnx` + `libdeko3d` + `fo4_rhi` live output AND `fo4_pe_load("sdmc:/Fallout 4 GOTY/Fallout4.exe")` succeeded (`59.13 MiB` mapped + `260,313` `DIR64` relocs patched on console).
  - Note: launch via Files browser in 4IFIR `hbmenu` until icon/forwarder is added. `fo4_win32_io.c` patched to restrict `64 KiB` `_IOFBF` to read-only handles (rebuilt in `p008`).
- **Do not repeat**:
  - Do **NOT** use `aarch64-none-elf` Itanium ABI for `f4_decomp`.
  - Do **NOT** apply `_IOFBF` `64 KiB` buffering to write/log handles on Switch.
  - Always pass `/errorlimit:0` to `lld-link-18` when counting unresolved symbols.
- **Exact next step (`p008`)**: Bridge `CRT`/`MSVCR110` (`338` imports) + `267,480` data symbols toward headless `f4_decomp` startup (`P2` RAM gate `<= 2.0 GB`).
