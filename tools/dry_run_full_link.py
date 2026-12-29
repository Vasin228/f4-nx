#!/usr/bin/env python3
"""
Full-game AArch64 COFF link dry-run for fo4-nx (runs natively inside WSL).

Links all compiled `.obj` files in `/home/vasin/.cache/fo4-nx-obj` with
`build/link/aliases_all.rsp` (385K /alternatename: aliases) using
`lld-link-18 /machine:arm64 /dll /noentry /nodefaultlib /force:multiple /errorlimit:0`,
then classifies every undefined symbol and writes:
  - `docs/FULL_LINK_AUDIT.md` (safe summary, no game code)
  - `build/full_link_report.json` (gitignored detailed counts + samples)
"""

from __future__ import annotations

import collections
import json
import pathlib
import re
import subprocess
import time

ROOT = pathlib.Path("/mnt/d/Anti/fo4-nx")
CACHE_DIR = pathlib.Path("/home/vasin/.cache/fo4-nx-obj")
ALIAS_RSP = ROOT / "build" / "link" / "aliases_all.rsp"
OBJ_RSP = pathlib.Path("/tmp/fo4_full_objs.rsp")
OUT_DLL = pathlib.Path("/tmp/fo4_full_dry.dll")
REPORT_JSON = ROOT / "build" / "full_link_report.json"
UNDEFS_JSON = ROOT / "build" / "full_link_undefs.json"
AUDIT_MD = ROOT / "docs" / "FULL_LINK_AUDIT.md"

UNDEF_RE = re.compile(r"undefined symbol:\s*(\S+)")
DUP_RE = re.compile(r"duplicate symbol:\s*(\S+)")


def classify(sym: str) -> str:
    s = sym.lstrip("_")
    if sym.startswith("__imp_"):
        return "import_dll"
    if sym.startswith("DAT_") or re.match(r"DAT_[0-9A-Fa-f]{7,}", sym):
        return "pe_data_DAT"
    if sym.startswith("??_7") or sym.startswith("??_R"):
        return "pe_vtable_rtti"
    if sym.startswith("__real@") or sym.startswith("__xmm@"):
        return "pe_float_const"
    if sym.startswith("??_C@"):
        return "pe_string_lit"
    if sym.startswith("FUN_") or re.match(r"FUN_[0-9A-Fa-f]{7,}", sym):
        return "f4_code_FUN"
    if sym.startswith("?") or s.startswith("?"):
        return "cpp_mangled"
    if sym.startswith("__") or s in ("memcpy", "memset", "memmove", "memcmp", "strlen", "strcpy", "strcmp", "strncmp", "malloc", "free", "calloc", "realloc", "fopen", "fclose", "fread", "fwrite", "fseek", "ftell", "sprintf", "snprintf", "vsnprintf", "printf", "fprintf", "qsort", "bsearch", "sqrt", "sqrtf", "sin", "sinf", "cos", "cosf", "tan", "tanf", "atan2", "atan2f", "pow", "powf", "exp", "expf", "log", "logf", "floor", "floorf", "ceil", "ceilf", "fabs", "fabsf", "fmod", "fmodf", "abort", "exit", "atexit", "time", "strchr", "strrchr", "strstr", "strtol", "strtoul", "strtod", "atoi", "atof", "tolower", "toupper", "wcslen", "wcscpy", "wcscmp", "wcsncpy"):
        return "crt_or_intrinsic"
    return "other_c_or_win32"


def main() -> int:
    t0 = time.time()
    objs = sorted(str(p) for p in CACHE_DIR.glob("*.obj") if p.stat().st_size > 0)
    for extra in ("/tmp/fo4_win32_coff_shim.obj", "/tmp/fo4_disabled_middleware.obj"):
        if pathlib.Path(extra).is_file():
            objs.append(extra)
    print(f"Found {len(objs)} non-empty .obj files (incl. COFF shims)", flush=True)
    OBJ_RSP.write_text("\n".join(objs) + "\n", encoding="utf-8")

    # Copy & deduplicate alias rsp to /tmp (first rule per LHS wins so lld-link doesn't abort on conflicts)
    local_alias = pathlib.Path("/tmp/fo4_aliases.rsp")
    seen_lhs: set[str] = {"??1BSPathingSolution@@QEAA@XZ"}  # conflicts with embedded .drectve in .obj
    kept: list[str] = []
    skipped_conflicts = 0
    for line in ALIAS_RSP.read_text(encoding="utf-8", errors="replace").splitlines():
        if line.startswith("/alternatename:") and "=" in line:
            lhs = line[len("/alternatename:"):].split("=", 1)[0]
            if lhs in seen_lhs:
                skipped_conflicts += 1
                continue
            seen_lhs.add(lhs)
        kept.append(line)
    local_alias.write_text("\n".join(kept) + "\n", encoding="utf-8")
    print(f"Aliases prepared: kept={len(kept):,} skipped_lhs_conflicts={skipped_conflicts:,}", flush=True)

    cmd = [
        "lld-link-18",
        "/machine:arm64",
        "/dll",
        "/noentry",
        "/nodefaultlib",
        "/force:multiple",
        "/errorlimit:0",
        f"@{OBJ_RSP}",
        f"@{local_alias}",
        f"/out:{OUT_DLL}",
    ]
    print("Running lld-link-18...", flush=True)
    t_link = time.time()
    proc = subprocess.run(cmd, capture_output=True, text=True, errors="replace")
    link_sec = round(time.time() - t_link, 1)
    print(f"lld-link-18 exited {proc.returncode} in {link_sec}s", flush=True)

    text = (proc.stderr or "") + "\n" + (proc.stdout or "")
    undef_set: set[str] = set()
    dup_set: set[str] = set()
    other_errs: collections.Counter[str] = collections.Counter()

    for line in text.splitlines():
        m = UNDEF_RE.search(line)
        if m:
            undef_set.add(m.group(1))
            continue
        m = DUP_RE.search(line)
        if m:
            dup_set.add(m.group(1))
            continue
        if "error:" in line:
            other_errs[line.split("error:", 1)[-1].strip()[:100]] += 1

    buckets: collections.Counter[str] = collections.Counter()
    samples: dict[str, list[str]] = collections.defaultdict(list)
    by_bucket: dict[str, list[str]] = collections.defaultdict(list)
    for sym in sorted(undef_set):
        b = classify(sym)
        buckets[b] += 1
        by_bucket[b].append(sym)
        if len(samples[b]) < 15:
            samples[b].append(sym)

    UNDEFS_JSON.parent.mkdir(parents=True, exist_ok=True)
    UNDEFS_JSON.write_text(json.dumps(dict(by_bucket), indent=2), encoding="utf-8")

    total_sec = round(time.time() - t0, 1)
    report = {
        "obj_count": len(objs),
        "link_exit": proc.returncode,
        "link_sec": link_sec,
        "total_sec": total_sec,
        "unique_undefined": len(undef_set),
        "unique_duplicates": len(dup_set),
        "buckets": dict(buckets.most_common()),
        "other_errors": dict(other_errs.most_common(10)),
        "samples": {k: v for k, v in samples.items()},
    }
    REPORT_JSON.parent.mkdir(parents=True, exist_ok=True)
    REPORT_JSON.write_text(json.dumps(report, indent=2), encoding="utf-8")

    md = [
        "# Full-Game AArch64 COFF Link Dry-Run Audit (`p015`)",
        "",
        f"- Objects linked: **`{len(objs):,}`**",
        f"- Alias file: `build/link/aliases_all.rsp` (`385,018` `/alternatename:` rules)",
        f"- `lld-link-18 /machine:arm64` time: **`{link_sec} s`** (exit `{proc.returncode}`)",
        f"- Unique undefined symbols: **`{len(undef_set):,}`**",
        f"- Unique duplicate symbols (`/force:multiple`): **`{len(dup_set):,}`**",
        "",
        "## Undefined Symbols by Category",
        "",
        "| Bucket | Unique Count | Share |",
        "|---|---:|---:|",
    ]
    denom = max(1, len(undef_set))
    for k, v in buckets.most_common():
        md.append(f"| `{k}` | **{v:,}** | {100.0 * v / denom:.1f}% |")
    md.append("")
    md.append("## Sample Symbols (Non-Data / Non-FUN)")
    for k in ("import_dll", "crt_or_intrinsic", "other_c_or_win32", "cpp_mangled"):
        if samples.get(k):
            md.append(f"\n### `{k}` (`{buckets[k]:,}`)")
            for s in samples[k][:10]:
                md.append(f"- `{s}`")
    AUDIT_MD.write_text("\n".join(md) + "\n", encoding="utf-8")

    print(f"DONE in {total_sec}s: undef={len(undef_set):,} dup={len(dup_set):,} -> {AUDIT_MD}")
    for k, v in buckets.most_common():
        print(f"  {k:20s}: {v:8,}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
