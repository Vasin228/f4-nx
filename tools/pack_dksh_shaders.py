#!/usr/bin/env python3
"""
Pack compiled Maxwell `.dksh` shaders from `/home/vasin/.cache/fo4-nx-dksh`
into one 256-byte-aligned binary archive for fast Switch SD loading:
  `build/generated/fo4_shaders.pack` (gitignored).

Format ("F4SH", v1):
  Header (16 B): magic[4]="F4SH", uint32 version=1, uint32 count, uint32 reserved=0
  Entry[count] (24 B each):
    uint32 index, uint32 stage (0=VS,1=PS,2=CS,3=HS,4=DS),
    uint32 fxp_offset, uint32 data_offset, uint32 data_size, uint32 reserved
  Payloads: 256-byte aligned raw `.dksh` blobs.
"""

from __future__ import annotations

import pathlib
import re
import struct

ROOT = pathlib.Path("/mnt/d/Anti/fo4-nx")
DKSH_DIR = pathlib.Path("/home/vasin/.cache/fo4-nx-dksh")
OUT_PACK = ROOT / "build" / "generated" / "fo4_shaders.pack"

STAGE_ID = {"VS": 0, "PS": 1, "CS": 2, "HS": 3, "DS": 4}
NAME_RE = re.compile(r"^(\d+)_(VS|PS|CS|HS|DS)_([0-9a-fA-F]+)\.dksh$")


def align_up(x: int, a: int) -> int:
    return (x + (a - 1)) & ~(a - 1)


def main() -> int:
    files = sorted(DKSH_DIR.glob("*.dksh"))
    entries: list[tuple[int, int, int, bytes]] = []
    for p in files:
        m = NAME_RE.match(p.name)
        if not m:
            continue
        idx = int(m.group(1))
        st = STAGE_ID[m.group(2)]
        fxp_off = int(m.group(3), 16)
        blob = p.read_bytes()
        entries.append((idx, st, fxp_off, blob))

    header_sz = 16
    table_sz = len(entries) * 24
    cursor = align_up(header_sz + table_sz, 256)

    table = bytearray()
    payload = bytearray(cursor - (header_sz + table_sz))
    for idx, st, fxp_off, blob in entries:
        data_off = cursor
        data_sz = len(blob)
        table += struct.pack("<IIIIII", idx, st, fxp_off, data_off, data_sz, 0)
        payload += blob
        padded = align_up(data_sz, 256)
        if padded > data_sz:
            payload += b"\x00" * (padded - data_sz)
        cursor += padded

    OUT_PACK.parent.mkdir(parents=True, exist_ok=True)
    with OUT_PACK.open("wb") as f:
        f.write(struct.pack("<4sIII", b"F4SH", 1, len(entries), 0))
        f.write(table)
        f.write(payload)

    print(f"Packed {len(entries):,} shaders -> {OUT_PACK} ({OUT_PACK.stat().st_size / (1024*1024):.2f} MiB)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
