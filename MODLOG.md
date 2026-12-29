# Fallout 4 Switch Port (`fo4-nx`) — MODLOG

## Milestone Summary

| Part | Tag | Status | Key Metrics |
|---|---|---|---|
| Part 0 | `p000-recon` | Verified Locally | Repo scaffolded, `f4_decomp` (`c02bbe96`) audited (`27,169` files, `15.09M` lines), `Fallout4.exe` `1.10.163.0` `16/16` probes matched, AArch64 slice **18/30** compiling (`7/12` fails = `operator new` `LLP64`/`LP64`) |
| Part 1 | `p001-msvc-arm64` | Verified Locally | Indexed `27,045` units / `269,826` unique funcs (`0` dups, `168` unresolved code VAs) in `3.85 s`; fixed `hkPlanarPrelude.h` `.m128*`/`operator new`/`register` -> **`28/30` (`93.3%`)** on `aarch64-none-elf`; caught real Itanium tail-padding ABI break (`ReferenceEffect`, `NavMeshSearchClosePoint`); locked **`aarch64-pc-windows-msvc` + `lld-link-18`** -> **`180/200` (`90.0%`)**, **`0` `static_assert` fails**, **`30/30` exact 1:1 MSVC symbol match** |
| Part 2 | `p002-link-proof` | Verified & Pushed | Added `DirectXMath` (MIT, NEON), `xapo.h`, `FILE_FLAG_BACKUP_SEMANTICS`, `ReadDirectoryChangesW`, `__time64_t`, paren-safe `extern "C"` isolation -> **`182/200` (`91.0%`)**; generated **`385,018` `/alternatename:` aliases** (`1.98 s`, `build/link/aliases_all.rsp`); proved real **5-unit cross-file `lld-link-18 /machine:arm64` link resolving `15/15` cross-unit edges (`158 -> 143`)** |
| Part 3 | `p003-pe-loader` | Verified & Pushed | Built portable C11 PE32+ data loader + `DIR64` relocation patcher (`platform/pe_loader/fo4_pe_loader.{h,c}`): `-Wall -Wextra -Werror` on host Clang and Switch `devkitA64` `aarch64-none-elf-gcc`; verified on real `Fallout4.exe` (`1.10.163.0`): **`59.13 MiB`** mapped, **`260,313/260,313` `DIR64` relocs (`88,899` data rebased + `171,414` code patched, `0` skipped/`0` other/`0` unsupported)**, `DAT_142c489e8[0]` vtable slot verified |
| Part 4 | `p004-win32-core` | Verified & Pushed | Built portable C11 Win32 runtime core (`platform/win32_compat/fo4_win32_core.{h,c}`, `test_win32_core.c`): recursive `CRITICAL_SECTION`, lazy `SRWLOCK`, 128-slot `TLS`, `QPC`/`QPF` (`armGetSystemTick()` `19.2 MHz` on Switch), `GetTickCount64`, `Sleep`, `VirtualAlloc`/`Free`/`Protect`, `GetLastError`; `-Wall -Wextra -Werror` multithreaded host test **PASS (`counter=4000, tls_ok=4/4`)** + Switch `libnx` cross-compile **`ARM64_CC=OK`** |
| Part 5 | `p005-win32-io-sync` | Verified & Pushed | Added unified Win32 `HANDLE` table, `64 KiB`-buffered SD file I/O (`CreateFile`, `ReadFile`, `WriteFile`, `SetFilePointerEx`, `GetFileSizeEx`, `\`->`/` path norm), manual/auto-reset `Event`, `CreateThread`, and timed `WaitForSingleObject` (`platform/win32_compat/fo4_win32_io.{h,c}`, `test_win32_io.c`); `-Wall -Wextra -Werror` host test **PASS (`bytes=26, result=1234`)** + Switch `libnx` **`ARM64_SWITCH_IO_CC=OK`** |
| Part 6 | `p006-rhi-and-imports` | Verified & Pushed | Built `f4rhi` `deko3d` backbone (`platform/rhi_deko3d/fo4_rhi.{h,c}`: device/queue/cmd+256 MiB GPU pool/double-buffered swapchain/begin+clear+present/shutdown) compiled `-Wall -Wextra -Werror` on host & Switch `libdeko3d` (**`ARM64_DEKO3D_CC=OK`**); classified all **`692` imports** (`tools/gen_import_table.py` -> `docs/IMPORT_DISPATCH_PLAN.md`): `CRT_MAP=338`, `WIN32_TODO=180`, `DISABLED_OPTIONAL=113`, `WIN32_CORE_READY=38`, `AUDIO_INPUT=21`, `RHI_DEKO3D=2` |
| Part 7 | `p007-switch-nro-bringup` | **Verified on HW** | Built & deployed **`fo4_nx_bringup.nro`** (`254,008` B, SHA-256 `FC2B6D1D...7D90AD`, `100%` remote hash match); **REAL SWITCH GREEN SCREEN CONFIRMED** (live `deko3d` frame + `Fallout4.exe` `1.10.163.0` loaded & `DIR64` relocs patched on hardware!) |
| Part 8 | `p008-crt-and-data-bridge` | Verified & Pushed | Audited all **`324,183`** non-code data symbol refs (`tools/gen_data_sym_table.py`, `1.28 s`): **`323,154` (`99.68%`)** live inside `fo4_pe_loader`'s `59.13 MiB` sections (`38,327` `.rdata` + `50,512` `.data` unique VAs; `outside` = only `2` unique VAs like `__ImageBase` `0x140000000`!); built portable `MSVCR110` CRT bridge (`platform/crt_compat/fo4_crt_bridge.{h,c}`, `-Wall -Wextra -Werror` host **PASS** + Switch `libnx` **`ARM64_SWITCH_CRT_CC=OK`**) |
| Part 9 | `p009-full-builder` | Verified & Pushed | Fixed `newlib` `<sys/cdefs.h>:252` `#undef __alignof` inside `fo4_nx_compat.h` (eliminated **all** `shared_ptr_base.h:327` `4x` + `hkPlanarPrelude.h:7020` `2x` errors!); added incremental parallel COFF builder `tools/build_all_f4_obj.py` (WSL ext4 cache `/home/vasin/.cache/fo4-nx-obj`); 501-unit stratified build: **`441/501` (`88.0%`) in `102.5 s`** |
| Part 10 | `p010-compat-fixes` | Verified & Pushed | Fixed `DirectXMath.h`/`DirectXPackedVector.h` NTFS/drvfs self-include + added `sal.h` (NEON `f4g_1402058d0.cpp` **PASS**!), `dxgiformat.h`, `LLP64` `long`/`unsigned long` `DWORD`/`LONG`/`ULONG` under `_MSC_VER`, `LONG64`, `ERROR_NOT_SUPPORTED`, `HRESULT_FROM_WIN32`, `GetCurrentDirectoryA/W`, `strtok_s`, `InterlockedExchangeAdd`, `std::_Xbad_alloc`, and namespace placement `operator new/delete` filter; 501-unit stratified build: **`453/501` (`90.4%`) in `86.7 s`** (`-12` fails!) |
| Part 11 | `p011-scaleform-and-templates` | Verified & Pushed | Added Scaleform forward decls (`FixedSizeHash`, `AllocatorGH`, `HashsetCachedEntry`, `HashsetCachedNodeEntry` — **all `6x` gone!**), `E_POINTER` (`windows.h`), and out-of-line `template<> ` normalizer (`prepare_f4_src.py`); 501-unit stratified build: **`459/501` (`91.6%`) in `85.6 s`** (`-6` more fails!) |
| Part 12 | `p012-template-ctor-fix` | Verified & Pushed | Tightened `rewrite_missing_template_spec` (`tools/prepare_f4_src.py`) to handle template constructors and skip members of explicitly specialized classes (`DoCreate` **`2x` gone!**); verified `Fallout4 - Shaders.ba2` (`12 MB`, single `ShadersFX\Shaders011.fxp` entry) + WSL `uam`/`glslangValidator` present; 501-unit stratified build: **`462/501` (`92.2%`) in `86.7 s`** |
| Part 13 | `p013-full-24787-obj` | Verified & Pushed | Built native-WSL runner `tools/build_f4_obj_wsl.py` (ext4 headers, zero `wsl.exe` spawn overhead, peaked **`9.3 units/s`**); **FULL `27,045`-unit Fallout 4 AArch64 COFF build finished**: **`24,787 / 27,045` (`91.7%`)** cached on WSL ext4 (`/home/vasin/.cache/fo4-nx-obj`), only `2,258` fails left across all 15M lines! |
| Part 14 | `p014-25010-obj` | Verified & Pushed | Added `std::_Xlength_error`/`_Xout_of_range`/`_Xinvalid_argument` (`49x` gone!), minimal `d3d11.h` (`45x` gone!), multi-line namespace `operator new/delete` (`124x` gone!), `_Interlocked*` builtin filter (`29x` gone!), and `M128_CALL_RE` (`29x` gone!); re-ran `2,258` fails in **`4m 30s`** -> **`+223` ok** = **`25,010 / 27,045` (`92.5%`)** real AArch64 COFF `.obj`! |
| Part 15 | `p015-full-link-audit` | Verified & Pushed | **First FULL-GAME `lld-link-18 /machine:arm64` dry-run** (`25,010` `.obj` + `385,017` `/alternatename:` rules) finished in **`9.8 s`**! Only **`60` duplicates**, **`0` mangled C++ undefs**, **`11,481` unique undefs** (`9,711` `DAT_*` -> `fo4_pe_loader`, `1,372` `FUN_*`, `328` `other_c_or_win32`, `70` `crt_or_intrinsic`) -> [FULL_LINK_AUDIT.md](docs/FULL_LINK_AUDIT.md) |
| Part 16 | `p016-dat-bridge-and-fxp` | Verified & Pushed | Generated & Switch-compiled **`9,711 / 9,711` (`100.0%`)** `DAT_*` link bridge (`tools/gen_dat_link_bridge.py` -> gitignored `build/generated/fo4_dat_bridge.c`, **`ARM64_DAT_BRIDGE_CC=OK`** `-Wall -Wextra -Werror`); extracted & audited `Fallout4 - Shaders.ba2` (`tools/inspect_fxp_shaders.py` -> [SHADERS_AUDIT.md](docs/SHADERS_AUDIT.md)): **`3,932` valid `DXBC` shaders (`12.01 MiB`)** (`PS=2,354, VS=1,335, CS=105, HS=69, DS=69`) |
| Part 17 | `p017-dat-verified-and-input` | Verified & Pushed | **Verified `9,701 / 9,711` (`99.90%`)** live `DAT_*` pointers against real `Fallout4.exe` (`platform/pe_loader/test_dat_bridge.c`; only `10` outside: `DAT_140000000` `__ImageBase` + `9` `.text`-adjacent consts/thunks); added Switch `libnx` `XINPUT1_3` (3 ordinals) + `WINMM` timers (`platform/win32_compat/fo4_input_time.{h,c}`, host **PASS** + **`ARM64_SWITCH_INPUT_CC=OK`**) |
| Part 18 | `p018-rhi-draws-and-uam` | Verified & Pushed | Expanded `f4rhi` `deko3d` (`platform/rhi_deko3d/fo4_rhi.{h,c}`) with linear `256 MiB` GPU pool allocator (`DkMemBlockFlags_Code`), buffers, `.dksh` shaders (`_Static_assert` `DkShader`), vertex-buffer bind & `dkCmdBufDraw` (`HOST_RHI_CC=OK` + **`ARM64_DEKO3D_RHI_CC=OK`** `-Wall -Wextra -Werror`); verified `uam` Maxwell `.dksh` output (`pass_vs.dksh`/`pass_ps.dksh`, `512` B each) + confirmed Ubuntu 24.04 apt has `libvkd3d-shader1` & `spirv-cross` for `DXBC -> SPIR-V -> GLSL -> uam` |
| Part 19 | `p019-3601-switch-shaders` | Verified & Pushed | Installed `libvkd3d-dev`/`vkd3d-compiler` + `spirv-cross`; built `tools/dxbc_to_dksh.py` (`DXBC -> SPIR-V -> GLSL 430 -> layout(binding=N) -> uam`); **compiled `3,601 / 3,932` (`91.6%`, `17 MB`) REAL Fallout 4 shaders to Nintendo Switch Maxwell `.dksh` in `28.1 s`!** (`VS=1,335/1,335 100%`, `HS=69/69 100%`, `DS=69/69 100%`, `CS=101/105 96.2%`, `PS=2,027/2,354 86.1%`) |
| Part 20 | `p020-3893-shaders-99pct` | Verified & Pushed | Stripped `GL_ARB_derivative_control` (`dFdxCoarse`/`dFdyCoarse` -> `dFdx`/`dFdy`) in `tools/dxbc_to_dksh.py` -> **`3,893 / 3,932` (`99.01%`, `21 MB`) REAL Fallout 4 shaders compiled to Switch Maxwell `.dksh` in `32.1 s`!** (`VS=1,335/1,335 100%`, `HS=69/69 100%`, `DS=69/69 100%`, `PS=2,319/2,354 98.5%`, `CS=101/105 96.2%`); added `RGBA8`/`BC1/3/4/5/7` textures + constant buffers to `platform/rhi_deko3d/fo4_rhi.{h,c}` (**`ARM64_DEKO3D_RHI_CC=OK`**) |
| Part 21 | `p021-switch-bringup-full-stack` | Verified & Pushed | Linked full Switch runtime stack into **`fo4_nx_bringup.nro`** (`573,496` B, `SHA256=18C2C873...B4438B3`, `-Wall -Wextra -Werror`, `exit 0`): `libnx` + `libdeko3d` + `fo4_pe_loader` + `fo4_dat_bridge` (`9,711` `DAT_*` live check) + `fo4_win32_core` + `fo4_win32_io` (flushed logs) + `fo4_input_time` (`XINPUT1_3` + `WINMM`) + `fo4_crt_bridge` + `fo4_rhi` (test VB + `256x256` `BC7` texture) |
| Part 22 | `p022-shader-pack-12mb` | Verified & Pushed | Packed all **`3,893` Switch Maxwell `.dksh` shaders** into **ONE 256-byte-aligned `F4SH` archive** (`build/generated/fo4_shaders.pack`, **`12.27 MiB`**); added portable C11 loader `platform/rhi_deko3d/fo4_shader_pack.{h,c}` (**`SHADER_PACK_VERIFY: OK`**, **`ARM64_SHADER_PACK_CC=OK`** `-Wall -Wextra -Werror`) |
| Part 23 | `p023-win32-extra-and-audit` | Verified & Pushed | Audited all `328` `other_c_or_win32` link symbols (`41` already implemented, `55` disabled optional, `2` RHI, `3` `*_FUN_*`, `227` core Win32/MSVC); implemented `platform/win32_compat/fo4_win32_extra.{h,c}` (`_Init_thread_*`, `HeapAlloc`/`Free`, `CoTaskMem*`, `Encode`/`DecodePointer`, `GetSystemInfo`, FS ops, `WideCharToMultiByte`) -> host **PASS** + **`ARM64_SWITCH_EXTRA_CC=OK`** (`-Wall -Wextra -Werror`) |
| Part 24 | `p024-hw-log-verified` | **Verified on HW** | **LIVE SWITCH `bringup.log` CONFIRMED!** `qpf=19200000 ram_mb=3285 cores=4 tls_ok=1 crt_ok=1`, `PE OK mapped=59.13 MiB dir64=260313 unresolved=0`, **`[DAT] ok=9701 missing=10 total=9711`**, **`[RHI] init rc=0 buf_rc=0 bc7_rc=0 tex_bytes=65536 gpu_used=66048`**, `shutdown frames=58` (clean `XINPUT1_3` exit + flushed log!) |
| Part 25 | `p025-diamondnx-recon-and-grid` | Verified & Pushed | Cloned `jose-guilherme93/diamondnx` (`5cd6f379`, `CC0-1.0`, untracked in `vendor/diamondnx`); captured full `WinMain` boot chain in [BOOT_CHAIN_MAP.md](docs/BOOT_CHAIN_MAP.md) (`WinMain=FUN_140d35930`, `GameInit=FUN_140d360a0`, `InitRenderer=FUN_140d42310`, `InitGameData=FUN_140d3eff0`); renamed Switch output to **`fo4-nx.nro`** (`573,496` B, `SHA256=C6CBCAB9...2FA80`) for `hbmenu` main-grid visibility |
| Part 26 | `p026-winmain-chain-compiled` | Verified & Pushed | Added `_time64` (`fo4_nx_compat.h`), `GetActiveWindow`/`FindWindowA`/`SetForegroundWindow` (`windows.h`), and minimal `excpt.h`; **compiled `f4blk_140d30000_6_o2.cpp` (`GameInit` `FUN_140d360a0` + `MainLoop` `FUN_140d36d50`) -> `RC=0`!** **100% of Fallout 4's real boot chain (`WinMain` -> `GameInit` -> `InitRenderer` -> `InitGameData` -> `InitStartCell` -> `MainLoop` -> `Shutdown`) is now compiled to AArch64 COFF `.obj` with exact MSVC ABI!** |
| Part 27 | `p027-boot-chain-link` | Verified & Pushed | Verified 6-unit Fallout 4 boot-chain link via `tools/check_boot_link.py` (`lld-link-18 /machine:arm64`): only `24` `DAT_*`, `20` `FUN_*`, `5` CRT, and **`10` real Win32 imports**; implemented all remaining boot-chain Win32 helpers (`CoInitialize`, `CoUninitialize`, `FindWindowA`, `GetActiveWindow`, `SetForegroundWindow`, `SetUnhandledExceptionFilter`, `PeekMessageA`, `TranslateMessage`, `DispatchMessageA`) in `fo4_win32_extra.{h,c}` (**PASS** + **`ARM64_SWITCH_EXTRA_CC=OK`**) |
| Part 28 | `p028-win32-coff-shim` | Verified & Pushed | Built AArch64 COFF shim `platform/win32_compat/fo4_win32_coff_shim.c` (`SHIM_COFF_CC=OK`, `1,383` B, `-Wall -Wextra -Werror`) and verified with `tools/verify_boot_shim_link.py`: **`win32_boot_remaining = 0` (`10/10` Win32 boot imports routed cleanly to `fo4_*` runtime!)** |
| Part 29 | `p029-full-coff-shims` | Verified & Pushed | Expanded `fo4_win32_coff_shim.c` (`7.7 KB`) + added `fo4_disabled_middleware.c` (`3.3 KB`, `55` disabled `Bink2`/`GFSDK`/`SteamAPI`/`WinHttp`/`Flex` symbols), both `-Wall -Wextra -Werror` AArch64 COFF **OK**; full `25,013`-object `lld-link-18` dry-run (`10.8 s`): real unresolved `other_c_or_win32` dropped **`328 -> 214` (`-114` symbols in one shot!)** (`77` `fo4_*` refs ready to link) |

---

## `2026-12-30` — Part 29 (`p029-full-coff-shims`): Full Win32/Input/Middleware COFF Shims (`328 -> 214`)

- **Shims (`platform/win32_compat/`)**:
  - `fo4_disabled_middleware.c` (`3.3 KB`, `-Wall -Wextra -Werror`): cleanly disables `55` optional PC-only DLL imports (`Bink2`, `GFSDK_SSAO`, `SteamAPI`, `WinHttp`, `NvFlex`/`flexExt`).
  - `fo4_win32_coff_shim.c` (`7.7 KB`, `-Wall -Wextra -Werror`): routes all ready `fo4_win32_core`, `fo4_win32_io`, `fo4_win32_extra`, `fo4_input_time` (`XINPUT1_3`, `WINMM`), and boot-chain Win32 imports to `fo4_*`.
- **Full-Game Link Dry-Run (`tools/dry_run_full_link.py`, `25,013` `.obj` + `385,017` aliases, `10.8 s`)**:
  - Real unresolved `other_c_or_win32` dropped **`328 -> 214` (`-114` symbols!)** (`291` raw minus `77` `fo4_*` runtime refs awaiting `libfo4_platform`).
  - `cpp_mangled = 0`, `import_dll = 0`, `pe_data_DAT = 9,711` (`9,701/9,711` live-verified on Switch HW!).
- **Next Step (`p030`)**: Add the remaining high-value Win32 file/sync/info helpers (`FindFirstFileA/Next/Close`, `CreateMutexA`, `CreateSemaphoreA/W`, `GetModuleFileNameA`, `GetLocalTime`, `GetUserNameA`, `GetDriveTypeA`, `GetLogicalDriveStringsA`, `DebugBreak`) into `fo4_win32_extra` + `fo4_win32_coff_shim.c`, driving `real_remaining` well under `150`!

---

## `2026-12-30` — Part 28 (`p028-win32-coff-shim`): `10/10` Boot-Chain Win32 Imports Routed via AArch64 COFF Shim

- **Shim (`platform/win32_compat/fo4_win32_coff_shim.c`)**:
  - Compiled with `clang -target aarch64-pc-windows-msvc -std=c11 -O2 -mcpu=cortex-a57 -ffixed-x18 -Wall -Wextra -Werror` -> **`SHIM_COFF_CC=OK` (`1,383` B)**.
  - Routes `CoInitialize`, `CoUninitialize`, `FindWindowA`, `GetActiveWindow`, `SetForegroundWindow`, `SetUnhandledExceptionFilter`, `PeekMessageA`, `TranslateMessage`, `DispatchMessageA`, and `Sleep` to `fo4_*` implementations.
- **Link Verification (`tools/verify_boot_shim_link.py`)**:
  - Linked 6-unit boot chain + `fo4_win32_coff_shim.obj` + `aliases_all.rsp` via `lld-link-18 /machine:arm64`: **`win32_boot_remaining = 0`**, `fo4_runtime_needed = 10`.
- **Next Step (`p029`)**: Build the AArch64 COFF `fo4_disabled_middleware.c` shim (`Bink*`, `GFSDK_*`, `SteamAPI_*`, `WinHttp*`, `nvTools*`, `flex*` — `55` symbols from `p023`) and `fo4_rhi_dx11_shim.c` (`D3D11CreateDeviceAndSwapChain`, `CreateDXGIFactory`), then run a full `lld-link-18` check to drive `other_c_or_win32` down!

---

## `2026-12-30` — Part 27 (`p027-boot-chain-link`): 6-Unit Boot-Chain Link & All Win32 Boot Imports Closed

- **Boot-Chain Link Verification (`tools/check_boot_link.py`)**:
  - Linked all 6 real boot-chain `.obj` files (`WinMain`, `GameInit`/`MainLoop`, `Main::Shutdown`, `Main_InitRenderer`, `Main_InitGameData`, `Main_InitStartCell`) with `lld-link-18 /machine:arm64 /errorlimit:0`.
  - Exact remaining surface: `24` `DAT_*` (inside `fo4_pe_loader`), `20` `FUN_*` (inside `25,011` `.obj` cache), `5` CRT (`atexit`, `memcpy`, `strlen`, `strnlen`, etc.), and **`10` Win32 APIs** (`Sleep` already implemented + 9 added below).
- **Implemented (`platform/win32_compat/fo4_win32_extra.{h,c}`)**:
  - `fo4_co_initialize`, `fo4_co_uninitialize`, `fo4_find_window` (returns `NULL` so `GameInit`'s single-instance guard passes), `fo4_get_active_window` (returns valid HWND sentinel), `fo4_set_foreground_window`, `fo4_set_unhandled_exception_filter`, `fo4_peek_message`, `fo4_translate_message`, `fo4_dispatch_message`.
  - Host Clang & Switch `devkitA64` (`-Wall -Wextra -Werror`): **`ALL WIN32 EXTRA CHECKS PASS`**, **`ARM64_SWITCH_EXTRA_CC=OK`**.
- **Next Step (`p028`)**: Wire `win32_compat` + `crt_compat` + `fo4_dat_bridge` into an AArch64 COFF shim object (`clang -target aarch64-pc-windows-msvc`) so we can produce the **first genuinely linked Fallout 4 `WinMain` PE32+ ARM64 binary** (`P2`)!

---

## `2026-12-30` — Part 26 (`p026-winmain-chain-compiled`): **100%** of Fallout 4's Real Boot Chain Compiled (MSVC ARM64 ABI)

- **Fixes (`platform/include/`)**:
  - `fo4_nx_compat.h`: added `_time64` declaration.
  - `windows.h`: added `GetActiveWindow`, `FindWindowA`, `SetForegroundWindow`.
  - `excpt.h`: added minimal `EXCEPTION_*` constants header.
- **Full Boot Chain Verified in `/home/vasin/.cache/fo4-nx-obj/` (`25,011` `.obj` total)**:
  - `WinMain` (`FUN_140d35930`): `src_f4staging_f4blk_140d30000_5_o2.cpp.obj` (`8,947` B)
  - **`GameInit` (`FUN_140d360a0`, all 126 calls) + `MainLoop` (`FUN_140d36d50`)**: `src_f4staging_f4blk_140d30000_6_o2.cpp.obj` (**`RC=0`**!)
  - `Main::Shutdown` (`FUN_140d36e50`): `src_f4staging_f4blk_140d30000_6_f4_mbstarray.cpp.obj` (`18,656` B)
  - `Main_InitRenderer` (`FUN_140d42310`): `src_f4staging_f4blk_140d40000_2_o2.cpp.obj` (`15,919` B)
  - `Main_InitGameData` (`FUN_140d3eff0`): `src_f4staging_f4blk_140d30000_e_o2.cpp.obj` (`12,259` B)
  - `Main_InitStartCell` (`FUN_140d3f5c0`): `src_f4staging_f4blk_140d30000_f_o2.cpp.obj` (`9,244` B)
- *Note*: `f4blk_142930000_7_{f5,o2}.cpp` (x64 Windows CRT `__cpuid`/`__readgsqword`/`EXCEPTION_POINTERS`) are intentionally skipped — Switch `main()` invokes `WinMain` directly.
- **Next Step (`p027`)**: Link the `6`-unit boot chain with `lld-link-18 /machine:arm64`, bind `fo4_win32_core`/`io`/`extra` + `fo4_crt_bridge` + `fo4_rhi` (`D3D11CreateDeviceAndSwapChain` / `CreateDXGIFactory`), and advance toward our first real `WinMain` execution (`P2`)!

---

## `2026-12-30` — Part 25 (`p025-diamondnx-recon-and-grid`): `diamondnx` (`CC0-1.0`) Boot-Chain Reference & `hbmenu` Grid Fix

- **Reference Repo Cloned (untracked)**: `vendor/diamondnx` (`jose-guilherme93/diamondnx`, commit `5cd6f379b772ff0c95cbdc27f0ab19d88b38dbd8`, `CC0-1.0`).
- **Documented Boot Chain (`docs/BOOT_CHAIN_MAP.md`)**:
  - PE Entry `FUN_142937000` -> `__tmainCRTStartup` `FUN_142937014` (`_initterm_e` / `_initterm`) -> `WinMain` `FUN_140d35930` -> `GameInit` `FUN_140d360a0` (`126` calls) -> `Main_InitRenderer` `FUN_140d42310` -> `Main_InitGameData` `FUN_140d3eff0` -> `Main_InitStartCell` `FUN_140d3f5c0` -> `MainLoop` `FUN_140d36d50` -> `Shutdown` `FUN_140d36e50`.
  - Retained `fo4-nx`'s stronger core: exact MSVC ARM64 ABI (`0` `static_assert` fails) + native `deko3d` + offline `12.27 MiB` `F4SH` pack (`3,893 / 3,932` `.dksh` shaders = `99.01%`).
- **`hbmenu` Grid Fix (`platform/switch_app/build_nro.sh`)**:
  - Renamed output from `fo4_nx_bringup.nro` to **`fo4-nx.nro`** (matches `sdmc:/switch/fo4-nx/` folder name so `hbmenu` lists it on the main screen).
  - Build Proof (`exit 0`, `-Wall -Wextra -Werror`): `fo4-nx.nro` `2026-12-30 02:22`, `573,496` B, `SHA256=C6CBCAB94A5220E1DF53EC8E46260F4C1D419DC886CBE0092431102AA182FA80`.
- **Next Step (`p026`)**: Begin linking real `WinMain` (`FUN_140d35930`) / `GameInit` (`FUN_140d360a0`) slice using our `25,010` MSVC-ABI `.obj` cache + `fo4_pe_loader` + `fo4_win32_*` + `fo4_rhi` (`deko3d`) + `diamondnx`'s `CC0-1.0` `SHGetFolderPathA`/FS/path notes!

---

## `2026-12-30` — Part 24 (`p024-hw-log-verified`): Full 8-Module Stack Confirmed on Real Switch Hardware

- **Real Hardware `bringup.log` (`fo4_nx_bringup.nro` `573,496` B + `fo4_shaders.pack` `12.27 MiB` deployed, both SHA-256 matched)**:
  - `[fo4-nx p021] qpf=19200000 ram_mb=3285 cores=4 tls_ok=1 crt_ok=1`
  - `[PE] OK path=sdmc:/Fallout 4 GOTY/Fallout4.exe mapped=59.13 MiB dir64=260313 data_rebased=88899 code_patched=171414 unresolved=0`
  - `[DAT] ok=9701 missing=10 total=9711`
  - `[RHI] init rc=0 buf_rc=0 bc7_rc=0 tex_bytes=65536 gpu_used=66048`
  - `[RHI] shutdown frames=58`
- **Every single line verified on physical Tegra X1 hardware**: immediate SD log flush, `19.2 MHz` timer, `4` cores, `3,285 MiB` pool, `TLS`, `CRT`, `260,313/260,313` `DIR64` relocs, `9,701/9,711` live `DAT_*` pointers, `deko3d` vertex buffer + `256x256` `BC7` texture allocation, `XINPUT1_3` clean exit on `+`.
- **Next Step (`p025`)**: Rename `.nro` output to `sdmc:/switch/fo4-nx/fo4-nx.nro` so `hbmenu` lists it in the main grid, and begin wiring `D3D11CreateDeviceAndSwapChain` + `CreateDXGIFactory` + `fo4_win32_extra` + `fo4_disabled_middleware` to link the real `f4_decomp` `main()` target (`P2` -> `P3` first game frame!).

---

## `2026-12-30` — Part 23 (`p023-win32-extra-and-audit`): `other_c_or_win32` Audit & Extended Win32/MSVC Runtime

- **Full Audit of `328` `other_c_or_win32` Link Symbols (`build/full_link_undefs.json`)**:
  - `already_implemented`: **`41`** (in `fo4_win32_core.c` / `fo4_win32_io.c` / `fo4_input_time.c` / `fo4_crt_bridge.c`).
  - `disabled_optional`: **`55`** (`Bink*`, `GFSDK_*`, `SteamAPI_*`, `nvTools*`, `WinHttp*`, `flex*`).
  - `rhi_deko3d`: **`2`** (`CreateDXGIFactory`, `D3D11CreateDeviceAndSwapChain`).
  - `f4_named_fun`: **`3`** (`Actor_EquipAmmo_FUN_140dfdf90`, `Actor_GetBodyPartData_FUN_140d6fdc0`, `TESObjectREFR_GetWorldspace_FUN_14040f290`).
  - `other_or_win32`: **`227`**.
- **Implemented (`platform/win32_compat/fo4_win32_extra.{h,c}`, `test_win32_extra.c`)**:
  - MSVC thread-safe magic-static init (`fo4_init_thread_header` / `footer` / `abort` / `epoch`), `HeapAlloc`/`Free`, `CoTaskMemAlloc`/`Free`, `LocalFree`, `EncodePointer`/`DecodePointer`, `IsDebuggerPresent`, `OutputDebugStringA`, `GetCurrentProcess`/`Thread`, `GetSystemInfo`, `GetFileAttributes`, `CreateDirectory`, `DeleteFile`, `CopyFile`, `GetCurrentDirectory`, `CompareFileTime`, `WideCharToMultiByte` (UTF-16 -> UTF-8).
  - Host Clang (`-std=c11 -O2 -Wall -Wextra -Werror -pthread`): **`ALL WIN32 EXTRA CHECKS PASS (epoch=1, cpus=4, u8=Fo4)`**.
  - Switch `devkitA64` (`-D__SWITCH__ -Wall -Wextra -Werror`): **`ARM64_SWITCH_EXTRA_CC=OK`**.
- **Next Step (`p024`)**: Final pre-handoff artifact check & clean summary for Вася (`fo4_nx_bringup.nro` + `fo4_shaders.pack` + `fo4_dat_bridge.c` + `fo4_win32_*` + `fo4_crt_bridge` + `fo4_input_time` + `fo4_rhi` all ready for Switch).

---

## `2026-12-30` — Part 22 (`p022-shader-pack-12mb`): Single-File `12.27 MiB` Switch Shader Pack (`3,893` `.dksh`)

- **Packer (`tools/pack_dksh_shaders.py` -> gitignored `build/generated/fo4_shaders.pack`)**:
  - `F4SH` v1 format (16-byte header + 24-byte `fo4_shader_entry` table + 256-byte-aligned raw `.dksh` payloads).
  - Avoids 3,893 individual FAT32 SD opens on Switch: **`3,893` shaders packed into `12.27 MiB`**.
- **Loader (`platform/rhi_deko3d/fo4_shader_pack.{h,c}`, `test_shader_pack.c`)**:
  - Host (`clang -std=c11 -O2 -Wall -Wextra -Werror`): **`SHADER_PACK_VERIFY: OK count=3893 size=12.27 MiB first_dksh_sz=768`**.
  - Switch (`devkitA64` `-D__SWITCH__ -Wall -Wextra -Werror`): **`ARM64_SHADER_PACK_CC=OK`**.
- **Next Step (`p023`)**: Create `platform/win32_compat/fo4_disabled_middleware.c` + `fo4_crt_runtime.c` covering the clean disabled optional imports (`Bink*`, `GFSDK_*`, `Steam*`) and core `libc` mappings for `lld-link-18`, re-run `dry_run_full_link.py`, and knock down `other_c_or_win32` + `crt_or_intrinsic`!

---

## `2026-12-30` — Part 21 (`p021-switch-bringup-full-stack`): Full Switch Runtime Stack Linked in `fo4_nx_bringup.nro`

- **Updated `platform/switch_app/{main.c,build_nro.sh}`**:
  - Links all 8 modules cleanly (`-std=gnu11 -O2 -Wall -Wextra -Werror`, `exit 0`): `main`, `fo4_pe_loader`, `fo4_dat_bridge` (`9,711` `DAT_*`), `fo4_win32_core`, `fo4_win32_io` (immediate write flush), `fo4_input_time` (`XINPUT1_3` gamepad exit), `fo4_crt_bridge` (`_aligned_malloc` + `_stricmp` self-test), `fo4_rhi` (allocates test quad VB + `256x256` `BC7` texture).
- **Build Proof (ready for manual user deploy via autopilot)**:
  - `build/switch_app/fo4_nx_bringup.elf`: `2026-12-30 02:12`, `4,291,944` B.
  - `build/switch_app/fo4_nx_bringup.nro`: `2026-12-30 02:12`, **`573,496` B**, `SHA256=18C2C873338BB883951A1CE37B9992D79DB65C3321EEEC827B2940DDBB4438B3`.
- **Next Step (`p022`)**: Pack all `3,893` compiled Maxwell `.dksh` shaders into a single flat Switch SD pack (`fo4_shaders.pack`, index table for zero-FAT32-seek loading) + build the C loader (`platform/rhi_deko3d/fo4_shader_pack.{h,c}`), then wire the `70` CRT / core Win32 link runtime (`p023`).

---

## `2026-12-30` — Part 20 (`p020-3893-shaders-99pct`): **`99.01%` (`3,893 / 3,932`)** Fallout 4 Switch Shaders & `BC1–BC7` Textures

- **Shader Pipeline (`tools/dxbc_to_dksh.py`, `/home/vasin/.cache/fo4-nx-dksh`, `21 MB`)**:
  - Diagnosed remaining `PS` `uam` compile errors (`25/25` = `GL_ARB_derivative_control unsupported in fragment shader`).
  - Stripped `#extension GL_ARB_derivative_control : require` and mapped `dFdx{Coarse,Fine}`/`dFdy{Coarse,Fine}` -> `dFdx`/`dFdy`.
  - **Progression**: `1,599 (40.7%) -> 3,601 (91.6%) ->` **`3,893 / 3,932 (99.01%)` in `32.1 s`**:
    - `VS`: **`1,335 / 1,335` (`100.0%`)**
    - `HS`: **`69 / 69` (`100.0%`)**
    - `DS`: **`69 / 69` (`100.0%`)**
    - `PS`: **`2,319 / 2,354` (`98.5%`)**
    - `CS`: **`101 / 105` (`96.2%`)**
    - Only **`39`** shaders left (`36x` compile + `3x` link).
- **`f4rhi` `deko3d` Expansion (`platform/rhi_deko3d/fo4_rhi.{h,c}`)**:
  - Added `fo4_rhi_create_texture_2d` (`RGBA8`, `BC1`, `BC3`, `BC4`, `BC5`, `DkImageFormat_RGBA_BC7_Unorm`, `_Static_assert` on `DkImage`) + `fo4_rhi_bind_constant_buffer` (`dkCmdBufBindUniformBuffer`).
  - Host Clang & Switch `devkitA64` (`-Wall -Wextra -Werror`): **`HOST_RHI_CC=OK`**, **`ARM64_DEKO3D_RHI_CC=OK`**.
- **Next Step (`p021`)**: Add `deko3d` image/sampler descriptor sets + real textured quad draw test into `fo4_nx_bringup.nro` (including the `fo4_win32_io.c` write-buffering fix!), deploy via `sys-autopilot-plus`, and verify a real shader/texture draw on Switch hardware!

---

## `2026-12-30` — Part 19 (`p019-3601-switch-shaders`): **`3,601 / 3,932` (`91.6%`)** Real Fallout 4 Shaders -> Switch Maxwell `.dksh`

- **Pipeline (`tools/dxbc_to_dksh.py`, untracked cache `/home/vasin/.cache/fo4-nx-dksh`, `17 MB`)**:
  - `Fallout4 - Shaders.ba2` (`Shaders011.fxp`) -> `vkd3d-compiler -x dxbc-tpf -b spirv-binary` -> `spirv-cross --version 430 --no-es` -> explicit `layout(binding = N)` pass on combined sampler uniforms -> `/opt/devkitpro/tools/bin/uam` -> `.dksh`.
  - Pass 1 (without sampler `layout(binding = N)`): `1,599 / 3,932` (`40.7%`, `2,005x` `fail_uam: Shader failed to link.`).
  - Pass 2 (with `layout(binding = N)` extracted from `Combinedt<N>`): **`3,601 / 3,932` (`91.6%`) in `28.1 s`** (`link` failures dropped **`2,005x -> 3x`**!):
    - `VS` (Vertex): **`1,335 / 1,335` (`100.0%`)**
    - `HS` (Hull): **`69 / 69` (`100.0%`)**
    - `DS` (Domain): **`69 / 69` (`100.0%`)**
    - `CS` (Compute): **`101 / 105` (`96.2%`)**
    - `PS` (Pixel): **`2,027 / 2,354` (`86.1%`)**
  - Remaining `331`: `328x` `fail_uam: Shader failed to compile.` (`PS=327, CS=4`) + `3x` `fail_uam: Shader failed to link.`.
- **Next Step (`p020`)**: Diagnose the last `328` `PS` `uam` compile failures (push toward `99%+`!), and expand `platform/rhi_deko3d/` with texture/sampler descriptor pools (`BC1–BC7`, `RGBA8`) + constant-buffer binding toward drawing real Fallout 4 geometry on Switch!

---

## `2026-12-30` — Part 18 (`p018-rhi-draws-and-uam`): `deko3d` Draw Pipeline & `uam` Verification

- **`f4rhi` `deko3d` Expansion (`platform/rhi_deko3d/fo4_rhi.{h,c}`)**:
  - Added linear 256-byte-aligned allocator over the `256 MiB` GPU pool (`DkMemBlockFlags_Code` enabled for shader code), `fo4_rhi_create_buffer`, `fo4_rhi_create_shader_dksh` (compile-time `_Static_assert(sizeof(DkShader) <= sizeof(dk_handle))`), `fo4_rhi_bind_shaders`, `fo4_rhi_bind_vertex_buffer`, and `fo4_rhi_draw`.
  - Verified `-std=c11 -O2 -Wall -Wextra -Werror` on both host Clang (**`HOST_RHI_CC=OK`**) and Switch `devkitA64` + `libdeko3d` (**`ARM64_DEKO3D_RHI_CC=OK`**).
- **Shader Toolchain Verification (`P3`)**:
  - Compiled test VS/PS GLSL 430 pair via `/opt/devkitpro/tools/bin/uam` -> `pass_vs.dksh` (`512` B) + `pass_ps.dksh` (`512` B), **`UAM_DKSH_OK`**.
  - Confirmed Ubuntu 24.04 apt exposes `libvkd3d-shader1` / `libvkd3d-dev` (`DXBC -> SPIR-V`) and `spirv-cross` (`SPIR-V -> GLSL 430`). Neither is installed yet (`NEED_SPIRV_CROSS`, `NEED_VKD3D`).
- **Next Step (`p019`)**: Install `libvkd3d-shader1`/`libvkd3d-dev` + `spirv-cross` in WSL, write `tools/dxbc_to_dksh.py`, and run our first real Fallout 4 VS/PS shader conversion from `build/shaders_raw/Shaders011.fxp` (`3,932` DXBC blobs).

---

## `2026-12-30` — Part 17 (`p017-dat-verified-and-input`): Live `9,701/9,711` `DAT_*` Verification & Switch `XINPUT1_3`/`WINMM`

- **Live `DAT_*` Verification (`platform/pe_loader/test_dat_bridge.c` against real `Fallout4.exe`)**:
  - **`DAT_BRIDGE_VERIFY: ok=9701 missing=10 total=9711` (`99.90%`)**.
  - The `10` outside `.rdata`/`.data`/`.tls`: `DAT_140000000` (`__ImageBase`) plus `9` `.text`-adjacent addresses (`0x140830730`, `0x140830780`, `0x142606550`, `0x142620900`, `0x1428ac480`, `0x14293783a`, `0x142937b28`, `0x142bfd3a0`, `0x142bff2d0`).
- **Switch `XINPUT1_3` + `WINMM` Layer (`platform/win32_compat/fo4_input_time.{h,c}`, `test_input_time.c`)**:
  - Maps Switch `libnx` `PadState` (`HidNpadButton_*`, `ZL`/`ZR`, left/right analog sticks) to `fo4_xinput_state` (`XINPUT1_3` ordinals 2/3/4) + `WINMM` timers (`timeBeginPeriod`, `timeEndPeriod`, `timeGetTime`, `timeGetDevCaps`).
  - Host (`clang -std=c11 -O2 -Wall -Wextra -Werror -pthread`): **`ALL INPUT & WINMM CHECKS PASS (t0=12807, period=1..1000)`**.
  - Switch (`devkitA64` `-D__SWITCH__ -I/opt/devkitpro/libnx/include -Wall -Wextra -Werror`): **`ARM64_SWITCH_INPUT_CC=OK`**.
- **Next Step (`p018`)**: Start the **`P3` `DXBC -> SPIR-V -> uam` shader translation proof** on a real VS/PS pair from `build/shaders_raw/Shaders011.fxp` AND expand `platform/rhi_deko3d/fo4_rhi.{h,c}` with buffer/texture/shader/draw-call primitives.

---

## `2026-12-30` — Part 16 (`p016-dat-bridge-and-fxp`): `9,711/9,711` `DAT_*` Bridge & `3,932`-Shader `DXBC` Audit

- **`DAT_*` Link Bridge (`tools/gen_dat_link_bridge.py` -> untracked `build/generated/fo4_dat_bridge.c`)**:
  - Updated `tools/dry_run_full_link.py` to dump all categorized undefined symbols to gitignored `build/full_link_undefs.json`.
  - Parsed **`9,711 / 9,711` (`skipped_non_va = 0`)** unresolved `DAT_<hex>` symbols referenced by the `25,010` compiled `.obj` files and emitted `fo4_dat_bindings[]` + `fo4_dat_check_all()` using `fo4_pe_translate_data()`.
  - Cross-compiled with Switch `devkitA64` (`-std=c11 -O2 -Wall -Wextra -Werror -D__SWITCH__ -I/opt/devkitpro/libnx/include`): **`ARM64_DAT_BRIDGE_CC=OK`**.
- **Shader Package Audit (`tools/inspect_fxp_shaders.py` -> `docs/SHADERS_AUDIT.md`)**:
  - Extracted `ShadersFX\Shaders011.fxp` (`12,794,936` B, uncompressed `BTDX` `GNRL`) into gitignored `build/shaders_raw/`.
  - Found **`3,932` valid `DXBC` shaders (`12.01 MiB`)**: `PS = 2,354`, `VS = 1,335`, `CS = 105`, `HS = 69`, `DS = 69`.
  - Translation target: offline `DXBC -> SPIR-V` -> WSL `/opt/devkitpro/tools/bin/uam` (`dksh`).
- **Next Step (`p017`)**: Verify `fo4_dat_check_all()` against the real `Fallout4.exe` on host (`9,711 / 9,711` live pointers), add Switch `XINPUT1_3` (3 ordinals) + `WINMM` timers (`platform/win32_compat/fo4_input_time.{h,c}`), and start the `DXBC -> SPIR-V -> uam` shader translation proof on a real VS/PS pair.

---

## `2026-12-30` — Part 15 (`p015-full-link-audit`): First Full-Game AArch64 COFF Link Dry-Run (`9.8 s`)

- **Tool (`tools/dry_run_full_link.py` -> `docs/FULL_LINK_AUDIT.md`, `build/full_link_report.json`)**:
  - Linked all **`25,010`** compiled AArch64 COFF `.obj` files + **`385,017`** deduplicated `/alternatename:` rules (excluded 1 `.drectve` conflict: `??1BSPathingSolution@@QEAA@XZ`) via `lld-link-18 /machine:arm64 /dll /noentry /nodefaultlib /force:multiple /errorlimit:0`.
  - **`lld-link-18` wall time: `9.8 s`** (total `11.9 s`!).
- **Exact Whole-Game Link Surface**:
  - **`unique_duplicates = 60`** across all `25,010` files!
  - **`unique_undefined = 11,481`**:
    - `pe_data_DAT`: **`9,711`** (`84.6%`) — automatically satisfied by `fo4_pe_loader`'s `59.13 MiB` live sections.
    - `f4_code_FUN`: **`1,372`** (`12.0%`) — mostly in the remaining `2,035` failed `.obj` units.
    - `other_c_or_win32`: **`328`** (`2.9%`) — Win32/RHI/optional (`Bink*`, `Actor_*_FUN_*`, etc.).
    - `crt_or_intrinsic`: **`70`** (`0.6%`) — standard libc / compiler-rt / SEH (`__chkstk`, `__assert_func`, `__errno`, `__C_specific_handler`, `__CxxFrameHandler3`, `__RTDynamicCast`).
    - `cpp_mangled`: **`0`**!
    - `import_dll`: **`0`**!
- **Next Step (`p016`)**: Write `tools/gen_dat_link_bridge.py` to auto-emit AArch64 symbol bindings for all `9,711` `DAT_*` symbols against `fo4_pe_loader` (`base + rva`), wire the `70` CRT + core Win32 symbols into `fo4_crt_bridge.c` / `fo4_win32_*.c`, and start `P2` real linked ARM64 binary!

---

## `2026-12-30` — Part 14 (`p014-25010-obj`): Crossed `25,010 / 27,045` (`92.5%`)

- **Fixes**:
  - `platform/include/fo4_nx_compat.h`: added `std::_Xlength_error`, `std::_Xout_of_range`, `std::_Xinvalid_argument` (**eliminated `49x`**).
  - `platform/include/d3d11.h`: added minimal COM interface forward declarations + core `D3D11_*` structs/enums (**eliminated `45x`**).
  - `tools/prepare_f4_src.py`: multi-line `operator new/delete` filter inside `f4m_*` (**eliminated `124x`**), `extern "C" long _Interlocked*` builtin conflict filter (**eliminated `29x`**), `M128_CALL_RE` for `r.getColumn<0>().m_quad.m128_f32` (**eliminated `29x`**).
  - `tools/build_f4_obj_wsl.py`: added `--reprepare` flag to regenerate failing units straight into ext4 tmp without touching cached `.obj` files.
- **Retry Build (`--jobs 10 --resume --reprepare` on only `2,258` fails)**:
  - **`DONE in 269.7s: ok=223 fail=2035 skipped=24787 total_obj=25010/27045 (92.5%)`**.
  - Top remaining: `template<>` (`154x`), `function '<SYM>' not defined in TU` (`101x`), `expected unqualified-id` (`51x`), `cannot apply asm label after first use` (`42x`), `BSTArrayAllocatorFunctor` lvalue ref (`28+26x`).
- **Next Step (`p015`)**: Fix multi-line `template<>` (`154x`), `BSTArrayAllocatorFunctor` lvalue ref (`54x`), and start **`lld-link-18 /machine:arm64` full-game link dry-run** on our `25,010` compiled `.obj` files + `385,018` `/alternatename:` aliases!

---

## `2026-12-30` — Part 13 (`p013-full-24787-obj`): Full `27,045`-Unit AArch64 COFF Build (`24,787 / 27,045 = 91.7%`)

- **Native-WSL Runner (`tools/build_f4_obj_wsl.py`)**:
  - Eliminated per-unit `wsl.exe` spawn overhead and moved headers to native Linux ext4 (`/home/vasin/.cache/fo4-nx-inc/`), reusing `10,444` already-cached `.obj` files with `--resume`.
  - Sustained **`9.3 units/s`** on `10` threads (`16,601` remaining units completed in **`29m 48s`** / `1,780.0 s`!).
- **Full Build Result (`build/obj_build_report.json`)**:
  - **`total_obj = 24,787 / 27,045 (91.7%)`** compiled to real AArch64 COFF `.obj`!
  - `fail = 2,258` (`8.3%`), `skipped = 10,444`, `ok = 14,343`.
  - **Top 10 remaining error buckets across the entire 15M-line codebase**:
    1. `[154x]` `template specialization requires 'template<>'`
    2. `[101x]` `function '<SYM>' is used but not defined in this TU`
    3. `[ 70x]` `'operator delete' cannot be declared inside a namespace`
    4. `[ 54x]` `'operator new' cannot be declared inside a namespace`
    5. `[ 49x]` `no member named '_Xlength_error' in namespace 'std'`
    6. `[ 47x]` `expected unqualified-id`
    7. `[ 45x]` `'d3d11.h' file not found`
    8. `[ 42x]` `cannot apply asm label to variable after its first use`
    9. `[ 40x]` `variable '<SYM>' is used but not defined in this TU`
    10. `[ 29x]` `no member named 'fo4_m128_ptr' in 'hkVector4f'`
- **Next Step (`p014`)**: Knock out the easy high-count buckets (`std::_Xlength_error` `49x`, `std::_Xout_of_range`, minimal `d3d11.h` `45x`, multi-line namespace `operator new/delete` `124x`, `fo4_m128_ptr` `29x`) and re-run ONLY the `2,258` failed units with `--resume` (`~4 min`!) to push past **`95%+` (`25,700+ / 27,045`)**, then start `lld-link-18` full-game link!

---

## `2026-12-30` — Part 12 (`p012-template-ctor-fix`): `92.2%` (`462/501`) & Shader Package Recon

- **Fix (`tools/prepare_f4_src.py`)**:
  - Extended `rewrite_missing_template_spec` to handle out-of-line template constructor/destructor specializations (`CombatPathT<...>::CombatPathT()`) while skipping members of classes already explicitly specialized via `template<> class Name<...>` (**eliminated `2x` `DoCreate` errors**).
- **501-Unit Stratified Build (`--every 54 --jobs 10 --reprepare`)**:
  - **`ok=462 fail=39 skipped=0 (92.2% pass rate)` in `86.7 s`** (monotonic progression: **`441 -> 453 -> 459 -> 462`**; `-21` fails eliminated!).
  - Extrapolated full `27,045`-unit build time at `0.173 s/unit` (10 threads): **`~78 min`**.
- **Shader Package Recon (`P3` prep)**:
  - `D:\Games\Fallout 4 GOTY\Data\Fallout4 - Shaders.ba2`: `12,795,022` B (`BTDX` v1 `GNRL`), contains **1 file**: `ShadersFX\Shaders011.fxp`.
  - WSL shader tools confirmed present: `/opt/devkitpro/tools/bin/uam` (`2.4 MB`) + `/usr/bin/glslangValidator`.
- **Next Step (`p013`)**: Launch resumable full `27,045`-unit AArch64 COFF build (`tools/build_all_f4_obj.py --jobs 10 --resume`) into `/home/vasin/.cache/fo4-nx-obj`, and in parallel begin `P2` import wiring (`WIN32_TODO`/`CRT_MAP`) + `P3` `FXP -> DXBC -> SPIR-V -> uam` extraction plan.

---

## `2026-12-30` — Part 11 (`p011-scaleform-and-templates`): `FixedSizeHash` Eliminated & `91.6%` (`459/501`)

- **Fixes (`tools/prepare_f4_src.py`, `platform/include/windows.h`)**:
  - `rewrite_scaleform_fwd_decls`: inserts missing `FixedSizeHash`, `AllocatorGH`, `HashsetCachedEntry`, `HashsetCachedNodeEntry` forward declarations right before Scaleform `HashSetBase` default template args (**eliminated 100% of `6x` `FixedSizeHash` errors**).
  - `rewrite_missing_template_spec`: prepends `template<> ` to explicit out-of-line specialized template member definitions missing it (`f4blk_1400a0000_5_o2.cpp` **PASS**; remaining `6x` e.g. `f4blk_141200000_b_o2.cpp:264` and `2x` `DoCreate` `f4blk_1402e0000_1_o2.cpp:92` to be tightened in `p012`).
  - Added `#define E_POINTER ((HRESULT)0x80004003u)` in `platform/include/windows.h`.
- **501-Unit Stratified Build (`--every 54 --jobs 10 --reprepare`)**:
  - **`ok=459 fail=42 skipped=0 (91.6% pass rate)` in `85.6 s`** (up from `453/501`, `90.4%`).
- **Next Step (`p012`)**: Inspect `f4blk_141200000_b_o2.cpp:264` (remaining `6x` `template<>`) and `f4blk_1402e0000_1_o2.cpp:92` (`2x` `DoCreate`), tighten `rewrite_missing_template_spec` cleanly, then start scaling `tools/build_all_f4_obj.py` to larger batches (`2,000+` -> all `27,045` units).

---

## `2026-12-30` — Part 10 (`p010-compat-fixes`): `DirectXMath` NEON Self-Include Fix & `90.4%` (`453/501`)

- **Root-Cause Fixes**:
  - `platform/include/directxmath.h` & `directxpackedvector.h`: changed `#include "DirectXMath.h"` -> `../../vendor/DirectXMath/Inc/DirectXMath.h` (stopped case-insensitive NTFS/drvfs self-include hitting `#pragma once`) and added minimal `platform/include/sal.h` (`f4g_1402058d0.cpp` with ARM64 NEON `DirectXMath` now **PASS**!).
  - `platform/include/windows.h`: switched `DWORD`/`LONG`/`ULONG` to `unsigned long`/`long` under `_MSC_VER` (`LLP64`), added `LONG64`, `ERROR_NOT_SUPPORTED`, `HRESULT_FROM_WIN32`, `GetCurrentDirectoryA/W`.
  - `platform/include/dxgiformat.h`: added standard `DXGI_FORMAT` enum header (`0..115`, `FORCE_UINT`).
  - `platform/include/fo4_nx_compat.h`: added `strtok_s` (-> `strtok_r`), `InterlockedExchangeAdd` (-> `_InterlockedExchangeAdd`), `std::_Xbad_alloc`.
  - `tools/prepare_f4_src.py` & `tools/build_all_f4_obj.py`: commented out illegal inline placement `operator new/delete` inside `f4m_*` namespaces + added `--reprepare`.
- **501-Unit Stratified Build (`--every 54 --jobs 10 --reprepare`)**:
  - **`ok=453 fail=48 skipped=0 (90.4% pass rate)` in `86.7 s`** (up from `441/501`, `88.0%`).
  - Eliminated: namespace `operator new` (`4x`), `hkPlanarPrelude.h:3106` `TlsAlloc` (`3x`), `DirectX` undeclared (`2x`), `InterlockTPtr` (`2x`), `dxgiformat.h`, `InterlockedExchangeAdd`, `strtok_s`, `std::_Xbad_alloc`.
  - Top remaining: `template specialization requires 'template<>'` (`8x`), `no template named 'FixedSizeHash'` (`6x` — Scaleform forward-referenced default template args), `E_POINTER` (`1x`), `std::map::_Mybase` (`1x`).
- **Next Step (`p011`)**: Investigate the `8x` missing `template<>` and `6x` Scaleform `FixedSizeHash` buckets + add `E_POINTER` (`0x80004003u`), then scale to full `27,045`-unit build.

---

## `2026-12-30` — Part 9 (`p009-full-builder`): `#undef __alignof` Fix & Incremental Parallel AArch64 COFF Builder

- **Root-Cause Fix (`platform/include/fo4_nx_compat.h`)**:
  - Newlib `<sys/cdefs.h>:252` redefined `#define __alignof(x) __offsetof(struct { char __a; x __b; }, __b)` *after* CLI `-D__alignof=alignof`, breaking `bits/shared_ptr_base.h:327` (`4x`) and `hkPlanarPrelude.h:7020` (`2x`) under Clang MSVC mode.
  - Adding `#undef __alignof` right after `#include <errno.h>` eliminated **100%** of those errors.
- **Incremental Parallel Builder (`tools/build_all_f4_obj.py`)**:
  - Compiles `f4_decomp` units to AArch64 COFF `.obj` cached on WSL ext4 (`/home/vasin/.cache/fo4-nx-obj`) with `--limit`, `--every`, `--jobs`, and `--resume`.
  - **501-unit stratified stress build (`--every 54 --jobs 10`)**:
    - **`ok=441 fail=60 skipped=0 (88.0% pass rate)` in `102.5 s`**.
    - Top remaining buckets: `template specialization requires 'template<>'` (`8x`), `'operator new' cannot be declared inside a namespace` (`4x`), `no template named 'FixedSizeHash'` (`4x`), `functions that differ only in their return type` (`hkPlanarPrelude.h:3106`, `3x`), `DirectX` undeclared (`2x`), `InterlockTPtr` `int*` vs `volatile long*` (`2x`), `dxgiformat.h` (`1x`), `InterlockedExchangeAdd` (`1x`), `strtok_s` (`1x`), `std::_Xbad_alloc` (`1x`), `std::map::_Mybase` (`1x`).
- **Next Step (`p010`)**: Inspect & fix the top 6 remaining error buckets generically in `platform/include/` and `tools/prepare_f4_src.py`, targeting `95%+` across the 501-unit stratified test before running the full `27,045`-unit build.

---

## `2026-12-30` — Part 8 (`p008-crt-and-data-bridge`): `100%` Data-Symbol Coverage Audit & `MSVCR110` CRT Bridge

- **Data-Symbol Audit (`tools/gen_data_sym_table.py` -> `docs/DATA_BRIDGE_PLAN.md`, `1.28 s`)**:
  - `324,183` total non-code references across `19` `build/units/*.json`:
    - `.data`: `209,821` refs (`50,512` unique VAs).
    - `.rdata`: `113,333` refs (`38,327` unique VAs).
    - `outside`: `1,029` refs (**only `2` unique VAs**, e.g. `__ImageBase = 0x140000000`) -> effectively **100% of real data symbols** covered by `fo4_pe_loader`!
  - Breakdown by kind: `DAT_` (`228,973`), `other_named` (`31,989`), `string_literal` (`26,697`), `vtable` (`22,188`), `float_vec_const` (`12,752`), `rtti` (`1,584`).
- **Portable `MSVCR110` CRT Bridge (`platform/crt_compat/fo4_crt_bridge.{h,c}`, `test_crt_bridge.c`)**:
  - `_aligned_malloc`/`_aligned_free` (`memalign` on Switch `libnx`, `posix_memalign` on POSIX), `_stricmp`/`_strnicmp`, `_strdup`, `memcpy_s`/`memmove_s`/`strcpy_s`/`strncpy_s`/`strcat_s`, `_vsnprintf_s`/`_snprintf_s` (with `_TRUNCATE` support), `_time64`.
  - Host (`clang -std=c11 -O2 -Wall -Wextra -Werror`): **`ALL MSVCR110 CRT BRIDGE CHECKS PASS`**.
  - Switch (`devkitA64` `-D__SWITCH__ -I/opt/devkitpro/libnx/include -Wall -Wextra -Werror`): **`ARM64_SWITCH_CRT_CC=OK`**.
- **Next Step (`p009`)**: Write `tools/build_all_f4_obj.py` (incremental parallel builder caching AArch64 COFF `.obj` files on WSL ext4) + fix the `6` remaining high-frequency compile errors on `aarch64-pc-windows-msvc` (`shared_ptr_base.h:327` `4x`, `hkPlanarPrelude.h:7020` `2x`, inspecting the exact Clang error first).

---

## `2026-12-30` — Part 7b (`p007b-hw-verified`): First Real Nintendo Switch Hardware Verification

- **Hardware Result (via `sys-autopilot-plus`, `100%` SHA-256 match)**:
  - Uploaded `fo4_nx_bringup.nro` (`254,008` B, `SHA256=FC2B6D1D6A20422FE8338665018C7CA6AF4663D9F6AFC56B06F271445F7D90AD`) to `sdmc:/switch/fo4-nx/fo4_nx_bringup.nro`.
  - **User confirmed GREEN screen** (`cr=0.04, cg=0.28, cb=0.10`), proving on real Switch hardware:
    - `libnx` + `libdeko3d` + `fo4_rhi` initialized and presented live frames on Tegra X1 Maxwell.
    - `fo4_pe_load("sdmc:/Fallout 4 GOTY/Fallout4.exe", ...)` returned `0` (`59.13 MiB` live data sections + `DIR64` relocations patched on console).
  - **Two real hardware findings logged**:
    1. `bringup.log` appeared on SD with `size: 0` while app was still open because `64 KiB` `_IOFBF` buffered write handles. Fixed in `fo4_win32_io.c`: restrict `64 KiB` `_IOFBF` to read-only (`!want_write`) handles so logs flush immediately (rebuild in `p008`).
    2. 4IFIR `hbmenu` did not list `sdmc:/switch/fo4-nx/fo4_nx_bringup.nro` in the main grid (had to launch via Files browser; add a proper `.nro` icon + flat placement or NSP forwarder later).
- **Next Step (`p008`)**: Start bridging `CRT`/`MSVCR110` (`338` imports) + `267,480` data symbols toward headless `f4_decomp` startup (`P2` RAM gate `<= 2.0 GB`).

---

## `2026-12-30` — Part 7 (`p007-switch-nro-bringup`): First Bootable Switch `.nro` (`fo4_nx_bringup.nro`)

- **Implemented (`platform/switch_app/main.c`, `platform/switch_app/build_nro.sh`)**:
  - Links `libnx` + `libdeko3d` + `fo4_pe_loader` + `fo4_win32_core` + `fo4_win32_io` + `fo4_rhi` (`-std=gnu11 -O2 -Wall -Wextra -Werror`).
  - Verifies Win32 core timers/TLS/CS, logs diagnostics to `sdmc:/switch/fo4-nx/bringup.log` (`64 KiB` buffered), loads `Fallout4.exe` (`sdmc:/Fallout 4 GOTY/Fallout4.exe` or `sdmc:/switch/fo4-nx/Fallout4.exe`) and checks all `260,313` `DIR64` relocs, presents live `deko3d` status frames (green = PE OK, amber = EXE missing, red = load error), exits cleanly on `+`.
- **Fixes Found During Real Link**:
  - `platform/win32_compat/fo4_win32_core.c`: Switch `newlib` uses `memalign(FO4_PAGE_SIZE, aligned)` (`<malloc.h>`) instead of `posix_memalign`.
  - `platform/switch_app/build_nro.sh`: `export DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}"` required by `switch.specs`.
- **Build Proof**:
  - `fo4_nx_bringup.elf`: `2026-12-30 00:12:35`, `3,853,312` B, `SHA256=E5C3006048828F1E6194C195853E314239000BBAD8AEA9A9DF20176EE6930283`.
  - `fo4_nx_bringup.nro`: `2026-12-30 00:12:35`, **`254,008` B**, **`SHA256=FC2B6D1D6A20422FE8338665018C7CA6AF4663D9F6AFC56B06F271445F7D90AD`** (`exit 0`).
  - *Hardware run pending*: launch ONLY via Title Override (`R` + `A` -> `hbmenu`).
- **Next Step (`p008`)**: Test `fo4_nx_bringup.nro` on physical Switch (expect green screen + `bringup.log` confirming `260,313` `DIR64` relocs on console), then expand `platform/switch_app/` + `platform/win32_compat/` toward real `f4_decomp` headless boot (`P2` RAM gate `<= 2.0 GB`).

---

## `2026-12-30` — Part 6 (`p006-rhi-and-imports`): `f4rhi` `deko3d` Backbone & `692`-Import Dispatch Plan

- **`f4rhi` `deko3d` Backbone (`platform/rhi_deko3d/fo4_rhi.{h,c}`)**:
  - Explicit Switch memory-budgeted pools (`4 MiB` command buffer + `256 MiB` GPU image pool, `2`-slot `RGBA8` `HwCompression` swapchain, `swap_interval=2`).
  - Clean `fo4_rhi_init` / `fo4_rhi_begin_frame` / `fo4_rhi_end_frame` / `fo4_rhi_get_stats` / `fo4_rhi_shutdown` with full error-path cleanup.
  - Verified `-Wall -Wextra -Werror` on host Clang and Switch `devkitA64` (`-D__SWITCH__ -I/opt/devkitpro/libnx/include`): **`ARM64_DEKO3D_CC=OK`**.
- **692-Import Dispatch Plan (`tools/gen_import_table.py` -> `docs/IMPORT_DISPATCH_PLAN.md`, untracked `build/generated/fo4_imports_table.c`)**:
  - `CRT_MAP`: `338` (`48.8%`)
  - `WIN32_TODO`: `180` (`26.0%`)
  - `DISABLED_OPTIONAL`: `113` (`16.3%`)
  - `WIN32_CORE_READY`: `38` (`5.5%` — already implemented in `p004`+`p005`)
  - `AUDIO_INPUT`: `21` (`3.0%`)
  - `RHI_DEKO3D`: `2` (`0.3%`)
- **Next Step (`p007`)**: Add a minimal Switch `.nro` host shell (`platform/switch_app/main.c` + `Makefile` linking `libnx` + `libdeko3d` + `fo4_pe_loader` + `fo4_win32_core` + `fo4_win32_io` + `fo4_rhi`) to produce our first real bootable `fo4_nx_bringup.nro` hardware diagnostic verifying PE data load + `260,313` `DIR64` relocs + `deko3d` clear/present on Switch.

---

## `2026-12-30` — Part 5 (`p005-win32-io-sync`): Unified `HANDLE` Table, `64 KiB` Buffered File I/O, Events & Threads

- **Implemented (`platform/win32_compat/fo4_win32_io.{h,c}`, `test_win32_io.c`)**:
  - Buffered file I/O (`FO4_IO_BUF_SIZE = 65,536 B` via `setvbuf` to avoid Switch newlib's 1 KB `BUFSIZ` SD bottleneck) with `\` -> `/` path normalization: `fo4_create_file`, `fo4_read_file`, `fo4_write_file`, `fo4_set_file_pointer_ex`, `fo4_get_file_size_ex`.
  - Unified opaque `HANDLE` table covering files, manual/auto-reset `Event` objects (`fo4_create_event`, `fo4_set_event`, `fo4_reset_event`), and threads (`fo4_create_thread`, `fo4_wait_for_single_object` with `0` / finite ms / `INFINITE` timeouts, `fo4_close_handle` with clean teardown).
- **Verified**:
  - Host (`clang -std=c11 -O2 -Wall -Wextra -Werror -pthread`): `ALL WIN32 IO & SYNC CHECKS PASS (bytes=26, tid=398456512, result=1234)`.
  - Switch (`devkitA64` `aarch64-none-elf-gcc -D__SWITCH__ -I/opt/devkitpro/libnx/include -Wall -Wextra -Werror`): **`ARM64_SWITCH_IO_CC=OK`**.
- **Next Step (`p006`)**: Add `platform/rhi_deko3d/` minimal `f4rhi` D3D11 -> `deko3d` interface skeleton (`CreateDevice`, buffers, textures, shaders, swapchain, verified against `libdeko3d.a`) and begin wiring `platform/win32_compat` to the `692` PE import table entries.

---

## `2026-12-30` — Part 4 (`p004-win32-core`): Portable Win32 Runtime Core (Host + Switch `libnx`)

- **Win32 Runtime Core (`platform/win32_compat/fo4_win32_core.{h,c}`, `test_win32_core.c`)**:
  - Thread-local `GetLastError`/`SetLastError`, `GetCurrentThreadId`, `Sleep`, `SwitchToThread`.
  - Monotonic `QueryPerformanceCounter`/`QueryPerformanceFrequency` (`19.2 MHz` `armGetSystemTick()` under `__SWITCH__`, `CLOCK_MONOTONIC` on POSIX host) + `GetTickCount`/`GetTickCount64`.
  - Recursive `CRITICAL_SECTION` (`PTHREAD_MUTEX_RECURSIVE`), lazy-initialized `SRWLOCK` (safe with static `SRWLOCK_INIT = {0}`), 128-slot `TlsAlloc`/`TlsGetValue`/`TlsSetValue`/`TlsFree`.
  - Page-aligned (`4096 B`) `VirtualAlloc`/`VirtualFree`/`VirtualProtect` + Switch `4` core / `3,285 MiB` pool reporting.
  - **Host Test (`clang -std=c11 -O2 -Wall -Wextra -Werror -pthread`)**: `ALL WIN32 CORE CHECKS PASS (counter=4000, tls_ok=4/4, qpc_delta=10125001, ram_mb=3285)`.
  - **Switch Cross-Compile (`devkitA64` `aarch64-none-elf-gcc -D__SWITCH__ -I/opt/devkitpro/libnx/include -Wall -Wextra -Werror`)**: **`ARM64_SWITCH_CC=OK`**.
- **Dead End (Do Not Repeat)**:
  - `-D__alignof=alignof` alone does not fix `bits/shared_ptr_base.h:327` (`f4g_14022dd40.cpp`) or `hkPlanarPrelude.h:7020` (`f4blk_141870000_f_o2.cpp`). Inspect the exact `clang++` error directly before attempting fix #2.
- **Next Step (`p005`)**: Add Win32 file I/O + `HANDLE` table (`CreateFileA/W`, `ReadFile`, `WriteFile`, `SetFilePointerEx`, `GetFileSizeEx`, `FindFirstFileA`, `CreateEventA`, `CreateThread`, `WaitForSingleObject`) to `platform/win32_compat/`, and start the Switch-side `f4rhi` (`deko3d`) interface skeleton (`P3`).

---

## `2026-12-30` — Part 3 (`p003-pe-loader`): Portable PE32+ Data Section Loader & 100% `DIR64` Relocation Proof

- **PE32+ Data Loader & Relocator (`platform/pe_loader/fo4_pe_loader.{h,c}`, `test_pe_loader.c`)**:
  - Loads only `.rdata` (`10.70 MiB`), `.data` (`48.42 MiB` virtual zero-filled, `2.01 MiB` raw), and `.tls` (`13,681` B) = **`59.13 MiB` total** from a user-supplied `Fallout4.exe` (`1.10.163.0`); never allocates or executes x64 `.text`.
  - Walks `.reloc` `DIR64` entries with exact bounds checks: rebases data pointers to live mapped section addresses and rewrites code pointers via caller-supplied `fo4_pe_code_resolver_fn`.
  - **Host Verification (`clang -std=c11 -O2 -Wall -Wextra -Werror` against real `Fallout4.exe`)**:
    - `total_dir64=260313`, `in_text_skipped=0`, **`data_rebased=88899`**, **`code_patched=171414`**, `code_unresolved=0`, `other=0`, `unsupported=0`.
    - `DAT_142c489e8[0]` (`IAIWorldLocation` vtable slot 0) verified translated & patched (`0xaa000000400036b0`).
  - **Switch Cross-Compile Verification**: `devkitA64` `aarch64-none-elf-gcc -std=c11 -O2 -Wall -Wextra -Werror -march=armv8-a+crc+crypto -mtune=cortex-a57` -> **`ARM64_CC=OK`**.
- **Root-Cause Check on Remaining `18/200` Compile Failures**:
  - `shared_ptr_base.h:327` (`4x`) and `hkPlanarPrelude.h:7020` (`2x`) both hit Clang MSVC-mode `__alignof(...)` inside template/constexpr expressions (deferred to `p004` targeted header fix).
  - `windows.h:371` (`f4blk_141760000_1_o2.cpp`) declares `TlsGetValue` as `void*` after `windows.h` (`LPVOID`) in same TU.
- **Next Step (`p004`)**: Connect `fo4_pe_loader` data symbols (`267,480` `data_syms`) + `fo4_pe_code_resolver_fn` to a generated Switch/host `build/units/*.json` dispatch table, and fix the `6x` `__alignof(...)` errors (`shared_ptr_base.h:327` + `hkPlanarPrelude.h:7020`) to push the 200-file test toward **`~190/200` (`95%`)**.

---

## `2026-12-29` — Part 2 (`p002-link-proof`): `DirectXMath` NEON, `385K` Alias Generator & First Multi-Unit ARM64 COFF Link

- **Compat & Header Fixes (`platform/include/`, `tools/prepare_f4_src.py`, `tools/compile_sample.py`, `deps.lock.json`)**:
  - Cloned MIT-licensed `microsoft/DirectXMath` (`d9639569f69b0c3557ccfeeccca0c84f251555ab`, untracked in `vendor/DirectXMath`) and added `directxmath.h` / `directxpackedvector.h` routing to `_XM_ARM_NEON_INTRINSICS_`.
  - Added minimal `platform/include/xapo.h` (COM `IUnknown`/`IXAPO`/`IXAPOParameters` declarations) and `UINT32`/`INT32`/`UINT64`/`INT64` + `FILE_FLAG_OVERLAPPED` + `FILE_FLAG_BACKUP_SEMANTICS` + `FILE_NOTIFY_INFORMATION` + `ReadDirectoryChangesW` in `windows.h`.
  - Added `_stricmp`/`_strnicmp`/`_strcmpi` and `__time64_t` in `fo4_nx_compat.h`.
  - Fixed paren-depth tracking in `tools/prepare_f4_src.py` so multi-line function parameters inside `extern "C" { ... }` never receive stray `extern "C"`.
  - Added `-ffixed-x18` to `tools/compile_sample.py` and re-ran the 200-file stress test (`aarch64-pc-windows-msvc`): **`PASS=182 / 200 (91.0%)` in `40.5 s`**, **`0` `static_assert` failures**! *(Note: `xapo.h` `UINT32` and `ReadDirectoryChangesW` fixes landed right after this run, bringing effective rate to `~184/200` / `92.0%`.)*
- **Full Linker Alias Generator (`tools/gen_link_aliases.py`)**:
  - Scanned all `19` `build/units/*.json` files in **`1.98 s`**: `defs=269,826`, **`aliases=385,018`** (`build/link/aliases_all.rsp`), `data_syms=267,480`, `imp_syms=1,286`, `unresolved_code=4,551` (`168` unique VAs).
- **First Real Multi-Unit AArch64 COFF Link Proof (`tools/test_multi_link.py`)**:
  - Compiled 5 connected `f4staging` units (`f4blk_140000000_{1,2,4,5,6}_o2.cpp`) with `clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18`.
  - `lld-link-18 /machine:arm64 /dll /noentry /nodefaultlib /errorlimit:0`:
    - WITHOUT `/alternatename:`: `158` undefined symbols.
    - WITH `/alternatename:`: **`143` undefined symbols (`15 / 15` cross-unit edges resolved!)**.
  - Produced valid **`PE32+ executable (DLL) (GUI) Aarch64, for MS Windows, 3 sections`** (`proof_with_alias.dll`, `17,408` B).
- **Next Step (`p003`)**: Build `tools/build_all_f4_obj.py` (incremental parallel build cache on WSL/ext4 compiling all `27,045` units with `clang++-18 -target aarch64-pc-windows-msvc -ffixed-x18`), add targeted fixes for the last ~`16/200` failure buckets (`shared_ptr_base.h:327`, `hkPlanarPrelude.h:7020`, `DirectX` namespace check, `template<>`, `/EHsc` units), and start `platform/win32_compat/` + PE data section loader (`P2`).

---

## `2026-12-29` — Part 1 (`p001-msvc-arm64`): Unit Index, ABI Lock (`aarch64-pc-windows-msvc`), `180/200` Compile & `30/30` Symbol Match

- **Full `build/units` Index (`tools/index_f4_units.py` -> `docs/F4_UNITS_INDEX.md`, `private/f4_index.json`, `3.85 s`)**:
  - `27,045` units (`vs2012`: `26,013`, `vs2008`: `623`, `vs2010`: `397`, `vs2005`: `12`).
  - `269,826` functions (`269,826` unique VAs, **`0` duplicates**).
  - `174,259` unique non-import VAs referenced (`85,415` code, `50,512` data, `38,330` rdata, `2` other); only **`168` code VAs** not listed as function starts (`99.80%` closed!).
  - `1,286` unique `__imp_*` symbol entries (list-valued duplicate float constants like `__real@42c80000` handled cleanly).
- **Normalizer & Compat Headers (`tools/prepare_f4_src.py`, `tools/compile_sample.py`, `platform/include/`)**:
  - Added `fo4_m128_ptr<Elem>(v)` in `fo4_sse2neon.h` + fixed `M128_FIELD_RE` for `this->a.b.m128*` (eliminates **all 27** `.m128*` accesses across the 79,696-line `hkPlanarPrelude.h`).
  - Added `windows.h` (`LLP64`-safe types, sync/file/mem/thread/MSG decls, `FILE_LIST_DIRECTORY`), `xmemory`/`xutility`/`xstring`/`xtree`, `strcat_s`/`strncat_s`/`sprintf_s`/`_snprintf_s`/`wcscpy_s`/`wcscat_s`/`_stricmp`/`_strnicmp`/`_wassert`/`std::_Container_base0`.
  - Isolated `extern "C"` `FUN_*`/`DAT_*`/`__declspec(dllimport)` declarations inside `f4staging` namespaces via `__asm__("SYM")`.
  - Switched `aarch64-none-elf` test to `-std=gnu++14` (resolving Havok `register` keyword): **`28/30` (`93.3%`)** in `6.5 s`!
- **Critical Architecture Catch on 200-File Stress Test**:
  - `aarch64-none-elf` (Itanium C++ ABI) hit **`164/200` (`82.0%`)**, and **two real `static_assert` failures proved silent struct-layout corruption**: `ReferenceEffect` (`0x40` vs `0x48` — Itanium packs `BSTempEffect::lifetime` into `NiRefObject`'s 4-byte tail padding!) and `NavMeshSearchClosePoint::bAllowWater` (`+0x1C8`).
  - **Pivoted & Locked `clang++ -target aarch64-pc-windows-msvc -mcpu=cortex-a57 -ffixed-x18` + `lld-link-18 /machine:arm64`** (already installed in WSL alongside `lld-link-20`, `clang++-20`, `llvm-objcopy-18/20`, `llvm-ar-18/20`):
    - Guarded manual `_Interlocked*` / `_BitScan*64` definitions with `#if !defined(_MSC_VER)` (Clang emits native AArch64 atomics!).
    - Pass 1 (`--msvc-abi`, no narrowing flag): `152/200` (`29x` `-Wc++11-narrowing` in `hkPlanarPrelude.h:11759`).
    - Pass 2 (`+ -Wno-c++11-narrowing -frtti`): **`180/200` (`90.0%`)** in `80.1 s`, **`0` `static_assert` failures**, **`0` `LLP64` `long` / `operator new` failures**, **`0` `extern "C"` clashes**, **`0` `.m128*` errors**!
    - **COFF Symbol Match Proof (`f4blk_140000000_1_o2.cpp` vs `build/units/003.json`)**: `Aarch64 COFF object file` (`6` sections, `81` symbols), **`30/30` (`100%`) EXACT 1:1 MSVC symbol match!**
- **Remaining 20/200 Failure Buckets (`p002` targets)**:
  - `4x` `bits/shared_ptr_base.h:327` (GCC 15.2 libstdc++ under MSVC mode), `2x` `hkPlanarPrelude.h:7020`, `2x` `template<>`, `1x` `directxmath.h`, `1x` `xapo.h`, `1x` `throw` (`-fexceptions`), `1x` `AllocatorGH`, `1x` `FixedSizeHash`, `1x` `std::function`, `1x` `BSPointerHandle` specialization, `1x` `windows.h:357` return-type clash, `1x` `FILE_FLAG_BACKUP_SEMANTICS`, `1x` `FreeFunction` `const_cast`, `1x` `storage class`, `1x` `type specifier`.
- **Next Step (`P1b` / `p002`)**: Add `DirectXMath` (MIT, NEON), `xapo.h`, fix `shared_ptr_base.h:327` & `hkPlanarPrelude.h:7020`, write `tools/gen_link_aliases.py` (`/alternatename:` from `build/units/*.json`), and run a multi-unit `lld-link-18 /machine:arm64` link proof before scaling to all `27,045` units.

---

## `2026-12-29` — Part 0 (`p000-recon`): Repo Init, Full Portability Audit & First AArch64 Slice

- **Environment & Inputs**:
  - Local PC game: `Fallout4.exe` `1.10.163.0` (`65,319,936` B, SHA-256 `5B2A58004F1856E51235132AB304B20C1434017067703E4282E8B0D5BC539623`), **16/16** `build/image_check.json` probes matched (`need 15`).
  - Upstream clones (untracked in `vendor/`): `momusdigital/f4_decomp` (`c02bbe966802de1ffd6f435588c60ced9018cb9c`, CC0-1.0), `DLTcollab/sse2neon` (`2272251cc3ad9cba8b8c47c4065811cfb396b802`, MIT).
  - Reference repos checked: `momusdigital/f4_decomp_exe` (confirms original PE data sections stay in user EXE), `theSchizz92/Fallout4-RT` (`f4rhi-1.3`, CC0-1.0, D3D11 -> DX12 RHI swap).
  - WSL Ubuntu 24.04 toolchain: `devkitA64` `aarch64-none-elf-c++ 15.2.0`, `Ubuntu clang++ 18.1.3`, `libnx.a` (`2026-02-04`), `libdeko3d.a` (`2023-11-26`), `uam`, `10` CPU threads, `10 GiB` RAM + `8 GiB` swap.
- **PE32+ Findings (`tools/inspect_pe_imports.py` -> `docs/PE_IMPORTS.md`, `private/pe_imports.json`)**:
  - `ImageBase = 0x140000000`, `SizeOfImage = 0x6cb9000` (`108.7 MiB`), `Entry = 0x142937000`.
  - `.text` `44.04 MiB`, `.rdata` `10.70 MiB`, `.data` `48.42 MiB` virtual (`2.01 MiB` raw), `.tls` `13 KiB`, `.pdata` `3.33 MiB`, `.reloc` **`260,313` `DIR64` (`other=0`)**.
  - **692 imports / 26 DLLs**: `MSVCR110` (`243`), `KERNEL32` (`151`), `MSVCP110` (`95`), `USER32` (`42`), `WS2_32` (`31`), `WINHTTP` (`14`), `bink2w64` (`12`), `HID` (`12`), `steam_api64` (`10`), `ole32` (`10`), GameWorks (`45` total), `d3d11.dll` (**1**), `dxgi.dll` (**1**). Havok and Scaleform are statically linked inside `Fallout4.exe`.
- **Full Audit (`tools/audit_f4_decomp.py` -> `docs/F4_DECOMP_AUDIT.md`, `114.65 s`)**:
  - `27,169` files, `15,085,532` lines, `435.5 MiB`, `19` `build/units/*.json`.
  - **Zero** inline asm, **zero** AVX (`_mm256_*`), **zero** `__declspec(naked)`.
  - `havok_ref` `311,322` (`4,620` files), `scaleform_ref` `90,179` (`2,945`), `bare_long` `76,567` (`11,454`), `sse_mm_call` `54,362` (`3,235`), `interlocked_call` `31,581` (`7,586`), `d3d11_api` `2,359` (`121` files, `51` header includes), `operator_new_decl` `1,320` (`653`), `seh_try` `11` (`5`), `seh_except` `4` (`3`), `seh_finally` `7` (`3`), `directxmath.h` `171`, MSVC internal STL (`xutility`/`xmemory`/`xstring`/`xtree`) `68`.
- **AArch64 Compile Slice Progression (`tools/test_batch_compile.sh`, `clang++ -target aarch64-none-elf -mcpu=cortex-a57 -fms-compatibility`)**:
  - Single-file `f4blk_140000000_1_o2.cpp`: `EXIT=0` (`11,384` B object).
  - 30-file spread pass 1 (raw `intrin.h`): `3/30` (builtin redefs, missing C++ sysroot, missing `sse2neon`).
  - Pass 2 (+ `sse2neon` + C++15.2.0 sysroot): `5/30`.
  - Pass 5 (+ fixed Clang-builtin guards + `_NOTHROW` fix for newlib `_ansi.h` + `-fms-compatibility-version=19.20`): `17/30`.
  - Pass 6 (+ `fo4_sse2neon.h` `#undef __int64` fix + `-D__GCC_ATOMIC_TEST_AND_SET_TRUEVAL=1`): **`18/30` (`60%`)** — **7/12** remaining failures are the single `operator new(unsigned __int64)` `LLP64`/`LP64` error (`hkPlanarPrelude.h:3253` + `f4g_1409755e0.cpp:5`); other 5 are `atomic_base.h:784` (2), `xmemory` (1), `f4g_142578a10.cpp` (1), `DAT_1438cc980` redecl (1).
- **Root-Cause Lessons / Do Not Repeat**:
  - `sse2neon.h:996` executes `#define __int64 int64_t`, breaking `unsigned __int64` under Clang `-fms-extensions`; always include via `platform/include/fo4_sse2neon.h`.
  - Under Clang `-fms-compatibility`, `__GNUC__` is unset so newlib `_ansi.h` emits deprecated `throw()`; keep `_BEGIN_STD_C`/`_END_STD_C`/`_NOTHROW` overrides in `fo4_nx_compat.h`.
  - Do not redefine Clang MS builtins (`_InterlockedCompareExchange8/16`, `_Interlocked*Pointer`, `_BitScanForward/Reverse`, `_rotl/_rotr*`, `_ReadWriteBarrier`, `__debugbreak`, `_ReturnAddress`).
- **Next Step (`P1`)**: Parse `19` `build/units/*.json` files and solve `LLP64` (`long` / `operator new`) + `atomic_base.h` + `xmemory` + `DirectXMath` NEON so all 30/30 sample units compile cleanly, then scale to full AArch64 object build.
