# Fallout 4 Boot-Chain AArch64 PE32+ Link Prototype (`p032b`)

- Built in **`8.1 s`** via `tools/build_boot_pe.py`
- Output: `build/p032/fo4_boot_slice.dll` (`6,712,320` B, gitignored)
- `lld-link-18` exit: **`0`**, undefined symbols: **`0`** (down from **`34271`**)
- Aliases: **`570,454`** (`186956` overrides from `aliases_overrides.rsp`)
- Real `fo4_*` runtime IAT trampolines (`adrp/ldr/br x16`): **175**
- Placeholders (link-proof ONLY — trap `brk #0xF04` for code, 256 B zeroed `.data` for data): **12807** code traps + **6638** data placeholders

## PE32+ Header

- Machine: `0xaa64` (`0xaa64` = ARM64), PE magic: `0x20b` (`0x20b` = PE32+)
- ImageBase: `0x180000000`, SizeOfImage: `6,758,400` B (`0x672000`)
- Base relocations: **ABSOLUTE=48, DIR64=5324**

## Sections

| Name | RVA | Virtual Size | Raw Size | Flags |
|---|---:|---:|---:|---:|
| `.text` | `0x1000` | `4,223,944` | `4,224,000` | `0x60000020` |
| `.rdata` | `0x409000` | `441,480` | `441,856` | `0x40000040` |
| `.data` | `0x475000` | `1,884,256` | `1,858,048` | `0xc0000040` |
| `.pdata` | `0x642000` | `172,336` | `172,544` | `0x40000040` |
| `.CRT` | `0x66d000` | `16` | `512` | `0x40000040` |
| `.tls` | `0x66e000` | `2,536` | `2,560` | `0xc0000040` |
| `.reloc` | `0x66f000` | `11,456` | `11,776` | `0x42000040` |

## Switch ELF NRO Execution Path

Because `clang++ -target aarch64-pc-windows-msvc` emits AArch64 COFF/PE32+ (exact MSVC struct layout), it cannot be linked directly into devkitA64's ELF `.nro`:
1. Map `.text`/`.rdata`/`.data` of `fo4_boot_slice.dll` at `SizeOfImage` (`<= 1 MiB` for boot slice; contiguous aligned buffer).
2. Apply `IMAGE_REL_BASED_DIR64` (`type=10`) base relocations (already supported by `fo4_pe_loader`!). Note: `ABSOLUTE` (`type=0`) are padding entries.
3. Grant RX permissions on `.text` (`svcSetProcessMemoryPermission` or libnx `jitCreate` / `jitTransitionToExecutable`), flushing I-cache (`armDCacheFlush` + `armICacheInvalidate`).
4. Replace each `boot_stubs.s` placeholder iteratively with real runtime objects (`fo4_win32_*`, `fo4_crt_*`, `fo4_rhi`, `fo4_dat_bridge` -> live `Fallout4.exe` data) starting at `WinMain` (`FUN_140d35930`).
