# Fallout 4 (`1.10.163.0`) Boot Chain Map (`p025`)

Verified addresses cross-referenced from `diamondnx` (`5cd6f379`, `CC0-1.0`, `notes/22-boot-cadeia.md`) and our `vendor/f4_decomp` index (`269,826` funcs).

## Core Entry Points

| Stage | Address / Symbol | Role |
|---|---|---|
| PE Entry | `FUN_142937000` | Low-level CRT entry |
| CRT Startup | `FUN_142937014` | `_initterm_e(DAT_142c48858..DAT_142c48880)` -> `_initterm(DAT_142c18670..DAT_142c48850)` |
| `WinMain` | **`FUN_140d35930`** | Sets `hInstance`/`cmdLine`, runs `GameInit`, `MainLoop`, `Shutdown` |
| `GameInit` | **`FUN_140d360a0`** | 126 top-level subsystem init calls (`CoInitialize`, `FindWindowA == 0` guard) |
| `Main_InitRenderer` | **`FUN_140d42310`** | `Renderer::Init` -> `D3D11CreateDeviceAndSwapChain` (routes to `platform/rhi_deko3d/`) |
| `Main_InitGameData` | **`FUN_140d3eff0`** | Loads `Fallout4.esm` + registers `BA2` archives |
| `Main_InitStartCell` | **`FUN_140d3f5c0`** | Loads initial start cell |
| `MainLoop` | **`FUN_140d36d50`** | Frame loop (`Renderer::Begin/End`) |
| `Main::Shutdown` | **`FUN_140d36e50`** | Clean teardown |

## Architectural Advantage of `fo4-nx` Over `diamondnx`

- **Exact MSVC ABI**: `fo4-nx` compiles `f4_decomp` with `clang++ -target aarch64-pc-windows-msvc` (`0` `static_assert` fails), avoiding `diamondnx`'s `libstdc++` struct/string ABI patches (`BSStringPool`, `std::string`).
- **Native `deko3d` + Offline `.dksh`**: `fo4-nx` avoids Mesa NVK RAM/VRAM overhead and runtime shader translation (`3,893 / 3,932` = `99.01%` Fallout 4 shaders already compiled to a `12.27 MiB` `F4SH` pack).
- **Reused CC0-1.0 Knowledge**: Exact boot sequence, `.rodata`-in-RW linker note for `__nx_dynamic` relocs, `2 GiB` heap target, NSP packaging (`hacbrewpack`), and known `MainMenu.swf` (`Loader::CreateMovie`) checkpoints.
