# Handoff — Fallout 4 Native Switch Port (`fo4-nx`)

- **Current tag**: `p006-rhi-and-imports` (pushed to `https://github.com/Vasin228/f4-nx.git`, zero game code/assets tracked).
- **Locked ABI**: **`clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64`**. Exact MSVC struct layout (`0` `static_assert` fails), exact `LLP64`, **`30/30` exact 1:1 MSVC symbol match**.
- **Verified milestones (`p000`–`p006`)**:
  - Compile (`p002`): **`182/200` (`91.0%`)** on `aarch64-pc-windows-msvc`; `DirectXMath` NEON + `xapo.h` + `windows.h`.
  - Linker (`p002`): **`385,018` `/alternatename:` aliases** (`1.98 s`); 5-unit `lld-link-18` proof resolved **`15/15` cross-unit edges (`158 -> 143`)**.
  - **PE32+ loader (`p003`)**: **`59.13 MiB`** mapped, **`260,313/260,313` `DIR64` relocs (`88,899` data + `171,414` code, `0` skipped/`0` other)**, `ARM64_CC=OK`.
  - **Win32 core (`p004`)**: `CRITICAL_SECTION`, lazy `SRWLOCK`, 128-slot `TLS`, `QPC`/`QPF` (`19.2 MHz`), `VirtualAlloc`/`Free`/`Protect`, `GetLastError` -> host **PASS**, Switch `libnx` **`ARM64_SWITCH_CC=OK`**.
  - **Win32 I/O & sync (`p005`)**: unified `HANDLE` table, `64 KiB`-buffered SD I/O, `Event`, `CreateThread`, timed `WaitForSingleObject` -> host **PASS**, Switch `libnx` **`ARM64_SWITCH_IO_CC=OK`**.
  - **`f4rhi` `deko3d` + 692-import plan (`p006`)**: `platform/rhi_deko3d/fo4_rhi.{h,c}` compiles `-Wall -Wextra -Werror` against real `libdeko3d` (**`ARM64_DEKO3D_CC=OK`**); [IMPORT_DISPATCH_PLAN.md](docs/IMPORT_DISPATCH_PLAN.md) classifies all `692` imports (`CRT_MAP=338`, `WIN32_TODO=180`, `DISABLED_OPTIONAL=113`, `WIN32_CORE_READY=38`, `AUDIO_INPUT=21`, `RHI_DEKO3D=2`).
- **Do not repeat**:
  - Do **NOT** use `aarch64-none-elf` Itanium ABI for `f4_decomp`.
  - Always pass `/errorlimit:0` to `lld-link-18` when counting unresolved symbols.
  - `-D__alignof=alignof` alone does NOT fix `shared_ptr_base.h:327` or `hkPlanarPrelude.h:7020`.
- **Exact next step (`p007`)**: Build our first real linkable Switch `.nro` host shell (`platform/switch_app/main.c` + `Makefile`) linking `libnx` + `libdeko3d` + `fo4_pe_loader` + `fo4_win32_core` + `fo4_win32_io` + `fo4_rhi`, with `[BUILD PROOF]` (`elf2nro`, size, SHA-256).
