#!/usr/bin/env python3
"""
Incremental parallel AArch64 COFF builder for vendor/f4_decomp -> WSL ext4 cache.

Compiles `vendor/f4_decomp` units with `clang++ -target aarch64-pc-windows-msvc
-mcpu=cortex-a57 -ffixed-x18`, storing .obj outputs on fast WSL ext4
(`~/.cache/fo4-nx-obj`). Supports `--limit`, `--every`, `--jobs`, and `--resume`
so we can scale steadily from 200 -> 1,000 -> all 27,045 units.
"""

from __future__ import annotations

import argparse
import collections
import concurrent.futures
import json
import pathlib
import re
import subprocess
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parent.parent
F4_DIR = ROOT / "vendor" / "f4_decomp"
PREP_DIR = ROOT / "build" / "src_nx"
UNITS_DIR = F4_DIR / "build" / "units"
REPORT_PATH = ROOT / "build" / "obj_build_report.json"

sys.path.insert(0, str(ROOT / "tools"))
import prepare_f4_src


def to_wsl(p: pathlib.Path) -> str:
    s = str(p.resolve()).replace("\\", "/")
    if len(s) >= 2 and s[1] == ":":
        return f"/mnt/{s[0].lower()}{s[2:]}"
    return s


def load_unit_list() -> list[dict]:
    out: list[dict] = []
    for jf in sorted(UNITS_DIR.glob("*.json")):
        data = json.loads(jf.read_text(encoding="utf-8"))
        for u in data.get("units", []):
            src = u["source"].replace("\\", "/")
            if (F4_DIR / src).is_file():
                out.append({"source": src, "flags": u.get("flags", []), "compiler": u.get("compiler", "")})
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--limit", type=int, default=0, help="Max units to compile (0 = all)")
    ap.add_argument("--every", type=int, default=1, help="Sample every K-th unit")
    ap.add_argument("--jobs", type=int, default=10)
    ap.add_argument("--resume", action="store_true", help="Skip units whose .obj already exists")
    ap.add_argument("--reprepare", action="store_true", help="Re-run prepare_f4_src even if build/src_nx file exists")
    ap.add_argument("--cache-dir", default="/home/vasin/.cache/fo4-nx-obj", help="WSL ext4 object cache")
    args = ap.parse_args()

    t0 = time.time()
    units = load_unit_list()
    if args.every > 1:
        units = units[:: args.every]
    if args.limit > 0:
        units = units[: args.limit]

    # Ensure normalized headers exist once
    inc_src = F4_DIR / "include"
    if not (PREP_DIR / "include" / "f4_common.h").is_file():
        for hp in inc_src.rglob("*"):
            if hp.is_file():
                prepare_f4_src.prepare_file(hp, PREP_DIR / hp.relative_to(F4_DIR), is_staging=False, msvc_abi=True)

    # Create cache dir & check existing .obj set in one WSL call
    existing: set[str] = set()
    subprocess.run(["wsl.exe", "-e", "bash", "-c", f"mkdir -p {args.cache_dir}"], check=True)
    if args.resume:
        ls = subprocess.run(
            ["wsl.exe", "-e", "bash", "-c", f"find {args.cache_dir} -name '*.obj' -printf '%f\\n'"],
            capture_output=True,
            text=True,
        )
        existing = {line.strip() for line in ls.stdout.splitlines() if line.strip()}

    compat_wsl = to_wsl(ROOT / "platform" / "include")
    sse_wsl = to_wsl(ROOT / "vendor" / "sse2neon")
    dxm_wsl = to_wsl(ROOT / "vendor" / "DirectXMath" / "Inc")
    inc_wsl = to_wsl(PREP_DIR / "include")

    base_flags = [
        "-target", "aarch64-pc-windows-msvc",
        "-std=gnu++14",
        "-O2",
        "-mcpu=cortex-a57",
        "-ffixed-x18",
        "-fno-strict-aliasing",
        "-frtti",
        "-w",
        "-Wno-c++11-narrowing",
        "-fms-extensions",
        "-fms-compatibility-version=19.20",
        "-D__GCC_ATOMIC_TEST_AND_SET_TRUEVAL=1",
        "--sysroot=/opt/devkitpro/devkitA64/aarch64-none-elf",
        "-isystem", "/opt/devkitpro/devkitA64/aarch64-none-elf/include/c++/15.2.0",
        "-isystem", "/opt/devkitpro/devkitA64/aarch64-none-elf/include/c++/15.2.0/aarch64-none-elf",
        "-isystem", "/opt/devkitpro/devkitA64/aarch64-none-elf/include",
        f"-I{compat_wsl}",
        f"-I{sse_wsl}",
        f"-I{dxm_wsl}",
        f"-I{inc_wsl}",
        "-include", f"{compat_wsl}/fo4_nx_compat.h",
    ]

    def build_one(u: dict) -> tuple[str, str, str]:
        rel = u["source"]
        obj_name = rel.replace("/", "_") + ".obj"
        if args.resume and obj_name in existing:
            return rel, "skip", ""
        dst = PREP_DIR / rel
        if args.reprepare or not dst.is_file():
            prepare_f4_src.prepare_file(F4_DIR / rel, dst, is_staging=("f4staging" in rel), msvc_abi=True)
        src_wsl = to_wsl(dst)
        obj_wsl = f"{args.cache_dir}/{obj_name}"
        eh_flag = "-fexceptions" if "/EHsc" in u["flags"] else "-fno-exceptions"
        lang_flags = ["-x", "c", "-std=gnu11"] if rel.endswith(".c") else ["-std=gnu++14", "-frtti"]
        cmd = ["wsl.exe", "-e", "clang++", *base_flags]
        if rel.endswith(".c"):
            cmd = [x for x in cmd if x not in ("-std=gnu++14", "-frtti")]
            cmd += lang_flags
        cmd += [eh_flag, "-c", src_wsl, "-o", obj_wsl]
        proc = subprocess.run(cmd, capture_output=True, text=True, errors="replace")
        if proc.returncode == 0:
            return rel, "ok", ""
        errs = [l for l in (proc.stderr + "\n" + proc.stdout).splitlines() if "error:" in l]
        first = errs[0] if errs else (proc.stderr.strip().splitlines()[:1] or ["unknown"])[0]
        return rel, "fail", first

    ok = fail = skipped = 0
    hist: collections.Counter[str] = collections.Counter()
    samples: dict[str, str] = {}

    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as ex:
        for rel, status, err in ex.map(build_one, units):
            if status == "ok":
                ok += 1
            elif status == "skip":
                skipped += 1
            else:
                fail += 1
                key = err.split("error:", 1)[-1].strip() if "error:" in err else err
                key = re.sub(r"'[^']*(?:FUN|DAT)_[0-9A-Fa-f]+'", "'<SYM>'", key)
                key = re.sub(r"0x[0-9A-Fa-f]+", "0x<ADDR>", key)[:120]
                hist[key] += 1
                samples.setdefault(key, f"{rel} :: {err[:150]}")

    elapsed = round(time.time() - t0, 1)
    ran = ok + fail
    report = {
        "elapsed_sec": elapsed,
        "total_selected": len(units),
        "skipped": skipped,
        "ok": ok,
        "fail": fail,
        "pass_rate_pct": round(100.0 * ok / max(1, ran), 2),
        "top_errors": [{"count": c, "error": k, "example": samples[k]} for k, c in hist.most_common(20)],
    }
    REPORT_PATH.parent.mkdir(parents=True, exist_ok=True)
    REPORT_PATH.write_text(json.dumps(report, indent=2), encoding="utf-8")

    print(
        f"DONE in {elapsed}s: ok={ok} fail={fail} skipped={skipped} "
        f"({report['pass_rate_pct']:.1f}% of {ran} compiled) -> {REPORT_PATH}"
    )
    for row in report["top_errors"][:10]:
        print(f"  [{row['count']:3d}x] {row['error']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
