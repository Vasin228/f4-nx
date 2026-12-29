#!/usr/bin/env python3
"""
Generate canonical per-VA `/alternatename:` data aliases for fo4-nx (p040).

In `f4_decomp`, every staging unit declares its own namespace-scoped symbol for
the same PE32+ global address (e.g. `?DAT_1458d0898@f4m_...@@3PEAXEA`).
This tool collapses all of those mangled data references onto one canonical
`DAT_<9-hex-va>` symbol per VA so `lld-link-18` (and the runtime `fo4_pe_loader`
data bridge) only needs one binding per unique PE virtual address.

Outputs (gitignored):
  - `build/link/data_aliases.rsp`
  - `build/link/data_aliases_stats.json`
"""

from __future__ import annotations

import collections
import json
import pathlib
import re
import time

ROOT = pathlib.Path("/mnt/d/Anti/fo4-nx")
UNITS_DIR = ROOT / "vendor" / "f4_decomp" / "build" / "units"
UNDEFS_JSON = ROOT / "build" / "full_link_undefs.json"
OUT_RSP = ROOT / "build" / "link" / "data_aliases.rsp"
OUT_STATS = ROOT / "build" / "link" / "data_aliases_stats.json"

HEX_VA_RE = re.compile(r"0x([0-9A-Fa-f]{9})$")


def main() -> int:
    t0 = time.time()
    undef = json.loads(UNDEFS_JSON.read_text(encoding="utf-8", errors="replace"))
    mangled_undef = set(undef.get("mangled_cpp", []))
    plain_dat = set(undef.get("pe_data_DAT", []))

    # Build symbol -> VA map for non-function symbols from units/*.json (`sym -> "0x..."`)
    fn_vas: set[int] = set()
    sym_to_va: dict[str, int] = {}
    for jf in sorted(UNITS_DIR.glob("*.json")):
        data = json.loads(jf.read_text(encoding="utf-8", errors="replace"))
        for u in data.get("units", []):
            for fn in u.get("functions", []):
                addr = fn.get("address")
                if isinstance(addr, str) and addr.startswith("0x"):
                    fn_vas.add(int(addr, 16))
    for jf in sorted(UNITS_DIR.glob("*.json")):
        data = json.loads(jf.read_text(encoding="utf-8", errors="replace"))
        for u in data.get("units", []):
            syms = u.get("symbols", {})
            for name, va_s in syms.items():
                if not isinstance(name, str) or not name.startswith("?") or name not in mangled_undef:
                    continue
                if not isinstance(va_s, str) or not va_s.startswith("0x"):
                    continue
                va = int(va_s, 16)
                if va in fn_vas:
                    continue
                sym_to_va.setdefault(name, va)

    # Also keep canonical DAT_<va> VAs from plain_dat for stats
    canonical_vas: set[int] = set()
    for s in plain_dat:
        m = re.match(r"^DAT_([0-9A-Fa-f]{9})$", s)
        if m:
            canonical_vas.add(int(m.group(1), 16))

    lines: list[str] = []
    mapped_vas: set[int] = set()
    for sym in sorted(sym_to_va):
        va = sym_to_va[sym]
        mapped_vas.add(va)
        lines.append(f"/alternatename:{sym}=DAT_{va:09x}")

    OUT_RSP.parent.mkdir(parents=True, exist_ok=True)
    OUT_RSP.write_text("\n".join(lines) + "\n", encoding="utf-8")

    # Classify the remaining mangled_cpp not mapped as data
    unmapped = mangled_undef - set(sym_to_va)
    stats = {
        "elapsed_sec": round(time.time() - t0, 1),
        "mangled_undef_total": len(mangled_undef),
        "data_aliases_generated": len(lines),
        "unique_mangled_data_vas": len(mapped_vas),
        "unique_total_data_vas": len(mapped_vas | canonical_vas),
        "unmapped_mangled_remaining": len(unmapped),
    }
    OUT_STATS.write_text(json.dumps(stats, indent=2), encoding="utf-8")
    print(
        f"DONE in {stats['elapsed_sec']}s: data_aliases={len(lines):,} "
        f"unique_vas={len(mapped_vas):,} (total_with_plain={len(mapped_vas | canonical_vas):,}) "
        f"remaining_mangled={len(unmapped):,} -> {OUT_RSP}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
