#!/usr/bin/env python3
"""Dump PE32+ import table (all DLLs, names/ordinals, IAT VAs) from a user-supplied Fallout4.exe into docs/."""

from __future__ import annotations

import argparse
import json
import pathlib
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--image", required=True, type=pathlib.Path)
    args = ap.parse_args()

    b = args.image.read_bytes()
    pe_off = struct.unpack_from("<I", b, 0x3C)[0]
    if b[pe_off : pe_off + 4] != b"PE\0\0":
        print("ERROR: not a PE image", file=sys.stderr)
        return 1
    mach, nsec, _, _, _, opt_sz, _ = struct.unpack_from("<HHIIIHH", b, pe_off + 4)
    opt = pe_off + 24
    img_base = struct.unpack_from("<Q", b, opt + 24)[0]
    size_of_img = struct.unpack_from("<I", b, opt + 56)[0]
    ep_rva = struct.unpack_from("<I", b, opt + 16)[0]

    sec_off = opt + opt_sz
    secs = []
    for i in range(nsec):
        name, vsize, va, rsize, rptr, _, _, _, _, flags = struct.unpack_from("<8sIIIIIIHHI", b, sec_off + i * 40)
        secs.append((name.rstrip(b"\0").decode(errors="replace"), va, vsize, rsize, rptr, flags))

    def rva_to_off(rva: int) -> int | None:
        for _, va, vsize, rsize, rptr, _ in secs:
            if va <= rva < va + max(vsize, rsize):
                off = rptr + (rva - va)
                return off if off < len(b) else None
        return None

    imp_rva, _ = struct.unpack_from("<II", b, opt + 112 + 8)
    imp_off = rva_to_off(imp_rva)
    imports: dict[str, list[dict]] = {}
    total = 0
    while imp_off is not None:
        ilt, _, _, name_rva, iat = struct.unpack_from("<IIIII", b, imp_off)
        if name_rva == 0:
            break
        noff = rva_to_off(name_rva)
        dll = b[noff : b.index(b"\0", noff)].decode("ascii", errors="replace")
        entries = []
        idx = 0
        while True:
            t_rva = (ilt or iat) + idx * 8
            toff = rva_to_off(t_rva)
            if toff is None:
                break
            val = struct.unpack_from("<Q", b, toff)[0]
            if val == 0:
                break
            iat_va = img_base + iat + idx * 8
            if val & (1 << 63):
                entries.append({"iat_va": hex(iat_va), "ordinal": int(val & 0xFFFF)})
            else:
                hoff = rva_to_off(int(val & 0x7FFFFFFF))
                if hoff is not None:
                    end = b.index(b"\0", hoff + 2)
                    fname = b[hoff + 2 : end].decode("ascii", errors="replace")
                    entries.append({"iat_va": hex(iat_va), "name": fname})
            idx += 1
        imports[dll] = entries
        total += len(entries)
        imp_off += 20

    out_dir = ROOT / "private"
    out_dir.mkdir(parents=True, exist_ok=True)
    # Keep full IAT VA map private; emit summary markdown in docs/
    (out_dir / "pe_imports.json").write_text(
        json.dumps(
            {
                "image_base": hex(img_base),
                "size_of_image": hex(size_of_img),
                "entry_va": hex(img_base + ep_rva),
                "sections": [
                    {"name": s[0], "va": hex(img_base + s[1]), "vsize": s[2], "raw_size": s[3], "flags": hex(s[5])}
                    for s in secs
                ],
                "total_imports": total,
                "imports": imports,
            },
            indent=2,
        ),
        encoding="utf-8",
    )

    md = [
        "# Fallout4.exe Import Surface (`1.10.163.0`)",
        "",
        f"- Image base: `{hex(img_base)}`, SizeOfImage: `{hex(size_of_img)}` ({size_of_img / 1048576:.1f} MiB), Entry: `{hex(img_base + ep_rva)}`",
        f"- Total imports: **{total}** across **{len(imports)}** DLLs",
        "",
        "| DLL | Count | Switch Strategy |",
        "|---|---|---|",
    ]
    strategy = {
        "MSVCR110.dll": "Map to newlib / libnx C runtime + compat shims",
        "MSVCP110.dll": "Map to libstdc++ / compat shims (check MSVC ABI thunks)",
        "KERNEL32.dll": "Real libnx Win32 shim (threads, sync, files, VirtualAlloc, TLS, QPC)",
        "USER32.dll": "Minimal window / message loop / input shim",
        "WS2_32.dll": "Offline stub / optional BSD sockets",
        "WINHTTP.dll": "Offline stub (Bethesda.net)",
        "IPHLPAPI.DLL": "Offline stub",
        "d3d11.dll": "Custom f4rhi over deko3d (only 1 entry import!)",
        "dxgi.dll": "Custom f4rhi over deko3d (only 1 entry import!)",
        "bink2w64.dll": "Skip / optional FFmpeg replacement",
        "steam_api64.dll": "Offline stub",
        "XINPUT1_3.dll": "libnx Hid/Pad",
        "X3DAudio1_7.dll": "libnx audout/audren spatial math",
        "HID.DLL": "Stub / libnx",
        "SETUPAPI.dll": "Stub",
        "WINMM.dll": "libnx timer / audio",
        "ADVAPI32.dll": "Registry INI / stub",
        "ole32.dll": "Minimal COM / CoInitializeEx",
        "OLEAUT32.dll": "Stub",
        "SHELL32.dll": "SD card save/config paths",
        "GDI32.dll": "Stub",
        "flexRelease_x64.dll": "Disable / zero-op GameWorks",
        "flexExtRelease_x64.dll": "Disable / zero-op GameWorks",
        "GFSDK_GodraysLib.x64.dll": "Disable / zero-op GameWorks",
        "GFSDK_SSAO_D3D11.win64.dll": "Disable / zero-op GameWorks",
        "nvToolsExt64_1.dll": "No-op profiler markers",
    }
    for dll, ents in sorted(imports.items(), key=lambda kv: -len(kv[1])):
        md.append(f"| `{dll}` | {len(ents)} | {strategy.get(dll, 'TBD')} |")

    (ROOT / "docs" / "PE_IMPORTS.md").write_text("\n".join(md) + "\n", encoding="utf-8")
    print(f"Wrote private/pe_imports.json and docs/PE_IMPORTS.md ({len(imports)} DLLs, {total} imports)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
