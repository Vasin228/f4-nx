#!/usr/bin/env python3
"""Index all vendor/f4_decomp/build/units/*.json into private/f4_index.json + docs/F4_UNITS_INDEX.md."""

from __future__ import annotations

import collections
import json
import pathlib
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parent.parent
UNITS_DIR = ROOT / "vendor" / "f4_decomp" / "build" / "units"
OUT_JSON = ROOT / "private" / "f4_index.json"
OUT_MD = ROOT / "docs" / "F4_UNITS_INDEX.md"


def main() -> int:
    t0 = time.time()
    if not UNITS_DIR.is_dir():
        print(f"ERROR: missing {UNITS_DIR}", file=sys.stderr)
        return 1

    json_files = sorted(UNITS_DIR.glob("*.json"))
    compilers: collections.Counter[str] = collections.Counter()
    flags_combo: collections.Counter[str] = collections.Counter()
    src_roots: collections.Counter[str] = collections.Counter()
    funcs_by_addr: dict[str, dict] = {}
    dup_addrs = 0
    total_funcs = 0
    total_units = 0
    all_sym_addrs: set[str] = set()
    imp_sym_addrs: dict[str, str] = {}
    non_imp_refs: set[str] = set()

    units_summary = []
    for jf in json_files:
        data = json.loads(jf.read_text(encoding="utf-8"))
        units = data.get("units", [])
        for u in units:
            total_units += 1
            src = u["source"].replace("\\", "/")
            comp = u.get("compiler", "unknown")
            flags = tuple(u.get("flags", []))
            compilers[comp] += 1
            flags_combo[" ".join(flags)] += 1
            parts = src.split("/")
            root_key = "/".join(parts[:2]) if len(parts) >= 2 else src
            src_roots[root_key] += 1

            fn_list = u.get("functions", [])
            total_funcs += len(fn_list)
            for fn in fn_list:
                addr = fn["address"].lower()
                if addr in funcs_by_addr:
                    dup_addrs += 1
                funcs_by_addr[addr] = {
                    "src": src,
                    "sym": fn["symbol"],
                    "size": fn.get("size", 0),
                    "compiler": comp,
                }
            syms = u.get("symbols", {})
            for sname, saddr in syms.items():
                addrs = saddr if isinstance(saddr, list) else [saddr]
                for item in addrs:
                    la = item.lower()
                    all_sym_addrs.add(la)
                    if sname.startswith("__imp_"):
                        imp_sym_addrs[sname] = la
                    else:
                        non_imp_refs.add(la)

            units_summary.append({
                "source": src,
                "compiler": comp,
                "flags": list(flags),
                "func_count": len(fn_list),
                "sym_count": len(syms),
            })

    # Classify non-imp referenced addresses against Fallout4.exe sections (from PE layout)
    # .text 0x140001000..0x142c0ba8f, .interpr 0x142c0c000..0x142c166dc
    # .rdata 0x142c17000..0x1436cafff, .data 0x1436cb000..0x146736fff, .tls 0x146a8c000..0x146a8f571
    def classify(addr_hex: str) -> str:
        a = int(addr_hex, 16)
        if 0x140001000 <= a < 0x142C17000:
            return "code"
        if 0x142C17000 <= a < 0x1436CB000:
            return "rdata"
        if 0x1436CB000 <= a < 0x146737000:
            return "data"
        if 0x146A8C000 <= a < 0x146A90000:
            return "tls"
        return "other"

    ref_regions: collections.Counter[str] = collections.Counter()
    unresolved_code_refs = 0
    for a in non_imp_refs:
        reg = classify(a)
        ref_regions[reg] += 1
        if reg == "code" and a not in funcs_by_addr:
            unresolved_code_refs += 1

    # Save private full index (contains function symbols & addresses from f4_decomp)
    OUT_JSON.parent.mkdir(parents=True, exist_ok=True)
    OUT_JSON.write_text(
        json.dumps(
            {
                "json_files": len(json_files),
                "total_units": total_units,
                "total_functions": total_funcs,
                "unique_function_addrs": len(funcs_by_addr),
                "duplicate_function_addrs": dup_addrs,
                "compilers": dict(compilers.most_common()),
                "src_roots": dict(src_roots.most_common()),
                "unique_imp_symbols": len(imp_sym_addrs),
                "unique_non_imp_ref_addrs": len(non_imp_refs),
                "ref_regions": dict(ref_regions.most_common()),
                "unresolved_code_refs_not_in_funcs": unresolved_code_refs,
                "imp_symbols": imp_sym_addrs,
                "units": units_summary,
            },
            indent=2,
        ),
        encoding="utf-8",
    )

    elapsed = round(time.time() - t0, 2)
    md = [
        "# f4_decomp `build/units` Index Summary",
        "",
        f"- Parse time: **{elapsed} s** across **{len(json_files)}** JSON files",
        f"- Compilation units: **{total_units:,}**",
        f"- Functions listed: **{total_funcs:,}** (unique VAs: **{len(funcs_by_addr):,}**, duplicates: **{dup_addrs}**)",
        f"- Unique `__imp_*` symbols referenced: **{len(imp_sym_addrs):,}**",
        f"- Unique non-import referenced VAs: **{len(non_imp_refs):,}**",
        f"- Code VAs referenced but not listed as function start in `build/units`: **{unresolved_code_refs:,}**",
        "",
        "## Compilers",
        "",
        "| Compiler | Units |",
        "|---|---|",
    ]
    for k, v in compilers.most_common():
        md.append(f"| `{k}` | {v:,} |")

    md += ["", "## Source Roots", "", "| Root | Units |", "|---|---|"]
    for k, v in src_roots.most_common():
        md.append(f"| `{k}` | {v:,} |")

    md += ["", "## Referenced Address Regions", "", "| Region | Unique VAs |", "|---|---|"]
    for k, v in ref_regions.most_common():
        md.append(f"| `{k}` | {v:,} |")

    md += ["", "## Top Compiler Flag Combinations", "", "| Flags | Units |", "|---|---|"]
    for k, v in flags_combo.most_common(20):
        md.append(f"| `{k}` | {v:,} |")

    OUT_MD.write_text("\n".join(md) + "\n", encoding="utf-8")
    print(
        f"DONE in {elapsed}s: units={total_units:,} funcs={total_funcs:,} unique_va={len(funcs_by_addr):,} "
        f"dups={dup_addrs} imp_syms={len(imp_sym_addrs):,} unresolved_code={unresolved_code_refs:,}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
