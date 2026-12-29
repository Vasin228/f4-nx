#!/usr/bin/env python3
"""
Audit and classify all non-code data symbols (.rdata/.data/.tls) referenced by
vendor/f4_decomp/build/units/*.json and verify 100% coverage inside fo4_pe_loader's
59.13 MiB mapped sections.
"""

from __future__ import annotations

import collections
import json
import pathlib
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parent.parent
UNITS_DIR = ROOT / "vendor" / "f4_decomp" / "build" / "units"
OUT_MD = ROOT / "docs" / "DATA_BRIDGE_PLAN.md"
OUT_JSON = ROOT / "build" / "generated" / "data_syms_stats.json"

# Exact Fallout4.exe (1.10.163.0) mapped sections from fo4_pe_loader
RDATA_START, RDATA_END = 0x142C17000, 0x142C17000 + 11222576
DATA_START,  DATA_END  = 0x1436CB000, 0x1436CB000 + 50770712
TLS_START,   TLS_END   = 0x146A8C000, 0x146A8C000 + 13681


def classify_va(va: int) -> str:
    if RDATA_START <= va < RDATA_END:
        return "rdata"
    if DATA_START <= va < DATA_END:
        return "data"
    if TLS_START <= va < TLS_END:
        return "tls"
    if 0x140001000 <= va < 0x142C17000:
        return "code"
    return "outside"


def main() -> int:
    t0 = time.time()
    if not UNITS_DIR.is_dir():
        print(f"ERROR: missing {UNITS_DIR}", file=sys.stderr)
        return 1

    region_syms: collections.Counter[str] = collections.Counter()
    unique_vas: dict[str, set[int]] = collections.defaultdict(set)
    kind_counts: collections.Counter[str] = collections.Counter()
    outside_samples: list[tuple[str, str]] = []

    for jf in sorted(UNITS_DIR.glob("*.json")):
        data = json.loads(jf.read_text(encoding="utf-8"))
        for u in data.get("units", []):
            for sname, saddr in u.get("symbols", {}).items():
                if sname.startswith("__imp_"):
                    continue
                addrs = saddr if isinstance(saddr, list) else [saddr]
                va_str = addrs[0]
                va = int(va_str, 16)
                reg = classify_va(va)
                if reg == "code":
                    continue
                region_syms[reg] += 1
                unique_vas[reg].add(va)
                if "DAT_" in sname:
                    kind_counts["DAT_"] += 1
                elif sname.startswith("__real@") or sname.startswith("__xmm@"):
                    kind_counts["float_vec_const"] += 1
                elif sname.startswith("??_7"):
                    kind_counts["vtable"] += 1
                elif sname.startswith("??_C@"):
                    kind_counts["string_literal"] += 1
                elif sname.startswith("??_R"):
                    kind_counts["rtti"] += 1
                else:
                    kind_counts["other_named"] += 1
                if reg == "outside" and len(outside_samples) < 10:
                    outside_samples.append((sname, va_str))

    elapsed = round(time.time() - t0, 2)
    mapped_refs = region_syms["rdata"] + region_syms["data"] + region_syms["tls"]
    total_refs = mapped_refs + region_syms["outside"]
    stats = {
        "elapsed_sec": elapsed,
        "total_data_refs": total_refs,
        "mapped_refs": mapped_refs,
        "coverage_pct": round(100.0 * mapped_refs / max(1, total_refs), 4),
        "refs_by_region": dict(region_syms),
        "unique_vas_by_region": {k: len(v) for k, v in unique_vas.items()},
        "kind_counts": dict(kind_counts.most_common()),
        "outside_samples": outside_samples,
    }
    OUT_JSON.parent.mkdir(parents=True, exist_ok=True)
    OUT_JSON.write_text(json.dumps(stats, indent=2), encoding="utf-8")

    md = [
        "# Fallout 4 Data-Symbol Bridge Plan (`p008`)",
        "",
        f"- Scan time: **{elapsed} s**",
        f"- Total non-code symbol references: **{total_refs:,}**",
        f"- Covered inside `fo4_pe_loader` (`59.13 MiB`): **{mapped_refs:,}** (**{stats['coverage_pct']:.4f}%**)",
        f"- Outside mapped sections: **{region_syms['outside']:,}**",
        "",
        "## By PE Section",
        "",
        "| Section | Symbol Refs | Unique VAs |",
        "|---|---|---|",
    ]
    for sec in ("rdata", "data", "tls", "outside"):
        md.append(f"| `{sec}` | {region_syms[sec]:,} | {len(unique_vas[sec]):,} |")

    md += ["", "## By Symbol Kind", "", "| Kind | Refs |", "|---|---|"]
    for k, v in kind_counts.most_common():
        md.append(f"| `{k}` | {v:,} |")

    OUT_MD.write_text("\n".join(md) + "\n", encoding="utf-8")
    print(
        f"DONE in {elapsed}s: total={total_refs:,} mapped={mapped_refs:,} ({stats['coverage_pct']:.4f}%) "
        f"rdata_va={len(unique_vas['rdata']):,} data_va={len(unique_vas['data']):,} "
        f"tls_va={len(unique_vas['tls']):,} outside={region_syms['outside']:,}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
