#!/usr/bin/env python3
"""
Build a 0-undef AArch64 PE32+ link prototype for Fallout 4's 6-unit boot chain (`p032b`).

Combines:
  - 6 real compiled boot-chain COFF objects (`WinMain`, `GameInit`+`MainLoop`,
    `Main::Shutdown`, `Main_InitRenderer`, `Main_InitGameData`, `Main_InitStartCell`)
  - `platform/win32_compat/fo4_win32_coff_shim.c` (compiled to AArch64 COFF)
  - Deduplicated `/alternatename:` rules (+ `build/link/aliases_overrides.rsp` if present)
  - Generated link-proof AArch64 assembly placeholders (`build/p032/boot_stubs.s`,
    gitignored) ONLY for unresolved symbols outside the 6-unit slice:
      * data placeholders (`.data`, 16-byte aligned zero storage) for `DAT_*` / `?DAT_*` / vtables
      * `brk #0xF04; ret` trap stubs for unlinked code symbols (clearly audited, NOT silent fakes)

Links with `lld-link-18 /machine:arm64 /dll /noentry /nodefaultlib /force:multiple /demangle:no`,
verifies `exit 0` and `0` undefined symbols, inspects PE32+ sections & `.reloc` types,
and writes:
  - `build/p032/fo4_boot_slice.dll` (gitignored PE32+ ARM64 image)
  - `build/p032/REPORT.md` (gitignored detailed audit)
  - `docs/BOOT_PE_PROTOTYPE.md` (tracked concise summary + Switch loader roadmap)
"""

from __future__ import annotations

import collections
import pathlib
import re
import struct
import subprocess
import time

ROOT = pathlib.Path("/mnt/d/Anti/fo4-nx")
CACHE = pathlib.Path("/home/vasin/.cache/fo4-nx-obj")
ALIAS_SRC = ROOT / "build" / "link" / "aliases_all.rsp"
OVERRIDE_SRC = ROOT / "build" / "link" / "aliases_overrides.rsp"
DATA_ALIAS_SRC = ROOT / "build" / "link" / "data_aliases.rsp"
WORK = ROOT / "build" / "p032"
SHIM_SPECS = [
    ("platform/win32_compat/fo4_win32_coff_shim.c", "win32_compat", WORK / "fo4_win32_coff_shim.obj"),
    ("platform/win32_compat/fo4_disabled_middleware.c", "win32_compat", WORK / "fo4_disabled_middleware.obj"),
    ("platform/crt_compat/fo4_crt_abi.c", "crt_compat", WORK / "fo4_crt_abi.obj"),
    ("platform/rhi_deko3d/fo4_dx11_shim.c", "rhi_deko3d", WORK / "fo4_dx11_shim.obj"),
]
STUBS_S = WORK / "boot_stubs.s"
STUBS_OBJ = WORK / "boot_stubs.obj"
ALIAS_TMP = WORK / "boot_aliases.rsp"
OUT_DLL = WORK / "fo4_boot_slice.dll"
REPORT_MD = WORK / "REPORT.md"
DOC_MD = ROOT / "docs" / "BOOT_PE_PROTOTYPE.md"

BOOT_OBJS = [
    "src_f4staging_f4blk_140d30000_5_o2.cpp.obj",           # WinMain (FUN_140d35930)
    "src_f4staging_f4blk_140d30000_6_o2.cpp.obj",           # GameInit (FUN_140d360a0) + MainLoop (FUN_140d36d50)
    "src_f4staging_f4blk_140d30000_6_f4_mbstarray.cpp.obj", # Main::Shutdown (FUN_140d36e50)
    "src_f4staging_f4blk_140d40000_2_o2.cpp.obj",           # Main_InitRenderer (FUN_140d42310)
    "src_f4staging_f4blk_140d30000_e_o2.cpp.obj",           # Main_InitGameData (FUN_140d3eff0)
    "src_f4staging_f4blk_140d30000_f_o2.cpp.obj",           # Main_InitStartCell (FUN_140d3f5c0)
    # p051: first 6 GameInit callee units (all compiled to AArch64 COFF)
    "src_f4staging_f4blk_1401c0000_e_o2.cpp.obj",           # UserIdentityCache::FUN_1401cea50
    "src_f4staging_f4blk_141b10000_a_o2.cpp.obj",           # FUN_141b1afc0
    "src_f4staging_f4blk_141b40000_1_o2.cpp.obj",           # FUN_141b41a60
    "src_f4staging_f4blk_140d20000_4_o2.cpp.obj",           # FUN_140d246c0
    "src_f4global_f4g_141b7cf20.cpp.obj",                   # BSResource::InitSDM
    "src_f4staging_f4blk_141b70000_d_o2.cpp.obj",           # FUN_141b7d230
    "src_f4staging_f4blk_141c90000_5_o2.cpp.obj",           # FUN_141c952f0 (22 B, called by FUN_140d3ec60)
    # p055: FUN_140d3ee20 + BSResource::InitSDM real callees (13 -> 22 real game .obj!)
    "src_f4staging_f4blk_140d00000_c_o2.cpp.obj",           # FUN_140d0cc00 + FUN_140d0cc80
    "src_f4staging_f4blk_140d60000_9_o2.cpp.obj",           # FUN_140d69990
    "src_f4staging_f4blk_141480000_1_o2.cpp.obj",           # FUN_1414813f0
    "src_f4staging_f4blk_141b70000_0_o2.cpp.obj",           # KillArchive2ResourceManager (FUN_141b70390)
    "src_f4staging_f4blk_141b70000_1_o2.cpp.obj",           # FUN_141b716d0
    "src_f4staging_f4blk_141b80000_0_o2.cpp.obj",           # BSResource::DevNull ctor + FUN_141b803d0 + FUN_141b80520
    "src_f4staging_f4blk_141b80000_2_o2.cpp.obj",           # FUN_141b82500
    "src_f4staging_f4blk_141b80000_8_o2.cpp.obj",           # FUN_141b88110
    "src_f4staging_f4blk_141b80000_e_o2.cpp.obj",           # FUN_141b8eea0
    "src_f4staging_f4blk_142920000_c_o2.cpp.obj",           # FUN_14292ca40
    # p057: curated MemoryManager / BSTArrayBase / BSResource core (23 -> 38 real game .obj!)
    "src_f4global_f4g_141b0e470.cpp.obj",
    "src_f4global_f4g_141b0efd0.cpp.obj",
    "src_f4global_f4g_141b10e10.cpp.obj",
    "src_f4global_f4g_141b43db0.cpp.obj",
    "src_f4staging_f4blk_141b00000_9_o2.cpp.obj",
    "src_f4staging_f4blk_141b00000_f_o2.cpp.obj",
    "src_f4staging_f4blk_141b10000_0_o2.cpp.obj",
    "src_f4staging_f4blk_141b10000_1_o2.cpp.obj",
    "src_f4staging_f4blk_141b10000_2_o2.cpp.obj",
    "src_f4staging_f4blk_141b10000_3_o2.cpp.obj",
    "src_f4staging_f4blk_141b10000_4_o2.cpp.obj",
    "src_f4staging_f4blk_141b10000_5_o2.cpp.obj",
    "src_f4staging_f4blk_141b10000_b_o2.cpp.obj",
    "src_f4staging_f4blk_141b10000_d_o2.cpp.obj",
    "src_f4staging_f4blk_141b10000_f_o2.cpp.obj",
    # p058: remaining 44 curated 0x141b* BSResource/MemoryManager objs (38 -> 82 real game .obj!)
    "src_f4global_f4g_141b123b0.cpp.obj",
    "src_f4global_f4g_141b1c640.cpp.obj",
    "src_f4staging_f4blk_141b00000_c_f4.cpp.obj",
    "src_f4staging_f4blk_141b00000_e_f6.cpp.obj",
    "src_f4staging_f4blk_141b10000_6_o2.cpp.obj",
    "src_f4staging_f4blk_141b10000_7_o2.cpp.obj",
    "src_f4staging_f4blk_141b10000_c_o2.cpp.obj",
    "src_f4staging_f4blk_141b10000_e_f4.cpp.obj",
    "src_f4staging_f4blk_141b10000_e_o2.cpp.obj",
    "src_f4staging_f4blk_141b20000_0_o2.cpp.obj",
    "src_f4staging_f4blk_141b20000_5_o2.cpp.obj",
    "src_f4staging_f4blk_141b20000_6_o2.cpp.obj",
    "src_f4staging_f4blk_141b20000_7_o2.cpp.obj",
    "src_f4staging_f4blk_141b30000_d_o2.cpp.obj",
    "src_f4staging_f4blk_141b30000_f_f4.cpp.obj",
    "src_f4staging_f4blk_141b30000_f_o2.cpp.obj",
    "src_f4staging_f4blk_141b40000_0_o2.cpp.obj",
    "src_f4staging_f4blk_141b40000_5_o2.cpp.obj",
    "src_f4staging_f4blk_141b40000_e_f4.cpp.obj",
    "src_f4staging_f4blk_141b40000_f_f4.cpp.obj",
    "src_f4staging_f4blk_141b60000_f_f4.cpp.obj",
    "src_f4staging_f4blk_141b60000_f_o2.cpp.obj",
    "src_f4staging_f4blk_141b70000_1_f4.cpp.obj",
    "src_f4staging_f4blk_141b70000_2_o2.cpp.obj",
    "src_f4staging_f4blk_141b70000_4_f4.cpp.obj",
    "src_f4staging_f4blk_141b70000_4_o2.cpp.obj",
    "src_f4staging_f4blk_141b70000_5_o2.cpp.obj",
    "src_f4staging_f4blk_141b70000_7_o2.cpp.obj",
    "src_f4staging_f4blk_141b70000_8_f4.cpp.obj",
    "src_f4staging_f4blk_141b70000_9_o2.cpp.obj",
    "src_f4staging_f4blk_141b70000_a_o2.cpp.obj",
    "src_f4staging_f4blk_141b70000_c_o2.cpp.obj",
    "src_f4staging_f4blk_141b70000_e_o2.cpp.obj",
    "src_f4staging_f4blk_141b70000_f_f4.cpp.obj",
    "src_f4staging_f4blk_141b80000_0_f4.cpp.obj",
    "src_f4staging_f4blk_141b80000_2_f4.cpp.obj",
    "src_f4staging_f4blk_141b80000_3_f4.cpp.obj",
    "src_f4staging_f4blk_141b80000_3_o2.cpp.obj",
    "src_f4staging_f4blk_141b80000_7_o2.cpp.obj",
    "src_f4staging_f4blk_141b80000_a_o2.cpp.obj",
    "src_f4staging_f4blk_141b80000_c_o2.cpp.obj",
    "src_f4staging_f4blk_141b80000_d_o2.cpp.obj",
    "src_f4staging_f4blk_141b90000_7_o2.cpp.obj",
    "src_f4staging_f4blk_141ba0000_4_o2.cpp.obj",
    # p059: 45 curated 0x140d*/Settings/BSResource boot objs (82 -> 127 real game .obj!)
    "src_f4global_f4g_140550400.cpp.obj",
    "src_f4global_f4g_140d25480.cpp.obj",
    "src_f4global_f4g_140d267e0.cpp.obj",
    "src_f4global_f4g_141489d80.cpp.obj",
    "src_f4global_f4g_141b11070.cpp.obj",
    "src_f4staging_f4blk_140d00000_b_o2.cpp.obj",
    "src_f4staging_f4blk_140d00000_d_o2.cpp.obj",
    "src_f4staging_f4blk_140d10000_0_o2.cpp.obj",
    "src_f4staging_f4blk_140d10000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140d10000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140d10000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140d10000_d_f4.cpp.obj",
    "src_f4staging_f4blk_140d10000_d_o2.cpp.obj",
    "src_f4staging_f4blk_140d20000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140d20000_4_f4.cpp.obj",
    "src_f4staging_f4blk_140d20000_5_f4.cpp.obj",
    "src_f4staging_f4blk_140d20000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140d20000_6_o2.cpp.obj",
    "src_f4staging_f4blk_140d30000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140d30000_7_f4.cpp.obj",
    "src_f4staging_f4blk_140d30000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140d30000_d_o2.cpp.obj",
    "src_f4staging_f4blk_140d30000_f_o2_mnipoint3.cpp.obj",
    "src_f4staging_f4blk_140d40000_0_o2.cpp.obj",
    "src_f4staging_f4blk_140d40000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140d40000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140d40000_6_o2.cpp.obj",
    "src_f4staging_f4blk_140d40000_7_f4.cpp.obj",
    "src_f4staging_f4blk_140d40000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140d40000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140d40000_a_o2.cpp.obj",
    "src_f4staging_f4blk_140d40000_b_o2.cpp.obj",
    "src_f4staging_f4blk_140d40000_c_o2.cpp.obj",
    "src_f4staging_f4blk_140d40000_d_o2.cpp.obj",
    "src_f4staging_f4blk_140d50000_0_o2.cpp.obj",
    "src_f4staging_f4blk_140d50000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140d50000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140d50000_6_o2.cpp.obj",
    "src_f4staging_f4blk_140d60000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140d60000_a_f4.cpp.obj",
    "src_f4staging_f4blk_140d60000_a_o2.cpp.obj",
    "src_f4staging_f4blk_140d60000_c_o2.cpp.obj",
    "src_f4staging_f4blk_140d60000_d_o2.cpp.obj",
    "src_f4staging_f4blk_140da0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140db0000_0_o2.cpp.obj",
    # p062: 144 more curated 0x140c*/0x140d*/0x140e*/0x141b*/0x141c*/0x141d* boot/core objs (127 -> 271 real game .obj!)
    "src_f4global_f4g_140d2d2d0.cpp.obj",
    "src_f4global_f4g_140d3e7d0.cpp.obj",
    "src_f4global_f4g_140d41dc0.cpp.obj",
    "src_f4global_f4g_140dbf900.cpp.obj",
    "src_f4staging_f4blk_140000000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140000000_6_o2.cpp.obj",
    "src_f4staging_f4blk_140000000_e_o2.cpp.obj",
    "src_f4staging_f4blk_140010000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140020000_0_o2.cpp.obj",
    "src_f4staging_f4blk_1400f0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140100000_d_o2.cpp.obj",
    "src_f4staging_f4blk_140c00000_6_o2.cpp.obj",
    "src_f4staging_f4blk_140c10000_e_o2.cpp.obj",
    "src_f4staging_f4blk_140c40000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140c50000_c_o2.cpp.obj",
    "src_f4staging_f4blk_140c60000_c_o2.cpp.obj",
    "src_f4staging_f4blk_140c70000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140c80000_a_o2.cpp.obj",
    "src_f4staging_f4blk_140c80000_e_f4.cpp.obj",
    "src_f4staging_f4blk_140ca0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140cb0000_c_f4.cpp.obj",
    "src_f4staging_f4blk_140cb0000_c_o2.cpp.obj",
    "src_f4staging_f4blk_140cc0000_0_o2.cpp.obj",
    "src_f4staging_f4blk_140cd0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140cd0000_a_o2.cpp.obj",
    "src_f4staging_f4blk_140ce0000_c_f4.cpp.obj",
    "src_f4staging_f4blk_140cf0000_1_f4_mbsfixedstring.cpp.obj",
    "src_f4staging_f4blk_140cf0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140cf0000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140d00000_d_f4.cpp.obj",
    "src_f4staging_f4blk_140d10000_6_o2.cpp.obj",
    "src_f4staging_f4blk_140d10000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140d10000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140d10000_b_f2.cpp.obj",
    "src_f4staging_f4blk_140d10000_c_o2.cpp.obj",
    "src_f4staging_f4blk_140d10000_e_o2.cpp.obj",
    "src_f4staging_f4blk_140d10000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140d20000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140d20000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140d20000_b_o2.cpp.obj",
    "src_f4staging_f4blk_140d20000_c_o2.cpp.obj",
    "src_f4staging_f4blk_140d20000_d_f4.cpp.obj",
    "src_f4staging_f4blk_140d20000_d_o2.cpp.obj",
    "src_f4staging_f4blk_140d30000_3_f4.cpp.obj",
    "src_f4staging_f4blk_140d30000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140d30000_e_f4.cpp.obj",
    "src_f4staging_f4blk_140d40000_3_f4.cpp.obj",
    "src_f4staging_f4blk_140d40000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140d40000_5_f4.cpp.obj",
    "src_f4staging_f4blk_140d40000_6_f4.cpp.obj",
    "src_f4staging_f4blk_140d40000_b_f4.cpp.obj",
    "src_f4staging_f4blk_140d50000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140d50000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140d60000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140d60000_a_f2.cpp.obj",
    "src_f4staging_f4blk_140d60000_d_f2.cpp.obj",
    "src_f4staging_f4blk_140d70000_e_o2.cpp.obj",
    "src_f4staging_f4blk_140d80000_a_o2.cpp.obj",
    "src_f4staging_f4blk_140da0000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140da0000_d_f4.cpp.obj",
    "src_f4staging_f4blk_140da0000_d_o2.cpp.obj",
    "src_f4staging_f4blk_140db0000_0_f2_mnipoint3.cpp.obj",
    "src_f4staging_f4blk_140db0000_9_f4.cpp.obj",
    "src_f4staging_f4blk_140dc0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140dc0000_6_o2.cpp.obj",
    "src_f4staging_f4blk_140dd0000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140de0000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140de0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140de0000_d_o2.cpp.obj",
    "src_f4staging_f4blk_140df0000_0_o2.cpp.obj",
    "src_f4staging_f4blk_140df0000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140df0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140e00000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140e00000_4_f4.cpp.obj",
    "src_f4staging_f4blk_140e10000_0_f4.cpp.obj",
    "src_f4staging_f4blk_140e10000_0_o2.cpp.obj",
    "src_f4staging_f4blk_140e10000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140e10000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140e20000_0_o2.cpp.obj",
    "src_f4staging_f4blk_140e20000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140e60000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140e70000_0_o2.cpp.obj",
    "src_f4staging_f4blk_140e70000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140e70000_a_o2.cpp.obj",
    "src_f4staging_f4blk_140e80000_f_f4_mbstarray.cpp.obj",
    "src_f4staging_f4blk_140e90000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140e90000_6_o2.cpp.obj",
    "src_f4staging_f4blk_140e90000_a_f5_mbsintrusiverefcounted-nipoint3a-nipoint3copy.cpp.obj",
    "src_f4staging_f4blk_140eb0000_0_o2.cpp.obj",
    "src_f4staging_f4blk_141480000_2_o2.cpp.obj",
    "src_f4staging_f4blk_141480000_9_o2.cpp.obj",
    "src_f4staging_f4blk_141b10000_8_o2.cpp.obj",
    "src_f4staging_f4blk_141b10000_9_o2.cpp.obj",
    "src_f4staging_f4blk_141b20000_1_f4.cpp.obj",
    "src_f4staging_f4blk_141b20000_3_f4.cpp.obj",
    "src_f4staging_f4blk_141b20000_4_f4.cpp.obj",
    "src_f4staging_f4blk_141b20000_4_o2.cpp.obj",
    "src_f4staging_f4blk_141b20000_8_o2.cpp.obj",
    "src_f4staging_f4blk_141b20000_9_f4.cpp.obj",
    "src_f4staging_f4blk_141b20000_a_o2.cpp.obj",
    "src_f4staging_f4blk_141b20000_b_o2.cpp.obj",
    "src_f4staging_f4blk_141b30000_e_f4.cpp.obj",
    "src_f4staging_f4blk_141b50000_c_o2.cpp.obj",
    "src_f4staging_f4blk_141b60000_e_o2.cpp.obj",
    "src_f4staging_f4blk_141b70000_2_f4.cpp.obj",
    "src_f4staging_f4blk_141b70000_3_f4.cpp.obj",
    "src_f4staging_f4blk_141b70000_5_f4.cpp.obj",
    "src_f4staging_f4blk_141b70000_6_o2.cpp.obj",
    "src_f4staging_f4blk_141b80000_5_f4.cpp.obj",
    "src_f4staging_f4blk_141b80000_5_o2.cpp.obj",
    "src_f4staging_f4blk_141b80000_9_o2.cpp.obj",
    "src_f4staging_f4blk_141b80000_d_f4.cpp.obj",
    "src_f4staging_f4blk_141b90000_6_f4.cpp.obj",
    "src_f4staging_f4blk_141b90000_6_o2.cpp.obj",
    "src_f4staging_f4blk_141b90000_8_f4.cpp.obj",
    "src_f4staging_f4blk_141b90000_8_o2.cpp.obj",
    "src_f4staging_f4blk_141ba0000_3_f4.cpp.obj",
    "src_f4staging_f4blk_141ba0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_141ba0000_6_o2.cpp.obj",
    "src_f4staging_f4blk_141bb0000_9_f4.cpp.obj",
    "src_f4staging_f4blk_141bb0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_141bb0000_a_o2.cpp.obj",
    "src_f4staging_f4blk_141c80000_1_o2.cpp.obj",
    "src_f4staging_f4blk_141c90000_1_o2.cpp.obj",
    "src_f4staging_f4blk_141c90000_5_f4.cpp.obj",
    "src_f4staging_f4blk_141c90000_7_o2.cpp.obj",
    "src_f4staging_f4blk_141c90000_8_o2.cpp.obj",
    "src_f4staging_f4blk_141ca0000_3_o2.cpp.obj",
    "src_f4staging_f4blk_141ca0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_141ca0000_e_o2.cpp.obj",
    "src_f4staging_f4blk_141ca0000_f_o2.cpp.obj",
    "src_f4staging_f4blk_141cb0000_c_o2.cpp.obj",
    "src_f4staging_f4blk_141cc0000_d_o2.cpp.obj",
    "src_f4staging_f4blk_141cd0000_5_f4.cpp.obj",
    "src_f4staging_f4blk_141cd0000_8_o2.cpp.obj",
    "src_f4staging_f4blk_141cd0000_e_o2.cpp.obj",
    "src_f4staging_f4blk_141ce0000_6_o2.cpp.obj",
    "src_f4staging_f4blk_141cf0000_6_o2.cpp.obj",
    "src_f4staging_f4blk_141d30000_2_o2.cpp.obj",
    "src_f4staging_f4blk_141d60000_c_o2.cpp.obj",
    "src_f4staging_f4blk_141d70000_1_o2.cpp.obj",
    "src_f4staging_f4blk_141d70000_f_o2.cpp.obj",
    "src_f4staging_f4blk_141d80000_0_o2.cpp.obj",
    "src_f4staging_f4blk_141dc0000_9_o2.cpp.obj",
    # p063: 250 more curated real game objs resolving 271-obj boot PE traps (271 -> 521 real game .obj!)
    "src_f4global_f4g_140c8b180.cpp.obj",
    "src_f4global_f4g_140cbfe30.cpp.obj",
    "src_f4global_f4g_140cf33f0.cpp.obj",
    "src_f4global_f4g_140d002c0.cpp.obj",
    "src_f4global_f4g_140d00920.cpp.obj",
    "src_f4global_f4g_140d2ccf0.cpp.obj",
    "src_f4global_f4g_140d2ce40.cpp.obj",
    "src_f4global_f4g_140d2d160.cpp.obj",
    "src_f4global_f4g_140e13a30.cpp.obj",
    "src_f4global_f4g_140e1bcd0.cpp.obj",
    "src_f4global_f4g_141b11360.cpp.obj",
    "src_f4global_f4g_141b95770.cpp.obj",
    "src_f4global_f4g_141bb11e0.cpp.obj",
    "src_f4global_f4g_141c90580.cpp.obj",
    "src_f4global_f4g_141ca2a40.cpp.obj",
    "src_f4global_f4g_141cb9760.cpp.obj",
    "src_f4global_f4g_141cd4740.cpp.obj",
    "src_f4global_f4g_141dd7790.cpp.obj",
    "src_f4staging_f4blk_140c00000_4_f4.cpp.obj",
    "src_f4staging_f4blk_140c00000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140c00000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140c00000_a_o2.cpp.obj",
    "src_f4staging_f4blk_140c20000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140c20000_b_f4.cpp.obj",
    "src_f4staging_f4blk_140c30000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140c30000_1_o2_mbsfixedstring.cpp.obj",
    "src_f4staging_f4blk_140c40000_5_f2.cpp.obj",
    "src_f4staging_f4blk_140c40000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140c40000_6_o2.cpp.obj",
    "src_f4staging_f4blk_140c40000_e_f2.cpp.obj",
    "src_f4staging_f4blk_140c40000_f_f4.cpp.obj",
    "src_f4staging_f4blk_140c50000_0_f4.cpp.obj",
    "src_f4staging_f4blk_140c50000_0_o2.cpp.obj",
    "src_f4staging_f4blk_140c60000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140c60000_6_o2.cpp.obj",
    "src_f4staging_f4blk_140c60000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140c60000_a_f4.cpp.obj",
    "src_f4staging_f4blk_140c60000_a_o2.cpp.obj",
    "src_f4staging_f4blk_140c60000_b_o2.cpp.obj",
    "src_f4staging_f4blk_140c60000_d_o2.cpp.obj",
    "src_f4staging_f4blk_140c70000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140c70000_7_f4.cpp.obj",
    "src_f4staging_f4blk_140c80000_9_f4_mbsuntypedpointerhandle-hkmaskalign-hkvolatile-hkmasktocmpfdat142d33890-nipoint3copy-nipoint3ops-nipoint3.cpp.obj",
    "src_f4staging_f4blk_140c80000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140c80000_b_f4.cpp.obj",
    "src_f4staging_f4blk_140ca0000_3_f4.cpp.obj",
    "src_f4staging_f4blk_140ca0000_7_f2.cpp.obj",
    "src_f4staging_f4blk_140cb0000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140cb0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140cb0000_a_o2.cpp.obj",
    "src_f4staging_f4blk_140cb0000_d_f4.cpp.obj",
    "src_f4staging_f4blk_140cb0000_e_o2.cpp.obj",
    "src_f4staging_f4blk_140cb0000_f_f4.cpp.obj",
    "src_f4staging_f4blk_140cb0000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140cc0000_0_f4.cpp.obj",
    "src_f4staging_f4blk_140cc0000_b_o2.cpp.obj",
    "src_f4staging_f4blk_140cd0000_8_f4.cpp.obj",
    "src_f4staging_f4blk_140cd0000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140cd0000_b_o2.cpp.obj",
    "src_f4staging_f4blk_140cd0000_e_o2.cpp.obj",
    "src_f4staging_f4blk_140ce0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140ce0000_d_o2.cpp.obj",
    "src_f4staging_f4blk_140ce0000_f_f4.cpp.obj",
    "src_f4staging_f4blk_140ce0000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140cf0000_0_o2.cpp.obj",
    "src_f4staging_f4blk_140cf0000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140cf0000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140cf0000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140cf0000_d_o2.cpp.obj",
    "src_f4staging_f4blk_140cf0000_e_o2.cpp.obj",
    "src_f4staging_f4blk_140d00000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140d00000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140d00000_6_o2.cpp.obj",
    "src_f4staging_f4blk_140d00000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140d00000_a_f4.cpp.obj",
    "src_f4staging_f4blk_140d10000_4_f4.cpp.obj",
    "src_f4staging_f4blk_140d20000_9_f4.cpp.obj",
    "src_f4staging_f4blk_140d20000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140d20000_a_f4.cpp.obj",
    "src_f4staging_f4blk_140d20000_a_f4_mbstarray.cpp.obj",
    "src_f4staging_f4blk_140d20000_a_f4_mbsuntypedpointerhandle.cpp.obj",
    "src_f4staging_f4blk_140d20000_a_o2.cpp.obj",
    "src_f4staging_f4blk_140d30000_0_o2.cpp.obj",
    "src_f4staging_f4blk_140d30000_1_f4.cpp.obj",
    "src_f4staging_f4blk_140d30000_2_f4.cpp.obj",
    "src_f4staging_f4blk_140d30000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140d40000_3_f2.cpp.obj",
    "src_f4staging_f4blk_140d40000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140d50000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140d50000_b_o2.cpp.obj",
    "src_f4staging_f4blk_140d60000_4_f4.cpp.obj",
    "src_f4staging_f4blk_140d70000_0_o2.cpp.obj",
    "src_f4staging_f4blk_140d70000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140d70000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140d70000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140d80000_9_f4.cpp.obj",
    "src_f4staging_f4blk_140d80000_e_o2.cpp.obj",
    "src_f4staging_f4blk_140da0000_3_f4.cpp.obj",
    "src_f4staging_f4blk_140da0000_6_f4.cpp.obj",
    "src_f4staging_f4blk_140da0000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140da0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140da0000_c_f4.cpp.obj",
    "src_f4staging_f4blk_140da0000_e_o2.cpp.obj",
    "src_f4staging_f4blk_140db0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140db0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140db0000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140db0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140db0000_b_f4.cpp.obj",
    "src_f4staging_f4blk_140db0000_b_o2.cpp.obj",
    "src_f4staging_f4blk_140dc0000_5_f4.cpp.obj",
    "src_f4staging_f4blk_140dc0000_7_f4.cpp.obj",
    "src_f4staging_f4blk_140dc0000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140dc0000_e_o2.cpp.obj",
    "src_f4staging_f4blk_140dd0000_0_o2.cpp.obj",
    "src_f4staging_f4blk_140dd0000_2_f4.cpp.obj",
    "src_f4staging_f4blk_140dd0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140dd0000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140dd0000_7_f4.cpp.obj",
    "src_f4staging_f4blk_140dd0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140de0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140de0000_b_f4.cpp.obj",
    "src_f4staging_f4blk_140de0000_c_o2.cpp.obj",
    "src_f4staging_f4blk_140df0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140df0000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140df0000_e_o2.cpp.obj",
    "src_f4staging_f4blk_140df0000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140e00000_0_f4.cpp.obj",
    "src_f4staging_f4blk_140e00000_1_f4.cpp.obj",
    "src_f4staging_f4blk_140e00000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140e00000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140e00000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140e00000_c_f4.cpp.obj",
    "src_f4staging_f4blk_140e00000_f_f4.cpp.obj",
    "src_f4staging_f4blk_140e00000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140e10000_1_f4.cpp.obj",
    "src_f4staging_f4blk_140e10000_3_f4.cpp.obj",
    "src_f4staging_f4blk_140e10000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140e10000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140e10000_6_o2.cpp.obj",
    "src_f4staging_f4blk_140e10000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140e10000_a_o2.cpp.obj",
    "src_f4staging_f4blk_140e10000_b_o2.cpp.obj",
    "src_f4staging_f4blk_140e20000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140e20000_4_f5.cpp.obj",
    "src_f4staging_f4blk_140e20000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140e20000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140e20000_a_o2.cpp.obj",
    "src_f4staging_f4blk_140e20000_c_f4.cpp.obj",
    "src_f4staging_f4blk_140e30000_b_o2.cpp.obj",
    "src_f4staging_f4blk_140e40000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140e40000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140e40000_6_o2.cpp.obj",
    "src_f4staging_f4blk_140e40000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140e60000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140e70000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140e70000_4_f4.cpp.obj",
    "src_f4staging_f4blk_140e70000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140e70000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140e70000_8_f4.cpp.obj",
    "src_f4staging_f4blk_140e70000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140e70000_c_o2.cpp.obj",
    "src_f4staging_f4blk_140e80000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140e80000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140e80000_7_f4_mbstarray.cpp.obj",
    "src_f4staging_f4blk_140e80000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140e80000_d_f4.cpp.obj",
    "src_f4staging_f4blk_140e80000_d_o2.cpp.obj",
    "src_f4staging_f4blk_140e80000_e_o2.cpp.obj",
    "src_f4staging_f4blk_140e80000_f_f2.cpp.obj",
    "src_f4staging_f4blk_140e90000_0_o2.cpp.obj",
    "src_f4staging_f4blk_140e90000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140ea0000_f_f4.cpp.obj",
    "src_f4staging_f4blk_140eb0000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140ec0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140ec0000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140ec0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140ec0000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140ee0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140ee0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140ee0000_6_o2.cpp.obj",
    "src_f4staging_f4blk_140ee0000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140ee0000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140ee0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140ee0000_a_o2.cpp.obj",
    "src_f4staging_f4blk_140ee0000_b_o2.cpp.obj",
    "src_f4staging_f4blk_140ee0000_d_o2.cpp.obj",
    "src_f4staging_f4blk_140ee0000_e_o2.cpp.obj",
    "src_f4staging_f4blk_140ee0000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140ef0000_0_o2.cpp.obj",
    "src_f4staging_f4blk_140ef0000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140ef0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140ef0000_6_o2.cpp.obj",
    "src_f4staging_f4blk_140ef0000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140ef0000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140ef0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_141480000_c_o2.cpp.obj",
    "src_f4staging_f4blk_141b10000_8_f4.cpp.obj",
    "src_f4staging_f4blk_141b20000_6_f5.cpp.obj",
    "src_f4staging_f4blk_141b20000_8_f4.cpp.obj",
    "src_f4staging_f4blk_141b20000_9_o2_mbstarrayheap.cpp.obj",
    "src_f4staging_f4blk_141b20000_c_f4.cpp.obj",
    "src_f4staging_f4blk_141b20000_c_o2.cpp.obj",
    "src_f4staging_f4blk_141b20000_f_o2.cpp.obj",
    "src_f4staging_f4blk_141b50000_4_o2.cpp.obj",
    "src_f4staging_f4blk_141b50000_5_o2.cpp.obj",
    "src_f4staging_f4blk_141b60000_0_o2.cpp.obj",
    "src_f4staging_f4blk_141b60000_1_o2.cpp.obj",
    "src_f4staging_f4blk_141b70000_1_f4_mbsfixedstring.cpp.obj",
    "src_f4staging_f4blk_141b70000_d_f4.cpp.obj",
    "src_f4staging_f4blk_141b80000_4_o2.cpp.obj",
    "src_f4staging_f4blk_141b80000_6_f4.cpp.obj",
    "src_f4staging_f4blk_141b90000_5_o2.cpp.obj",
    "src_f4staging_f4blk_141b90000_6_f4_mbstarray.cpp.obj",
    "src_f4staging_f4blk_141b90000_7_f4.cpp.obj",
    "src_f4staging_f4blk_141b90000_9_o2.cpp.obj",
    "src_f4staging_f4blk_141b90000_a_o2.cpp.obj",
    "src_f4staging_f4blk_141ba0000_4_f4.cpp.obj",
    "src_f4staging_f4blk_141ba0000_f_o2.cpp.obj",
    "src_f4staging_f4blk_141bb0000_7_o2.cpp.obj",
    "src_f4staging_f4blk_141bb0000_e_f4.cpp.obj",
    "src_f4staging_f4blk_141bb0000_e_o2.cpp.obj",
    "src_f4staging_f4blk_141bb0000_f_o2.cpp.obj",
    "src_f4staging_f4blk_141bc0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_141c80000_1_f4.cpp.obj",
    "src_f4staging_f4blk_141c80000_6_o2.cpp.obj",
    "src_f4staging_f4blk_141c80000_7_o2.cpp.obj",
    "src_f4staging_f4blk_141c80000_f_o2.cpp.obj",
    "src_f4staging_f4blk_141c90000_2_o2.cpp.obj",
    "src_f4staging_f4blk_141c90000_3_o2.cpp.obj",
    "src_f4staging_f4blk_141c90000_9_o2.cpp.obj",
    "src_f4staging_f4blk_141c90000_a_o2.cpp.obj",
    "src_f4staging_f4blk_141c90000_b_o2.cpp.obj",
    "src_f4staging_f4blk_141c90000_c_o2.cpp.obj",
    "src_f4staging_f4blk_141ca0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_141ca0000_4_f4.cpp.obj",
    "src_f4staging_f4blk_141ca0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_141ca0000_6_o2.cpp.obj",
    "src_f4staging_f4blk_141ca0000_7_f4.cpp.obj",
    "src_f4staging_f4blk_141ca0000_7_o2.cpp.obj",
    "src_f4staging_f4blk_141ca0000_8_o2.cpp.obj",
    "src_f4staging_f4blk_141ca0000_a_o2.cpp.obj",
    "src_f4staging_f4blk_141ca0000_b_o2.cpp.obj",
    "src_f4staging_f4blk_141ca0000_d_o2.cpp.obj",
    "src_f4staging_f4blk_141cb0000_0_o2.cpp.obj",
    "src_f4staging_f4blk_141cb0000_2_f4.cpp.obj",
    "src_f4staging_f4blk_141cb0000_3_o2.cpp.obj",
    "src_f4staging_f4blk_141cb0000_6_f4_mbsfixedstring.cpp.obj",
    "src_f4staging_f4blk_141cb0000_6_o2.cpp.obj",
    "src_f4staging_f4blk_141cb0000_6_o2_mbstarrayheap-bstarray.cpp.obj",
    "src_f4staging_f4blk_141cb0000_8_f4_mbsfixedstring.cpp.obj",
]

DATA_SYM_RE = re.compile(r"^(?:DAT_|\?DAT_|\?\?_7|\?\?_R|\?PTR_|PTR_|_tls_index$)")


def is_data_sym(sym: str) -> bool:
    if DATA_SYM_RE.match(sym):
        return True
    if sym.startswith("__imp_"):
        return True
    # MSVC decorated data objects typically encode storage class 3/4 after @@
    if sym.startswith("?") and "@@3" in sym:
        return True
    return False


def build_aliases() -> tuple[int, int]:
    overrides: dict[str, str] = {}
    if OVERRIDE_SRC.is_file():
        for line in OVERRIDE_SRC.read_text(encoding="utf-8", errors="replace").splitlines():
            if line.startswith("/alternatename:") and "=" in line:
                lhs, rhs = line[len("/alternatename:"):].split("=", 1)
                overrides[lhs] = rhs
    overrides["?FormatTextBuffer@f4m_140d3ec60@@YAHPEAD_KPEBDZZ"] = "sprintf_s"

    seen = {"??1BSPathingSolution@@QEAA@XZ"}
    kept: list[str] = []
    ov_used = 0
    for line in ALIAS_SRC.read_text(encoding="utf-8", errors="replace").splitlines():
        if line.startswith("/alternatename:") and "=" in line:
            lhs = line[len("/alternatename:"):].split("=", 1)[0]
            if lhs in seen:
                continue
            seen.add(lhs)
            if lhs in overrides:
                line = f"/alternatename:{lhs}={overrides[lhs]}"
                ov_used += 1
        kept.append(line)
    for lhs, rhs in overrides.items():
        if lhs not in seen:
            seen.add(lhs)
            kept.append(f"/alternatename:{lhs}={rhs}")
            ov_used += 1
    data_added = 0
    if DATA_ALIAS_SRC.is_file():
        for line in DATA_ALIAS_SRC.read_text(encoding="utf-8", errors="replace").splitlines():
            if line.startswith("/alternatename:") and "=" in line:
                lhs = line[len("/alternatename:"):].split("=", 1)[0]
                if lhs not in seen:
                    seen.add(lhs)
                    kept.append(line)
                    data_added += 1
    for extra in (
        "/alternatename:?FormatTextBuffer@f4m_140d3ec60@@YAHPEAD_KPEBDZZ=sprintf_s",
    ):
        lhs = extra[len("/alternatename:"):].split("=", 1)[0]
        if lhs not in seen:
            seen.add(lhs)
            kept.append(extra)
    ALIAS_TMP.write_text("\n".join(kept) + "\n", encoding="utf-8")
    return len(kept), ov_used + data_added


def parse_pe_summary(pe_path: pathlib.Path) -> tuple[dict, list[dict], collections.Counter[int]]:
    data = pe_path.read_bytes()
    e_lfanew = struct.unpack_from("<I", data, 0x3C)[0]
    sig = data[e_lfanew : e_lfanew + 4]
    if sig != b"PE\x00\x00":
        raise RuntimeError(f"bad PE signature: {sig!r}")
    coff_off = e_lfanew + 4
    machine, nsec, _ts, _sym, _nsym, opt_sz, chars = struct.unpack_from("<HHIIIHH", data, coff_off)
    opt_off = coff_off + 20
    magic = struct.unpack_from("<H", data, opt_off)[0]
    image_base = struct.unpack_from("<Q", data, opt_off + 24)[0]
    size_of_image = struct.unpack_from("<I", data, opt_off + 56)[0]
    entry_rva = struct.unpack_from("<I", data, opt_off + 16)[0]

    # Data directory 5 = base relocation table (offset 112 in PE32+ opt header)
    reloc_rva, reloc_sz = struct.unpack_from("<II", data, opt_off + 112 + 5 * 8)

    sec_off = opt_off + opt_sz
    sections: list[dict] = []
    for i in range(nsec):
        s_name = data[sec_off : sec_off + 8].rstrip(b"\x00").decode("ascii", errors="replace")
        vsize, va, rsize, rptr = struct.unpack_from("<IIII", data, sec_off + 8)
        s_chars = struct.unpack_from("<I", data, sec_off + 36)[0]
        sections.append({"name": s_name, "rva": va, "vsize": vsize, "raw_off": rptr, "raw_sz": rsize, "chars": s_chars})
        sec_off += 40

    reloc_counts: collections.Counter[int] = collections.Counter()
    if reloc_rva and reloc_sz:
        # Map RVA -> file offset
        def rva_to_off(rva: int) -> int | None:
            for s in sections:
                if s["rva"] <= rva < s["rva"] + max(s["vsize"], s["raw_sz"]):
                    return s["raw_off"] + (rva - s["rva"])
            return None

        off = rva_to_off(reloc_rva)
        if off is not None:
            end = off + reloc_sz
            while off + 8 <= end:
                page_rva, blk_sz = struct.unpack_from("<II", data, off)
                if blk_sz < 8:
                    break
                n_ent = (blk_sz - 8) // 2
                for j in range(n_ent):
                    ent = struct.unpack_from("<H", data, off + 8 + j * 2)[0]
                    reloc_counts[ent >> 12] += 1
                off += blk_sz

    hdr = {
        "machine": hex(machine),
        "pe_magic": hex(magic),
        "image_base": hex(image_base),
        "size_of_image": size_of_image,
        "entry_rva": hex(entry_rva),
        "characteristics": hex(chars),
        "file_size": len(data),
    }
    return hdr, sections, reloc_counts


def main() -> int:
    t0 = time.time()
    WORK.mkdir(parents=True, exist_ok=True)

    # 1) Compile all 4 AArch64 COFF shims (Win32, disabled middleware, CRT ABI, DX11/DXGI)
    shim_objs: list[str] = []
    for rel, inc, out_obj in SHIM_SPECS:
        p = subprocess.run(
            [
                "clang", "-target", "aarch64-pc-windows-msvc", "-std=c11", "-O2",
                "-mcpu=cortex-a57", "-ffixed-x18", "-Wall", "-Wextra", "-Werror",
                f"-I{ROOT / 'platform' / inc}",
                "-c", str(ROOT / rel), "-o", str(out_obj),
            ],
            capture_output=True, text=True, errors="replace",
        )
        if p.returncode != 0:
            raise SystemExit(f"SHIM COMPILE FAILED: {rel}\n{p.stderr}")
        shim_objs.append(str(out_obj))

    alias_lines, ov_used = build_aliases()
    obj_paths = [str(CACHE / o) for o in BOOT_OBJS]
    for op in obj_paths:
        if not pathlib.Path(op).is_file():
            raise SystemExit(f"MISSING boot obj: {op}")

    # 2) Pass 1: collect exact unresolved symbols (/demangle:no)
    p1 = subprocess.run(
        [
            "lld-link-18", "/machine:arm64", "/dll", "/noentry", "/nodefaultlib",
            "/force:multiple", "/errorlimit:0", "/demangle:no",
            *obj_paths, *shim_objs, f"@{ALIAS_TMP}", f"/out:{OUT_DLL}",
        ],
        capture_output=True, text=True, errors="replace",
    )
    undef1 = sorted(set(
        line.split("undefined symbol: ", 1)[1].strip()
        for line in (p1.stderr + "\n" + p1.stdout).splitlines()
        if "undefined symbol: " in line
    ))
    print(f"Pass 1: rc={p1.returncode} undef={len(undef1)}", flush=True)

    # 3) Generate AArch64 COFF assembly placeholders:
    #    - `fo4_*` runtime imports -> real tail-call IAT trampolines (branch straight into Switch ELF NRO!)
    #    - canonical `DAT_<va>` symbols -> single 256 B slot per unique PE VA (aliases collapse `?DAT_<va>@f4m_*` -> `DAT_<va>`)
    #    - remaining non-canonical data symbols -> 256 B zeroed .data placeholders (.p2align 4)
    #    - remaining unlinked game symbols -> `brk #0xF04; ret` trap stubs (link-proof ONLY)
    data_syms: list[str] = []
    code_syms: list[str] = []
    fo4_syms: list[str] = []
    canonical_dats: set[str] = set()
    canon_re = re.compile(r"^\??(DAT_[0-9A-Fa-f]{9})(?:@|$)")
    for sym in undef1:
        if sym.startswith("fo4_"):
            fo4_syms.append(sym)
        elif is_data_sym(sym):
            m_dat = canon_re.match(sym)
            if m_dat:
                canonical_dats.add("DAT_" + m_dat.group(1)[4:].lower())
            else:
                data_syms.append(sym)
        else:
            code_syms.append(sym)

    # Collapse mangled `?DAT_<va>@...` -> canonical `DAT_<va>` in boot_aliases.rsp (replace-in-place)
    if canonical_dats:
        alias_lines_txt = ALIAS_TMP.read_text(encoding="utf-8", errors="replace").splitlines()
        dat_override_map: dict[str, str] = {}
        for sym in undef1:
            m_dat = canon_re.match(sym)
            if m_dat and sym.startswith("?"):
                dat_override_map[sym] = "DAT_" + m_dat.group(1)[4:].lower()
        seen_alias: set[str] = set()
        updated_lines: list[str] = []
        for l in alias_lines_txt:
            if l.startswith("/alternatename:") and "=" in l:
                lhs = l[len("/alternatename:"):].split("=", 1)[0]
                if lhs in dat_override_map:
                    seen_alias.add(lhs)
                    updated_lines.append(f"/alternatename:{lhs}={dat_override_map[lhs]}")
                    continue
                seen_alias.add(lhs)
            updated_lines.append(l)
        for lhs, rhs in dat_override_map.items():
            if lhs not in seen_alias:
                updated_lines.append(f"/alternatename:{lhs}={rhs}")
        ALIAS_TMP.write_text("\n".join(updated_lines) + "\n", encoding="utf-8")

    # Ensure every canonical `DAT_<va>` is emitted once in `.data` (real names match `fo4_pe_loader` VAs)
    data_syms = sorted(canonical_dats) + data_syms

    asm: list[str] = [
        "// Auto-generated by tools/build_boot_pe.py — link-proof + real fo4_* IAT trampolines.",
        ".text",
        ".p2align 4",
    ]
    for sym in fo4_syms:
        q = '"' + sym.replace('"', '\\"') + '"'
        qi = '"__fo4_iat_' + sym.replace('"', '\\"') + '"'
        asm.append(".p2align 4")
        asm.append(f".globl {q}")
        asm.append(f"{q}:")
        asm.append("    ldr x16, 1f")
        asm.append("    ldr x16, [x16]")
        asm.append("    br  x16")
        asm.append(".p2align 3")
        asm.append(f"1:  .quad {qi}")
    for sym in code_syms:
        q = '"' + sym.replace('"', '\\"') + '"'
        asm.append(".p2align 4")
        asm.append(f".globl {q}")
        asm.append(f"{q}:")
        asm.append("    brk #0xF04")
        asm.append("    ret")
    asm.append(".data")
    asm.append(".p2align 4")
    for sym in fo4_syms:
        qi = '"__fo4_iat_' + sym.replace('"', '\\"') + '"'
        asm.append(".p2align 3")
        asm.append(f".globl {qi}")
        asm.append(f"{qi}:")
        asm.append("    .quad 0")
    for sym in data_syms:
        q = '"' + sym.replace('"', '\\"') + '"'
        asm.append(".p2align 4")
        asm.append(f".globl {q}")
        asm.append(f"{q}:")
        asm.append("    .space 256")
    STUBS_S.write_text("\n".join(asm) + "\n", encoding="utf-8")
    print(f"Generated stubs: fo4_iat={len(fo4_syms)} code_traps={len(code_syms)} data_placeholders={len(data_syms)}", flush=True)

    # 4) Assemble placeholder object
    pa = subprocess.run(
        [
            "clang", "-target", "aarch64-pc-windows-msvc", "-mcpu=cortex-a57", "-ffixed-x18",
            "-c", str(STUBS_S), "-o", str(STUBS_OBJ),
        ],
        capture_output=True, text=True, errors="replace",
    )
    if pa.returncode != 0:
        raise SystemExit(f"STUBS ASM FAILED:\n{pa.stderr[:1200]}")

    # 5) Pass 2: link 0-undef AArch64 PE32+ image + emit /map for exact IAT slot RVAs
    MAP_PATH = WORK / "fo4_boot_slice.map"
    p2 = subprocess.run(
        [
            "lld-link-18", "/machine:arm64", "/dll", "/noentry", "/nodefaultlib",
            "/force:multiple", "/errorlimit:0", "/demangle:no",
            f"/map:{MAP_PATH}",
            *obj_paths, *shim_objs, str(STUBS_OBJ), f"@{ALIAS_TMP}", f"/out:{OUT_DLL}",
        ],
        capture_output=True, text=True, errors="replace",
    )
    undef2 = [
        line.split("undefined symbol: ", 1)[1].strip()
        for line in (p2.stderr + "\n" + p2.stdout).splitlines()
        if "undefined symbol: " in line
    ]
    print(f"Pass 2: rc={p2.returncode} undef={len(undef2)} size={OUT_DLL.stat().st_size if OUT_DLL.is_file() else 0} B", flush=True)
    if p2.returncode != 0 or undef2:
        print((p2.stderr + "\n" + p2.stdout)[:2000])
        return 2

    hdr, sections, relocs = parse_pe_summary(OUT_DLL)
    img_base_int = int(hdr["image_base"], 16)
    # Parse exact RVAs for all __fo4_iat_* slots, canonical DAT_<va> placeholders, and key entries from /map
    iat_rvas: dict[str, int] = {}
    dat_rvas: dict[str, int] = {}
    entry_rvas: dict[str, int] = {}
    dat_va_re = re.compile(r"^DAT_([0-9A-Fa-f]{9})$")
    if MAP_PATH.is_file():
        for mline in MAP_PATH.read_text(encoding="utf-8", errors="replace").splitlines():
            parts = mline.split()
            if len(parts) >= 3:
                sym = parts[1]
                try:
                    va = int(parts[2], 16)
                except ValueError:
                    continue
                if va < img_base_int:
                    continue
                rva = va - img_base_int
                if sym.startswith("__fo4_iat_fo4_"):
                    iat_rvas[sym[len("__fo4_iat_"):]] = rva
                elif dat_va_re.match(sym):
                    dat_rvas[sym] = rva
                elif sym in ("CoInitialize", "FindWindowA", "GetActiveWindow", "FUN_140d35930") or any(
                    sym.startswith(p) for p in ("?FUN_140d35930@", "?FUN_141b41a60@", "?FUN_140d3ec60@", "?FUN_1401cea50@")
                ):
                    entry_rvas[sym] = rva

    import json as _json
    (WORK / "fo4_boot_iat.json").write_text(
        _json.dumps({"image_base": hdr["image_base"], "iat_count": len(iat_rvas), "entries": entry_rvas, "iat_rvas": dict(sorted(iat_rvas.items()))}, indent=2),
        encoding="utf-8",
    )
    (WORK / "fo4_boot_dat.json").write_text(
        _json.dumps({"image_base": hdr["image_base"], "dat_count": len(dat_rvas), "dat_rvas": dict(sorted(dat_rvas.items()))}, indent=2),
        encoding="utf-8",
    )
    print(f"Exported IAT map: {len(iat_rvas)} slots, {len(entry_rvas)} key entries -> {WORK / 'fo4_boot_iat.json'}", flush=True)
    print(f"Exported DAT map: {len(dat_rvas)} canonical DAT_<va> slots -> {WORK / 'fo4_boot_dat.json'}", flush=True)
    reloc_names = {0: "ABSOLUTE", 3: "HIGHLOW", 10: "DIR64"}
    reloc_str = ", ".join(f"{reloc_names.get(k, f'type_{k}')}={v}" for k, v in sorted(relocs.items()))
    elapsed = round(time.time() - t0, 1)

    BT = chr(96)
    lines = [
        "# Fallout 4 Boot-Chain AArch64 PE32+ Link Prototype (`p032b`)",
        "",
        f"- Built in **`{elapsed} s`** via `tools/build_boot_pe.py`",
        f"- Output: `build/p032/fo4_boot_slice.dll` (`{hdr['file_size']:,}` B, gitignored)",
        f"- `lld-link-18` exit: **`0`**, undefined symbols: **`0`** (down from **`{len(undef1)}`**)",
        f"- Aliases: **`{alias_lines:,}`** (`{ov_used}` overrides from `aliases_overrides.rsp`)",
        f"- Real `fo4_*` runtime IAT trampolines (`adrp/ldr/br x16`): **{len(fo4_syms)}**",
        f"- Placeholders (link-proof ONLY — trap `brk #0xF04` for code, 256 B zeroed `.data` for data): **{len(code_syms)}** code traps + **{len(data_syms)}** data placeholders",
        "",
        "## PE32+ Header",
        "",
        f"- Machine: `{hdr['machine']}` (`0xaa64` = ARM64), PE magic: `{hdr['pe_magic']}` (`0x20b` = PE32+)",
        f"- ImageBase: `{hdr['image_base']}`, SizeOfImage: `{hdr['size_of_image']:,}` B (`0x{hdr['size_of_image']:x}`)",
        f"- Base relocations: **{reloc_str or 'none'}**",
        "",
        "## Sections",
        "",
        "| Name | RVA | Virtual Size | Raw Size | Flags |",
        "|---|---:|---:|---:|---:|",
    ]
    for s in sections:
        lines.append(f"| `{s['name']}` | `0x{s['rva']:x}` | `{s['vsize']:,}` | `{s['raw_sz']:,}` | `0x{s['chars']:08x}` |")

    lines += [
        "",
        "## Switch ELF NRO Execution Path",
        "",
        "Because `clang++ -target aarch64-pc-windows-msvc` emits AArch64 COFF/PE32+ (exact MSVC struct layout), it cannot be linked directly into devkitA64's ELF `.nro`:",
        "1. Map `.text`/`.rdata`/`.data` of `fo4_boot_slice.dll` at `SizeOfImage` (`<= 1 MiB` for boot slice; contiguous aligned buffer).",
        "2. Apply `IMAGE_REL_BASED_DIR64` (`type=10`) base relocations (already supported by `fo4_pe_loader`!). Note: `ABSOLUTE` (`type=0`) are padding entries.",
        "3. Grant RX permissions on `.text` (`svcSetProcessMemoryPermission` or libnx `jitCreate` / `jitTransitionToExecutable`), flushing I-cache (`armDCacheFlush` + `armICacheInvalidate`).",
        "4. Replace each `boot_stubs.s` placeholder iteratively with real runtime objects (`fo4_win32_*`, `fo4_crt_*`, `fo4_rhi`, `fo4_dat_bridge` -> live `Fallout4.exe` data) starting at `WinMain` (`FUN_140d35930`).",
    ]
    DOC_MD.write_text("\n".join(lines) + "\n", encoding="utf-8")

    rep_lines = list(lines) + [
        "",
        f"## Code Trap Stub Sample (first 40 of {len(code_syms)})",
    ] + [f"- {BT}{s}{BT}" for s in code_syms[:40]] + [
        "",
        f"## Data Placeholder Sample (first 40 of {len(data_syms)})",
    ] + [f"- {BT}{s}{BT}" for s in data_syms[:40]]
    REPORT_MD.write_text("\n".join(rep_lines) + "\n", encoding="utf-8")

    print(f"OK: {OUT_DLL} ({hdr['file_size']:,} B, machine={hdr['machine']}, relocs=[{reloc_str}]) -> {REPORT_MD}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
