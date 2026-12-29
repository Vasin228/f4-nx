# Fallout 4 Switch Port (`fo4-nx`) — MODLOG

## Milestone Summary

| Part | Tag | Status | Key Metrics |
|---|---|---|---|
| Part 0 | `p000-recon` | Verified Locally | Repo scaffolded, `f4_decomp` (`c02bbe96`) audited (`27,169` files, `15.09M` lines), `Fallout4.exe` `1.10.163.0` `16/16` probes matched, AArch64 slice **18/30** compiling (`7/12` fails = `operator new` `LLP64`/`LP64`) |

---

## `2026-12-29` — Part 0 (`p000-recon`): Repo Init, Full Portability Audit & First AArch64 Slice

- **Environment & Inputs**:
  - Local PC game: `Fallout4.exe` `1.10.163.0` (`65,319,936` B, SHA-256 `5B2A58004F1856E51235132AB304B20C1434017067703E4282E8B0D5BC539623`), **16/16** `build/image_check.json` probes matched (`need 15`).
  - Upstream clones (untracked in `vendor/`): `momusdigital/f4_decomp` (`c02bbe966802de1ffd6f435588c60ced9018cb9c`, CC0-1.0), `DLTcollab/sse2neon` (`2272251cc3ad9cba8b8c47c4065811cfb396b802`, MIT).
  - Reference repos checked: `momusdigital/f4_decomp_exe` (confirms original PE data sections stay in user EXE), `theSchizz92/Fallout4-RT` (`f4rhi-1.3`, CC0-1.0, D3D11 -> DX12 RHI swap).
  - WSL Ubuntu 24.04 toolchain: `devkitA64` `aarch64-none-elf-c++ 15.2.0`, `Ubuntu clang++ 18.1.3`, `libnx.a` (`2026-02-04`), `libdeko3d.a` (`2023-11-26`), `uam`, `10` CPU threads, `10 GiB` RAM + `8 GiB` swap.
- **PE32+ Findings (`tools/inspect_pe_imports.py` -> `docs/PE_IMPORTS.md`, `private/pe_imports.json`)**:
  - `ImageBase = 0x140000000`, `SizeOfImage = 0x6cb9000` (`108.7 MiB`), `Entry = 0x142937000`.
  - `.text` `44.04 MiB`, `.rdata` `10.70 MiB`, `.data` `48.42 MiB` virtual (`2.01 MiB` raw), `.tls` `13 KiB`, `.pdata` `3.33 MiB`, `.reloc` **`260,313` `DIR64` (`other=0`)**.
  - **692 imports / 26 DLLs**: `MSVCR110` (`243`), `KERNEL32` (`151`), `MSVCP110` (`95`), `USER32` (`42`), `WS2_32` (`31`), `WINHTTP` (`14`), `bink2w64` (`12`), `HID` (`12`), `steam_api64` (`10`), `ole32` (`10`), GameWorks (`45` total), `d3d11.dll` (**1**), `dxgi.dll` (**1**). Havok and Scaleform are statically linked inside `Fallout4.exe`.
- **Full Audit (`tools/audit_f4_decomp.py` -> `docs/F4_DECOMP_AUDIT.md`, `114.65 s`)**:
  - `27,169` files, `15,085,532` lines, `435.5 MiB`, `19` `build/units/*.json`.
  - **Zero** inline asm, **zero** AVX (`_mm256_*`), **zero** `__declspec(naked)`.
  - `havok_ref` `311,322` (`4,620` files), `scaleform_ref` `90,179` (`2,945`), `bare_long` `76,567` (`11,454`), `sse_mm_call` `54,362` (`3,235`), `interlocked_call` `31,581` (`7,586`), `d3d11_api` `2,359` (`121` files, `51` header includes), `operator_new_decl` `1,320` (`653`), `seh_try` `11` (`5`), `seh_except` `4` (`3`), `seh_finally` `7` (`3`), `directxmath.h` `171`, MSVC internal STL (`xutility`/`xmemory`/`xstring`/`xtree`) `68`.
- **AArch64 Compile Slice Progression (`tools/test_batch_compile.sh`, `clang++ -target aarch64-none-elf -mcpu=cortex-a57 -fms-compatibility`)**:
  - Single-file `f4blk_140000000_1_o2.cpp`: `EXIT=0` (`11,384` B object).
  - 30-file spread pass 1 (raw `intrin.h`): `3/30` (builtin redefs, missing C++ sysroot, missing `sse2neon`).
  - Pass 2 (+ `sse2neon` + C++15.2.0 sysroot): `5/30`.
  - Pass 5 (+ fixed Clang-builtin guards + `_NOTHROW` fix for newlib `_ansi.h` + `-fms-compatibility-version=19.20`): `17/30`.
  - Pass 6 (+ `fo4_sse2neon.h` `#undef __int64` fix + `-D__GCC_ATOMIC_TEST_AND_SET_TRUEVAL=1`): **`18/30` (`60%`)** — **7/12** remaining failures are the single `operator new(unsigned __int64)` `LLP64`/`LP64` error (`hkPlanarPrelude.h:3253` + `f4g_1409755e0.cpp:5`); other 5 are `atomic_base.h:784` (2), `xmemory` (1), `f4g_142578a10.cpp` (1), `DAT_1438cc980` redecl (1).
- **Root-Cause Lessons / Do Not Repeat**:
  - `sse2neon.h:996` executes `#define __int64 int64_t`, breaking `unsigned __int64` under Clang `-fms-extensions`; always include via `platform/include/fo4_sse2neon.h`.
  - Under Clang `-fms-compatibility`, `__GNUC__` is unset so newlib `_ansi.h` emits deprecated `throw()`; keep `_BEGIN_STD_C`/`_END_STD_C`/`_NOTHROW` overrides in `fo4_nx_compat.h`.
  - Do not redefine Clang MS builtins (`_InterlockedCompareExchange8/16`, `_Interlocked*Pointer`, `_BitScanForward/Reverse`, `_rotl/_rotr*`, `_ReadWriteBarrier`, `__debugbreak`, `_ReturnAddress`).
- **Next Step (`P1`)**: Parse `19` `build/units/*.json` files and solve `LLP64` (`long` / `operator new`) + `atomic_base.h` + `xmemory` + `DirectXMath` NEON so all 30/30 sample units compile cleanly, then scale to full AArch64 object build.
