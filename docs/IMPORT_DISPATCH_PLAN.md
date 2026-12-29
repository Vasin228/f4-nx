# Fallout 4 (`1.10.163.0`) Import Dispatch Plan

- Total imports classified: **692**

## By Implementation Bucket

| Bucket | Count | Share |
|---|---|---|
| `CRT_MAP` | **338** | 48.8% |
| `WIN32_TODO` | **180** | 26.0% |
| `DISABLED_OPTIONAL` | **113** | 16.3% |
| `WIN32_CORE_READY` | **38** | 5.5% |
| `AUDIO_INPUT` | **21** | 3.0% |
| `RHI_DEKO3D` | **2** | 0.3% |

## Key Coverage Notes

- Already implemented in `platform/win32_compat/` (`p004`+`p005`): **`38`** core `KERNEL32` primitives.
- Graphics (`d3d11.dll` + `dxgi.dll`): **`2`** entry points (routed to `platform/rhi_deko3d/`).
- Disabled optional middleware (GameWorks / Bethesda.net / Steam / Bink): **`113`** imports.
- Standard C/C++ runtime (`MSVCR110` + `MSVCP110`): **`338`** imports.
- Audio & Input (`XINPUT1_3`, `X3DAudio1_7`, `WINMM`, `HID`): **`21`** imports.
- Remaining Win32 APIs (`KERNEL32`/`USER32`/`ADVAPI32`/`ole32`/`SHELL32`/`GDI32`/`SETUPAPI`/`OLEAUT32`): **`180`** imports.
