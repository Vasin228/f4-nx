# fo4-nx — Native Nintendo Switch Port of Fallout 4

Experimental native AArch64 (`aarch64`) Nintendo Switch port of **Fallout 4 PC `1.10.163.0`**, built around the public-domain [f4_decomp](https://github.com/momusdigital/f4_decomp) C++ reconstruction and a custom Switch platform layer (`libnx` + `deko3d`).

> **Status: `p058b-hw-verified` (Switch HW-Verified 82-Obj `213 KiB` Boot PE, `560/571` Live `DAT_<va>`, Live `Fallout4.INI` Path + `159/159` IAT + Live DX11 `CreateBuffer`/`CreateTexture2D` + Real Maxwell `.dksh` Shaders, `94.0%` COFF)** — Not a playable game yet. This repository holds only Switch-side compatibility headers, PE/shader loaders, Win32/CRT/D3D11 shims, build/audit scripts, and engineering docs.

## Live Nintendo Switch Hardware Highlights (`p053b`)

Confirmed on physical Nintendo Switch (Tegra X1) via `bringup.log` (`fo4-nx.nro` `688,184` B, SHA-256 `C3E67EE8800370AF96C02A7C5E9FE9707BB46664582E73A99F29CFDB39044C5A`):

- **Runtime core**: `qpf=19200000`, `ram_mb=3285`, `cores=4`, `tls_ok=1`, `crt_ok=1`
- **PE32+ data loader**: `Fallout4.exe` mapped **`59.13 MiB`**, **`260,313 / 260,313` `DIR64` relocations** (`88,899` data rebased + `171,414` code patched, **`unresolved=0`**), **`[DAT] ok=9701 missing=10 total=9711`**
- **Live 13-obj AArch64 MSVC `GameInit` execution (unified `svcMapProcessCodeMemory` `Perm_Rx` + `Perm_Rw`)**:
  - **`[BOOT-DAT] ok=257 missing=7 total=264`** (`97.35%` live `Fallout4.exe` globals populated on hardware!)
  - **`[GAMEINIT-LIVE] fun_141b41a60_ok=1 fun_1401cea50_ok=1 fun_140d3ec60_ok=1 save_path="sdmc:/switch/fo4-nx\My Games\Fallout4\Fallout4.INI"`**
  - **`[PE-EXEC] OK dir64=183 text_rel=16 bound=156/156 co_init=0 find_win=0x0 active_hwnd=0x5f3331c01c`**
- **Live D3D11→`deko3d` + real Fallout 4 Maxwell `.dksh` shaders**:
  - **`[DX11-LIVE] dev_rc=0 fl=0xb000 buf_rc=0 buf=0x5f33320430 buffers=1`** (`ID3D11Device::CreateBuffer()` -> `deko3d`)
  - **`[RHI] init rc=0 buf_rc=0 bc7_rc=0 tex_bytes=65536 gpu_used=66048`**
  - **`[RHI-DRAW] pack_rc=0 count=3893`** — real Fallout 4 **`VS idx 3642` + `PS idx 3647` Maxwell `.dksh` shaders** loaded from `fo4_shaders.pack`, rendering **`313/313` frames** (`0` failures, clean `+` exit)

## Current Engineering Metrics (`p046`)

| Area | Verified Metric |
|---|---|
| **Locked ABI** | `clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64` (`0` `static_assert` fails, exact `LLP64`, `30/30` MSVC symbol match) |
| **Game C++ COFF compilation** | **`25,422 / 27,045` (`94.0%`)** units compiled (`1,623` remaining; **`+411`** across `p043`–`p050`, **`6/6`** first `GameInit` callees ready) |
| **Full-game link surface (`/demangle:no`)** | **`264,206 -> 253,214 -> 59,130`** unique undefs (**`-77.6%`**) with `60,307` canonical `DAT_<va>` (`f4_code_FUN`: **`1,372 -> 1,165`, `-207`!**) |
| **Canonical data verification** | **`60,176 / 60,236` (`99.90%`)** `DAT_<va>` addresses verified live inside `Fallout4.exe` |
| **Offline Maxwell `.dksh` shaders** | **`3,893 / 3,932` (`99.01%`)** compiled (`DXBC -> vkd3d -> spirv-cross -> uam`), packed into **`12.27 MiB`** `fo4_shaders.pack` (`VS/HS/DS` **`100%`**, `PS` `98.5%`, `CS` `96.2%`) |
| **127-obj `WinMain` boot PE (`fo4_boot_slice.dll`)** | **`618,496` B**, **`0` undef**, **`316 KiB`** `.text`, **`159`** IAT trampolines, **`951`** data slots (**`871 / 885 = 98.42%`** populated live from `Fallout4.exe`) |
| **Plain actionable Win32 / RHI undefs** | **`0`** Win32, **`0`** D3D11/DXGI (`fo4_dx11_shim.c`), **`11`** MSVC CRT/EH/RTTI remaining |

## Legal & Hygiene Rules

- **Zero copyrighted code or assets** are committed here. `vendor/`, `private/`, `build/`, `.exe`, `.dll`, `.ba2`, `.esm`, `.esp`, `.fos`, `.nro`, `.elf`, `.o`, `.obj`, `.lib`, `.pdb`, and generated objects/shaders are gitignored.
- Supply your own legally owned copy of **Fallout 4 GOTY PC `1.10.163.0`** (`Fallout4.exe` SHA-256 `5B2A58004F1856E51235132AB304B20C1434017067703E4282E8B0D5BC539623`).
- Pinned upstream references are recorded in [deps.lock.json](deps.lock.json).

## Architecture & Repository Layout

- `platform/include/` — ARM64/MSVC compatibility headers (`fo4_nx_compat.h`, `windows.h`, `d3d11.h`, `new.h`, `excpt.h`, `intrin.h`, `fo4_sse2neon.h`, `xmmintrin.h`..`nmmintrin.h`, `directxmath.h`, `sal.h`).
- `platform/pe_loader/` — PE32+ data loader (`fo4_pe_loader.{h,c}`), W^X executable image mapper & dual-base `DIR64` relocator (`fo4_pe_exec.{h,c}`), IAT/DAT binders and live verification tests.
- `platform/win32_compat/` — Switch `libnx` implementations of Win32 core (`CRITICAL_SECTION`, `SRWLOCK`, `TLS`, `QPC`/`QPF`, `VirtualAlloc`), buffered SD I/O & threads, FS enumeration/sync, `XINPUT1_3` + `WINMM`, COFF shim, and disabled optional PC middleware (`Bink2`, `GFSDK`, `SteamAPI`, `WinHttp`, `NvFlex`, `WSA`, `X3DAudio`).
- `platform/crt_compat/` — `MSVCR110` CRT bridge and AArch64 COFF CRT ABI exports (`fo4_crt_bridge.{h,c}`, `fo4_crt_abi.c`).
- `platform/rhi_deko3d/` — Native `deko3d` RHI (linear GPU pool, `RGBA8`/`BC1–BC7` textures, image/sampler descriptor sets, draw pipeline), `F4SH` shader pack loader (`fo4_shader_pack.{h,c}`), and D3D11/DXGI shim (`fo4_dx11_shim.{h,c}`).
- `platform/switch_app/` — Homebrew bringup NRO (`main.c`, `build_nro.sh`) producing `fo4-nx.nro` for `hbmenu`.
- `tools/` — Parallel WSL COFF builder (`build_f4_obj_wsl.py`), lexer-safe source normalizer (`prepare_f4_src.py`), `DXBC -> .dksh` shader pipeline (`dxbc_to_dksh.py`, `pack_dksh_shaders.py`), link/alias/override generators (`dry_run_full_link.py`, `gen_alias_overrides.py`, `gen_data_aliases.py`), and boot-PE builder/binders (`build_boot_pe.py`, `gen_boot_iat_header.py`, `gen_boot_dat_loader.py`).
- `docs/` — [FULL_LINK_AUDIT.md](docs/FULL_LINK_AUDIT.md), [BOOT_PE_PROTOTYPE.md](docs/BOOT_PE_PROTOTYPE.md), [BOOT_CHAIN_MAP.md](docs/BOOT_CHAIN_MAP.md), [SHADERS_AUDIT.md](docs/SHADERS_AUDIT.md), [IMPORT_DISPATCH_PLAN.md](docs/IMPORT_DISPATCH_PLAN.md), [ARCHITECTURE.md](docs/ARCHITECTURE.md), [ROADMAP.md](docs/ROADMAP.md).

## Next Milestones

1. **`p047`**: Link `fo4_boot_dat_bind.c` into `build_nro.sh` + `main.c` and verify `[BOOT-DAT] ok=179/183` on live Switch hardware with the `84,992` B `fo4_boot_slice.dll`.
2. **Headless `WinMain` (`P2`)**: Step into real `WinMain` (`FUN_140d35930`) -> `GameInit` (`FUN_140d360a0`) -> `Main_InitRenderer` (`FUN_140d42310`) -> `Main_InitGameData` (`FUN_140d3eff0`, RAM gate `<= 2.0 GiB`).
3. **First game frame (`P3`)**: Wire `BSGraphics::Renderer` -> `fo4_rhi` (`deko3d`) + `fo4_shaders.pack`, stage `Data\Fallout4*` (`~12 GB`) on SD, and render `MainMenu.swf`.
