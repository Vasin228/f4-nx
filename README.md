# fo4-nx — Native Nintendo Switch Port of Fallout 4

Experimental native ARM64 (`aarch64`) Nintendo Switch port scaffold built around the public-domain [f4_decomp](https://github.com/momusdigital/f4_decomp) C++ reconstruction of **Fallout 4 PC `1.10.163.0`**.

> **Status: `p006-rhi-and-imports` (`182/200` Compile, `385K` Aliases, 5-Unit Link Proof, 100% `DIR64` PE Loader, Win32 Core + `64 KiB` I/O, `f4rhi` `deko3d` Backbone & 692-Import Plan)** — Not a playable game yet. This repository holds only Switch-side compatibility headers, loaders, build/audit scripts, and architecture docs.

## Legal & Hygiene Rules

- **Zero copyrighted code or assets** are committed here. `vendor/`, `private/`, `build/`, `.exe`, `.dll`, `.ba2`, `.esm`, `.fos`, `.nro`, `.elf`, and generated objects/shaders are gitignored.
- Supply your own legally owned copy of **Fallout 4 GOTY PC `1.10.163.0`**.
- Pinned upstream references are recorded in [deps.lock.json](deps.lock.json).

## Verified `p000-recon` Facts

- **Target EXE**: `Fallout4.exe` `1.10.163.0` (`65,319,936` B, SHA-256 `5B2A58004F1856E51235132AB304B20C1434017067703E4282E8B0D5BC539623`), **16/16** `f4_decomp` probes matched.
- **Data sections** (loaded from user's own `Fallout4.exe` at boot): `.rdata` `10.70 MiB`, `.data` `48.42 MiB` virtual (`2.01 MiB` raw initialized), `.tls` `13 KiB`, `260,313` `DIR64` relocations (`other=0`).
- **Import surface**: `692` imports across `26` DLLs — `d3d11.dll` has **1** import, `dxgi.dll` has **1** import (see [docs/PE_IMPORTS.md](docs/PE_IMPORTS.md)).
- **`f4_decomp` audit** (`27,169` files, `15,085,532` lines, `435.5 MiB`, `19` `build/units/*.json`): **0** inline asm, **0** AVX `_mm256_*`, **0** `__declspec(naked)`, only **11** `__try` (5 files), **51** D3D11/DXGI header includes — see [docs/F4_DECOMP_AUDIT.md](docs/F4_DECOMP_AUDIT.md).
- **First AArch64 slice**: **`28/30` (`93.3%`)** on `aarch64-none-elf`; **`180/200` (`90.0%`)** on **`aarch64-pc-windows-msvc` + `lld-link-18`** (exact MSVC struct layout, `0` `static_assert` fails, **`30/30`** exact 1:1 MSVC symbol match vs `build/units/003.json`).
- **Build index** ([docs/F4_UNITS_INDEX.md](docs/F4_UNITS_INDEX.md)): `27,045` units, `269,826` unique functions (`0` dups), `168` unresolved code VAs (`99.80%` closed).

## Layout

- `platform/include/` — ARM64 shims (`intrin.h`, `fo4_sse2neon.h`, `xmmintrin.h`..`nmmintrin.h`, `fo4_nx_compat.h`).
- `tools/audit_f4_decomp.py` — Parallel static portability scanner.
- `tools/inspect_pe_imports.py` — Extracts PE32+ sections, relocations, and imports (keeps full IAT map in gitignored `private/`).
- `tools/test_batch_compile.sh` — 30-file spread AArch64 compilation smoke harness.
- `docs/` — [F4_DECOMP_AUDIT.md](docs/F4_DECOMP_AUDIT.md), [PE_IMPORTS.md](docs/PE_IMPORTS.md), [ARCHITECTURE.md](docs/ARCHITECTURE.md), [ROADMAP.md](docs/ROADMAP.md).
