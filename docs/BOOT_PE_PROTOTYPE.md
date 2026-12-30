# Fallout 4 Boot-Chain AArch64 PE32+ Link Prototype (`p032b`)

- Built in **`8.4 s`** via `tools/build_boot_pe.py`
- Output: `build/p032/fo4_boot_slice.dll` (`4,763,648` B, gitignored)
- `lld-link-18` exit: **`0`**, undefined symbols: **`0`** (down from **`25749`**)
- Aliases: **`570,414`** (`186518` overrides from `aliases_overrides.rsp`)
- Real `fo4_*` runtime IAT trampolines (`adrp/ldr/br x16`): **168**
- Placeholders (link-proof ONLY — trap `brk #0xF04` for code, 256 B zeroed `.data` for data): **9671** code traps + **5165** data placeholders

## PE32+ Header

- Machine: `0xaa64` (`0xaa64` = ARM64), PE magic: `0x20b` (`0x20b` = PE32+)
- ImageBase: `0x180000000`, SizeOfImage: `4,804,608` B (`0x495000`)
- Base relocations: **ABSOLUTE=25, DIR64=3981**

## Sections

| Name | RVA | Virtual Size | Raw Size | Flags |
|---|---:|---:|---:|---:|
| `.text` | `0x1000` | `2,888,072` | `2,888,192` | `0x60000020` |
| `.rdata` | `0x2c3000` | `298,408` | `298,496` | `0x40000040` |
| `.data` | `0x30c000` | `1,463,200` | `1,441,280` | `0xc0000040` |
| `.pdata` | `0x472000` | `122,528` | `122,880` | `0x40000040` |
| `.CRT` | `0x490000` | `16` | `512` | `0x40000040` |
| `.tls` | `0x491000` | `2,500` | `2,560` | `0xc0000040` |
| `.reloc` | `0x492000` | `8,532` | `8,704` | `0x42000040` |

## Switch ELF NRO Execution Path

Because `clang++ -target aarch64-pc-windows-msvc` emits AArch64 COFF/PE32+ (exact MSVC struct layout), it cannot be linked directly into devkitA64's ELF `.nro`:
1. Map `.text`/`.rdata`/`.data` of `fo4_boot_slice.dll` at `SizeOfImage` (`<= 1 MiB` for boot slice; contiguous aligned buffer).
2. Apply `IMAGE_REL_BASED_DIR64` (`type=10`) base relocations (already supported by `fo4_pe_loader`!). Note: `ABSOLUTE` (`type=0`) are padding entries.
3. Grant RX permissions on `.text` (`svcSetProcessMemoryPermission` or libnx `jitCreate` / `jitTransitionToExecutable`), flushing I-cache (`armDCacheFlush` + `armICacheInvalidate`).
4. Replace each `boot_stubs.s` placeholder iteratively with real runtime objects (`fo4_win32_*`, `fo4_crt_*`, `fo4_rhi`, `fo4_dat_bridge` -> live `Fallout4.exe` data) starting at `WinMain` (`FUN_140d35930`).
