#!/usr/bin/env python3
"""Parallel AArch64 compilation harness for normalized build/src_nx/ units."""

from __future__ import annotations

import argparse
import collections
import concurrent.futures
import pathlib
import re
import subprocess
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parent.parent
F4_DIR = ROOT / "vendor" / "f4_decomp"
PREP_DIR = ROOT / "build" / "src_nx"


def to_wsl(p: pathlib.Path) -> str:
    s = str(p.resolve()).replace("\\", "/")
    if len(s) >= 2 and s[1] == ":":
        return f"/mnt/{s[0].lower()}{s[2:]}"
    return s


def pick_files(count: int) -> list[str]:
    all_cpp = sorted(
        p.relative_to(F4_DIR).as_posix()
        for d in ("src/f4staging", "src/f4global")
        for p in (F4_DIR / d).rglob("*.cpp")
    )
    if count >= len(all_cpp):
        return all_cpp
    step = max(1, len(all_cpp) // count)
    return all_cpp[::step][:count]


def compile_one(args: tuple[str, list[str], str]) -> tuple[str, bool, str]:
    rel, cflags, out_dir_wsl = args
    src_wsl = to_wsl(PREP_DIR / rel)
    obj_name = rel.replace("/", "_") + ".o"
    obj_wsl = f"{out_dir_wsl}/{obj_name}"
    cmd = ["wsl.exe", "-e", "clang++", *cflags, "-c", src_wsl, "-o", obj_wsl]
    proc = subprocess.run(cmd, capture_output=True, text=True, errors="replace")
    if proc.returncode == 0:
        return rel, True, ""
    err_lines = [l for l in (proc.stderr + "\n" + proc.stdout).splitlines() if "error:" in l]
    first = err_lines[0] if err_lines else (proc.stderr.strip().splitlines()[:1] or ["unknown"])[0]
    return rel, False, first


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--count", type=int, default=30)
    ap.add_argument("--jobs", type=int, default=8)
    ap.add_argument("--ms-compat", action="store_true", help="Enable -fms-compatibility")
    ap.add_argument("--msvc-abi", action="store_true", help="Use target aarch64-pc-windows-msvc (exact MSVC struct layout + LLP64 + mangling)")
    ap.add_argument("--only-prepared", action="store_true")
    args = ap.parse_args()

    t0 = time.time()
    rels = pick_files(args.count)
    if not args.only_prepared:
        print(f"Normalizing {len(rels)} sources + include/ into build/src_nx/ (msvc_abi={args.msvc_abi}) ...")
        import prepare_f4_src

        inc_src = F4_DIR / "include"
        for hp in inc_src.rglob("*"):
            if hp.is_file():
                prepare_f4_src.prepare_file(hp, PREP_DIR / hp.relative_to(F4_DIR), is_staging=False, msvc_abi=args.msvc_abi)
        for rel in rels:
            prepare_f4_src.prepare_file(F4_DIR / rel, PREP_DIR / rel, is_staging=("f4staging" in rel), msvc_abi=args.msvc_abi)

    compat_wsl = to_wsl(ROOT / "platform" / "include")
    sse_wsl = to_wsl(ROOT / "vendor" / "sse2neon")
    dxm_wsl = to_wsl(ROOT / "vendor" / "DirectXMath" / "Inc")
    inc_wsl = to_wsl(PREP_DIR / "include")
    out_wsl = "/tmp/fo4_nx_batch"
    subprocess.run(["wsl.exe", "-e", "bash", "-c", f"rm -rf {out_wsl} && mkdir -p {out_wsl}"], check=True)

    target = "aarch64-pc-windows-msvc" if args.msvc_abi else "aarch64-none-elf"
    cflags = [
        "-target", target,
        "-std=gnu++14",
        "-O2",
        "-mcpu=cortex-a57",
        "-ffixed-x18",
        "-fno-strict-aliasing",
        "-fno-exceptions",
        "-frtti",
        "-w",
        "-Wno-c++11-narrowing",
        "-fms-extensions",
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
    if args.msvc_abi:
        cflags += ["-fms-compatibility-version=19.20"]
    elif args.ms_compat:
        cflags += ["-fms-compatibility", "-fms-compatibility-version=19.20"]

    print(f"Compiling {len(rels)} units with clang++ ({args.jobs} jobs, target={target}) ...")
    ok = 0
    fail = 0
    hist: collections.Counter[str] = collections.Counter()
    samples: dict[str, list[str]] = collections.defaultdict(list)
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as ex:
        for rel, passed, err in ex.map(compile_one, [(r, cflags, out_wsl) for r in rels]):
            if passed:
                ok += 1
            else:
                fail += 1
                # Bucket error by message after 'error:'
                key = err.split("error:", 1)[-1].strip() if "error:" in err else err
                key = re.sub(r"'[^']*(?:FUN|DAT)_[0-9A-Fa-f]+'", "'<SYM>'", key)
                key = re.sub(r"0x[0-9A-Fa-f]+", "0x<ADDR>", key)[:120]
                hist[key] += 1
                if len(samples[key]) < 2:
                    samples[key].append(f"{rel} :: {err[:160]}")

    elapsed = round(time.time() - t0, 1)
    print(f"=== SUMMARY ({elapsed}s): PASS={ok} FAIL={fail} TOTAL={ok + fail} ({100.0 * ok / max(1, ok + fail):.1f}%) ===")
    for key, cnt in hist.most_common(20):
        print(f"  [{cnt:3d}x] {key}")
        for s in samples[key]:
            print(f"        ex: {s}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
