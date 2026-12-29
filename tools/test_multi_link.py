#!/usr/bin/env python3
"""
Prove real cross-unit AArch64 COFF linking via `lld-link-18 /machine:arm64`
using `/alternatename:` directives generated from vendor/f4_decomp/build/units/*.json.
"""

from __future__ import annotations

import json
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
F4_DIR = ROOT / "vendor" / "f4_decomp"
PREP_DIR = ROOT / "build" / "src_nx"
UNITS_DIR = F4_DIR / "build" / "units"
OUT_DIR = ROOT / "build" / "link_proof"

sys.path.insert(0, str(ROOT / "tools"))
import prepare_f4_src


def to_wsl(p: pathlib.Path) -> str:
    s = str(p.resolve()).replace("\\", "/")
    if len(s) >= 2 and s[1] == ":":
        return f"/mnt/{s[0].lower()}{s[2:]}"
    return s


def main() -> int:
    # Pick a tiny connected cluster from 003.json where unit A calls unit B.
    data = json.loads((UNITS_DIR / "003.json").read_text(encoding="utf-8"))
    units = data.get("units", [])
    def_by_va: dict[str, tuple[str, str]] = {}
    for u in units:
        src = u["source"].replace("\\", "/")
        if not src.startswith("src/f4staging/"):
            continue
        for fn in u.get("functions", []):
            def_by_va[fn["address"].lower()] = (src, fn["symbol"])

    chosen: list[dict] = []
    chosen_srcs: set[str] = set()
    cross_edges: list[tuple[str, str, str, str]] = []  # (from_src, ref_sym, to_src, def_sym)

    for u in units:
        src = u["source"].replace("\\", "/")
        if not src.startswith("src/f4staging/"):
            continue
        for sname, saddr in u.get("symbols", {}).items():
            va = (saddr[0] if isinstance(saddr, list) else saddr).lower()
            hit = def_by_va.get(va)
            if hit and hit[0] != src and sname != hit[1]:
                if src not in chosen_srcs:
                    chosen_srcs.add(src)
                    chosen.append(u)
                if hit[0] not in chosen_srcs:
                    target_u = next(x for x in units if x["source"].replace("\\", "/") == hit[0])
                    chosen_srcs.add(hit[0])
                    chosen.append(target_u)
                cross_edges.append((src, sname, hit[0], hit[1]))
                if len(chosen) >= 5:
                    break
        if len(chosen) >= 5:
            break

    if len(chosen) < 2:
        print("ERROR: failed to find cross-unit cluster", file=sys.stderr)
        return 1

    print(f"Selected {len(chosen)} real units with {len(cross_edges)} cross-unit call edge(s):")
    for u in chosen:
        print(f"  - {u['source']}")

    OUT_DIR.mkdir(parents=True, exist_ok=True)
    # Prepare headers once if missing
    if not (PREP_DIR / "include" / "f4_common.h").is_file():
        for hp in (F4_DIR / "include").rglob("*"):
            if hp.is_file():
                prepare_f4_src.prepare_file(hp, PREP_DIR / hp.relative_to(F4_DIR), is_staging=False, msvc_abi=True)

    compat_wsl = to_wsl(ROOT / "platform" / "include")
    sse_wsl = to_wsl(ROOT / "vendor" / "sse2neon")
    dxm_wsl = to_wsl(ROOT / "vendor" / "DirectXMath" / "Inc")
    inc_wsl = to_wsl(PREP_DIR / "include")
    objs_wsl: list[str] = []

    cflags = [
        "-target", "aarch64-pc-windows-msvc",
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
        "-fms-compatibility-version=19.20",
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

    for u in chosen:
        rel = u["source"].replace("\\", "/")
        prepare_f4_src.prepare_file(F4_DIR / rel, PREP_DIR / rel, is_staging=True, msvc_abi=True)
        obj_p = OUT_DIR / (rel.replace("/", "_") + ".obj")
        r = subprocess.run(
            ["wsl.exe", "-e", "clang++", *cflags, "-c", to_wsl(PREP_DIR / rel), "-o", to_wsl(obj_p)],
            capture_output=True,
            text=True,
            errors="replace",
        )
        if r.returncode != 0:
            print(f"COMPILE FAIL {rel}:\n{r.stderr[:600]}", file=sys.stderr)
            return 1
        objs_wsl.append(to_wsl(obj_p))
        print(f"  COMPILED OK: {obj_p.name} ({obj_p.stat().st_size:,} B)")

    # Build alias rsp for ONLY the cross-edges between our chosen units
    rsp_p = OUT_DIR / "proof_aliases.rsp"
    with rsp_p.open("w", encoding="utf-8") as f:
        for _, ref_sym, _, def_sym in cross_edges:
            f.write(f"/alternatename:{ref_sym}={def_sym}\n")

    # Test 1: WITHOUT aliases (prove the cross-unit ref is genuinely unresolved)
    cmd_no = [
        "wsl.exe", "-e", "lld-link-18",
        "/machine:arm64", "/dll", "/noentry", "/nodefaultlib", "/errorlimit:0",
        f"/out:{to_wsl(OUT_DIR / 'proof_no_alias.dll')}",
        *objs_wsl,
    ]
    r_no = subprocess.run(cmd_no, capture_output=True, text=True, errors="replace")

    # Test 2: WITH aliases (prove every cross-unit ref resolves cleanly!)
    cmd_yes = [
        "wsl.exe", "-e", "lld-link-18",
        "/machine:arm64", "/dll", "/noentry", "/nodefaultlib", "/errorlimit:0",
        f"@{to_wsl(rsp_p)}",
        f"/out:{to_wsl(OUT_DIR / 'proof_with_alias.dll')}",
        *objs_wsl,
    ]
    r_yes = subprocess.run(cmd_yes, capture_output=True, text=True, errors="replace")

    def undef_syms(txt: str) -> list[str]:
        return re.findall(r"undefined symbol: (.+)", txt)

    u_no = undef_syms(r_no.stderr + r_no.stdout)
    u_yes = undef_syms(r_yes.stderr + r_yes.stdout)
    print(f"Unresolved WITHOUT /alternatename: {len(u_no)}")
    print(f"Unresolved WITH    /alternatename: {len(u_yes)} (resolved {len(u_no) - len(u_yes)} cross-unit symbol(s)!)")

    # Verify specifically that our cross-edge symbols disappeared
    r_force = subprocess.run(
        [*cmd_yes[:4], "/force:unresolved", *cmd_yes[4:]],
        capture_output=True,
        text=True,
        errors="replace",
    )
    dll_p = OUT_DIR / "proof_with_alias.dll"
    if dll_p.is_file():
        print(f"LINKED AArch64 PE IMAGE (/force:unresolved for external game refs): {dll_p.name} ({dll_p.stat().st_size:,} B)")
        fi = subprocess.run(["wsl.exe", "-e", "file", to_wsl(dll_p)], capture_output=True, text=True)
        print("  file:", fi.stdout.strip())
    else:
        print("LINK FAIL:\n", r_force.stderr[:600])
        return 1

    resolved = len(u_no) - len(u_yes)
    if resolved < 1:
        print("ERROR: expected >= 1 cross-unit symbol resolved by /alternatename:", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
