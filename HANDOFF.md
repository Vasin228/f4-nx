# Handoff — Fallout 4 Native Switch Port (`fo4-nx`)

- **Current tag**: `p008-crt-and-data-bridge` (pushed to `https://github.com/Vasin228/f4-nx.git`, zero game code/assets tracked).
- **Locked ABI**: **`clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64`**. Exact MSVC struct layout (`0` `static_assert` fails), exact `LLP64`, **`30/30` exact 1:1 MSVC symbol match**.
- **Verified on real Nintendo Switch hardware (`p007b`)**:
  - `fo4_nx_bringup.nro` (`254,008` B, `SHA256=FC2B6D1D...7D90AD`) -> **GREEN screen confirmed on Switch** (`libnx` + `libdeko3d` + `fo4_pe_load("sdmc:/Fallout 4 GOTY/Fallout4.exe")` OK). Write-buffering fix applied in `fo4_win32_io.c` (rebuilt next NRO).
- **Verified `p008` milestones**:
  - **`tools/gen_data_sym_table.py`** ([DATA_BRIDGE_PLAN.md](docs/DATA_BRIDGE_PLAN.md), `1.28 s`): **`323,154 / 324,183` (`99.68%`)** non-code data refs live inside `fo4_pe_loader`'s `59.13 MiB` (`38,327` `.rdata` + `50,512` `.data` unique VAs; `outside` = only `2` unique VAs such as `__ImageBase = 0x140000000`).
  - **`platform/crt_compat/fo4_crt_bridge.{h,c}`**: `_aligned_malloc`/`_aligned_free`, `_stricmp`/`_strnicmp`, `_strdup`, `memcpy_s`/`memmove_s`/`strcpy_s`/`strncpy_s`/`strcat_s`, `_vsnprintf_s`/`_snprintf_s`, `_time64` -> host **PASS**, Switch `libnx` **`ARM64_SWITCH_CRT_CC=OK`**.
- **Do not repeat**:
  - Do **NOT** use `aarch64-none-elf` Itanium ABI for `f4_decomp`.
  - Do **NOT** apply `_IOFBF` `64 KiB` buffering to write/log handles on Switch.
  - `-D__alignof=alignof` alone does NOT fix `shared_ptr_base.h:327` or `hkPlanarPrelude.h:7020`.
- **Exact next step (`p009`)**: Fix the exact error in `shared_ptr_base.h:327` (`4x`) & `hkPlanarPrelude.h:7020` (`2x`) by inspecting full Clang diagnostics, then add incremental parallel builder `tools/build_all_f4_obj.py`.
