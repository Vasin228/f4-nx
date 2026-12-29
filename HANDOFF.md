# Handoff — Fallout 4 Native Switch Port (`fo4-nx`)

- **Current tag**: `p007-switch-nro-bringup` (pushed to `https://github.com/Vasin228/f4-nx.git`, zero game code/assets tracked).
- **Locked ABI**: **`clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64`**. Exact MSVC struct layout (`0` `static_assert` fails), exact `LLP64`, **`30/30` exact 1:1 MSVC symbol match**.
- **Latest built binary (hardware test pending)**:
  - `build/switch_app/fo4_nx_bringup.nro`: `2026-12-30 00:12:35`, **`254,008` B**, `SHA256=FC2B6D1D6A20422FE8338665018C7CA6AF4663D9F6AFC56B06F271445F7D90AD` (`exit 0`, `-Wall -Wextra -Werror`).
  - Links `libnx` + `libdeko3d` + `fo4_pe_loader` + `fo4_win32_core` + `fo4_win32_io` + `fo4_rhi`.
- **Verified milestones (`p000`–`p007`)**:
  - Compile (`p002`): **`182/200` (`91.0%`)** on `aarch64-pc-windows-msvc`; `385,018` `/alternatename:` aliases; 5-unit `lld-link-18` proof (`15/15` edges resolved).
  - **PE32+ loader (`p003`)**: **`59.13 MiB`** mapped, **`260,313/260,313` `DIR64` relocs (`88,899` data + `171,414` code)**.
  - **Win32 core (`p004`) + I/O/sync (`p005`)**: host tests **PASS**; Switch `libnx` linked into `fo4_nx_bringup.nro` (`memalign` fix applied).
  - **`f4rhi` `deko3d` (`p006`) + `692`-import plan**: [IMPORT_DISPATCH_PLAN.md](docs/IMPORT_DISPATCH_PLAN.md).
- **Do not repeat**:
  - Do **NOT** use `aarch64-none-elf` Itanium ABI for `f4_decomp`.
  - Always pass `/errorlimit:0` to `lld-link-18` when counting unresolved symbols.
  - Switch `newlib` lacks `posix_memalign` — use `memalign` under `#if defined(__SWITCH__)`.
- **Exact next step (`p008`)**: Copy `build/switch_app/fo4_nx_bringup.nro` to `/switch/fo4-nx/`, launch via Title Override (`R` + `A` -> `hbmenu`), verify green screen + `bringup.log` (`260,313` `DIR64` relocs on hardware), then move into full `f4_decomp` headless boot (`P2` RAM gate `<= 2.0 GB`).
