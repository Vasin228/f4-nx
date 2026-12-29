#!/usr/bin/env python3
"""
Read-only recon of Fallout4 - Shaders.ba2 (BTDX GNRL) -> ShadersFX\\Shaders011.fxp.

Never commits extracted shaders; extracts to gitignored `build/shaders_raw/`
and writes a summary report to `docs/SHADERS_AUDIT.md`.
"""

from __future__ import annotations

import collections
import pathlib
import struct
import zlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
BA2_PATH = pathlib.Path(r"D:\Games\Fallout 4 GOTY\Data\Fallout4 - Shaders.ba2")
RAW_DIR = ROOT / "build" / "shaders_raw"
AUDIT_MD = ROOT / "docs" / "SHADERS_AUDIT.md"


def extract_first_gnrl(ba2: pathlib.Path) -> pathlib.Path:
    RAW_DIR.mkdir(parents=True, exist_ok=True)
    with ba2.open("rb") as f:
        magic, ver, typ, num_files, name_off = struct.unpack("<4sI4sIQ", f.read(24))
        assert magic == b"BTDX" and typ == b"GNRL", f"unexpected BA2 header: {magic} {typ}"
        # GNRL entry: name_hash(I) ext(4s) dir_hash(I) flags(I) offset(Q) packed_sz(I) unpacked_sz(I) align(I) = 36 B
        name_hash, ext, dir_hash, flags, data_off, packed_sz, unpacked_sz, align = struct.unpack(
            "<I4sIIQIII", f.read(36)
        )
        f.seek(data_off)
        if packed_sz:
            blob = zlib.decompress(f.read(packed_sz))
        else:
            blob = f.read(unpacked_sz)
    out = RAW_DIR / "Shaders011.fxp"
    out.write_bytes(blob)
    print(f"Extracted {out.name}: packed={packed_sz:,} unpacked={len(blob):,} B")
    return out


def scan_dxbc(fxp_path: pathlib.Path) -> None:
    data = fxp_path.read_bytes()
    offsets: list[int] = []
    pos = 0
    while True:
        idx = data.find(b"DXBC", pos)
        if idx < 0:
            break
        # Validate DXBC total size header at +24
        if idx + 32 <= len(data):
            total_sz = struct.unpack_from("<I", data, idx + 24)[0]
            if 64 <= total_sz <= len(data) - idx and total_sz < 4 * 1024 * 1024:
                offsets.append(idx)
                pos = idx + total_sz
                continue
        pos = idx + 4

    stages: collections.Counter[str] = collections.Counter()
    models: collections.Counter[str] = collections.Counter()
    stage_map = {0: "PS", 1: "VS", 2: "GS", 3: "HS", 4: "DS", 5: "CS"}
    total_dxbc_bytes = 0

    for off in offsets:
        total_sz = struct.unpack_from("<I", data, off + 24)[0]
        total_dxbc_bytes += total_sz
        chunk_count = struct.unpack_from("<I", data, off + 28)[0]
        if chunk_count > 64:
            stages["unknown"] += 1
            continue
        found = False
        for c in range(chunk_count):
            c_off = struct.unpack_from("<I", data, off + 32 + c * 4)[0]
            if off + c_off + 12 > len(data):
                break
            tag = data[off + c_off : off + c_off + 4]
            if tag in (b"SHDR", b"SHEX"):
                ver_tok = struct.unpack_from("<I", data, off + c_off + 8)[0]
                st = stage_map.get((ver_tok >> 16) & 0xFFFF, "other")
                maj = (ver_tok >> 4) & 0xF
                mn = ver_tok & 0xF
                stages[st] += 1
                models[f"{st}_{maj}_{mn}"] += 1
                found = True
                break
        if not found:
            stages["unknown"] += 1

    md = [
        "# Fallout 4 Shader Package Audit (`p016`)",
        "",
        f"- Source archive: `Fallout4 - Shaders.ba2` (`{BA2_PATH.stat().st_size:,}` B)",
        f"- Extracted package: `ShadersFX\\Shaders011.fxp` (`{len(data):,}` B)",
        f"- Valid `DXBC` shader blobs found: **`{len(offsets):,}`** (`{total_dxbc_bytes / (1024 * 1024):.2f} MiB`)",
        "",
        "## By Shader Stage",
        "",
        "| Stage | Count |",
        "|---|---:|",
    ]
    for k, v in stages.most_common():
        md.append(f"| `{k}` | **{v:,}** |")
    md += [
        "",
        "## By Shader Model",
        "",
        "| Model | Count |",
        "|---|---:|",
    ]
    for k, v in models.most_common():
        md.append(f"| `{k}` | **{v:,}** |")
    md += [
        "",
        "## Switch Translation Plan (`P3`)",
        "",
        "- WSL already has `/opt/devkitpro/tools/bin/uam` (`2.4 MB`) + `/usr/bin/glslangValidator`.",
        "- Next step: translate `DXBC -> SPIR-V` offline (via `vkd3d-shader` / `dxbc2spirv`), then compile to Maxwell `dksh` via `uam`.",
    ]
    AUDIT_MD.write_text("\n".join(md) + "\n", encoding="utf-8")
    print(f"Found {len(offsets):,} DXBC shaders ({total_dxbc_bytes / (1024 * 1024):.2f} MiB) -> {AUDIT_MD}")
    for k, v in stages.most_common():
        print(f"  {k:8s}: {v:6,}")


def main() -> int:
    fxp = extract_first_gnrl(BA2_PATH)
    scan_dxbc(fxp)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
