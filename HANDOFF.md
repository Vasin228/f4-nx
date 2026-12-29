# Handoff — Fallout 4 Native Switch Port (`fo4-nx`)

- **Current tag**: `p000-recon` (local repo `D:\Anti\fo4-nx`, zero game code/assets tracked).
- **Pinned inputs** ([deps.lock.json](deps.lock.json)): `Fallout4.exe` `1.10.163.0` (`65,319,936` B, SHA-256 `5B2A58004F1856E51235132AB304B20C1434017067703E4282E8B0D5BC539623`, **16/16** probes match); `vendor/f4_decomp` (`c02bbe96`, CC0-1.0); `vendor/sse2neon` (`2272251c`, MIT).
- **Key verified numbers** ([F4_DECOMP_AUDIT.md](docs/F4_DECOMP_AUDIT.md), [PE_IMPORTS.md](docs/PE_IMPORTS.md)):
  - `27,169` files, `15.09M` lines, `435.5 MiB`, `19` `build/units/*.json`.
  - `0` inline asm, `0` AVX, `0` `__declspec(naked)`, `11` `__try` (`5` files), `51` D3D11/DXGI includes (`1`+`1` DLL imports).
  - PE data: `.rdata` `10.70 MiB`, `.data` `48.42 MiB` virtual (`2.01 MiB` raw), `.tls` `13 KiB`, `260,313` `DIR64` relocs (`other=0`).
  - AArch64 slice (`clang++ -target aarch64-none-elf -mcpu=cortex-a57 -fms-compatibility`): **18/30** pass (`7/12` fails = `operator new(unsigned __int64)` `LLP64`/`LP64`).
- **Do not repeat**: including raw `sse2neon.h` (`#define __int64 int64_t` breaks `unsigned __int64` — use `fo4_sse2neon.h`); redefining Clang MS builtins; omitting `_NOTHROW` guard in `fo4_nx_compat.h`.
- **Exact next step (`P1`)**: Write `tools/index_f4_units.py` to parse the `19` `build/units/*.json` files (`269,826` funcs + symbol->VA map), decide `Option A` (`aarch64-none-elf` + `LLP64` rewrite) vs `Option B` (`aarch64-pc-windows-msvc`), fix the 5 remaining error classes (`operator new`, `atomic_base.h:784`, `xmemory`, `f4g_142578a10`, `DAT_1438cc980`), and reach **30/30** sample compile.
