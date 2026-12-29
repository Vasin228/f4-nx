#!/usr/bin/env python3
"""
Fast native-WSL incremental parallel AArch64 COFF builder for fo4-nx.

Runs *inside* WSL (zero wsl.exe spawn overhead per unit) and reads headers from
native Linux ext4 (`/home/vasin/.cache/fo4-nx-inc`) while reusing the existing
`/home/vasin/.cache/fo4-nx-obj` cache (`--resume` skips every existing .obj).
"""

from __future__ import annotations

import argparse
import collections
import concurrent.futures
import json
import os
import pathlib
import re
import subprocess
import sys
import time

ROOT = pathlib.Path("/mnt/d/Anti/fo4-nx")
F4_DIR = ROOT / "vendor" / "f4_decomp"
PREP_DIR = ROOT / "build" / "src_nx"
UNITS_DIR = F4_DIR / "build" / "units"
REPORT_PATH = ROOT / "build" / "obj_build_report.json"

sys.path.insert(0, str(ROOT / "tools"))
import prepare_f4_src


def load_unit_list() -> list[dict]:
    out: list[dict] = []
    for jf in sorted(UNITS_DIR.glob("*.json")):
        data = json.loads(jf.read_text(encoding="utf-8"))
        for u in data.get("units", []):
            src = u["source"].replace("\\", "/")
            if (F4_DIR / src).is_file():
                out.append({"source": src, "flags": u.get("flags", [])})
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 10)
    ap.add_argument("--resume", action="store_true")
    ap.add_argument("--reprepare", action="store_true", help="Re-run prepare_f4_src into ext4 tmp for every unit compiled")
    ap.add_argument("--cache-dir", default="/home/vasin/.cache/fo4-nx-obj")
    ap.add_argument("--inc-root", default="/home/vasin/.cache/fo4-nx-inc")
    ap.add_argument("--limit", type=int, default=0)
    args = ap.parse_args()

    t0 = time.time()
    cache = pathlib.Path(args.cache_dir)
    inc_root = pathlib.Path(args.inc_root)
    cache.mkdir(parents=True, exist_ok=True)

    existing: set[str] = set()
    if args.resume:
        existing = {p.name for p in cache.glob("*.obj") if p.stat().st_size > 0}

    units = load_unit_list()
    if args.limit > 0:
        units = units[: args.limit]
    todo = [u for u in units if not (args.resume and (u["source"].replace("/", "_") + ".obj") in existing)]
    skipped = len(units) - len(todo)
    print(f"Loaded {len(units)} units: {skipped} cached (skipped), {len(todo)} to compile on {args.jobs} jobs", flush=True)

    compat_dir = str(inc_root / "platform_include")
    sse_dir = str(inc_root / "sse2neon")
    dxm_dir = str(inc_root / "dxm")
    f4inc_dir = str(inc_root / "f4_include")

    base_flags = [
        "-target", "aarch64-pc-windows-msvc",
        "-O2",
        "-mcpu=cortex-a57",
        "-ffixed-x18",
        "-fno-strict-aliasing",
        "-w",
        "-Wno-c++11-narrowing",
        "-fms-extensions",
        "-fms-compatibility-version=19.20",
        "-D__GCC_ATOMIC_TEST_AND_SET_TRUEVAL=1",
        "--sysroot=/opt/devkitpro/devkitA64/aarch64-none-elf",
        "-isystem", "/opt/devkitpro/devkitA64/aarch64-none-elf/include/c++/15.2.0",
        "-isystem", "/opt/devkitpro/devkitA64/aarch64-none-elf/include/c++/15.2.0/aarch64-none-elf",
        "-isystem", "/opt/devkitpro/devkitA64/aarch64-none-elf/include",
        f"-I{compat_dir}",
        f"-I{sse_dir}",
        f"-I{dxm_dir}",
        f"-I{f4inc_dir}",
        "-include", f"{compat_dir}/fo4_nx_compat.h",
    ]

    # Pre-create a tiny local ext4 staging dir for source files being compiled
    src_tmp_root = pathlib.Path("/home/vasin/.cache/fo4-nx-src-tmp")
    src_tmp_root.mkdir(parents=True, exist_ok=True)

    def build_one(u: dict) -> tuple[str, str, str]:
        rel = u["source"]
        obj_name = rel.replace("/", "_") + ".obj"
        obj_path = cache / obj_name
        src_prep = PREP_DIR / rel
        if args.reprepare or not src_prep.is_file():
            # Normalize straight to fast ext4 temp file (and skip slow /mnt/d write)
            tmp_src = src_tmp_root / rel.replace("/", "_")
            prepare_f4_src.prepare_file(F4_DIR / rel, tmp_src, is_staging=("f4staging" in rel), msvc_abi=True)
            in_path = str(tmp_src)
            cleanup_tmp = True
        else:
            in_path = str(src_prep)
            cleanup_tmp = False

        eh_flag = "-fexceptions" if "/EHsc" in u["flags"] else "-fno-exceptions"
        lang_flags = ["-x", "c", "-std=gnu11"] if rel.endswith(".c") else ["-std=gnu++14", "-frtti"]
        cmd = ["clang++", *base_flags, *lang_flags, eh_flag, "-c", in_path, "-o", str(obj_path)]
        try:
            proc = subprocess.run(cmd, capture_output=True, text=True, errors="replace")
        finally:
            if cleanup_tmp:
                try:
                    os.unlink(in_path)
                except OSError:
                    pass
        if proc.returncode == 0:
            return rel, "ok", ""
        errs = [l for l in (proc.stderr + "\n" + proc.stdout).splitlines() if "error:" in l]
        first = errs[0] if errs else (proc.stderr.strip().splitlines()[:1] or ["unknown"])[0]
        return rel, "fail", first

    ok = fail = 0
    hist: collections.Counter[str] = collections.Counter()
    samples: dict[str, str] = {}
    last_log = time.time()

    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as ex:
        for idx, (rel, status, err) in enumerate(ex.map(build_one, todo), 1):
            if status == "ok":
                ok += 1
            else:
                fail += 1
                key = err.split("error:", 1)[-1].strip() if "error:" in err else err
                key = re.sub(r"'[^']*(?:FUN|DAT)_[0-9A-Fa-f]+'", "'<SYM>'", key)
                key = re.sub(r"0x[0-9A-Fa-f]+", "0x<ADDR>", key)[:120]
                hist[key] += 1
                samples.setdefault(key, f"{rel} :: {err[:150]}")
            now = time.time()
            if now - last_log >= 30.0 or idx == len(todo):
                rate = idx / max(0.001, now - t0)
                eta_m = (len(todo) - idx) / max(0.001, rate) / 60.0
                print(f"[{idx}/{len(todo)}] ok={ok} fail={fail} rate={rate:.1f}/s eta={eta_m:.1f}m", flush=True)
                last_log = now

    elapsed = round(time.time() - t0, 1)
    ran = ok + fail
    report = {
        "elapsed_sec": elapsed,
        "total_selected": len(units),
        "skipped": skipped,
        "ok": ok,
        "fail": fail,
        "total_obj_ok": skipped + ok,
        "pass_rate_pct": round(100.0 * ok / max(1, ran), 2),
        "overall_pass_pct": round(100.0 * (skipped + ok) / max(1, len(units)), 2),
        "top_errors": [{"count": c, "error": k, "example": samples[k]} for k, c in hist.most_common(20)],
    }
    REPORT_PATH.write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(f"DONE in {elapsed}s: ok={ok} fail={fail} skipped={skipped} total_obj={skipped+ok}/{len(units)} ({report['overall_pass_pct']:.1f}%)", flush=True)
    for row in report["top_errors"][:10]:
        print(f"  [{row['count']:3d}x] {row['error']}", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
