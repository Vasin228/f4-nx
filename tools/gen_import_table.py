#!/usr/bin/env python3
"""Classify all 692 Fallout4.exe PE imports into Switch implementation buckets."""

from __future__ import annotations

import collections
import json
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
IN_JSON = ROOT / "private" / "pe_imports.json"
OUT_MD = ROOT / "docs" / "IMPORT_DISPATCH_PLAN.md"
OUT_C = ROOT / "build" / "generated" / "fo4_imports_table.c"

CORE_READY = {
    "GetLastError", "SetLastError", "GetCurrentThreadId", "Sleep", "SwitchToThread",
    "GetTickCount", "GetTickCount64", "QueryPerformanceCounter", "QueryPerformanceFrequency",
    "InitializeCriticalSection", "InitializeCriticalSectionAndSpinCount",
    "DeleteCriticalSection", "EnterCriticalSection", "TryEnterCriticalSection", "LeaveCriticalSection",
    "InitializeSRWLock", "AcquireSRWLockExclusive", "AcquireSRWLockShared",
    "ReleaseSRWLockExclusive", "ReleaseSRWLockShared",
    "TlsAlloc", "TlsGetValue", "TlsSetValue", "TlsFree",
    "VirtualAlloc", "VirtualFree", "VirtualProtect",
    "CreateFileA", "ReadFile", "WriteFile", "SetFilePointerEx", "GetFileSizeEx",
    "CreateEventA", "SetEvent", "ResetEvent", "CreateThread", "WaitForSingleObject", "CloseHandle",
    "GetSystemInfo", "GlobalMemoryStatusEx",
}

DISABLED_DLLS = {
    "flexRelease_x64.dll", "flexExtRelease_x64.dll", "GFSDK_GodraysLib.x64.dll",
    "GFSDK_SSAO_D3D11.win64.dll", "nvToolsExt64_1.dll", "steam_api64.dll",
    "WINHTTP.dll", "WS2_32.dll", "IPHLPAPI.DLL", "bink2w64.dll",
}

AUDIO_INPUT_DLLS = {"XINPUT1_3.dll", "X3DAudio1_7.dll", "WINMM.dll", "HID.DLL"}
RHI_DLLS = {"d3d11.dll", "dxgi.dll"}
CRT_DLLS = {"MSVCR110.dll", "MSVCP110.dll"}


def classify(dll: str, name: str) -> str:
    if dll in RHI_DLLS:
        return "RHI_DEKO3D"
    if dll in DISABLED_DLLS:
        return "DISABLED_OPTIONAL"
    if dll in AUDIO_INPUT_DLLS:
        return "AUDIO_INPUT"
    if dll in CRT_DLLS:
        return "CRT_MAP"
    if dll == "KERNEL32.dll" and name in CORE_READY:
        return "WIN32_CORE_READY"
    return "WIN32_TODO"


def main() -> int:
    if not IN_JSON.is_file():
        print(f"ERROR: missing {IN_JSON}; run tools/inspect_pe_imports.py first", file=sys.stderr)
        return 1
    data = json.loads(IN_JSON.read_text(encoding="utf-8"))
    buckets: collections.Counter[str] = collections.Counter()
    by_dll_bucket: dict[str, collections.Counter[str]] = collections.defaultdict(collections.Counter)
    rows = []

    for dll, ents in data["imports"].items():
        for e in ents:
            name = e.get("name") or f"ord_{e.get('ordinal', 0)}"
            b = classify(dll, name)
            buckets[b] += 1
            by_dll_bucket[dll][b] += 1
            rows.append((e["iat_va"], dll, name, b))

    OUT_C.parent.mkdir(parents=True, exist_ok=True)
    with OUT_C.open("w", encoding="utf-8") as f:
        f.write("/* Auto-generated from local private/pe_imports.json — do not commit. */\n")
        f.write("#include <stdint.h>\n")
        f.write("typedef struct fo4_import_desc { uint64_t iat_va; const char* dll; const char* name; const char* bucket; } fo4_import_desc;\n")
        f.write("const fo4_import_desc g_fo4_imports[] = {\n")
        for iat_va, dll, name, b in rows:
            f.write(f'    {{ {iat_va}ULL, "{dll}", "{name}", "{b}" }},\n')
        f.write("};\n")
        f.write(f"const uint32_t g_fo4_imports_count = {len(rows)}u;\n")

    total = len(rows)
    md = [
        "# Fallout 4 (`1.10.163.0`) Import Dispatch Plan",
        "",
        f"- Total imports classified: **{total}**",
        "",
        "## By Implementation Bucket",
        "",
        "| Bucket | Count | Share |",
        "|---|---|---|",
    ]
    for b, cnt in buckets.most_common():
        md.append(f"| `{b}` | **{cnt}** | {100.0 * cnt / total:.1f}% |")

    md += [
        "",
        "## Key Coverage Notes",
        "",
        f"- Already implemented in `platform/win32_compat/` (`p004`+`p005`): **`{buckets['WIN32_CORE_READY']}`** core `KERNEL32` primitives.",
        f"- Graphics (`d3d11.dll` + `dxgi.dll`): **`{buckets['RHI_DEKO3D']}`** entry points (routed to `platform/rhi_deko3d/`).",
        f"- Disabled optional middleware (GameWorks / Bethesda.net / Steam / Bink): **`{buckets['DISABLED_OPTIONAL']}`** imports.",
        f"- Standard C/C++ runtime (`MSVCR110` + `MSVCP110`): **`{buckets['CRT_MAP']}`** imports.",
        f"- Audio & Input (`XINPUT1_3`, `X3DAudio1_7`, `WINMM`, `HID`): **`{buckets['AUDIO_INPUT']}`** imports.",
        f"- Remaining Win32 APIs (`KERNEL32`/`USER32`/`ADVAPI32`/`ole32`/`SHELL32`/`GDI32`/`SETUPAPI`/`OLEAUT32`): **`{buckets['WIN32_TODO']}`** imports.",
    ]
    OUT_MD.write_text("\n".join(md) + "\n", encoding="utf-8")
    print(f"DONE: {total} imports classified -> {OUT_MD} & {OUT_C}")
    for b, cnt in buckets.most_common():
        print(f"  {b:20s} {cnt:4d} ({100.0*cnt/total:5.1f}%)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
