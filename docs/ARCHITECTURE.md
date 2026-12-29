# fo4-nx Architecture

## Core Design Principle

Do **not** statically recompile `Fallout4.exe` AMD64 machine code (proven non-viable on UE5 Win64 in `gate-nx`, reaching `0.08266%` of `.text` even with a full PDB). Compile `momusdigital/f4_decomp` (`273,058 / 273,101` functions, CC0-1.0) natively to AArch64, and pair it with a clean Horizon OS / `libnx` / `deko3d` runtime.

## Key Architectural Fact: Original PE Data Sections

`f4_decomp` reconstructs **code** (`.text`), not initialized `.data`/`.rdata` vtables, string literals, or static globals. On Switch:

1. At boot, read `.rdata` (`10.70 MiB`), `.data` (`2.01 MiB` raw -> `48.42 MiB` virtual), and `.tls` (`13 KiB`) from the user's own `sdmc:/.../Fallout4.exe` (`1.10.163.0`, probe-verified).
2. Walk the `260,313` `DIR64` relocations in `.reloc` (`other=0`):
   - Pointers into `.rdata`/`.data`/`.tls` rebase to the Switch guest data base.
   - Pointers into `.text` (`0x140001000..0x142c17000`, e.g., vtable slots and function pointers) rewrite to native AArch64 function addresses via the generated `0x14xxxxxxx -> &fn` dispatch table (built from `build/units/*.json`).
   - Direct calls resolve at **native AArch64 link time** (zero runtime dispatch cost).

## ABI & Toolchain Decision (`LOCKED` in `p001-msvc-arm64`)

A 200-file stress test proved that `aarch64-none-elf` (Itanium C++ ABI / `LP64`) **silently breaks struct layouts** against `Fallout4.exe`'s `.data` sections because Itanium reuses tail padding on inherited classes (`sizeof(ReferenceEffect) = 0x40` instead of `0x48`; `NavMeshSearchClosePoint::bAllowWater` shifted off `+0x1C8`).

**Chosen architecture: `clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64`**:
- **100% exact MSVC C++ record layout** (`0` `static_assert` mismatches across 200 files).
- **100% exact `LLP64`** (`sizeof(long) == 4`, `size_t == unsigned __int64` — eliminates all `76,567` `long` and `1,320` `operator new` hazards without rewriting).
- **100% exact MSVC symbol mangling** matching `vendor/f4_decomp/build/units/*.json` 1-to-1 -> `lld-link-18` resolves all `269,826` functions and `88,842` `.rdata`/`.data` globals automatically via generated `/alternatename:` alias directives.
- **Built-in AArch64 `_Interlocked*` atomics** + `sse2neon` (`fo4_sse2neon.h`) NEON intrinsics.
- **Host boundary (Switch `libnx` + `deko3d`)**: `lld-link-18 /machine:arm64` links the game code into a flat, fixed-base native AArch64 PE image embedded directly inside the Switch `.nro` (no runtime JIT or dynamic RWX needed). Non-variadic AAPCS64 register conventions (`x0..x7`, `v0..v7`, callee-saved `x19..x28`, `x29`/`x30`, `sp`) match between Windows ARM64 and Horizon OS; `-ffixed-x18` keeps `x18` untouched, and thin variadic thunks bridge `printf`/`sprintf`/`sscanf`.

## Subsystem Plan

| Subsystem | Source Reality | Switch Implementation |
|---|---|---|
| CPU / SIMD | `54,362` `_mm_*`, `0` AVX, `171` `directxmath.h` | `sse2neon` (`fo4_sse2neon.h`) + `DirectXMath` (`_XM_ARM_NEON_INTRINSICS_`) |
| Atomics / Intrinsics | `31,581` `_Interlocked*`, `2,408` `_mm_mfence`, `742` `__rdtsc` | `platform/include/intrin.h` + Clang MS builtins (`cntvct_el0`, `__atomic_*`) |
| SEH (`__try`/`__except`) | Only `11` `__try` in `5` files | Manual clean replacement with error checks / guard paths |
| Win32 (`KERNEL32`/`USER32`) | `151` + `42` imports | Adapt proven `libnx` wrappers (threads, sync, TLS, VirtualAlloc, buffered SD I/O) |
| CRT (`MSVCR110`/`MSVCP110`) | `243` + `95` imports + `68` MSVC internal STL includes | Map to `newlib`/`libstdc++` + thin compat wrappers for `memcpy_s`/MSVC STL stubs |
| Physics & UI | Havok (`311K` refs) & Scaleform (`90K` refs) are **in-source** | Compile directly to AArch64; route Scaleform draws through `f4rhi` |
| Graphics (`d3d11.dll`/`dxgi.dll`) | Only `1`+`1` DLL imports, `51` header includes, `121` files | Custom `f4rhi` over `deko3d` (patterned after `Fallout4-RT` `f4rhi`), offline DXBC -> SPIR-V -> `DKSH` (`uam`) |
| Audio | `XAudio2` (`21` files), `X3DAudio1_7` (`2` imports) | `libnx` `audout`/`audren` mixer + 3D attenuation math |
| Video & Optional Middleware | `bink2w64` (`12`), `steam_api64` (`10`), GameWorks (`45`) | Disabled/stubbed cleanly; optional FFmpeg later for Bink |
| Memory Budget (~3.2 GB) | `4Windows` hit `2.04 GB` arena + `416 MB` VRAM + `700 MB` swap | Require `Fallout4-Lite MAX` (`5.47 GB` BA2s), no GameWorks/shadows/grass, `480p-540p` + `FSR 1` + strict `deko3d` pool |
