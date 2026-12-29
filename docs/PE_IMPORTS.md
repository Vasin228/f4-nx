# Fallout4.exe Import Surface (`1.10.163.0`)

- Image base: `0x140000000`, SizeOfImage: `0x6cb9000` (108.7 MiB), Entry: `0x142937000`
- Total imports: **692** across **26** DLLs

| DLL | Count | Switch Strategy |
|---|---|---|
| `MSVCR110.dll` | 243 | Map to newlib / libnx C runtime + compat shims |
| `KERNEL32.dll` | 151 | Real libnx Win32 shim (threads, sync, files, VirtualAlloc, TLS, QPC) |
| `MSVCP110.dll` | 95 | Map to libstdc++ / compat shims (check MSVC ABI thunks) |
| `USER32.dll` | 42 | Minimal window / message loop / input shim |
| `WS2_32.dll` | 31 | Offline stub / optional BSD sockets |
| `flexRelease_x64.dll` | 28 | Disable / zero-op GameWorks |
| `WINHTTP.dll` | 14 | Offline stub (Bethesda.net) |
| `bink2w64.dll` | 12 | Skip / optional FFmpeg replacement |
| `HID.DLL` | 12 | Stub / libnx |
| `steam_api64.dll` | 10 | Offline stub |
| `ole32.dll` | 10 | Minimal COM / CoInitializeEx |
| `GFSDK_GodraysLib.x64.dll` | 8 | Disable / zero-op GameWorks |
| `ADVAPI32.dll` | 6 | Registry INI / stub |
| `flexExtRelease_x64.dll` | 6 | Disable / zero-op GameWorks |
| `SETUPAPI.dll` | 4 | Stub |
| `WINMM.dll` | 4 | libnx timer / audio |
| `XINPUT1_3.dll` | 3 | libnx Hid/Pad |
| `SHELL32.dll` | 2 | SD card save/config paths |
| `X3DAudio1_7.dll` | 2 | libnx audout/audren spatial math |
| `nvToolsExt64_1.dll` | 2 | No-op profiler markers |
| `GDI32.dll` | 2 | Stub |
| `IPHLPAPI.DLL` | 1 | Offline stub |
| `GFSDK_SSAO_D3D11.win64.dll` | 1 | Disable / zero-op GameWorks |
| `d3d11.dll` | 1 | Custom f4rhi over deko3d (only 1 entry import!) |
| `dxgi.dll` | 1 | Custom f4rhi over deko3d (only 1 entry import!) |
| `OLEAUT32.dll` | 1 | Stub |
