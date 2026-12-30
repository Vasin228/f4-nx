# Fallout 4 Boot-Chain AArch64 PE32+ Link Prototype (`p032b`)

- Built in **`7.5 s`** via `tools/build_boot_pe.py`
- Output: `build/p032/fo4_boot_slice.dll` (`618,496` B, gitignored)
- `lld-link-18` exit: **`0`**, undefined symbols: **`0`** (down from **`4123`**)
- Aliases: **`570,403`** (`186276` overrides from `aliases_overrides.rsp`)
- Real `fo4_*` runtime IAT trampolines (`adrp/ldr/br x16`): **159**
- Placeholders (link-proof ONLY — trap `brk #0xF04` for code, 256 B zeroed `.data` for data): **1675** code traps + **951** data placeholders

## PE32+ Header

- Machine: `0xaa64` (`0xaa64` = ARM64), PE magic: `0x20b` (`0x20b` = PE32+)
- ImageBase: `0x180000000`, SizeOfImage: `638,976` B (`0x9c000`)
- Base relocations: **ABSOLUTE=2, DIR64=428**

## Sections

| Name | RVA | Virtual Size | Raw Size | Flags |
|---|---:|---:|---:|---:|
| `.text` | `0x1000` | `323,560` | `323,584` | `0x60000020` |
| `.rdata` | `0x50000` | `27,140` | `27,648` | `0x40000040` |
| `.data` | `0x57000` | `261,072` | `250,368` | `0xc0000040` |
| `.pdata` | `0x97000` | `14,536` | `14,848` | `0x40000040` |
| `.reloc` | `0x9b000` | `916` | `1,024` | `0x42000040` |

## Switch ELF NRO Execution Path

Because `clang++ -target aarch64-pc-windows-msvc` emits AArch64 COFF/PE32+ (exact MSVC struct layout), it cannot be linked directly into devkitA64's ELF `.nro`:
1. Map `.text`/`.rdata`/`.data` of `fo4_boot_slice.dll` at `SizeOfImage` (`<= 1 MiB` for boot slice; contiguous aligned buffer).
2. Apply `IMAGE_REL_BASED_DIR64` (`type=10`) base relocations (already supported by `fo4_pe_loader`!). Note: `ABSOLUTE` (`type=0`) are padding entries.
3. Grant RX permissions on `.text` (`svcSetProcessMemoryPermission` or libnx `jitCreate` / `jitTransitionToExecutable`), flushing I-cache (`armDCacheFlush` + `armICacheInvalidate`).
4. Replace each `boot_stubs.s` placeholder iteratively with real runtime objects (`fo4_win32_*`, `fo4_crt_*`, `fo4_rhi`, `fo4_dat_bridge` -> live `Fallout4.exe` data) starting at `WinMain` (`FUN_140d35930`).
