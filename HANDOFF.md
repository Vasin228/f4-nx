# Handoff — Fallout 4 Native Switch Port (`fo4-nx`)

- **Current tag**: `p003-pe-loader` (pushed to `https://github.com/Vasin228/f4-nx.git`, zero game code/assets tracked).
- **Locked ABI**: **`clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64`**. Exact MSVC struct layout (`0` `static_assert` fails), exact `LLP64`, **`30/30` exact 1:1 MSVC symbol match**.
- **Verified `p002` + `p003` milestones**:
  - Compile: **`182/200` (`91.0%`)** on `aarch64-pc-windows-msvc`; `DirectXMath` NEON + `xapo.h` + `windows.h` updates in place.
  - Linker aliases (`tools/gen_link_aliases.py`): **`385,018` `/alternatename:` aliases** (`1.98 s`); 5-unit `lld-link-18` proof resolved **`15/15` cross-unit edges (`158 -> 143`)**.
  - **PE32+ data loader (`platform/pe_loader/fo4_pe_loader.{h,c}`)** verified `-Wall -Wextra -Werror` on host Clang AND Switch `devkitA64` (`ARM64_CC=OK`): **`59.13 MiB`** mapped (`.rdata` `10.70 MiB`, `.data` `48.42 MiB` virtual / `2.01 MiB` raw, `.tls` `13,681` B), **`260,313/260,313` `DIR64` relocs (`88,899` data rebased + `171,414` code patched, `0` skipped/`0` other/`0` unsupported)**, `DAT_142c489e8[0]` vtable verified.
- **Do not repeat**:
  - Do **NOT** use `aarch64-none-elf` Itanium ABI for `f4_decomp` (breaks `ReferenceEffect` / `NavMeshSearchClosePoint` layouts).
  - Always pass `/errorlimit:0` to `lld-link-18` when counting unresolved symbols.
  - Always include `sse2neon.h` via `fo4_sse2neon.h`; guard `_Interlocked*` with `#if !defined(_MSC_VER)`.
- **Exact next step (`p004`)**: Fix the `6x` `__alignof(...)` errors (`shared_ptr_base.h:327` `4x`, `hkPlanarPrelude.h:7020` `2x`) toward `~190/200` (`95%`), build the `267,480` data-symbol table hook into `fo4_pe_loader`, and start wiring `platform/win32_compat/` for the `151` `KERNEL32` + `MSVCR110` core imports.
