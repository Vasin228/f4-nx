# Fallout 4 Boot-Chain AArch64 PE32+ Link Prototype (`p032b`)

- Built in **`8.4 s`** via `tools/build_boot_pe.py`
- Output: `build/p032/fo4_boot_slice.dll` (`4,013,568` B, gitignored)
- `lld-link-18` exit: **`0`**, undefined symbols: **`0`** (down from **`21693`**)
- Aliases: **`570,409`** (`186329` overrides from `aliases_overrides.rsp`)
- Real `fo4_*` runtime IAT trampolines (`adrp/ldr/br x16`): **169**
- Placeholders (link-proof ONLY — trap `brk #0xF04` for code, 256 B zeroed `.data` for data): **8474** code traps + **4112** data placeholders

## PE32+ Header

- Machine: `0xaa64` (`0xaa64` = ARM64), PE magic: `0x20b` (`0x20b` = PE32+)
- ImageBase: `0x180000000`, SizeOfImage: `4,050,944` B (`0x3dd000`)
- Base relocations: **ABSOLUTE=17, DIR64=3139**

## Sections

| Name | RVA | Virtual Size | Raw Size | Flags |
|---|---:|---:|---:|---:|
| `.text` | `0x1000` | `2,522,344` | `2,522,624` | `0x60000020` |
| `.rdata` | `0x269000` | `240,932` | `241,152` | `0x40000040` |
| `.data` | `0x2a4000` | `1,153,280` | `1,131,520` | `0xc0000040` |
| `.pdata` | `0x3be000` | `106,728` | `107,008` | `0x40000040` |
| `.CRT` | `0x3d9000` | `16` | `512` | `0x40000040` |
| `.tls` | `0x3da000` | `2,500` | `2,560` | `0xc0000040` |
| `.reloc` | `0x3db000` | `6,688` | `7,168` | `0x42000040` |

## Switch ELF NRO Execution Path

Because `clang++ -target aarch64-pc-windows-msvc` emits AArch64 COFF/PE32+ (exact MSVC struct layout), it cannot be linked directly into devkitA64's ELF `.nro`:
1. Map `.text`/`.rdata`/`.data` of `fo4_boot_slice.dll` at `SizeOfImage` (`<= 1 MiB` for boot slice; contiguous aligned buffer).
2. Apply `IMAGE_REL_BASED_DIR64` (`type=10`) base relocations (already supported by `fo4_pe_loader`!). Note: `ABSOLUTE` (`type=0`) are padding entries.
3. Grant RX permissions on `.text` (`svcSetProcessMemoryPermission` or libnx `jitCreate` / `jitTransitionToExecutable`), flushing I-cache (`armDCacheFlush` + `armICacheInvalidate`).
4. Replace each `boot_stubs.s` placeholder iteratively with real runtime objects (`fo4_win32_*`, `fo4_crt_*`, `fo4_rhi`, `fo4_dat_bridge` -> live `Fallout4.exe` data) starting at `WinMain` (`FUN_140d35930`).
