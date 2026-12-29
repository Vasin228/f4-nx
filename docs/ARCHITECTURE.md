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

## LLP64 vs LP64 (Critical Decision for P1)

`f4_decomp` assumes Windows x64 `LLP64` (`sizeof(long) == 4`, `size_t == unsigned __int64`), whereas `aarch64-none-elf` is `LP64` (`sizeof(long) == 8`, `size_t == unsigned long`). The audit found **`76,567` bare `long` tokens** and **`1,320` `operator new(unsigned __int64)` declarations**.

Two options to evaluate in `P1`:
- **Option A (`aarch64-none-elf` + AST/source normalization)**: Rewrites bare `long` -> `int32_t` and `operator new(unsigned __int64)` -> `operator new(size_t)` into an untracked build cache; maps `build/units/*.json` MSVC mangled symbols to Itanium ABI symbols via Clang/Python linker-script generator. Native `libnx` + `deko3d` + `libstdc++` linking works seamlessly.
- **Option B (`clang -target aarch64-pc-windows-msvc`)**: Native `LLP64` (`sizeof(long) == 4`) and exact MSVC mangling matching `build/units/*.json` out of the box, **but** requires a clean COFF-to-ELF or dual-module boundary against `libnx`/`deko3d` (which are ELF).

Default recommendation: benchmark a 200-file unit-link slice under **Option A** first (cleanest native Switch ELF linking, zero ABI bridging risk across `libnx`/`deko3d`), while verifying struct offsets against `Fallout4.exe` globals and `.fos` saves.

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
