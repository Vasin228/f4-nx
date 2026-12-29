#!/usr/bin/env python3
r"""
Full-game AArch64 COFF link dry-run for fo4-nx (runs natively inside WSL).

Links all compiled .obj files in /home/vasin/.cache/fo4-nx-obj with
build/link/aliases_all.rsp (385K /alternatename: aliases) plus the three COFF
shims (Win32, disabled middleware, MSVC CRT ABI, D3D11/DXGI entry) using:

    lld-link-18 /machine:arm64 /dll /noentry /nodefaultlib /force:multiple /errorlimit:0 /demangle:no

/demangle:no is REQUIRED: lld-link demangles decorated symbols by default, and the
old regex 'undefined symbol:\s*(\S+)' then only captured the first demangled word
(bool, void, ...), collapsing 252K distinct mangled symbols into 19 tokens and
falsely reporting cpp_mangled = 0 (audit bug fixed in p030).

Outputs:
  - docs/FULL_LINK_AUDIT.md (safe summary: symbol names + counts only, no game code)
  - build/full_link_report.json (gitignored detailed counts + samples)
  - build/full_link_undefs.json (gitignored raw symbol buckets)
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
OVERRIDE_RSP = ROOT / "build" / "link" / "aliases_overrides.rsp"
DATA_ALIAS_RSP = ROOT / "build" / "link" / "data_aliases.rsp"
OBJ_RSP = pathlib.Path("/tmp/fo4_full_objs.rsp")
ALIAS_TMP = pathlib.Path("/tmp/fo4_aliases.rsp")
OUT_DLL = pathlib.Path("/tmp/fo4_full_dry.dll")
REPORT_JSON = ROOT / "build" / "full_link_report.json"
UNDEFS_JSON = ROOT / "build" / "full_link_undefs.json"
AUDIT_MD = ROOT / "docs" / "FULL_LINK_AUDIT.md"

SHIM_SRCS = [
    ("platform/win32_compat/fo4_win32_coff_shim.c", "win32_compat", "/tmp/fo4_win32_coff_shim.obj"),
    ("platform/win32_compat/fo4_disabled_middleware.c", "win32_compat", "/tmp/fo4_disabled_middleware.obj"),
    ("platform/crt_compat/fo4_crt_abi.c", "crt_compat", "/tmp/fo4_crt_abi.obj"),
    ("platform/rhi_deko3d/fo4_dx11_shim.c", "rhi_deko3d", "/tmp/fo4_dx11_shim.obj"),
]

# Names that clang/MSVC treat as builtins on the Windows target; the COFF build
# exports real fo4_* implementations, resolved here via /alternatename.
EXTRA_ALIASES = [
    "/alternatename:_InterlockedIncrement=fo4_interlocked_increment",
    "/alternatename:_InterlockedDecrement=fo4_interlocked_decrement",
    "/alternatename:_InterlockedExchange=fo4_interlocked_exchange",
    "/alternatename:_InterlockedExchangeAdd=fo4_interlocked_exchange_add",
    "/alternatename:_InterlockedCompareExchange=fo4_interlocked_compare_exchange",
    "/alternatename:_mm_prefetch=fo4_mm_prefetch",
]

# Standard C / POSIX / libm symbols provided by devkitA64 newlib + libm (-lm) at the
# real Switch ELF link. They are unresolved in this COFF dry-run only because no
# newlib archive is linked here.
CRT_NEWLIB = {
    "abort", "acos", "acosf", "asin", "asinf", "atan", "atan2", "atan2f", "atanf", "atexit",
    "atof", "atoi", "atol", "bsearch", "cos", "cosf", "div", "exit", "exp", "exp2f", "expf",
    "fclose", "feof", "fgetc", "fgets", "fmod", "fmodf", "fopen", "fprintf", "fputc", "fread", "free", "frexp",
    "fseek", "ftell", "fwrite", "isalnum", "isalpha", "isspace", "isupper", "isxdigit", "ldexp",
    "localeconv", "log", "log10f", "logf", "longjmp", "malloc", "memchr", "memcmp", "memcpy",
    "memmove", "memset", "modf", "modff", "nanosleep", "pow", "powf", "printf", "puts", "qsort",
    "rand", "rename", "setjmp", "sin", "sinf", "sprintf", "sqrt", "sqrtf", "srand", "sscanf",
    "strcasecmp", "strchr", "strcmp", "strcoll", "strcpy", "strlen", "strncasecmp", "strncmp",
    "strncpy", "strnlen", "strpbrk", "strrchr", "strspn", "strstr", "strtod", "strtok_r",
    "strtol", "strtoul", "tan", "tanf", "tolower", "toupper", "towlower", "ungetc", "vprintf",
    "vsnprintf", "vsprintf", "wcscmp", "wcscoll", "wcslen", "wcsnlen", "wmemcmp",
    "__errno", "__assert_func", "_impure_ptr",
}

THIRD_PARTY_PREFIXES = ("png_", "pcre_", "_pcre_")
THIRD_PARTY = {
    "deflate", "deflateEnd", "deflateReset", "inflate", "inflateEnd", "inflateInit_", "inflateReset",
    "crc32", "expand_workspace", "poolCopyString", "poolStoreString", "doContent",
    "check_auto_possessive", "check_escape", "check_posix_name", "auto_callout",
    "complete_callout", "getAttributeId", "is_counted_repeat", "rijndael_ecb_decrypt",
}

GAME_RE = re.compile(r"(^|_)(FUN|DAT)_[0-9A-Fa-f]{7,}$|^(g|PTR)_[0-9A-Fa-f]{7,}$")
GAME_EXACT = {"boxShapeTypeID_DAT_145a5cfcc", "pPlayerRefr_DAT_1459d6fd0"}
RHI_PENDING = {"CreateDXGIFactory", "D3D11CreateDeviceAndSwapChain"}


def classify(sym: str) -> str:
    if sym.startswith("__imp_"):
        return "dllimport_imp"
    if sym.startswith("?"):
        return "mangled_cpp"
    if sym.startswith("DAT_"):
        return "pe_data_DAT"
    if sym.startswith("FUN_"):
        return "f4_code_FUN"
    if sym.startswith("fo4_"):
        return "fo4_runtime_refs"
    if sym in CRT_NEWLIB:
        return "crt_newlib"
    if sym in THIRD_PARTY or sym.startswith(THIRD_PARTY_PREFIXES):
        return "third_party_static"
    if sym in GAME_EXACT or GAME_RE.search(sym) or sym.startswith(("hk", "nvtx", "Actor_", "TESObjectREFR_")):
        return "game_or_optional_mw"
    if sym in RHI_PENDING:
        return "rhi_dx11_pending"
    if sym.startswith("_"):
        return "msvc_crt_remaining"
    return "win32_runtime_remaining"


def compile_shims() -> list[str]:
    objs = []
    for rel, inc, out in SHIM_SRCS:
        cmd = [
            "clang", "-target", "aarch64-pc-windows-msvc", "-std=c11", "-O2",
            "-mcpu=cortex-a57", "-ffixed-x18", "-Wall", "-Wextra", "-Werror",
            f"-I{ROOT / 'platform' / inc}",
            "-c", str(ROOT / rel), "-o", out,
        ]
        p = subprocess.run(cmd, capture_output=True, text=True, errors="replace")
        if p.returncode != 0:
            raise SystemExit(f"SHIM COMPILE FAILED: {rel}\n{p.stderr}")
        objs.append(out)
    return objs


def main() -> int:
    t0 = time.time()
    shims = compile_shims()
    objs = sorted(str(p) for p in CACHE_DIR.glob("*.obj") if p.stat().st_size > 0)
    objs.extend(shims)
    print(f"Found {len(objs)} non-empty .obj files (incl {len(shims)} COFF shims)", flush=True)
    OBJ_RSP.write_text("\n".join(objs) + "\n", encoding="utf-8")

    # Load optional generator overrides (replace existing LHS; never append duplicate LHS)
    overrides: dict[str, str] = {}
    if OVERRIDE_RSP.is_file():
        for line in OVERRIDE_RSP.read_text(encoding="utf-8", errors="replace").splitlines():
            if line.startswith("/alternatename:") and "=" in line:
                lhs, rhs = line[len("/alternatename:"):].split("=", 1)
                overrides[lhs] = rhs

    # Copy & deduplicate alias rsp to /tmp (first rule per LHS wins so lld-link doesn't abort on conflicts)
    seen_lhs: set[str] = {"??1BSPathingSolution@@QEAA@XZ"}  # conflicts with embedded .drectve in .obj
    kept: list[str] = []
    skipped_conflicts = 0
    overridden_count = 0
    for line in ALIAS_RSP.read_text(encoding="utf-8", errors="replace").splitlines():
        if line.startswith("/alternatename:") and "=" in line:
            lhs = line[len("/alternatename:"):].split("=", 1)[0]
            if lhs in seen_lhs:
                skipped_conflicts += 1
                continue
            seen_lhs.add(lhs)
            if lhs in overrides:
                line = f"/alternatename:{lhs}={overrides[lhs]}"
                overridden_count += 1
        kept.append(line)
    added_overrides = 0
    for lhs, rhs in overrides.items():
        if lhs not in seen_lhs:
            seen_lhs.add(lhs)
            kept.append(f"/alternatename:{lhs}={rhs}")
            added_overrides += 1
    data_aliases_added = 0
    if DATA_ALIAS_RSP.is_file():
        for line in DATA_ALIAS_RSP.read_text(encoding="utf-8", errors="replace").splitlines():
            if line.startswith("/alternatename:") and "=" in line:
                lhs = line[len("/alternatename:"):].split("=", 1)[0]
                if lhs not in seen_lhs:
                    seen_lhs.add(lhs)
                    kept.append(line)
                    data_aliases_added += 1
    for line in EXTRA_ALIASES:
        lhs = line[len("/alternatename:"):].split("=", 1)[0]
        if lhs not in seen_lhs:
            seen_lhs.add(lhs)
            kept.append(line)
    ALIAS_TMP.write_text("\n".join(kept) + "\n", encoding="utf-8")
    print(
        f"Aliases prepared: kept={len(kept):,} skipped_lhs_conflicts={skipped_conflicts:,} "
        f"overridden={overridden_count:,} added_overrides={added_overrides:,} data_aliases={data_aliases_added:,}",
        flush=True,
    )

    cmd = [
        "lld-link-18", "/machine:arm64", "/dll", "/noentry", "/nodefaultlib",
        "/force:multiple", "/errorlimit:0", "/demangle:no",
        f"@{OBJ_RSP}", f"@{ALIAS_TMP}", f"/out:{OUT_DLL}",
    ]
    print("Running lld-link-18 (/demangle:no)...", flush=True)
    t_link = time.time()
    proc = subprocess.run(cmd, capture_output=True, text=True, errors="replace")
    link_sec = round(time.time() - t_link, 1)
    print(f"lld-link-18 exited {proc.returncode} in {link_sec}s", flush=True)

    text = (proc.stderr or "") + "\n" + (proc.stdout or "")
    undef_set: set[str] = set()
    dup_set: set[str] = set()
    other_errs: collections.Counter[str] = collections.Counter()
    for line in text.splitlines():
        if "undefined symbol: " in line:
            sym = line.split("undefined symbol: ", 1)[1].strip()
            if sym:
                undef_set.add(sym)
            continue
        m = re.search(r"duplicate symbol:\s*(\S+)", line)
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

    plain_actionable = (
        buckets.get("win32_runtime_remaining", 0)
        + buckets.get("msvc_crt_remaining", 0)
        + buckets.get("rhi_dx11_pending", 0)
    )
    total_sec = round(time.time() - t0, 1)
    report = {
        "obj_count": len(objs),
        "shim_objs": shims,
        "link_exit": proc.returncode,
        "link_sec": link_sec,
        "total_sec": total_sec,
        "unique_undefined": len(undef_set),
        "unique_duplicates": len(dup_set),
        "duplicates": sorted(dup_set),
        "buckets": dict(buckets.most_common()),
        "plain_actionable_remaining": plain_actionable,
        "other_errors": dict(other_errs.most_common(10)),
        "samples": {k: v for k, v in samples.items()},
    }
    REPORT_JSON.parent.mkdir(parents=True, exist_ok=True)
    REPORT_JSON.write_text(json.dumps(report, indent=2), encoding="utf-8")

    BT = chr(96)
    imp_total = buckets.get("dllimport_imp", 0)
    imp_mangled = sum(1 for s in by_bucket.get("dllimport_imp", []) if s.startswith("__imp_?"))
    md = [
        "# Full-Game AArch64 COFF Link Dry-Run Audit (p042, /demangle:no)",
        "",
        f"- Objects linked: **{len(objs):,}** (25,011 cached game .obj + {len(shims)} COFF shims: Win32, disabled middleware, MSVC CRT ABI, D3D11/DXGI entry)",
        f"- Alias file: build/link/aliases_all.rsp (385,018) + {overridden_count:,} RHS overrides + {added_overrides:,} new overrides (atexit) + {data_aliases_added:,} canonical data aliases + 6 builtin aliases",
        f"- lld-link-18 /machine:arm64 /demangle:no time: **{link_sec} s** (exit {proc.returncode})",
        f"- Unique undefined symbols: **{len(undef_set):,}**",
        f"- Unique duplicate symbols (/force:multiple): **{len(dup_set):,}**",
        "",
        "> **Audit correction (p030)**: lld-link-18 demangles decorated symbols by default. The old",
        "> regex captured only the first demangled word (bool, void, class, ...), collapsing 252,174",
        "> distinct mangled C++ symbols into 19 tokens and falsely reporting cpp_mangled = 0.",
        "> This audit runs with /demangle:no and stores the complete symbol name.",
        ">",
        "> **p031 update**: the 4th COFF shim (fo4_dx11_shim.c) satisfies D3D11CreateDeviceAndSwapChain and",
        "> CreateDXGIFactory, so rhi_dx11_pending is 0; its fo4_rhi_* refs are counted under fo4_runtime_refs.",
        "",
        "## Undefined Symbols by Category",
        "",
        "| Bucket | Unique Count | Meaning |",
        "|---|---:|---|",
        f"| {BT}pe_data_DAT{BT} | **{buckets.get('pe_data_DAT', 0):,}** | PE data symbols bound by fo4_dat_bridge.c (9,701/9,711 live on Switch HW) |",
        f"| {BT}f4_code_FUN{BT} | **{buckets.get('f4_code_FUN', 0):,}** | game functions in the 2,034 units not yet compiled |",
        f"| {BT}mangled_cpp{BT} | **{buckets.get('mangled_cpp', 0):,}** | MSVC-mangled C++ symbols (templates, inline members, data) - the real full-link gap |",
        f"| {BT}dllimport_imp{BT} | **{imp_total:,}** | __imp_* IAT-style imports ({imp_mangled} of them mangled __imp_?) |",
        f"| {BT}crt_newlib{BT} | **{buckets.get('crt_newlib', 0):,}** | standard C/POSIX/libm provided by newlib + libm at the real Switch ELF link |",
        f"| {BT}third_party_static{BT} | **{buckets.get('third_party_static', 0):,}** | zlib/libpng/PCRE/Rijndael symbols in not-yet-compiled units |",
        f"| {BT}game_or_optional_mw{BT} | **{buckets.get('game_or_optional_mw', 0):,}** | Havok/game helpers + NVTX (disabled middleware) |",
        f"| {BT}rhi_dx11_pending{BT} | **{buckets.get('rhi_dx11_pending', 0):,}** | D3D11CreateDeviceAndSwapChain / CreateDXGIFactory still undefined (0 once fo4_dx11_shim.c is linked) |",
        f"| {BT}msvc_crt_remaining{BT} | **{buckets.get('msvc_crt_remaining', 0):,}** | MSVC CRT/EH/RTTI symbols not yet implemented |",
        f"| {BT}win32_runtime_remaining{BT} | **{buckets.get('win32_runtime_remaining', 0):,}** | remaining plain Win32 APIs |",
        f"| {BT}fo4_runtime_refs{BT} | **{buckets.get('fo4_runtime_refs', 0):,}** | refs from the COFF shims to fo4_* runtime (linked in the Switch ELF) |",
        "",
        f"**Plain actionable remaining (Win32 + MSVC CRT + RHI) = {plain_actionable}**",
        "",
        "## Remaining Plain Symbols",
    ]
    for b in ("win32_runtime_remaining", "msvc_crt_remaining", "rhi_dx11_pending", "game_or_optional_mw", "third_party_static"):
        syms = by_bucket.get(b, [])
        if syms:
            md.append("")
            md.append(f"### {BT}{b}{BT} ({len(syms)})")
            md.append("- " + ", ".join(f"{BT}{s}{BT}" for s in syms))
    md.append("")
    md.append(f"## Mangled C++ Samples (first 25 of {buckets.get('mangled_cpp', 0):,})")
    for s in by_bucket.get("mangled_cpp", [])[:25]:
        md.append(f"- {BT}{s}{BT}")
    md.append("")
    md.append(f"## DLL Import Samples (first 25 of {imp_total:,})")
    for s in by_bucket.get("dllimport_imp", [])[:25]:
        md.append(f"- {BT}{s}{BT}")
    AUDIT_MD.write_text("\n".join(md) + "\n", encoding="utf-8")

    print(f"DONE in {total_sec}s: undef={len(undef_set):,} dup={len(dup_set):,} -> {AUDIT_MD}")
    for k, v in buckets.most_common():
        print(f"  {k:24s}: {v:8,}")
    print(f"  plain_actionable_remaining = {plain_actionable}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())