#!/usr/bin/env python3
"""
Compile `platform/win32_compat/fo4_win32_coff_shim.c` as AArch64 COFF and
link it with Fallout 4's 6-unit boot chain (`p028`) via `lld-link-18 /machine:arm64`.
"""

from __future__ import annotations

import collections
import pathlib
import re
import subprocess

ROOT = pathlib.Path("/mnt/d/Anti/fo4-nx")
CACHE = pathlib.Path("/home/vasin/.cache/fo4-nx-obj")
ALIAS_SRC = ROOT / "build" / "link" / "aliases_all.rsp"
ALIAS_TMP = pathlib.Path("/tmp/fo4_boot_aliases.rsp")
SHIM_SRC = ROOT / "platform" / "win32_compat" / "fo4_win32_coff_shim.c"
SHIM_OBJ = pathlib.Path("/tmp/fo4_win32_coff_shim.obj")
OUT_DLL = pathlib.Path("/tmp/fo4_boot_with_shim.dll")

BOOT_OBJS = [
    "src_f4staging_f4blk_140d30000_5_o2.cpp.obj",           # WinMain (FUN_140d35930)
    "src_f4staging_f4blk_140d30000_6_o2.cpp.obj",           # GameInit (FUN_140d360a0) + MainLoop (FUN_140d36d50)
    "src_f4staging_f4blk_140d30000_6_f4_mbstarray.cpp.obj", # Main::Shutdown (FUN_140d36e50)
    "src_f4staging_f4blk_140d40000_2_o2.cpp.obj",           # Main_InitRenderer (FUN_140d42310)
    "src_f4staging_f4blk_140d30000_e_o2.cpp.obj",           # Main_InitGameData (FUN_140d3eff0)
    "src_f4staging_f4blk_140d30000_f_o2.cpp.obj",           # Main_InitStartCell (FUN_140d3f5c0)
]

WIN32_BOOT_SYMS = {
    "CoInitialize", "CoUninitialize", "FindWindowA", "GetActiveWindow",
    "SetForegroundWindow", "SetUnhandledExceptionFilter",
    "PeekMessageA", "TranslateMessage", "DispatchMessageA", "Sleep",
}


def main() -> int:
    # Compile Win32 COFF shim
    cc = subprocess.run(
        [
            "clang",
            "-target", "aarch64-pc-windows-msvc",
            "-std=c11", "-O2",
            "-mcpu=cortex-a57", "-ffixed-x18",
            "-Wall", "-Wextra", "-Werror",
            f"-I{ROOT / 'platform' / 'win32_compat'}",
            "-c", str(SHIM_SRC),
            "-o", str(SHIM_OBJ),
        ],
        capture_output=True, text=True, errors="replace",
    )
    if cc.returncode != 0:
        print("SHIM COMPILE FAILED:")
        print(cc.stderr)
        return 1
    print(f"SHIM_COFF_CC=OK ({SHIM_OBJ.stat().st_size} B)")

    obj_paths = [str(CACHE / o) for o in BOOT_OBJS]
    for p in obj_paths:
        if not pathlib.Path(p).is_file():
            raise SystemExit(f"MISSING: {p}")

    if not ALIAS_TMP.is_file():
        seen = {"??1BSPathingSolution@@QEAA@XZ"}
        kept = []
        for line in ALIAS_SRC.read_text(encoding="utf-8", errors="replace").splitlines():
            if line.startswith("/alternatename:") and "=" in line:
                lhs = line[len("/alternatename:"):].split("=", 1)[0]
                if lhs in seen:
                    continue
                seen.add(lhs)
            kept.append(line)
        ALIAS_TMP.write_text("\n".join(kept) + "\n", encoding="utf-8")

    p_yes = subprocess.run(
        [
            "lld-link-18", "/machine:arm64", "/dll", "/noentry", "/nodefaultlib",
            "/force:multiple", "/errorlimit:0", "/demangle:no",
            *obj_paths, str(SHIM_OBJ), f"@{ALIAS_TMP}", f"/out:{OUT_DLL}",
        ],
        capture_output=True, text=True, errors="replace",
    )
    # /demangle:no is required: lld-link demangles by default and a `(\S+)` regex
    # would only capture the first demangled word for C++ names (audit fix, p030).
    undef = set(re.findall(r"undefined symbol: (.+)$", p_yes.stderr + p_yes.stdout, re.M))
    win32_left = sorted(undef & WIN32_BOOT_SYMS)
    fo4_runtime_left = sorted(s for s in undef if s.startswith("fo4_"))
    mangled = sorted(s for s in undef if s.startswith("?"))
    imp = sorted(s for s in undef if s.startswith("__imp_"))
    other_left = sorted(s for s in undef if not s.startswith(("DAT_", "FUN_", "fo4_", "_", "?", "__imp_")))

    print(f"Boot-chain + Win32 COFF shim link: total_undef={len(undef)} (mangled_cpp={len(mangled)}, dllimport_imp={len(imp)}, win32_boot_remaining={len(win32_left)}, fo4_runtime_needed={len(fo4_runtime_left)})")
    print(f"  win32_boot_remaining: {win32_left}")
    print(f"  fo4_runtime_needed  : {fo4_runtime_left}")
    print(f"  other_non_dat_fun   : {other_left}")
    return 0 if len(win32_left) == 0 else 2


if __name__ == "__main__":
    raise SystemExit(main())
