# Fallout 4 Boot-Chain AArch64 PE32+ Link Prototype (`p032b`)

- Built in **`14.9 s`** via `tools/build_boot_pe.py`
- Output: `build/p032/fo4_boot_slice.dll` (`101,376` B, gitignored)
- `lld-link-18` exit: **`0`**, undefined symbols: **`0`** (down from **`856`**)
- Aliases: **`385,018`** (`890` overrides from `aliases_overrides.rsp`)
- Placeholders (link-proof ONLY — trap `brk #0xF04` for code, 256 B zeroed `.data` for data): **576** code traps + **280** data placeholders

## PE32+ Header

- Machine: `0xaa64` (`0xaa64` = ARM64), PE magic: `0x20b` (`0x20b` = PE32+)
- ImageBase: `0x180000000`, SizeOfImage: `118,784` B (`0x1d000`)
- Base relocations: **DIR64=8**

## Sections

| Name | RVA | Virtual Size | Raw Size | Flags |
|---|---:|---:|---:|---:|
| `.text` | `0x1000` | `25,480` | `25,600` | `0x60000020` |
| `.rdata` | `0x8000` | `968` | `1,024` | `0x40000040` |
| `.data` | `0x9000` | `72,980` | `72,192` | `0xc0000040` |
| `.pdata` | `0x1b000` | `624` | `1,024` | `0x40000040` |
| `.reloc` | `0x1c000` | `32` | `512` | `0x42000040` |

## Switch ELF NRO Execution Path

Because `clang++ -target aarch64-pc-windows-msvc` emits AArch64 COFF/PE32+ (exact MSVC struct layout), it cannot be linked directly into devkitA64's ELF `.nro`:
1. Map `.text`/`.rdata`/`.data` of `fo4_boot_slice.dll` at `SizeOfImage` (`<= 1 MiB` for boot slice; contiguous aligned buffer).
2. Apply `IMAGE_REL_BASED_DIR64` (`type=10`) base relocations (already supported by `fo4_pe_loader`!). Note: `ABSOLUTE` (`type=0`) are padding entries.
3. Grant RX permissions on `.text` (`svcSetProcessMemoryPermission` or libnx `jitCreate` / `jitTransitionToExecutable`), flushing I-cache (`armDCacheFlush` + `armICacheInvalidate`).
4. Replace each `boot_stubs.s` placeholder iteratively with real runtime objects (`fo4_win32_*`, `fo4_crt_*`, `fo4_rhi`, `fo4_dat_bridge` -> live `Fallout4.exe` data) starting at `WinMain` (`FUN_140d35930`).
