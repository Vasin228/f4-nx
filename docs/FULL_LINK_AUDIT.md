# Full-Game AArch64 COFF Link Dry-Run Audit (`p015`)

- Objects linked: **`25,013`**
- Alias file: `build/link/aliases_all.rsp` (`385,018` `/alternatename:` rules)
- `lld-link-18 /machine:arm64` time: **`10.8 s`** (exit `1`)
- Unique undefined symbols: **`11,444`**
- Unique duplicate symbols (`/force:multiple`): **`60`**

## Undefined Symbols by Category

| Bucket | Unique Count | Share |
|---|---:|---:|
| `pe_data_DAT` | **9,711** | 84.9% |
| `f4_code_FUN` | **1,372** | 12.0% |
| `other_c_or_win32` | **291** | 2.5% |
| `crt_or_intrinsic` | **70** | 0.6% |

## Sample Symbols (Non-Data / Non-FUN)

### `crt_or_intrinsic` (`70`)
- `__C_specific_handler`
- `__CxxFrameHandler3`
- `__RTDynamicCast`
- `__WSAFDIsSet`
- `__assert_func`
- `__chkstk`
- `__clean_type_info_names_internal`
- `__declspec(dllimport)`
- `__dllonexit`
- `__errno`

### `other_c_or_win32` (`291`)
- `Actor_EquipAmmo_FUN_140dfdf90`
- `Actor_GetBodyPartData_FUN_140d6fdc0`
- `CoCreateInstance`
- `CoSetProxyBlanket`
- `CreateDXGIFactory`
- `CreateFileW`
- `CreateMutexA`
- `CreateSemaphoreA`
- `CreateSemaphoreW`
- `D3D11CreateDeviceAndSwapChain`
