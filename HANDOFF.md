# Handoff — Fallout 4 Native Switch Port (`fo4-nx`)

- **Current tag**: `p004-win32-core` (pushed to `https://github.com/Vasin228/f4-nx.git`, zero game code/assets tracked).
- **Locked ABI**: **`clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64`**. Exact MSVC struct layout (`0` `static_assert` fails), exact `LLP64`, **`30/30` exact 1:1 MSVC symbol match**.
- **Verified milestones (`p000`–`p004`)**:
  - Compile (`p002`): **`182/200` (`91.0%`)** on `aarch64-pc-windows-msvc`; `DirectXMath` NEON + `xapo.h` + `windows.h`.
  - Linker (`p002`): **`385,018` `/alternatename:` aliases** (`1.98 s`); 5-unit `lld-link-18` proof resolved **`15/15` cross-unit edges (`158 -> 143`)**.
  - **PE32+ loader (`p003`)**: **`59.13 MiB`** mapped, **`260,313/260,313` `DIR64` relocs (`88,899` data + `171,414` code, `0` skipped/`0` other)**, `ARM64_CC=OK`.
  - **Win32 core (`p004`, `platform/win32_compat/fo4_win32_core.{h,c}`)**: `CRITICAL_SECTION`, lazy `SRWLOCK`, 128-slot `TLS`, `QPC`/`QPF` (`19.2 MHz` `armGetSystemTick()` on Switch), `VirtualAlloc`/`Free`/`Protect`, `GetLastError` -> host test **PASS (`counter=4000, tls_ok=4/4`)**, Switch `libnx` **`ARM64_SWITCH_CC=OK`**.
- **Do not repeat**:
  - Do **NOT** use `aarch64-none-elf` Itanium ABI for `f4_decomp` (breaks `ReferenceEffect` / `NavMeshSearchClosePoint`).
  - Always pass `/errorlimit:0` to `lld-link-18` when counting unresolved symbols.
  - `-D__alignof=alignof` alone does NOT fix `shared_ptr_base.h:327` or `hkPlanarPrelude.h:7020`.
- **Exact next step (`p005`)**: Add Win32 file I/O + event/thread `HANDLE` table (`CreateFileA`, `ReadFile`, `WriteFile`, `SetFilePointerEx`, `GetFileSizeEx`, `CreateEventA`, `CreateThread`, `WaitForSingleObject`) to `platform/win32_compat/` with buffered SD reads (`64 KB+`) and host+ARM64 tests.
