# Handoff — Fallout 4 Native Switch Port (`fo4-nx`)

- **Current tag**: `p005-win32-io-sync` (pushed to `https://github.com/Vasin228/f4-nx.git`, zero game code/assets tracked).
- **Locked ABI**: **`clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64`**. Exact MSVC struct layout (`0` `static_assert` fails), exact `LLP64`, **`30/30` exact 1:1 MSVC symbol match**.
- **Verified milestones (`p000`–`p005`)**:
  - Compile (`p002`): **`182/200` (`91.0%`)** on `aarch64-pc-windows-msvc`; `DirectXMath` NEON + `xapo.h` + `windows.h`.
  - Linker (`p002`): **`385,018` `/alternatename:` aliases** (`1.98 s`); 5-unit `lld-link-18` proof resolved **`15/15` cross-unit edges (`158 -> 143`)**.
  - **PE32+ loader (`p003`)**: **`59.13 MiB`** mapped, **`260,313/260,313` `DIR64` relocs (`88,899` data + `171,414` code, `0` skipped/`0` other)**, `ARM64_CC=OK`.
  - **Win32 core (`p004`)**: `CRITICAL_SECTION`, lazy `SRWLOCK`, 128-slot `TLS`, `QPC`/`QPF` (`19.2 MHz` Switch), `VirtualAlloc`/`Free`/`Protect`, `GetLastError` -> host **PASS**, Switch `libnx` **`ARM64_SWITCH_CC=OK`**.
  - **Win32 I/O & sync (`p005`, `platform/win32_compat/fo4_win32_io.{h,c}`)**: unified `HANDLE` table, `64 KiB`-buffered SD file I/O (`\`->`/`), manual/auto-reset `Event`, `CreateThread`, timed `WaitForSingleObject` -> host **PASS (`bytes=26, result=1234`)**, Switch `libnx` **`ARM64_SWITCH_IO_CC=OK`**.
- **Do not repeat**:
  - Do **NOT** use `aarch64-none-elf` Itanium ABI for `f4_decomp`.
  - Always pass `/errorlimit:0` to `lld-link-18` when counting unresolved symbols.
  - `-D__alignof=alignof` alone does NOT fix `shared_ptr_base.h:327` or `hkPlanarPrelude.h:7020`.
- **Exact next step (`p006`)**: Create `platform/rhi_deko3d/` minimal `f4rhi` D3D11 -> `deko3d` backend skeleton (verified compiling against `libdeko3d.a`) and build the `692`-entry import dispatch table (`private/pe_imports.json`) linking game imports to `platform/win32_compat/` + `f4rhi`.
