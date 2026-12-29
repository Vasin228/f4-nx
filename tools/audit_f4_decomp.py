#!/usr/bin/env python3
"""Fast parallel static portability audit for vendor/f4_decomp -> Switch (AArch64 / libnx / deko3d)."""

from __future__ import annotations

import collections
import concurrent.futures
import json
import pathlib
import re
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parent.parent
F4_DIR = ROOT / "vendor" / "f4_decomp"
OUT_JSON = ROOT / "docs" / "f4_decomp_audit.json"
OUT_MD = ROOT / "docs" / "F4_DECOMP_AUDIT.md"

EXTS = {".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".inl", ".inc"}

PATTERNS = {
    "seh_try": r"\b__try\b",
    "seh_except": r"\b__except\b",
    "seh_finally": r"\b__finally\b",
    "inline_asm": r"\b(?:__asm|_asm)\b",
    "declspec_thread": r"__declspec\s*\(\s*thread\s*\)",
    "declspec_dll": r"__declspec\s*\(\s*dll(?:import|export)\s*\)",
    "declspec_novtable": r"__declspec\s*\(\s*novtable\s*\)",
    "declspec_naked": r"__declspec\s*\(\s*naked\s*\)",
    "declspec_align": r"__declspec\s*\(\s*align\s*\(",
    "forceinline": r"\b__forceinline\b",
    "calling_conv": r"\b(?:__fastcall|__stdcall|__cdecl|__thiscall|__vectorcall)\b",
    "ms_int": r"\b__int(?:8|16|32|64)\b",
    "pragma_pack": r"#\s*pragma\s+pack\b",
    "bare_long": r"(?<![A-Za-z0-9_])(?:unsigned\s+|signed\s+)?long(?![A-Za-z0-9_])(?!\s+long)",
    "sse_mm_call": r"\b_mm_[a-zA-Z0-9_]+\s*\(",
    "mm256_call": r"\b_mm256_[a-zA-Z0-9_]+\s*\(",
    "interlocked_call": r"\b_?Interlocked[A-Za-z0-9_]+\s*\(",
    "operator_new_decl": r"\boperator\s+new\s*\(\s*(?:unsigned\s+__int64|uint64_t|unsigned\s+long\s+long)",
    "msvc_misc_intrinsic": (
        r"\b(?:__rdtsc|__cpuid|__cpuidex|_BitScanForward|_BitScanReverse|_BitScanForward64|"
        r"_BitScanReverse64|_byteswap_ushort|_byteswap_ulong|_byteswap_uint64|_rotl|_rotr|"
        r"_rotl64|_rotr64|_mul128|_umul128|_ReturnAddress|__debugbreak|"
        r"__movsb|__movsd|__movsq|__stosb|__stosd|__stosq|_mm_pause|_mm_mfence|_mm_sfence|_mm_lfence|"
        r"__readgsqword|__writegsqword)\s*\("
    ),
    "d3d11_api": r"\b(?:ID3D11[A-Za-z0-9_]*|D3D11CreateDevice[A-Za-z0-9_]*|IDXGI[A-Za-z0-9_]*)\b",
    "xaudio_api": r"\b(?:IXAudio2[A-Za-z0-9_]*|XAudio2Create|X3DAudio[A-Za-z0-9_]*)\b",
    "xinput_api": r"\b(?:XInput[A-Za-z0-9_]*|IDirectInput[A-Za-z0-9_]*)\b",
    "win_virtualmem": r"\b(?:VirtualAlloc|VirtualFree|VirtualProtect|VirtualQuery|CreateFileMapping[AW]?|MapViewOfFile)\b",
    "win_threads": r"\b(?:CreateThread|_beginthreadex|CreateEvent[AW]?|CreateMutex[AW]?|CreateSemaphore[AW]?|"
                   r"InitializeCriticalSection[A-Za-z]*|EnterCriticalSection|LeaveCriticalSection|"
                   r"InitializeSRWLock|AcquireSRWLock|WaitForSingleObject[A-Za-z]*|WaitForMultipleObjects[A-Za-z]*|"
                   r"TlsAlloc|TlsGetValue|TlsSetValue|SleepConditionVariable[A-Za-z]*)\b",
    "win_io": r"\b(?:CreateFile[AW]?|ReadFile|WriteFile|SetFilePointer[A-Za-z]*|FindFirstFile[AW]?|GetFileAttributes[AW]?)\b",
    "external_dll_names": (
        r"\b(?:bink2w64|GFSDK_GodraysLib|GFSDK_SSAO|flexRelease|flexExtRelease|cudart64|nvToolsExt|"
        r"steam_api64|Galaxy64|d3d11\.dll|dxgi\.dll|d3dcompiler|xaudio2|xinput|dinput8|dbghelp)\b"
    ),
    "havok_ref": r"\b(?:hknp|hkp|hkb|hkcd|hkVector4|hkQsTransform)[A-Za-z0-9_]*\b",
    "scaleform_ref": r"\b(?:GFx|Scaleform)[A-Za-z0-9_]*\b",
}

COMPILED = {k: re.compile(v) for k, v in PATTERNS.items()}
INCLUDE_RE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]', re.MULTILINE)
WIN_HDR_RE = re.compile(
    r"^(?:windows|winbase|winnt|winuser|windef|winsock2?|ws2tcpip|d3d11|d3d11_\d|d3dcommon|d3dcompiler|"
    r"dxgi|dxgi1_\d|xaudio2|x3daudio|xinput|dinput|mmreg|mmsystem|dsound|intrin|xmmintrin|emmintrin|"
    r"pmmintrin|tmmintrin|smmintrin|nmmintrin|immintrin|wmmintrin|process|io|direct|excpt|eh|sal|"
    r"objbase|unknwn|ole2|shlobj|shlwapi|shellapi|dbghelp|tlhelp32|psapi|bcrypt|wincrypt|winhttp|wininet|"
    r"crtdbg|malloc|tchar|strsafe|comdef|atlbase|wrl|xmemory|xutility|xstring|xstddef|xtree|xhash)",
    re.IGNORECASE,
)


def scan_chunk(paths: list[tuple[pathlib.Path, str, str]]) -> tuple:
    n_files = 0
    n_bytes = 0
    n_lines = 0
    counts: collections.Counter[str] = collections.Counter()
    files_with: collections.Counter[str] = collections.Counter()
    win_hdrs: collections.Counter[str] = collections.Counter()
    ext_dlls: collections.Counter[str] = collections.Counter()
    d3d_syms: collections.Counter[str] = collections.Counter()
    intrinsics: collections.Counter[str] = collections.Counter()
    sd_files: collections.Counter[str] = collections.Counter()
    sd_lines: collections.Counter[str] = collections.Counter()

    # Fast literal pre-filters per pattern to skip regex when absent
    PRE = {
        "seh_try": "__try",
        "seh_except": "__except",
        "seh_finally": "__finally",
        "inline_asm": "asm",
        "declspec_thread": "__declspec",
        "declspec_dll": "__declspec",
        "declspec_novtable": "__declspec",
        "declspec_naked": "__declspec",
        "declspec_align": "__declspec",
        "forceinline": "__forceinline",
        "calling_conv": "__",
        "ms_int": "__int",
        "pragma_pack": "pack",
        "bare_long": "long",
        "sse_mm_call": "_mm_",
        "mm256_call": "_mm256_",
        "interlocked_call": "Interlocked",
        "operator_new_decl": "operator",
        "msvc_misc_intrinsic": "_",
        "d3d11_api": "D3D11",
        "xaudio_api": "Audio",
        "xinput_api": "Input",
        "win_virtualmem": "Virtual",
        "win_threads": "e",
        "win_io": "File",
        "external_dll_names": ".",
        "havok_ref": "hk",
        "scaleform_ref": "F",
    }

    for p, top, sd in paths:
        data = p.read_bytes()
        n_files += 1
        n_bytes += len(data)
        text = data.decode("utf-8", errors="replace")
        nl = text.count("\n") + 1
        n_lines += nl
        if top == "src":
            sd_files[sd] += 1
            sd_lines[sd] += nl
        for key, pat in COMPILED.items():
            tok = PRE[key]
            if key not in ("d3d11_api", "external_dll_names", "scaleform_ref") and tok not in text:
                continue
            if key == "d3d11_api" and ("D3D11" not in text and "DXGI" not in text):
                continue
            if key == "scaleform_ref" and ("GFx" not in text and "Scaleform" not in text):
                continue
            hits = pat.findall(text)
            if hits:
                counts[key] += len(hits)
                files_with[key] += 1
                if key == "external_dll_names":
                    for h in hits:
                        ext_dlls[h.lower()] += 1
                elif key == "d3d11_api":
                    for h in hits:
                        d3d_syms[h] += 1
                elif key == "msvc_misc_intrinsic":
                    for h in hits:
                        intrinsics[h.rstrip("(").strip()] += 1
        if "#include" in text or "# include" in text:
            for inc in INCLUDE_RE.findall(text):
                base = inc.replace("\\", "/").split("/")[-1].lower()
                stem = base[:-2] if base.endswith(".h") else base
                if WIN_HDR_RE.match(stem):
                    win_hdrs[base] += 1

    return n_files, n_bytes, n_lines, counts, files_with, win_hdrs, ext_dlls, d3d_syms, intrinsics, sd_files, sd_lines


def main() -> int:
    t0 = time.time()
    if not F4_DIR.is_dir():
        print(f"ERROR: missing {F4_DIR}", file=sys.stderr)
        return 1

    top_dirs: collections.Counter[str] = collections.Counter()
    src_paths: list[tuple[pathlib.Path, str, str]] = []
    unit_json_count = 0

    for p in F4_DIR.rglob("*"):
        if ".git" in p.parts or not p.is_file():
            continue
        rel = p.relative_to(F4_DIR)
        top = rel.parts[0] if len(rel.parts) > 1 else "(root)"
        top_dirs[top] += 1
        if top == "build" and p.suffix.lower() == ".json" and "units" in rel.parts:
            unit_json_count += 1
        if p.suffix.lower() in EXTS:
            sd = rel.parts[1] if (top == "src" and len(rel.parts) >= 3) else ("(src root)" if top == "src" else "")
            src_paths.append((p, top, sd))

    chunk_sz = max(1, (len(src_paths) + 31) // 32)
    chunks = [src_paths[i : i + chunk_sz] for i in range(0, len(src_paths), chunk_sz)]

    total_files = total_bytes = total_lines = 0
    counts: collections.Counter[str] = collections.Counter()
    files_with: collections.Counter[str] = collections.Counter()
    win_hdrs: collections.Counter[str] = collections.Counter()
    ext_dlls: collections.Counter[str] = collections.Counter()
    d3d_syms: collections.Counter[str] = collections.Counter()
    intrinsics: collections.Counter[str] = collections.Counter()
    sd_files: collections.Counter[str] = collections.Counter()
    sd_lines: collections.Counter[str] = collections.Counter()

    with concurrent.futures.ThreadPoolExecutor(max_workers=16) as ex:
        for res in ex.map(scan_chunk, chunks):
            nf, nb, nl, c, fw, wh, ed, ds, intr, sf, sl = res
            total_files += nf
            total_bytes += nb
            total_lines += nl
            counts.update(c)
            files_with.update(fw)
            win_hdrs.update(wh)
            ext_dlls.update(ed)
            d3d_syms.update(ds)
            intrinsics.update(intr)
            sd_files.update(sf)
            sd_lines.update(sl)

    report = {
        "elapsed_sec": round(time.time() - t0, 2),
        "total_source_files": total_files,
        "total_source_bytes": total_bytes,
        "total_source_lines": total_lines,
        "build_unit_json_files": unit_json_count,
        "top_dirs": dict(top_dirs.most_common(25)),
        "src_subdirs_files": dict(sd_files.most_common(30)),
        "src_subdirs_lines": dict(sd_lines.most_common(30)),
        "pattern_hits": dict(counts.most_common()),
        "pattern_files": dict(files_with.most_common()),
        "top_win_headers": dict(win_hdrs.most_common(40)),
        "external_dll_refs": dict(ext_dlls.most_common(30)),
        "top_d3d11_symbols": dict(d3d_syms.most_common(30)),
        "top_msvc_intrinsics": dict(intrinsics.most_common(30)),
    }
    OUT_JSON.parent.mkdir(parents=True, exist_ok=True)
    OUT_JSON.write_text(json.dumps(report, indent=2), encoding="utf-8")

    md = [
        "# f4_decomp Switch / ARM64 Portability Audit",
        "",
        f"- Scan time: **{report['elapsed_sec']} s**",
        f"- Source files scanned: **{total_files:,}**",
        f"- Total source size: **{total_bytes / (1024 * 1024):.1f} MiB**",
        f"- Total source lines: **{total_lines:,}**",
        f"- `build/units/*.json`: **{unit_json_count:,}**",
        "",
        "## `src/` Layout",
        "",
        "| Dir | Files | Lines |",
        "|---|---|---|",
    ]
    for k, ln in sd_lines.most_common(30):
        md.append(f"| `{k}` | {sd_files[k]:,} | {ln:,} |")
    md += ["", "## Portability Hazards", "", "| Pattern | Total Hits | Files |", "|---|---|---|"]
    for k, v in counts.most_common():
        md.append(f"| `{k}` | {v:,} | {files_with[k]:,} |")
    md += ["", "## Windows / MSVC / DirectX Headers", "", "| Header | Includes |", "|---|---|"]
    for k, v in win_hdrs.most_common(35):
        md.append(f"| `{k}` | {v:,} |")
    md += ["", "## External DLL / Middleware References", "", "| Name | Hits |", "|---|---|"]
    for k, v in ext_dlls.most_common(25):
        md.append(f"| `{k}` | {v:,} |")
    md += ["", "## Top D3D11 / DXGI Symbols", "", "| Symbol | Hits |", "|---|---|"]
    for k, v in d3d_syms.most_common(30):
        md.append(f"| `{k}` | {v:,} |")
    md += ["", "## Top MSVC Intrinsics", "", "| Intrinsic | Hits |", "|---|---|"]
    for k, v in intrinsics.most_common(30):
        md.append(f"| `{k}` | {v:,} |")

    OUT_MD.write_text("\n".join(md) + "\n", encoding="utf-8")
    print(f"DONE in {report['elapsed_sec']}s: Files={total_files:,} Lines={total_lines:,} Size={total_bytes / (1024*1024):.1f} MiB")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
