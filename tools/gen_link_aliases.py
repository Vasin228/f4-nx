#!/usr/bin/env python3
"""
Generate lld-link-18 /alternatename: response file and VA->symbol map from
vendor/f4_decomp/build/units/*.json for linking AArch64 COFF objects produced
by `clang++ -target aarch64-pc-windows-msvc`.

Every function defined in `build/units/*.json` gets a canonical symbol
`f4_va_<hex>` pointing to its real compiled MSVC-mangled symbol. Every external
reference in `symbols` (excluding `__imp_*`) that resolves to a known code VA
gets an `/alternatename:<ref_sym>=<def_sym>` directive so separate `f4m_<addr>`
namespaces link together cleanly with zero edits to vendor/f4_decomp.

Outputs stay under gitignored `build/link/` and `private/`.
"""

from __future__ import annotations

import argparse
import json
import pathlib
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parent.parent
UNITS_DIR = ROOT / "vendor" / "f4_decomp" / "build" / "units"
OUT_DIR = ROOT / "build" / "link"


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--subset", nargs="*", help="Optional relative unit paths to emit aliases for")
    args = ap.parse_args()

    t0 = time.time()
    if not UNITS_DIR.is_dir():
        print(f"ERROR: missing {UNITS_DIR}", file=sys.stderr)
        return 1

    subset = {s.replace("\\", "/") for s in args.subset} if args.subset else None
    def_by_va: dict[str, str] = {}
    unit_syms: list[tuple[str, dict]] = []

    for jf in sorted(UNITS_DIR.glob("*.json")):
        data = json.loads(jf.read_text(encoding="utf-8"))
        for u in data.get("units", []):
            src = u["source"].replace("\\", "/")
            for fn in u.get("functions", []):
                va = fn["address"].lower()
                def_by_va[va] = fn["symbol"]
            if subset is None or src in subset:
                unit_syms.append((src, u.get("symbols", {})))

    aliases: dict[str, str] = {}
    data_refs: dict[str, str] = {}
    imp_refs: dict[str, str] = {}
    skipped_same = 0
    unresolved_code = 0

    for _, syms in unit_syms:
        for sname, saddr in syms.items():
            addrs = saddr if isinstance(saddr, list) else [saddr]
            va = addrs[0].lower()
            if sname.startswith("__imp_"):
                imp_refs[sname] = va
                continue
            target = def_by_va.get(va)
            if target is not None:
                if target == sname:
                    skipped_same += 1
                else:
                    aliases[sname] = target
            else:
                va_int = int(va, 16)
                if 0x140001000 <= va_int < 0x142C17000:
                    unresolved_code += 1
                else:
                    data_refs[sname] = va

    OUT_DIR.mkdir(parents=True, exist_ok=True)
    rsp_path = OUT_DIR / ("aliases_subset.rsp" if subset else "aliases_all.rsp")
    with rsp_path.open("w", encoding="utf-8") as f:
        for ref_sym, def_sym in sorted(aliases.items()):
            f.write(f"/alternatename:{ref_sym}={def_sym}\n")

    meta_path = OUT_DIR / ("alias_stats_subset.json" if subset else "alias_stats_all.json")
    stats = {
        "elapsed_sec": round(time.time() - t0, 2),
        "subset_mode": subset is not None,
        "units_scanned": len(unit_syms),
        "known_code_defs": len(def_by_va),
        "alternatename_count": len(aliases),
        "direct_same_name_refs": skipped_same,
        "data_symbol_refs": len(data_refs),
        "imp_symbol_refs": len(imp_refs),
        "unresolved_code_refs": unresolved_code,
    }
    meta_path.write_text(json.dumps(stats, indent=2), encoding="utf-8")
    print(
        f"DONE in {stats['elapsed_sec']}s: defs={stats['known_code_defs']:,} "
        f"aliases={stats['alternatename_count']:,} data_syms={stats['data_symbol_refs']:,} "
        f"imp_syms={stats['imp_symbol_refs']:,} unresolved_code={stats['unresolved_code_refs']:,} "
        f"-> {rsp_path}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
