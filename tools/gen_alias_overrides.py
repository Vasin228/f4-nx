#!/usr/bin/env python3
"""
Generate reproducible `/alternatename:` RHS overrides for fo4-nx (p032a).

Reads:
  - vendor/f4_decomp/build/units/*.json
  - build/link/aliases_all.rsp
  - build/full_link_undefs.json (from tools/dry_run_full_link.py with /demangle:no)
  - /home/vasin/.cache/fo4-nx-obj/*.obj (via llvm-nm-18 --defined-only)

Writes (gitignored):
  - build/link/aliases_overrides.rsp

Each line is `/alternatename:<lhs>=<new_rhs>`. Consumers MUST replace any
existing rule with the same `<lhs>` instead of appending duplicates.
"""

from __future__ import annotations

import collections
import json
import pathlib
import subprocess
import time

ROOT = pathlib.Path("/mnt/d/Anti/fo4-nx")
UNITS_DIR = ROOT / "vendor" / "f4_decomp" / "build" / "units"
CACHE_DIR = pathlib.Path("/home/vasin/.cache/fo4-nx-obj")
ALIAS_RSP = ROOT / "build" / "link" / "aliases_all.rsp"
UNDEFS_JSON = ROOT / "build" / "full_link_undefs.json"
OUT_RSP = ROOT / "build" / "link" / "aliases_overrides.rsp"

STATIC_OVERRIDES = [
    ("atexit", "?atexit@@YAHP6AXXZ@Z"),
]


def load_fn_sym_to_obj() -> dict[str, list[str]]:
    """Map MSVC function symbol -> list of existing cached .obj paths."""
    obj_set = {p.name for p in CACHE_DIR.glob("*.obj") if p.stat().st_size > 0}
    mapping: dict[str, list[str]] = collections.defaultdict(list)
    for jf in sorted(UNITS_DIR.glob("*.json")):
        data = json.loads(jf.read_text(encoding="utf-8", errors="replace"))
        for u in data.get("units", []):
            src = u.get("source", "").replace("\\", "/")
            obj_name = src.replace("/", "_") + ".obj"
            if obj_name not in obj_set:
                continue
            obj_path = str(CACHE_DIR / obj_name)
            for fn in u.get("functions", []):
                sym = fn.get("symbol")
                if sym:
                    mapping[sym].append(obj_path)
    return mapping


def load_aliases() -> dict[str, str]:
    aliases: dict[str, str] = {}
    for line in ALIAS_RSP.read_text(encoding="utf-8", errors="replace").splitlines():
        if line.startswith("/alternatename:") and "=" in line:
            lhs, rhs = line[len("/alternatename:"):].split("=", 1)
            if lhs not in aliases and lhs != "??1BSPathingSolution@@QEAA@XZ":
                aliases[lhs] = rhs
    return aliases


def nm_defined_syms(obj_path: str) -> set[str]:
    p = subprocess.run(
        ["llvm-nm-18", "--defined-only", obj_path],
        capture_output=True, text=True, errors="replace",
    )
    out: set[str] = set()
    if p.returncode != 0:
        return out
    for line in p.stdout.splitlines():
        parts = line.split()
        if len(parts) >= 3:
            out.add(parts[2])
    return out


def same_stem_candidates(rhs: str, defined: set[str]) -> list[str]:
    if rhs.startswith("?") and "@@" in rhs:
        stem = rhs.split("@@", 1)[0] + "@@"
        return [s for s in defined if s.startswith(stem)]
    return []


def main() -> int:
    t0 = time.time()
    undef_data = json.loads(UNDEFS_JSON.read_text(encoding="utf-8", errors="replace"))
    candidates_syms: list[tuple[str, str]] = []
    for s in undef_data.get("mangled_cpp", []):
        candidates_syms.append((s, "mangled"))
    for s in undef_data.get("f4_code_FUN", []):
        candidates_syms.append((s, "plainFUN"))
    for s in undef_data.get("pe_data_DAT", []):
        candidates_syms.append((s, "plainDAT"))

    aliases = load_aliases()
    fn_to_obj = load_fn_sym_to_obj()
    print(f"Indexed {len(aliases):,} aliases, {len(fn_to_obj):,} compiled fn symbols in {time.time() - t0:.1f}s", flush=True)

    cases: list[tuple[str, str, str, str]] = []
    for sym, kind in candidates_syms:
        rhs = aliases.get(sym)
        if not rhs or not rhs.startswith("?"):
            continue
        objs = fn_to_obj.get(rhs)
        if not objs:
            continue
        cases.append((sym, rhs, objs[0], kind))

    uniq_objs = sorted({c[2] for c in cases})
    print(f"Checking {len(cases):,} alias drift candidates across {len(uniq_objs):,} unique .obj files...", flush=True)

    defined_cache: dict[str, set[str]] = {}
    for i, obj in enumerate(uniq_objs, 1):
        defined_cache[obj] = nm_defined_syms(obj)
        if i % 200 == 0 or i == len(uniq_objs):
            print(f"  llvm-nm {i}/{len(uniq_objs)}", flush=True)

    overrides: dict[str, str] = {}
    counts: collections.Counter[str] = collections.Counter()
    for lhs, rhs, obj, kind in cases:
        ds = defined_cache[obj]
        if rhs in ds:
            continue
        cands = same_stem_candidates(rhs, ds)
        if len(cands) == 1 and cands[0] != rhs:
            overrides[lhs] = cands[0]
            counts[kind] += 1

    lines = [f"/alternatename:{lhs}={rhs}" for lhs, rhs in STATIC_OVERRIDES]
    for lhs in sorted(overrides):
        lines.append(f"/alternatename:{lhs}={overrides[lhs]}")

    OUT_RSP.parent.mkdir(parents=True, exist_ok=True)
    OUT_RSP.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(
        f"DONE in {time.time() - t0:.1f}s: static={len(STATIC_OVERRIDES)} + "
        f"drift_overrides={len(overrides)} ({dict(counts)}) -> {OUT_RSP}",
        flush=True,
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
