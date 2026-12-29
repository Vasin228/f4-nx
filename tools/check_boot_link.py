#!/usr/bin/env python3
"""
Verify cross-unit AArch64 COFF linking of Fallout 4's 6-unit boot chain (`p027`):
  WinMain -> GameInit -> Main_InitRenderer -> Main_InitGameData -> Main_InitStartCell -> MainLoop -> Shutdown
"""

from __future__ import annotations

import collections
import pathlib
import re
import subprocess

CACHE = pathlib.Path("/home/vasin/.cache/fo4-nx-obj")
ALIAS_SRC = pathlib.Path("/mnt/d/Anti/fo4-nx/build/link/aliases_all.rsp")
ALIAS_TMP = pathlib.Path("/tmp/fo4_boot_aliases.rsp")
OUT_DLL = pathlib.Path("/tmp/fo4_boot_slice.dll")

BOOT_OBJS = [
    "src_f4staging_f4blk_140d30000_5_o2.cpp.obj",           # WinMain (FUN_140d35930)
    "src_f4staging_f4blk_140d30000_6_o2.cpp.obj",           # GameInit (FUN_140d360a0) + MainLoop (FUN_140d36d50)
    "src_f4staging_f4blk_140d30000_6_f4_mbstarray.cpp.obj", # Main::Shutdown (FUN_140d36e50)
    "src_f4staging_f4blk_140d40000_2_o2.cpp.obj",           # Main_InitRenderer (FUN_140d42310)
    "src_f4staging_f4blk_140d30000_e_o2.cpp.obj",           # Main_InitGameData (FUN_140d3eff0)
    "src_f4staging_f4blk_140d30000_f_o2.cpp.obj",           # Main_InitStartCell (FUN_140d3f5c0)
]


def main() -> int:
    obj_paths = [str(CACHE / o) for o in BOOT_OBJS]
    for p in obj_paths:
        if not pathlib.Path(p).is_file():
            raise SystemExit(f"MISSING: {p}")

    # Deduplicate alias LHS keys cleanly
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

    # 1. Without aliases
    p_no = subprocess.run(
        ["lld-link-18", "/machine:arm64", "/dll", "/noentry", "/nodefaultlib", "/force:multiple", "/errorlimit:0", "/demangle:no", *obj_paths, f"/out:{OUT_DLL}"],
        capture_output=True, text=True, errors="replace",
    )
    # /demangle:no keeps full MSVC-mangled names; the old (\S+) regex on demangled
    # output collapsed 679 mangled boot-chain undefs into 15 first-word tokens (p030 fix).
    u_no = set(re.findall(r"undefined symbol: (.+)$", p_no.stderr + p_no.stdout, re.M))

    # 2. With aliases
    p_yes = subprocess.run(
        ["lld-link-18", "/machine:arm64", "/dll", "/noentry", "/nodefaultlib", "/force:multiple", "/errorlimit:0", "/demangle:no", *obj_paths, f"@{ALIAS_TMP}", f"/out:{OUT_DLL}"],
        capture_output=True, text=True, errors="replace",
    )
    u_yes = set(re.findall(r"undefined symbol: (.+)$", p_yes.stderr + p_yes.stdout, re.M))

    b = collections.Counter()
    win32 = []
    for s in sorted(u_yes):
        if s.startswith("__imp_"):
            b["dllimport_imp"] += 1
        elif s.startswith("DAT_"):
            b["pe_data_DAT"] += 1
        elif s.startswith("FUN_"):
            b["f4_code_FUN"] += 1
        elif s.startswith("?"):
            b["cpp_mangled"] += 1
        elif s.startswith("_"):
            b["crt_or_msvc"] += 1
        else:
            b["win32_or_other"] += 1
            win32.append(s)

    print(f"Boot-chain link (6 units): without_alias={len(u_no)} -> with_alias={len(u_yes)} (resolved {len(u_no) - len(u_yes)} internal edges)")
    for k, v in b.most_common():
        print(f"  {k:16s}: {v}")
    print("  win32_or_other :", ", ".join(win32))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
