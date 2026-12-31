#!/usr/bin/env python3
"""
Pack compiled Maxwell `.dksh` shaders from `/home/vasin/.cache/fo4-nx-dksh`
into one 256-byte-aligned binary archive for fast Switch SD loading:
  `build/generated/fo4_shaders.pack` (gitignored).

Format ("F4SH", v2):
  Header (16 B): magic[4]="F4SH", uint32 version=2, uint32 count, uint32 reserved=0
  Entry[count] (24 B each):
    uint32 index, uint32 stage (0=VS,1=PS,2=CS,3=HS,4=DS),
    uint32 fxp_offset, uint32 data_offset, uint32 data_size,
    uint32 dxbc_hash (FNV-1a 32 of the source DXBC bytecode blob)
  Payloads: 256-byte aligned raw `.dksh` blobs.

v2 adds the DXBC hash so the DX11 shim can map the bytecode the game passes
to CreateVertexShader/CreatePixelShader straight to the compiled .dksh entry.
"""

from __future__ import annotations

import hashlib
import pathlib
import re
import struct

ROOT = pathlib.Path("/mnt/d/Anti/fo4-nx")
DKSH_DIR = pathlib.Path("/home/vasin/.cache/fo4-nx-dksh")
OUT_PACK = ROOT / "build" / "generated" / "fo4_shaders.pack"
FXP_PATH = ROOT / "build" / "shaders_raw" / "Shaders011.fxp"

STAGE_ID = {"VS": 0, "PS": 1, "CS": 2, "HS": 3, "DS": 4}
NAME_RE = re.compile(r"^(\d+)_(VS|PS|CS|HS|DS)_([0-9a-fA-F]+)\.dksh$")


def align_up(x: int, a: int) -> int:
    return (x + (a - 1)) & ~(a - 1)


def fnv1a32(data: bytes) -> int:
    h = 2166136261
    for b in data:
        h ^= b
        h = (h * 16777619) & 0xFFFFFFFF
    return h


def dxbc_hash(fxp: bytes, off: int, want_stage: int) -> int:
    if off < 0 or off + 32 > len(fxp) or fxp[off:off + 4] != b"DXBC":
        raise SystemExit(f"DXBC magic missing at fxp offset 0x{off:x}")
    total_sz = struct.unpack_from("<I", fxp, off + 24)[0]
    if total_sz < 64 or off + total_sz > len(fxp):
        raise SystemExit(f"bad DXBC size {total_sz} at fxp offset 0x{off:x}")
    # Cross-check the stage against the SHDR/SHEX version token.
    chunk_count = struct.unpack_from("<I", fxp, off + 28)[0]
    stage_map = {0: 1, 1: 0, 2: -1, 3: 3, 4: 4, 5: 2}  # DXBC token -> F4SH stage (0=PS,1=VS,3=HS,4=DS,5=CS)
    found = None
    for c in range(min(chunk_count, 64)):
        c_off = struct.unpack_from("<I", fxp, off + 32 + c * 4)[0]
        if off + c_off + 12 > len(fxp):
            break
        tag = fxp[off + c_off:off + c_off + 4]
        if tag in (b"SHDR", b"SHEX"):
            ver_tok = struct.unpack_from("<I", fxp, off + c_off + 8)[0]
            found = (ver_tok >> 16) & 0xFFFF
            break
    if found is not None and stage_map.get(found) != want_stage:
        raise SystemExit(f"stage mismatch at 0x{off:x}: name stage {want_stage}, blob {found}")
    return fnv1a32(fxp[off:off + total_sz])


def main() -> int:
    files = sorted(DKSH_DIR.glob("*.dksh"))
    fxp = FXP_PATH.read_bytes() if FXP_PATH.is_file() else None
    entries: list[tuple[int, int, int, bytes, int]] = []
    for p in files:
        m = NAME_RE.match(p.name)
        if not m:
            continue
        idx = int(m.group(1))
        st = STAGE_ID[m.group(2)]
        fxp_off = int(m.group(3), 16)
        blob = p.read_bytes()
        h = dxbc_hash(fxp, fxp_off, st) if fxp is not None else 0
        entries.append((idx, st, fxp_off, blob, h))

    # The FXP stores many identical bytecode blobs at different offsets (same
    # DXBC -> same .dksh). Those "duplicates" are harmless for hash lookup.
    # A few bytecode blobs were compiled twice with a 1-2 byte difference in the
    # generated Maxwell code (uam register choice); both variants are valid and
    # hash lookup simply returns the first one.
    seen: dict[tuple[int, int], tuple[int, str]] = {}
    duplicates = 0
    variants = 0
    for idx, st, _fxp_off, blob, h in entries:
        if h == 0:
            continue
        key = (st, h)
        dk_sig = hashlib.sha256(blob).hexdigest()
        if key in seen:
            _prev_idx, prev_sig = seen[key]
            if prev_sig == dk_sig:
                duplicates += 1
            else:
                variants += 1
        else:
            seen[key] = (idx, dk_sig)

    header_sz = 16
    table_sz = len(entries) * 24
    cursor = align_up(header_sz + table_sz, 256)

    table = bytearray()
    payload = bytearray(cursor - (header_sz + table_sz))
    for idx, st, fxp_off, blob, h in entries:
        data_off = cursor
        data_sz = len(blob)
        table += struct.pack("<IIIIII", idx, st, fxp_off, data_off, data_sz, h)
        payload += blob
        padded = align_up(data_sz, 256)
        if padded > data_sz:
            payload += b"\x00" * (padded - data_sz)
        cursor += padded

    OUT_PACK.parent.mkdir(parents=True, exist_ok=True)
    with OUT_PACK.open("wb") as f:
        f.write(struct.pack("<4sIII", b"F4SH", 2, len(entries), 0))
        f.write(table)
        f.write(payload)

    hashed = sum(1 for e in entries if e[4] != 0)
    print(f"Packed {len(entries):,} shaders (v2, dxbc hashed={hashed:,}, identical_dups={duplicates}, "
          f"variants={variants}) -> {OUT_PACK} ({OUT_PACK.stat().st_size / (1024*1024):.2f} MiB)")
    return 0 if hashed == len(entries) else 1


if __name__ == "__main__":
    raise SystemExit(main())
