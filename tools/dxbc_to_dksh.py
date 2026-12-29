#!/usr/bin/env python3
"""
Offline shader pipeline for fo4-nx (runs inside WSL):
  Shaders011.fxp -> DXBC -> vkd3d-compiler (SPIR-V) -> spirv-cross (GLSL 430) -> uam (Maxwell .dksh)

Never commits extracted or compiled shaders; writes `.dksh` outputs to
`/home/vasin/.cache/fo4-nx-dksh` and reports stats to `build/shader_compile_report.json`.
"""

from __future__ import annotations

import argparse
import collections
import concurrent.futures
import json
import os
import pathlib
import re
import struct
import subprocess
import time

ROOT = pathlib.Path("/mnt/d/Anti/fo4-nx")
FXP_PATH = ROOT / "build" / "shaders_raw" / "Shaders011.fxp"
REPORT_PATH = ROOT / "build" / "shader_compile_report.json"

STAGE_MAP = {0: ("PS", "frag"), 1: ("VS", "vert"), 2: ("GS", "geom"), 3: ("HS", "tess_ctrl"), 4: ("DS", "tess_eval"), 5: ("CS", "comp")}


def scan_dxbc(data: bytes) -> list[tuple[int, int, str, str]]:
    out: list[tuple[int, int, str, str]] = []
    pos = 0
    while True:
        idx = data.find(b"DXBC", pos)
        if idx < 0:
            break
        if idx + 32 <= len(data):
            total_sz = struct.unpack_from("<I", data, idx + 24)[0]
            if 64 <= total_sz <= len(data) - idx and total_sz < 4 * 1024 * 1024:
                chunk_count = struct.unpack_from("<I", data, idx + 28)[0]
                st, uam_st = "UNK", ""
                if chunk_count <= 64:
                    for c in range(chunk_count):
                        c_off = struct.unpack_from("<I", data, idx + 32 + c * 4)[0]
                        if idx + c_off + 12 > len(data):
                            break
                        tag = data[idx + c_off : idx + c_off + 4]
                        if tag in (b"SHDR", b"SHEX"):
                            ver_tok = struct.unpack_from("<I", data, idx + c_off + 8)[0]
                            st, uam_st = STAGE_MAP.get((ver_tok >> 16) & 0xFFFF, ("UNK", ""))
                            break
                out.append((idx, total_sz, st, uam_st))
                pos = idx + total_sz
                continue
        pos = idx + 4
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--limit", type=int, default=0)
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 10)
    ap.add_argument("--out-dir", default="/home/vasin/.cache/fo4-nx-dksh")
    args = ap.parse_args()

    t0 = time.time()
    data = FXP_PATH.read_bytes()
    entries = [e for e in scan_dxbc(data) if e[3]]
    if args.limit > 0:
        entries = entries[: args.limit]

    out_dir = pathlib.Path(args.out_dir)
    tmp_dir = pathlib.Path("/tmp/fo4_sh_tmp")
    out_dir.mkdir(parents=True, exist_ok=True)
    tmp_dir.mkdir(parents=True, exist_ok=True)

    def convert_one(item: tuple[int, tuple[int, int, str, str]]) -> tuple[str, str, str]:
        i, (off, sz, st, uam_st) = item
        stem = f"{i:04d}_{st}_{off:08x}"
        dxbc_p = tmp_dir / f"{stem}.dxbc"
        spv_p = tmp_dir / f"{stem}.spv"
        glsl_p = tmp_dir / f"{stem}.glsl"
        dksh_p = out_dir / f"{stem}.dksh"
        try:
            dxbc_p.write_bytes(data[off : off + sz])
            p1 = subprocess.run(
                ["vkd3d-compiler", "-x", "dxbc-tpf", "-b", "spirv-binary", "-o", str(spv_p), str(dxbc_p)],
                capture_output=True, text=True, errors="replace",
            )
            if p1.returncode != 0 or not spv_p.is_file():
                err = (p1.stderr.strip().splitlines()[:1] or ["vkd3d failed"])[0]
                return st, "fail_vkd3d", err[:120]
            p2 = subprocess.run(
                ["spirv-cross", "--version", "430", "--no-es", "--output", str(glsl_p), str(spv_p)],
                capture_output=True, text=True, errors="replace",
            )
            if p2.returncode != 0 or not glsl_p.is_file():
                err = (p2.stderr.strip().splitlines()[:1] or ["spirv-cross failed"])[0]
                return st, "fail_spirv_cross", err[:120]
            # uam requires explicit layout(binding = N) on combined samplers and lacks GL_ARB_derivative_control
            glsl_txt = glsl_p.read_text(encoding="utf-8", errors="replace")
            if "GL_ARB_derivative_control" in glsl_txt:
                glsl_txt = glsl_txt.replace("#extension GL_ARB_derivative_control : require", "")
                glsl_txt = re.sub(r"\bdFdx(?:Coarse|Fine)\b", "dFdx", glsl_txt)
                glsl_txt = re.sub(r"\bdFdy(?:Coarse|Fine)\b", "dFdy", glsl_txt)
            if "uniform sampler" in glsl_txt:
                slot = [0]
                def _add_bind(m: re.Match[str]) -> str:
                    name = m.group(2)
                    tm = re.search(r"Combinedt(\d+)", name)
                    b = int(tm.group(1)) if tm else slot[0]
                    slot[0] = max(slot[0] + 1, b + 1)
                    return f"layout(binding = {b}) {m.group(1)}{name};"
                glsl_txt = re.sub(
                    r"^(uniform\s+(?:[iu]?sampler\w+)\s+)([A-Za-z_][A-Za-z0-9_]*)\s*;",
                    _add_bind,
                    glsl_txt,
                    flags=re.MULTILINE,
                )
            glsl_p.write_text(glsl_txt, encoding="utf-8")
            p3 = subprocess.run(
                ["/opt/devkitpro/tools/bin/uam", "-s", uam_st, "-o", str(dksh_p), str(glsl_p)],
                capture_output=True, text=True, errors="replace",
            )
            if p3.returncode != 0 or not dksh_p.is_file():
                err = (p3.stderr.strip().splitlines()[:1] or ["uam failed"])[0]
                return st, "fail_uam", err[:120]
            return st, "ok", ""
        finally:
            for p in (dxbc_p, spv_p, glsl_p):
                try:
                    p.unlink()
                except OSError:
                    pass

    counts: collections.Counter[str] = collections.Counter()
    by_stage: collections.Counter[str] = collections.Counter()
    err_hist: collections.Counter[str] = collections.Counter()

    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as ex:
        for st, status, err in ex.map(convert_one, enumerate(entries)):
            counts[status] += 1
            by_stage[f"{st}:{status}"] += 1
            if err:
                err_hist[f"{status}: {err}"] += 1

    elapsed = round(time.time() - t0, 1)
    ok = counts["ok"]
    report = {
        "elapsed_sec": elapsed,
        "total": len(entries),
        "ok": ok,
        "pass_rate_pct": round(100.0 * ok / max(1, len(entries)), 2),
        "counts": dict(counts),
        "by_stage": dict(by_stage.most_common()),
        "top_errors": [{"count": c, "error": k} for k, c in err_hist.most_common(15)],
    }
    REPORT_PATH.write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(f"DONE in {elapsed}s: ok={ok}/{len(entries)} ({report['pass_rate_pct']:.1f}%) counts={dict(counts)}")
    for row in report["top_errors"][:8]:
        print(f"  [{row['count']:3d}x] {row['error']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
