# Fallout 4 Boot-Chain AArch64 PE32+ Link Prototype (`p032b`)

- Built in **`10.0 s`** via `tools/build_boot_pe.py`
- Output: `build/p032/fo4_boot_slice.dll` (`4,042,752` B, gitignored)
- `lld-link-18` exit: **`0`**, undefined symbols: **`0`** (down from **`21968`**)
- Aliases: **`570,410`** (`186343` overrides from `aliases_overrides.rsp`)
- Real `fo4_*` runtime IAT trampolines (`adrp/ldr/br x16`): **169**
- Placeholders (link-proof ONLY — trap `brk #0xF04` for code, 256 B zeroed `.data` for data): **8623** code traps + **4143** data placeholders

## PE32+ Header

- Machine: `0xaa64` (`0xaa64` = ARM64), PE magic: `0x20b` (`0x20b` = PE32+)
- ImageBase: `0x180000000`, SizeOfImage: `4,083,712` B (`0x3e5000`)
- Base relocations: **ABSOLUTE=18, DIR64=3140**

## Sections

| Name | RVA | Virtual Size | Raw Size | Flags |
|---|---:|---:|---:|---:|
| `.text` | `0x1000` | `2,542,552` | `2,542,592` | `0x60000020` |
| `.rdata` | `0x26e000` | `241,868` | `242,176` | `0x40000040` |
| `.data` | `0x2aa000` | `1,161,280` | `1,139,200` | `0xc0000040` |
| `.pdata` | `0x3c6000` | `107,136` | `107,520` | `0x40000040` |
| `.CRT` | `0x3e1000` | `16` | `512` | `0x40000040` |
| `.tls` | `0x3e2000` | `2,500` | `2,560` | `0xc0000040` |
| `.reloc` | `0x3e3000` | `6,700` | `7,168` | `0x42000040` |

## Switch ELF NRO Execution Path

Because `clang++ -target aarch64-pc-windows-msvc` emits AArch64 COFF/PE32+ (exact MSVC struct layout), it cannot be linked directly into devkitA64's ELF `.nro`:
1. Map `.text`/`.rdata`/`.data` of `fo4_boot_slice.dll` at `SizeOfImage` (`<= 1 MiB` for boot slice; contiguous aligned buffer).
2. Apply `IMAGE_REL_BASED_DIR64` (`type=10`) base relocations (already supported by `fo4_pe_loader`!). Note: `ABSOLUTE` (`type=0`) are padding entries.
3. Grant RX permissions on `.text` (`svcSetProcessMemoryPermission` or libnx `jitCreate` / `jitTransitionToExecutable`), flushing I-cache (`armDCacheFlush` + `armICacheInvalidate`).
4. Replace each `boot_stubs.s` placeholder iteratively with real runtime objects (`fo4_win32_*`, `fo4_crt_*`, `fo4_rhi`, `fo4_dat_bridge` -> live `Fallout4.exe` data) starting at `WinMain` (`FUN_140d35930`).
