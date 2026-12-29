# Fallout 4 Shader Package Audit (`p016`)

- Source archive: `Fallout4 - Shaders.ba2` (`12,795,022` B)
- Extracted package: `ShadersFX\Shaders011.fxp` (`12,794,936` B)
- Valid `DXBC` shader blobs found: **`3,932`** (`12.01 MiB`)

## By Shader Stage

| Stage | Count |
|---|---:|
| `PS` | **2,354** |
| `VS` | **1,335** |
| `CS` | **105** |
| `HS` | **69** |
| `DS` | **69** |

## By Shader Model

| Model | Count |
|---|---:|
| `PS_5_0` | **2,354** |
| `VS_5_0` | **1,335** |
| `CS_5_0` | **105** |
| `HS_5_0` | **69** |
| `DS_5_0` | **69** |

## Switch Translation Plan (`P3`)

- WSL already has `/opt/devkitpro/tools/bin/uam` (`2.4 MB`) + `/usr/bin/glslangValidator`.
- Next step: translate `DXBC -> SPIR-V` offline (via `vkd3d-shader` / `dxbc2spirv`), then compile to Maxwell `dksh` via `uam`.
