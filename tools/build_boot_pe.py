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
    ("platform/win32_compat/fo4_scaleform_shims.c", "win32_compat", WORK / "fo4_scaleform_shims.obj"),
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
    # p066: atexit (FUN_142936bcc) for BSResource::InitSDM
    "src_f4global_f4g_142936bcc.cpp.obj",
    # p067: AddDownloadedContentToFileList (FUN_1401189d0) — last trap in FUN_140d3ee20!
    "src_f4staging_f4blk_140110000_8_f4.cpp.obj",
    # p070: BSSystemUtility::Init + FUN_14292ca40 callees
    "src_f4staging_f4blk_142920000_b_o2.cpp.obj",
    "src_f4staging_f4blk_142920000_d_o2.cpp.obj",
    # p075: _onexit (FUN_142936b1c) for atexit under FUN_140d3ee20
    "src_f4staging_f4blk_142930000_6_o2.cpp.obj",
    # p076: remaining depth-4 callees under FUN_140d3ee20 (FUN_140172f50, AutoScrapBuffer)
    "src_f4staging_f4blk_140170000_2_f4.cpp.obj",
    "src_f4staging_f4blk_141b00000_e_o2.cpp.obj",
    # p077: Stage 1 full-depth batch (14 cached objs under FUN_140d3ee20 + BSResource::InitSDM)
    "src_f4staging_f4blk_140100000_b_o2.cpp.obj",
    "src_f4staging_f4blk_140170000_4_o2.cpp.obj",
    "src_f4staging_f4blk_1401d0000_6_o2.cpp.obj",
    "src_f4staging_f4blk_1403a0000_8_o2.cpp.obj",
    "src_f4staging_f4blk_1403b0000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140540000_e_o2.cpp.obj",
    "src_f4staging_f4blk_140550000_0_o2.cpp.obj",
    "src_f4staging_f4blk_1407a0000_7_o2.cpp.obj",
    "src_f4staging_f4blk_1407a0000_f_o2.cpp.obj",
    "src_f4staging_f4blk_1407b0000_8_o2.cpp.obj",
    "src_f4staging_f4blk_1407c0000_b_o2.cpp.obj",
    "src_f4staging_f4blk_141250000_a_o2.cpp.obj",
    "src_f4staging_f4blk_141b10000_c_f4.cpp.obj",
    "src_f4staging_f4blk_141c80000_d_o2.cpp.obj",
    # p077: 5 newly compiled Stage-1 BSResource/FUN_140d3ee20 objs
    "src_f4staging_f4blk_141b00000_e_f4.cpp.obj",
    "src_f4staging_f4blk_141b40000_2_o2.cpp.obj",
    "src_f4staging_f4blk_141b40000_3_o2.cpp.obj",
    "src_f4staging_f4blk_141b50000_9_o2.cpp.obj",
    "src_f4staging_f4blk_141b80000_f_o2.cpp.obj",
    # p077b: 7 more cached Stage-1 objs resolving depth 6-12 traps
    "src_f4staging_f4blk_1401d0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140540000_5_o2.cpp.obj",
    "src_f4staging_f4blk_1407a0000_7_f4.cpp.obj",
    "src_f4staging_f4blk_1407a0000_8_o2.cpp.obj",
    "src_f4staging_f4blk_1407b0000_3_o2.cpp.obj",
    "src_f4staging_f4blk_1407b0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_141b40000_3_f4.cpp.obj",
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
    # p065: 500 more curated real game objs resolving 521-obj boot PE traps (521 -> 1021 real game .obj!)
    "src_f4global_f4g_140cbe2c0.cpp.obj",
    "src_f4global_f4g_140cdd220.cpp.obj",
    "src_f4global_f4g_140cebd20.cpp.obj",
    "src_f4global_f4g_140cef520.cpp.obj",
    "src_f4global_f4g_140cf3980.cpp.obj",
    "src_f4global_f4g_140d60440.cpp.obj",
    "src_f4global_f4g_140da8700.cpp.obj",
    "src_f4global_f4g_140dc7c10.cpp.obj",
    "src_f4global_f4g_140dd33e0.cpp.obj",
    "src_f4global_f4g_140dfed60.cpp.obj",
    "src_f4global_f4g_140e219a0.cpp.obj",
    "src_f4global_f4g_140e228f0.cpp.obj",
    "src_f4global_f4g_140e35510.cpp.obj",
    "src_f4global_f4g_140e3b430.cpp.obj",
    "src_f4global_f4g_140e3c9c0.cpp.obj",
    "src_f4global_f4g_140e503b0.cpp.obj",
    "src_f4global_f4g_140e52110.cpp.obj",
    "src_f4global_f4g_140e703c0.cpp.obj",
    "src_f4global_f4g_140e7f1b0.cpp.obj",
    "src_f4global_f4g_140e7f820.cpp.obj",
    "src_f4global_f4g_140e87890.cpp.obj",
    "src_f4global_f4g_140ec6e40.cpp.obj",
    "src_f4global_f4g_14148a370.cpp.obj",
    "src_f4global_f4g_14148c660.cpp.obj",
    "src_f4global_f4g_141b61dd0.cpp.obj",
    "src_f4global_f4g_141b92840.cpp.obj",
    "src_f4global_f4g_141c963b0.cpp.obj",
    "src_f4global_f4g_141c97610.cpp.obj",
    "src_f4global_f4g_141c99860.cpp.obj",
    "src_f4global_f4g_141c9a100.cpp.obj",
    "src_f4staging_f4blk_140c00000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140c00000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140c10000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140c20000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140c20000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140c20000_e_o2.cpp.obj",
    "src_f4staging_f4blk_140c30000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140c40000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140c40000_c_o2.cpp.obj",
    "src_f4staging_f4blk_140c50000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140c50000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140c50000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140c60000_6_f4.cpp.obj",
    "src_f4staging_f4blk_140c60000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140c60000_e_o2.cpp.obj",
    "src_f4staging_f4blk_140c60000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140c70000_0_o2.cpp.obj",
    "src_f4staging_f4blk_140c70000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140c70000_3_f2.cpp.obj",
    "src_f4staging_f4blk_140c70000_d_o2.cpp.obj",
    "src_f4staging_f4blk_140c80000_9_o2_mhkmaskalign-hkmasktocmpfdat142d33890.cpp.obj",
    "src_f4staging_f4blk_140c80000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140c90000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140c90000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140ca0000_6_f2.cpp.obj",
    "src_f4staging_f4blk_140ca0000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140cb0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140cb0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140cb0000_6_o2.cpp.obj",
    "src_f4staging_f4blk_140cb0000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140cb0000_b_o2.cpp.obj",
    "src_f4staging_f4blk_140cb0000_d_o2.cpp.obj",
    "src_f4staging_f4blk_140cc0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140cc0000_a_o2.cpp.obj",
    "src_f4staging_f4blk_140cd0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140cd0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140cd0000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140cd0000_b_f4.cpp.obj",
    "src_f4staging_f4blk_140cd0000_c_o2.cpp.obj",
    "src_f4staging_f4blk_140cd0000_d_o2.cpp.obj",
    "src_f4staging_f4blk_140cd0000_e_f4.cpp.obj",
    "src_f4staging_f4blk_140ce0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140ce0000_a_o2.cpp.obj",
    "src_f4staging_f4blk_140ce0000_d_f4.cpp.obj",
    "src_f4staging_f4blk_140ce0000_e_f4_mbsfixedstring.cpp.obj",
    "src_f4staging_f4blk_140ce0000_e_o2.cpp.obj",
    "src_f4staging_f4blk_140cf0000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140cf0000_2_f4.cpp.obj",
    "src_f4staging_f4blk_140cf0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140cf0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140cf0000_9_f4_mbsscraparray-bstarray.cpp.obj",
    "src_f4staging_f4blk_140cf0000_a_o2.cpp.obj",
    "src_f4staging_f4blk_140cf0000_c_f4.cpp.obj",
    "src_f4staging_f4blk_140d00000_2_f4.cpp.obj",
    "src_f4staging_f4blk_140d00000_3_f4.cpp.obj",
    "src_f4staging_f4blk_140d00000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140d00000_6_f4.cpp.obj",
    "src_f4staging_f4blk_140d00000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140d00000_a_o2.cpp.obj",
    "src_f4staging_f4blk_140d10000_d_f2.cpp.obj",
    "src_f4staging_f4blk_140d30000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140d30000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140d30000_a_o2.cpp.obj",
    "src_f4staging_f4blk_140d30000_b_o2.cpp.obj",
    "src_f4staging_f4blk_140d40000_1_f4.cpp.obj",
    "src_f4staging_f4blk_140d40000_1_f5.cpp.obj",
    "src_f4staging_f4blk_140d50000_9_f2.cpp.obj",
    "src_f4staging_f4blk_140d50000_c_f4.cpp.obj",
    "src_f4staging_f4blk_140d50000_e_f4.cpp.obj",
    "src_f4staging_f4blk_140d50000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140d60000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140d70000_2_f4.cpp.obj",
    "src_f4staging_f4blk_140d70000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140d70000_7_f4_mnipoint3.cpp.obj",
    "src_f4staging_f4blk_140d70000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140d70000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140d80000_6_f2_mhkmasktocmpfdat142d3f0a0.cpp.obj",
    "src_f4staging_f4blk_140d80000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140d80000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140d90000_6_o2.cpp.obj",
    "src_f4staging_f4blk_140d90000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140d90000_a_f5_mnipoint3ops.cpp.obj",
    "src_f4staging_f4blk_140d90000_e_o2_mnipoint3.cpp.obj",
    "src_f4staging_f4blk_140da0000_4_f2.cpp.obj",
    "src_f4staging_f4blk_140da0000_a_o2.cpp.obj",
    "src_f4staging_f4blk_140da0000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140db0000_6_o2.cpp.obj",
    "src_f4staging_f4blk_140db0000_7_f4.cpp.obj",
    "src_f4staging_f4blk_140dc0000_3_f2.cpp.obj",
    "src_f4staging_f4blk_140dc0000_7_f4_mnipoint3copy.cpp.obj",
    "src_f4staging_f4blk_140dc0000_8_f4.cpp.obj",
    "src_f4staging_f4blk_140dc0000_9_f5_mnipoint3a-nipoint4.cpp.obj",
    "src_f4staging_f4blk_140dc0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140dc0000_c_f2_mnipoint3copy-nipoint3ops.cpp.obj",
    "src_f4staging_f4blk_140dc0000_c_f4.cpp.obj",
    "src_f4staging_f4blk_140dc0000_c_o2.cpp.obj",
    "src_f4staging_f4blk_140dc0000_d_o2.cpp.obj",
    "src_f4staging_f4blk_140dd0000_0_f4.cpp.obj",
    "src_f4staging_f4blk_140dd0000_3_f4.cpp.obj",
    "src_f4staging_f4blk_140dd0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140dd0000_5_f4.cpp.obj",
    "src_f4staging_f4blk_140dd0000_6_o2.cpp.obj",
    "src_f4staging_f4blk_140dd0000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140dd0000_9_f4.cpp.obj",
    "src_f4staging_f4blk_140dd0000_c_f4.cpp.obj",
    "src_f4staging_f4blk_140dd0000_d_o2.cpp.obj",
    "src_f4staging_f4blk_140dd0000_e_f4.cpp.obj",
    "src_f4staging_f4blk_140de0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140de0000_6_f2.cpp.obj",
    "src_f4staging_f4blk_140de0000_b_o2.cpp.obj",
    "src_f4staging_f4blk_140de0000_e_o2.cpp.obj",
    "src_f4staging_f4blk_140df0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140df0000_7_f2.cpp.obj",
    "src_f4staging_f4blk_140df0000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140df0000_9_f2.cpp.obj",
    "src_f4staging_f4blk_140df0000_a_f2.cpp.obj",
    "src_f4staging_f4blk_140df0000_d_o2.cpp.obj",
    "src_f4staging_f4blk_140df0000_f_f4.cpp.obj",
    "src_f4staging_f4blk_140e00000_4_f2.cpp.obj",
    "src_f4staging_f4blk_140e00000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140e00000_b_o2.cpp.obj",
    "src_f4staging_f4blk_140e00000_e_f4_mbsfixedstring.cpp.obj",
    "src_f4staging_f4blk_140e10000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140e10000_8_f4.cpp.obj",
    "src_f4staging_f4blk_140e10000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140e10000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140e10000_c_f4.cpp.obj",
    "src_f4staging_f4blk_140e10000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140e20000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140e20000_5_f4.cpp.obj",
    "src_f4staging_f4blk_140e20000_6_f4.cpp.obj",
    "src_f4staging_f4blk_140e20000_6_o2.cpp.obj",
    "src_f4staging_f4blk_140e20000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140e20000_b_f4.cpp.obj",
    "src_f4staging_f4blk_140e20000_b_o2.cpp.obj",
    "src_f4staging_f4blk_140e20000_c_o2.cpp.obj",
    "src_f4staging_f4blk_140e20000_d_o2.cpp.obj",
    "src_f4staging_f4blk_140e20000_e_f4.cpp.obj",
    "src_f4staging_f4blk_140e20000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140e30000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140e30000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140e30000_5_f4.cpp.obj",
    "src_f4staging_f4blk_140e30000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140e30000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140e40000_5_f4.cpp.obj",
    "src_f4staging_f4blk_140e40000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140e40000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140e40000_b_o2.cpp.obj",
    "src_f4staging_f4blk_140e60000_1_f4.cpp.obj",
    "src_f4staging_f4blk_140e60000_2_f4_mnipoint3copy.cpp.obj",
    "src_f4staging_f4blk_140e60000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140e60000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140e60000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140e60000_a_o2.cpp.obj",
    "src_f4staging_f4blk_140e60000_e_f4_mbsintrusiverefcounted-nipoint3copy-nipoint3ops-nipoint3.cpp.obj",
    "src_f4staging_f4blk_140e60000_e_o2.cpp.obj",
    "src_f4staging_f4blk_140e60000_f_f4.cpp.obj",
    "src_f4staging_f4blk_140e70000_0_f4.cpp.obj",
    "src_f4staging_f4blk_140e70000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140e70000_2_f2.cpp.obj",
    "src_f4staging_f4blk_140e70000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140e70000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140e70000_e_f4_mnipoint3copy.cpp.obj",
    "src_f4staging_f4blk_140e70000_e_o2.cpp.obj",
    "src_f4staging_f4blk_140e80000_6_f4.cpp.obj",
    "src_f4staging_f4blk_140e80000_6_f4_mhkmaskalign-hkdisablemathconstructors-hkmasktocmpfdat142d42600-nipoint3copy-nipoint3math-nipoint3ops-nipoint3.cpp.obj",
    "src_f4staging_f4blk_140e80000_7_f4.cpp.obj",
    "src_f4staging_f4blk_140e80000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140e80000_9_f4.cpp.obj",
    "src_f4staging_f4blk_140e80000_a_f4.cpp.obj",
    "src_f4staging_f4blk_140e80000_a_o2.cpp.obj",
    "src_f4staging_f4blk_140e80000_b_o2.cpp.obj",
    "src_f4staging_f4blk_140e90000_2_f4.cpp.obj",
    "src_f4staging_f4blk_140e90000_3_f4.cpp.obj",
    "src_f4staging_f4blk_140e90000_4_f4.cpp.obj",
    "src_f4staging_f4blk_140e90000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140ea0000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140eb0000_3_f4.cpp.obj",
    "src_f4staging_f4blk_140ec0000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140ec0000_d_f4.cpp.obj",
    "src_f4staging_f4blk_140ec0000_e_o2_mnipoint3copy-nipoint3ops-nipoint3.cpp.obj",
    "src_f4staging_f4blk_140ec0000_f_f4.cpp.obj",
    "src_f4staging_f4blk_140ed0000_0_f4.cpp.obj",
    "src_f4staging_f4blk_140ed0000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140ed0000_4_f4.cpp.obj",
    "src_f4staging_f4blk_140ed0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140ed0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140ed0000_e_o2.cpp.obj",
    "src_f4staging_f4blk_140ef0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140ef0000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140ef0000_b_o2.cpp.obj",
    "src_f4staging_f4blk_141b00000_c_o2.cpp.obj",
    "src_f4staging_f4blk_141b20000_0_f4.cpp.obj",
    "src_f4staging_f4blk_141b20000_d_o2.cpp.obj",
    "src_f4staging_f4blk_141b20000_e_o2.cpp.obj",
    "src_f4staging_f4blk_141b50000_0_f4.cpp.obj",
    "src_f4staging_f4blk_141b50000_5_f4.cpp.obj",
    "src_f4staging_f4blk_141b60000_d_f4.cpp.obj",
    "src_f4staging_f4blk_141b80000_4_f4.cpp.obj",
    "src_f4staging_f4blk_141b90000_0_f2.cpp.obj",
    "src_f4staging_f4blk_141b90000_3_f4.cpp.obj",
    "src_f4staging_f4blk_141b90000_3_o2.cpp.obj",
    "src_f4staging_f4blk_141b90000_e_o2.cpp.obj",
    "src_f4staging_f4blk_141b90000_f_o2.cpp.obj",
    "src_f4staging_f4blk_141ba0000_1_o2.cpp.obj",
    "src_f4staging_f4blk_141ba0000_b_f2.cpp.obj",
    "src_f4staging_f4blk_141bb0000_0_f4.cpp.obj",
    "src_f4staging_f4blk_141bb0000_0_o2.cpp.obj",
    "src_f4staging_f4blk_141bb0000_1_f2.cpp.obj",
    "src_f4staging_f4blk_141bb0000_1_o2.cpp.obj",
    "src_f4staging_f4blk_141bb0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_141bb0000_8_f4.cpp.obj",
    "src_f4staging_f4blk_141bb0000_f_f4.cpp.obj",
    "src_f4staging_f4blk_141bc0000_4_f2.cpp.obj",
    "src_f4staging_f4blk_141bc0000_6_f2.cpp.obj",
    "src_f4staging_f4blk_141c00000_f_o2.cpp.obj",
    "src_f4staging_f4blk_141c80000_3_o2.cpp.obj",
    "src_f4staging_f4blk_141c80000_4_o2.cpp.obj",
    "src_f4staging_f4blk_141c80000_5_o2.cpp.obj",
    "src_f4staging_f4blk_141c80000_9_f4.cpp.obj",
    "src_f4staging_f4blk_141c80000_9_o2.cpp.obj",
    "src_f4staging_f4blk_141c80000_a_f4.cpp.obj",
    "src_f4staging_f4blk_141c80000_b_o2.cpp.obj",
    "src_f4staging_f4blk_141c80000_c_o2.cpp.obj",
    "src_f4staging_f4blk_141c90000_0_o2.cpp.obj",
    "src_f4staging_f4blk_141c90000_4_o2.cpp.obj",
    "src_f4staging_f4blk_141c90000_b_f4.cpp.obj",
    "src_f4staging_f4blk_141c90000_c_f4.cpp.obj",
    "src_f4staging_f4blk_141c90000_d_o2.cpp.obj",
    "src_f4staging_f4blk_141c90000_e_o2.cpp.obj",
    "src_f4staging_f4blk_141c90000_f_o2.cpp.obj",
    "src_f4staging_f4blk_141ca0000_0_o2.cpp.obj",
    "src_f4staging_f4blk_141ca0000_1_o2.cpp.obj",
    "src_f4staging_f4blk_141ca0000_2_f4.cpp.obj",
    "src_f4staging_f4blk_141ca0000_a_f4.cpp.obj",
    "src_f4staging_f4blk_141cb0000_0_f4.cpp.obj",
    "src_f4staging_f4blk_141cb0000_1_o2.cpp.obj",
    "src_f4staging_f4blk_141cb0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_141cb0000_3_f4.cpp.obj",
    "src_f4staging_f4blk_141cb0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_141cb0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_141cb0000_7_f4.cpp.obj",
    "src_f4staging_f4blk_141cb0000_7_o2.cpp.obj",
    "src_f4staging_f4blk_141cb0000_8_o2.cpp.obj",
    "src_f4staging_f4blk_141cb0000_9_f4.cpp.obj",
    "src_f4staging_f4blk_141cb0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_141cb0000_a_o2.cpp.obj",
    "src_f4staging_f4blk_141cb0000_d_f4.cpp.obj",
    "src_f4staging_f4blk_141cb0000_d_o2.cpp.obj",
    "src_f4staging_f4blk_141cb0000_e_o2.cpp.obj",
    "src_f4staging_f4blk_141cc0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_141cc0000_b_o2.cpp.obj",
    "src_f4staging_f4blk_141cc0000_e_o2.cpp.obj",
    "src_f4staging_f4blk_141cc0000_f_o2.cpp.obj",
    "src_f4staging_f4blk_141cd0000_0_o2.cpp.obj",
    "src_f4staging_f4blk_141cd0000_1_o2.cpp.obj",
    "src_f4staging_f4blk_141cd0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_141cd0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_141cd0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_141cd0000_7_o2.cpp.obj",
    "src_f4staging_f4blk_141cd0000_d_f4.cpp.obj",
    "src_f4staging_f4blk_141cd0000_d_o2.cpp.obj",
    "src_f4staging_f4blk_141cd0000_e_f2_mnipoint3math-nipoint3ops-nipoint3.cpp.obj",
    "src_f4staging_f4blk_141cd0000_e_f4.cpp.obj",
    "src_f4staging_f4blk_141ce0000_6_f4.cpp.obj",
    "src_f4staging_f4blk_141ce0000_7_f4_mbstarray.cpp.obj",
    "src_f4staging_f4blk_141ce0000_8_f4_mbstarrayheap-bstarray.cpp.obj",
    "src_f4staging_f4blk_141ce0000_8_o2.cpp.obj",
    "src_f4staging_f4blk_141cf0000_0_o2.cpp.obj",
    "src_f4staging_f4blk_141cf0000_2_f4.cpp.obj",
    "src_f4staging_f4blk_141cf0000_5_f4.cpp.obj",
    "src_f4staging_f4blk_141cf0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_141cf0000_6_f4.cpp.obj",
    "src_f4staging_f4blk_141d30000_3_o2.cpp.obj",
    "src_f4staging_f4blk_141d60000_a_o2.cpp.obj",
    "src_f4staging_f4blk_141d60000_b_o2.cpp.obj",
    "src_f4staging_f4blk_141d60000_c_f4.cpp.obj",
    "src_f4staging_f4blk_141d60000_d_f4_mhkdisablemathconstructors.cpp.obj",
    "src_f4staging_f4blk_141d60000_d_o2.cpp.obj",
    "src_f4staging_f4blk_141d60000_e_o2.cpp.obj",
    "src_f4staging_f4blk_141d60000_f_o2.cpp.obj",
    "src_f4staging_f4blk_141d70000_3_o2.cpp.obj",
    "src_f4staging_f4blk_141d70000_5_o2.cpp.obj",
    "src_f4staging_f4blk_141d70000_6_o2.cpp.obj",
    "src_f4staging_f4blk_141d70000_7_o2.cpp.obj",
    "src_f4staging_f4blk_141d70000_c_o2.cpp.obj",
    "src_f4staging_f4blk_141d70000_e_f4.cpp.obj",
    "src_f4staging_f4blk_141d80000_3_o2.cpp.obj",
    "src_f4staging_f4blk_141d80000_3_o2_mhkdisablemathconstructors.cpp.obj",
    "src_f4staging_f4blk_141d80000_4_o2.cpp.obj",
    "src_f4staging_f4blk_141d80000_c_o2.cpp.obj",
    "src_f4staging_f4blk_141d90000_7_o2.cpp.obj",
    "src_f4staging_f4blk_141da0000_7_o2.cpp.obj",
    "src_f4staging_f4blk_141db0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_141dc0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_141dc0000_a_o2.cpp.obj",
    "src_f4staging_f4blk_141dc0000_f_o2.cpp.obj",
    "src_f4staging_f4blk_141dd0000_7_f4.cpp.obj",
    "src_f4staging_f4blk_141dd0000_8_o2.cpp.obj",
    "src_f4global_f4g_1400f4700.cpp.obj",
    "src_f4global_f4g_1401414d0.cpp.obj",
    "src_f4global_f4g_14018faf0.cpp.obj",
    "src_f4global_f4g_1401a0d00.cpp.obj",
    "src_f4global_f4g_1401c8490.cpp.obj",
    "src_f4global_f4g_14021ed80.cpp.obj",
    "src_f4global_f4g_140262680.cpp.obj",
    "src_f4global_f4g_1402627d0.cpp.obj",
    "src_f4global_f4g_14037a0d0.cpp.obj",
    "src_f4global_f4g_14055d170.cpp.obj",
    "src_f4global_f4g_1405ab070.cpp.obj",
    "src_f4staging_f4blk_140000000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140000000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140000000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140000000_6_f4.cpp.obj",
    "src_f4staging_f4blk_140000000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140000000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140000000_a_o2.cpp.obj",
    "src_f4staging_f4blk_140000000_c_o2.cpp.obj",
    "src_f4staging_f4blk_140000000_d_f4.cpp.obj",
    "src_f4staging_f4blk_140000000_e_f4.cpp.obj",
    "src_f4staging_f4blk_140000000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140010000_0_o2.cpp.obj",
    "src_f4staging_f4blk_140010000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140010000_2_f5_mbsfixedstring-bsscraparray-bstarray-nipoint3a-nipoint3copy-nipoint3ops-nipoint3.cpp.obj",
    "src_f4staging_f4blk_140010000_c_o2.cpp.obj",
    "src_f4staging_f4blk_140010000_d_o2.cpp.obj",
    "src_f4staging_f4blk_140010000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140020000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140020000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140020000_3_f4.cpp.obj",
    "src_f4staging_f4blk_140020000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140020000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140020000_6_f2.cpp.obj",
    "src_f4staging_f4blk_140020000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140020000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140030000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140030000_6_o2.cpp.obj",
    "src_f4staging_f4blk_140030000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140030000_b_o2.cpp.obj",
    "src_f4staging_f4blk_140040000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140040000_3_f4.cpp.obj",
    "src_f4staging_f4blk_140040000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140040000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140040000_6_o2.cpp.obj",
    "src_f4staging_f4blk_140040000_c_o2.cpp.obj",
    "src_f4staging_f4blk_140050000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140060000_c_f2.cpp.obj",
    "src_f4staging_f4blk_140060000_c_o2.cpp.obj",
    "src_f4staging_f4blk_140060000_d_o2.cpp.obj",
    "src_f4staging_f4blk_140060000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140070000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140070000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140070000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140070000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140070000_b_o2.cpp.obj",
    "src_f4staging_f4blk_140070000_e_f2.cpp.obj",
    "src_f4staging_f4blk_140070000_e_o2.cpp.obj",
    "src_f4staging_f4blk_140080000_0_o2.cpp.obj",
    "src_f4staging_f4blk_140080000_6_f4.cpp.obj",
    "src_f4staging_f4blk_140080000_8_f4.cpp.obj",
    "src_f4staging_f4blk_140080000_a_o2.cpp.obj",
    "src_f4staging_f4blk_140080000_b_o2.cpp.obj",
    "src_f4staging_f4blk_140080000_e_o2.cpp.obj",
    "src_f4staging_f4blk_140080000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140090000_6_f4.cpp.obj",
    "src_f4staging_f4blk_140090000_6_o2.cpp.obj",
    "src_f4staging_f4blk_140090000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140090000_8_f4.cpp.obj",
    "src_f4staging_f4blk_140090000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140090000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140090000_b_o2.cpp.obj",
    "src_f4staging_f4blk_1400a0000_a_o2.cpp.obj",
    "src_f4staging_f4blk_1400a0000_b_o2.cpp.obj",
    "src_f4staging_f4blk_1400a0000_c_o2.cpp.obj",
    "src_f4staging_f4blk_1400b0000_3_o2.cpp.obj",
    "src_f4staging_f4blk_1400b0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_1400b0000_d_f4.cpp.obj",
    "src_f4staging_f4blk_1400b0000_d_o2.cpp.obj",
    "src_f4staging_f4blk_1400c0000_1_f2.cpp.obj",
    "src_f4staging_f4blk_1400c0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_1400c0000_6_o2.cpp.obj",
    "src_f4staging_f4blk_1400e0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_1400e0000_5_f4.cpp.obj",
    "src_f4staging_f4blk_1400e0000_7_o2.cpp.obj",
    "src_f4staging_f4blk_1400e0000_8_o2.cpp.obj",
    "src_f4staging_f4blk_1400e0000_a_o2.cpp.obj",
    "src_f4staging_f4blk_1400e0000_d_f4.cpp.obj",
    "src_f4staging_f4blk_1400e0000_d_o2.cpp.obj",
    "src_f4staging_f4blk_1400e0000_e_f4.cpp.obj",
    "src_f4staging_f4blk_1400e0000_e_o2.cpp.obj",
    "src_f4staging_f4blk_1400e0000_f_f4.cpp.obj",
    "src_f4staging_f4blk_1400e0000_f_o2.cpp.obj",
    "src_f4staging_f4blk_1400f0000_0_o2.cpp.obj",
    "src_f4staging_f4blk_1400f0000_1_o2.cpp.obj",
    "src_f4staging_f4blk_1400f0000_2_f4.cpp.obj",
    "src_f4staging_f4blk_1400f0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_1400f0000_5_f4.cpp.obj",
    "src_f4staging_f4blk_1400f0000_6_o2.cpp.obj",
    "src_f4staging_f4blk_1400f0000_b_f4.cpp.obj",
    "src_f4staging_f4blk_1400f0000_b_o2.cpp.obj",
    "src_f4staging_f4blk_1400f0000_c_o2.cpp.obj",
    "src_f4staging_f4blk_1400f0000_d_f4.cpp.obj",
    "src_f4staging_f4blk_1400f0000_d_o2.cpp.obj",
    "src_f4staging_f4blk_1400f0000_e_o2.cpp.obj",
    "src_f4staging_f4blk_140100000_0_o2.cpp.obj",
    "src_f4staging_f4blk_140100000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140100000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140100000_a_f4.cpp.obj",
    "src_f4staging_f4blk_140100000_a_o2.cpp.obj",
    "src_f4staging_f4blk_140100000_c_o2.cpp.obj",
    "src_f4staging_f4blk_140100000_e_f4.cpp.obj",
    "src_f4staging_f4blk_140110000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140110000_6_f4_mbstarray.cpp.obj",
    "src_f4staging_f4blk_140110000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140110000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140110000_b_o2.cpp.obj",
    "src_f4staging_f4blk_140110000_d_f4.cpp.obj",
    "src_f4staging_f4blk_140120000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140120000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140120000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140120000_b_o2.cpp.obj",
    "src_f4staging_f4blk_140120000_d_o2.cpp.obj",
    "src_f4staging_f4blk_140120000_d_f4.cpp.obj",  # p072: TESFile ctor
    "src_f4staging_f4blk_140120000_e_f4.cpp.obj",  # p072: TESFile::CloseTES
    "src_f4staging_f4blk_140130000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140130000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140130000_e_o2.cpp.obj",
    "src_f4staging_f4blk_140130000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140140000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140140000_6_o2.cpp.obj",
    "src_f4staging_f4blk_140140000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140140000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140140000_9_f4.cpp.obj",
    "src_f4staging_f4blk_140140000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140140000_a_o2.cpp.obj",
    "src_f4staging_f4blk_140150000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140150000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140150000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140150000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140150000_b_f4.cpp.obj",
    "src_f4staging_f4blk_140160000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140160000_3_f4.cpp.obj",
    "src_f4staging_f4blk_140160000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140160000_a_f4.cpp.obj",
    "src_f4staging_f4blk_140160000_a_o2.cpp.obj",
    "src_f4staging_f4blk_140170000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140170000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140170000_8_f4.cpp.obj",
    "src_f4staging_f4blk_140170000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140180000_0_o2.cpp.obj",
    "src_f4staging_f4blk_140180000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140180000_b_f4.cpp.obj",
    "src_f4staging_f4blk_140180000_b_o2.cpp.obj",
    "src_f4staging_f4blk_140180000_c_f4.cpp.obj",
    "src_f4staging_f4blk_140180000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140190000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140190000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140190000_b_o2.cpp.obj",
    "src_f4staging_f4blk_1401a0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_1401a0000_3_o2.cpp.obj",
    "src_f4staging_f4blk_1401a0000_5_f4.cpp.obj",
    "src_f4staging_f4blk_1401a0000_6_o2.cpp.obj",
    "src_f4staging_f4blk_1401a0000_b_o2.cpp.obj",
    "src_f4staging_f4blk_1401a0000_c_f2.cpp.obj",
    "src_f4staging_f4blk_1401a0000_c_o2.cpp.obj",
    "src_f4staging_f4blk_1401b0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_1401b0000_3_o2.cpp.obj",
    "src_f4staging_f4blk_1401b0000_6_o2.cpp.obj",
    "src_f4staging_f4blk_1401b0000_d_o2.cpp.obj",
    "src_f4staging_f4blk_1401c0000_0_f4.cpp.obj",
    "src_f4staging_f4blk_1401c0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_1401c0000_6_f4_mbsuntypedpointerhandle.cpp.obj",
    # p086 (Stages 6-9 batch): 29 real cached .obj files (SpecifyMemoryLayout + GameInit + MainLoop)
    "src_f4global_f4g_1409fd0c0.cpp.obj",
    "src_f4global_f4g_140d0c160.cpp.obj",
    "src_f4global_f4g_142860640.cpp.obj",
    "src_f4staging_f4blk_1401d0000_6_f4.cpp.obj",
    "src_f4staging_f4blk_1401e0000_8_f4.cpp.obj",
    "src_f4staging_f4blk_140260000_7_f4.cpp.obj",
    "src_f4staging_f4blk_140570000_0_o2.cpp.obj",
    "src_f4staging_f4blk_140610000_a_f4.cpp.obj",
    "src_f4staging_f4blk_140630000_0_o2.cpp.obj",
    "src_f4staging_f4blk_140630000_3_f4.cpp.obj",
    "src_f4staging_f4blk_140630000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140630000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140660000_c_o2.cpp.obj",
    "src_f4staging_f4blk_140670000_8_f4.cpp.obj",
    "src_f4staging_f4blk_1406b0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_1407c0000_b_f4.cpp.obj",
    "src_f4staging_f4blk_140820000_f_o2.cpp.obj",
    "src_f4staging_f4blk_1409c0000_2_f4.cpp.obj",
    "src_f4staging_f4blk_140b00000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140bc0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140f00000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140f80000_c_o2.cpp.obj",
    "src_f4staging_f4blk_140fc0000_8_f4.cpp.obj",
    "src_f4staging_f4blk_140fd0000_f_o2.cpp.obj",
    "src_f4staging_f4blk_141250000_b_f4_mbsscraparray-bstarrayheap-bstarray.cpp.obj",
    "src_f4staging_f4blk_1414a0000_6_o2.cpp.obj",
    "src_f4staging_f4blk_142570000_1_o2.cpp.obj",
    "src_f4staging_f4blk_142860000_e_o2.cpp.obj",
    "src_f4staging_f4blk_142890000_c_f4.cpp.obj",
    # p088 (Stage 10): BSGraphics::Renderer::Init + Main::PerformGameReset
    "src_f4global_f4g_141d09da0.cpp.obj",
    "src_f4staging_f4blk_140d30000_b_f4.cpp.obj",
    # p089 (Stage 10): BSGraphics::Renderer::Begin + DrawTriShape + FUN_141d0b390/b3b0
    "src_f4staging_f4blk_141d00000_b_o2.cpp.obj",
    # p107: real CreateSwapChainRenderTarget (swapchain/backbuffer/present bridge)
    "src_f4staging_f4blk_141d10000_7_o2.cpp.obj",
    # p092 (Stage 7 finish push): Main ctor + InitializeStaticServices + JobSystem + PlayerStart
    "src_f4staging_f4blk_140d30000_5_f4.cpp.obj",
    "src_f4staging_f4blk_140d30000_c_o2.cpp.obj",
    "src_f4staging_f4blk_141b40000_8_o2.cpp.obj",
    "src_f4staging_f4blk_141b40000_e_o2.cpp.obj",
    "src_f4staging_f4blk_141b50000_0_o2.cpp.obj",
    "src_f4staging_f4blk_1412a0000_1_o2.cpp.obj",
    # p093 (GameInit 121/129 -> 126/129 = 97.7%!)
    "src_f4staging_f4blk_1406a0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140130000_7_o2.cpp.obj",
    "src_f4staging_f4blk_141b60000_2_o2.cpp.obj",
    "src_f4staging_f4blk_142860000_0_o2.cpp.obj",
    "src_f4staging_f4blk_142480000_5_o2.cpp.obj",
    # p094: 12 real cached .obj files for Main_InitGameData (9/25 -> ~22/25 = 88%!)
    "src_f4staging_f4blk_140750000_6_o2.cpp.obj",
    "src_f4staging_f4blk_140760000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140800000_2_f4.cpp.obj",
    "src_f4staging_f4blk_140d30000_f_f4.cpp.obj",
    "src_f4staging_f4blk_140f40000_d_o2.cpp.obj",
    "src_f4staging_f4blk_140f90000_0_f4.cpp.obj",
    "src_f4staging_f4blk_141370000_1_o2.cpp.obj",
    "src_f4staging_f4blk_1424a0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_1424a0000_4_f4.cpp.obj",
    "src_f4staging_f4blk_142530000_0_o2.cpp.obj",
    "src_f4staging_f4blk_142530000_1_o2.cpp.obj",
    "src_f4staging_f4blk_142530000_2_o2.cpp.obj",
    # p095: DynamicNavmesh ctor + Main_RegisterResourceArchives override -> Main_InitGameData 23/25 (92%!)
    "src_f4global_f4g_1424d6990.cpp.obj",
    # p096: CharacterCollisionHandler + MovementAvoidanceManager ctors -> Main_InitGameData 25/25 (100%!)
    "src_f4staging_f4blk_140f20000_4_o2.cpp.obj",
    # p097: MainLoop 5/11 -> 11/11 (timers, message loop, input time, culling process, sun queries)
    "src_f4staging_f4blk_142920000_6_o2.cpp.obj",
    "src_f4staging_f4blk_140d30000_8_f2.cpp.obj",
    "src_f4staging_f4blk_1409e0000_6_o2.cpp.obj",
    "src_f4staging_f4blk_142850000_7_o2.cpp.obj",
    "src_f4staging_f4blk_142820000_e_o2.cpp.obj",
    # p098: Main_InitStartCell 7/21 -> 21/21 (12 new units; f4blk_140d40000_3_f4 refreshed for ForEachFormOfType)
    "src_f4staging_f4blk_1400f0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140110000_2_f4.cpp.obj",
    "src_f4staging_f4blk_140ae0000_1_f4.cpp.obj",
    "src_f4global_f4g_1407fa780.cpp.obj",
    "src_f4staging_f4blk_1400f0000_7_o2.cpp.obj",
    "src_f4staging_f4blk_1400f0000_8_f4.cpp.obj",
    "src_f4staging_f4blk_140110000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140110000_2_o2.cpp.obj",
    "src_f4global_f4g_140492560.cpp.obj",
    "src_f4staging_f4blk_1400f0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_1401d0000_3_f4.cpp.obj",
    "src_f4staging_f4blk_1400f0000_7_f4.cpp.obj",
    # p099: GameInit 126/129 -> 129/129 (3 remaining traps)
    "src_f4staging_f4blk_141ce0000_0_o2.cpp.obj",
    "src_f4staging_f4blk_142860000_e_f4.cpp.obj",
    "src_f4staging_f4blk_141b60000_7_o2.cpp.obj",

    # p101: L2 batch 1 (25 cached objs, 56 overrides)
    "src_f4staging_f4blk_1403b0000_1_f4.cpp.obj",
    "src_f4staging_f4blk_1403b0000_9_f4.cpp.obj",
    "src_f4staging_f4blk_140490000_3_f4.cpp.obj",
    "src_f4staging_f4blk_140490000_6_f4.cpp.obj",
    "src_f4staging_f4blk_1406e0000_1_o2.cpp.obj",
    "src_f4staging_f4blk_1406e0000_8_o2.cpp.obj",
    "src_f4staging_f4blk_1406f0000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140710000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140750000_7_f4.cpp.obj",
    "src_f4staging_f4blk_140830000_2_o2.cpp.obj",
    "src_f4staging_f4blk_1409c0000_1_o2.cpp.obj",
    "src_f4staging_f4blk_1409c0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_1409d0000_d_o2.cpp.obj",
    "src_f4staging_f4blk_1409f0000_d_o2.cpp.obj",
    "src_f4staging_f4blk_140f00000_3_f4.cpp.obj",
    "src_f4staging_f4blk_140f00000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140f50000_f_o2.cpp.obj",
    "src_f4staging_f4blk_141250000_b_o2.cpp.obj",
    "src_f4staging_f4blk_141b30000_e_o2.cpp.obj",
    "src_f4staging_f4blk_142040000_a_o2.cpp.obj",
    "src_f4staging_f4blk_142040000_b_o2.cpp.obj",
    "src_f4staging_f4blk_142040000_c_o2.cpp.obj",
    "src_f4staging_f4blk_1424a0000_5_f4.cpp.obj",
    "src_f4staging_f4blk_142810000_3_o2.cpp.obj",
    "src_f4staging_f4blk_1428c0000_5_o2.cpp.obj",

    # p102: L2 batch 2 (110 cached objs, 107 overrides)
    "src_f4global_f4g_1403754a0.cpp.obj",
    "src_f4global_f4g_1406686f0.cpp.obj",
    "src_f4global_f4g_141d17e10.cpp.obj",
    "src_f4staging_f4blk_140010000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140030000_0_f4.cpp.obj",
    "src_f4staging_f4blk_140060000_e_o2.cpp.obj",
    "src_f4staging_f4blk_1400e0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_1400f0000_6_f4.cpp.obj",
    "src_f4staging_f4blk_1400f0000_a_o2.cpp.obj",
    "src_f4staging_f4blk_1400f0000_d_f4_mbstarray.cpp.obj",
    "src_f4staging_f4blk_140100000_e_o2.cpp.obj",
    "src_f4staging_f4blk_140110000_7_f4_mbsscraparray-bstarray.cpp.obj",
    "src_f4staging_f4blk_140130000_0_o2.cpp.obj",
    "src_f4staging_f4blk_1401d0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_1401e0000_1_o2.cpp.obj",
    "src_f4staging_f4blk_1401e0000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140250000_e_f4.cpp.obj",
    "src_f4staging_f4blk_140260000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140260000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140260000_b_o2_mbstarray.cpp.obj",
    "src_f4staging_f4blk_140370000_a_o2.cpp.obj",
    "src_f4staging_f4blk_1403a0000_6_o2.cpp.obj",
    "src_f4staging_f4blk_1403b0000_3_o2.cpp.obj",
    "src_f4staging_f4blk_1403b0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_1403b0000_6_o2.cpp.obj",
    "src_f4staging_f4blk_1403b0000_d_f4.cpp.obj",
    "src_f4staging_f4blk_1403b0000_e_o2_mbstarrayheap.cpp.obj",
    "src_f4staging_f4blk_1403d0000_e_o2.cpp.obj",
    "src_f4staging_f4blk_1403f0000_d_f4.cpp.obj",
    "src_f4staging_f4blk_1404e0000_1_o2.cpp.obj",
    "src_f4staging_f4blk_1404e0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_1404e0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140560000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140570000_a_o2.cpp.obj",
    "src_f4staging_f4blk_1405a0000_a_f4.cpp.obj",
    "src_f4staging_f4blk_140610000_a_o2.cpp.obj",
    "src_f4staging_f4blk_140640000_d_f2.cpp.obj",
    "src_f4staging_f4blk_140670000_c_o2.cpp.obj",
    "src_f4staging_f4blk_140670000_f_o2.cpp.obj",
    "src_f4staging_f4blk_1406b0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_1406c0000_0_o2.cpp.obj",
    "src_f4staging_f4blk_1406c0000_1_o2.cpp.obj",
    "src_f4staging_f4blk_1406c0000_3_o2.cpp.obj",
    "src_f4staging_f4blk_1406c0000_8_o2.cpp.obj",
    "src_f4staging_f4blk_1406c0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_1406c0000_b_o2.cpp.obj",
    "src_f4staging_f4blk_1406c0000_d_o2.cpp.obj",
    "src_f4staging_f4blk_1406d0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_1406d0000_3_o2.cpp.obj",
    "src_f4staging_f4blk_1406d0000_8_o2.cpp.obj",
    "src_f4staging_f4blk_1406d0000_a_o2.cpp.obj",
    "src_f4staging_f4blk_1406d0000_b_o2.cpp.obj",
    "src_f4staging_f4blk_1406e0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_1406e0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_1406e0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_1406e0000_7_o2.cpp.obj",
    "src_f4staging_f4blk_1406e0000_a_o2.cpp.obj",
    "src_f4staging_f4blk_1406e0000_c_o2.cpp.obj",
    "src_f4staging_f4blk_1406f0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_1406f0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_1406f0000_e_o2.cpp.obj",
    "src_f4staging_f4blk_140700000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140700000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140700000_b_o2.cpp.obj",
    "src_f4staging_f4blk_140700000_f_o2.cpp.obj",
    "src_f4staging_f4blk_1407c0000_2_f4.cpp.obj",
    "src_f4staging_f4blk_1407e0000_0_o2.cpp.obj",
    "src_f4staging_f4blk_140810000_0_f4.cpp.obj",
    "src_f4staging_f4blk_140840000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140c80000_c_o2.cpp.obj",
    "src_f4staging_f4blk_140d30000_c_f4.cpp.obj",
    "src_f4staging_f4blk_140d60000_0_o2.cpp.obj",
    "src_f4staging_f4blk_140eb0000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140f90000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140fd0000_f_o2_mbsuntypedpointerhandle.cpp.obj",
    "src_f4staging_f4blk_140fe0000_0_f4_mnipoint3.cpp.obj",
    "src_f4staging_f4blk_140fe0000_0_o2.cpp.obj",
    "src_f4staging_f4blk_1412a0000_7_f4.cpp.obj",
    "src_f4staging_f4blk_1412b0000_9_f4.cpp.obj",
    "src_f4staging_f4blk_141370000_0_f4_mbstarray.cpp.obj",
    "src_f4staging_f4blk_141600000_e_f4.cpp.obj",
    "src_f4staging_f4blk_1416e0000_e_f4.cpp.obj",
    "src_f4staging_f4blk_141710000_7_o2.cpp.obj",
    "src_f4staging_f4blk_141710000_c_o2.cpp.obj",
    "src_f4staging_f4blk_141ac0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_141ac0000_a_f4.cpp.obj",
    "src_f4staging_f4blk_141b60000_0_f4.cpp.obj",
    "src_f4staging_f4blk_141d10000_1_f2.cpp.obj",
    "src_f4staging_f4blk_141d70000_2_o2.cpp.obj",
    "src_f4staging_f4blk_141db0000_a_o2.cpp.obj",
    "src_f4staging_f4blk_142040000_2_f4_mbstarray.cpp.obj",
    "src_f4staging_f4blk_142480000_3_o2.cpp.obj",
    "src_f4staging_f4blk_142480000_6_f4.cpp.obj",
    "src_f4staging_f4blk_1424c0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_1424d0000_6_f4.cpp.obj",
    "src_f4staging_f4blk_1427a0000_c_o2.cpp.obj",
    "src_f4staging_f4blk_1427a0000_f_f4.cpp.obj",
    "src_f4staging_f4blk_1427d0000_7_o2.cpp.obj",
    "src_f4staging_f4blk_142810000_0_f4.cpp.obj",
    "src_f4staging_f4blk_142810000_0_o2.cpp.obj",
    "src_f4staging_f4blk_142810000_9_o2.cpp.obj",
    "src_f4staging_f4blk_142820000_7_o2.cpp.obj",
    "src_f4staging_f4blk_142820000_c_f4.cpp.obj",
    "src_f4staging_f4blk_142830000_a_o2.cpp.obj",
    "src_f4staging_f4blk_142840000_d_f4_mnipoint3.cpp.obj",
    "src_f4staging_f4blk_142870000_d_o2.cpp.obj",
    "src_f4staging_f4blk_142880000_4_o2.cpp.obj",
    "src_f4staging_f4blk_142890000_c_o2.cpp.obj",
    "src_f4staging_f4blk_1428c0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_1428c0000_6_o2.cpp.obj",

    # p103: compile 8 source units for 10 source_uncompiled L2 traps
    "src_f4global_f4g_141d48a90.cpp.obj",
    "src_f4staging_f4blk_140130000_1_o2.cpp.obj",
    "src_f4staging_f4blk_1407c0000_1_f5_mnipoint3ops-nipoint3.cpp.obj",
    "src_f4staging_f4blk_141b20000_a_f4_mbsfixedstring-bstarray.cpp.obj",
    "src_f4staging_f4blk_141b50000_4_f4.cpp.obj",
    "src_f4staging_f4blk_141b60000_3_o2.cpp.obj",
    "src_f4staging_f4blk_141d00000_a_o2.cpp.obj",
    "src_f4staging_f4blk_141d10000_1_o2.cpp.obj",

    # p104: close no_definition L2 traps via 171 cached objs + 2 compiled units + 231 overrides
    "src_f4global_f4g_1403b3c20.cpp.obj",
    "src_f4global_f4g_1403bfe60.cpp.obj",
    "src_f4global_f4g_1403df920.cpp.obj",
    "src_f4global_f4g_140cbcc90.cpp.obj",
    "src_f4global_f4g_140d414f0.cpp.obj",
    "src_f4global_f4g_14125b780.cpp.obj",
    "src_f4global_f4g_1412b9b70.cpp.obj",
    "src_f4global_f4g_1416f3270.cpp.obj",
    "src_f4global_f4g_141d0ae90.cpp.obj",
    "src_f4global_f4g_142110430.cpp.obj",
    "src_f4global_f4g_142486f30.cpp.obj",
    "src_f4global_f4g_1424a6ba0.cpp.obj",
    "src_f4global_f4g_142571f40.cpp.obj",
    "src_f4global_f4g_14281a8f0.cpp.obj",
    "src_f4staging_f4blk_140060000_6_o2.cpp.obj",
    "src_f4staging_f4blk_1400f0000_f_f4.cpp.obj",
    "src_f4staging_f4blk_140110000_3_f4.cpp.obj",
    "src_f4staging_f4blk_140150000_2_f4.cpp.obj",
    "src_f4staging_f4blk_140170000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140170000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140180000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140180000_c_o2.cpp.obj",
    "src_f4staging_f4blk_1401c0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_1401d0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_1401d0000_3_o2.cpp.obj",
    "src_f4staging_f4blk_1401d0000_8_o2.cpp.obj",
    "src_f4staging_f4blk_1401e0000_1_f4.cpp.obj",
    "src_f4staging_f4blk_1401e0000_4_f4.cpp.obj",
    "src_f4staging_f4blk_1401e0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_1401e0000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140240000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140260000_8_f2.cpp.obj",
    "src_f4staging_f4blk_140280000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140280000_2_o2.cpp.obj",
    "src_f4staging_f4blk_1402a0000_d_o2.cpp.obj",
    "src_f4staging_f4blk_140360000_d_o2.cpp.obj",
    "src_f4staging_f4blk_140370000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140380000_a_o2.cpp.obj",
    "src_f4staging_f4blk_140390000_2_o2.cpp.obj",
    "src_f4staging_f4blk_1403a0000_c_o2.cpp.obj",
    "src_f4staging_f4blk_1403a0000_f_f4.cpp.obj",
    "src_f4staging_f4blk_1403b0000_a_o2.cpp.obj",
    "src_f4staging_f4blk_1403b0000_b_f4.cpp.obj",
    "src_f4staging_f4blk_1403b0000_c_f4.cpp.obj",
    "src_f4staging_f4blk_1403c0000_1_o2.cpp.obj",
    "src_f4staging_f4blk_1403d0000_e_f4.cpp.obj",
    "src_f4staging_f4blk_1403e0000_b_o2.cpp.obj",
    "src_f4staging_f4blk_140430000_6_o2.cpp.obj",
    "src_f4staging_f4blk_140430000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140490000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140490000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140490000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140490000_5_f4_mbstarray.cpp.obj",
    "src_f4staging_f4blk_140490000_7_f4.cpp.obj",
    "src_f4staging_f4blk_140490000_7_o2.cpp.obj",
    "src_f4staging_f4blk_1404e0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140580000_a_o2.cpp.obj",
    "src_f4staging_f4blk_1405d0000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140610000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140630000_7_f4.cpp.obj",
    "src_f4staging_f4blk_140640000_c_o2.cpp.obj",
    "src_f4staging_f4blk_140650000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140670000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140680000_5_f2_mnipoint3math-nipoint3ops.cpp.obj",
    "src_f4staging_f4blk_140680000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140690000_4_f4.cpp.obj",
    "src_f4staging_f4blk_140690000_4_o2.cpp.obj",
    "src_f4staging_f4blk_1406b0000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140730000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140730000_d_o2.cpp.obj",
    "src_f4staging_f4blk_1407c0000_2_f4_mbstarrayheap-bstarray.cpp.obj",
    "src_f4staging_f4blk_1407c0000_d_o2.cpp.obj",
    "src_f4staging_f4blk_1407e0000_d_o2.cpp.obj",
    "src_f4staging_f4blk_1407e0000_e_f4.cpp.obj",
    "src_f4staging_f4blk_1407f0000_c_o2.cpp.obj",
    "src_f4staging_f4blk_140800000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140830000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140830000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140840000_0_o2.cpp.obj",
    "src_f4staging_f4blk_1409b0000_f_o2.cpp.obj",
    "src_f4staging_f4blk_1409c0000_0_f2_mnipoint2-nipoint3copy-nipoint3math-nipoint3ops-nipoint3.cpp.obj",
    "src_f4staging_f4blk_1409c0000_4_f5.cpp.obj",
    "src_f4staging_f4blk_1409e0000_5_f4.cpp.obj",
    "src_f4staging_f4blk_1409f0000_d_f4.cpp.obj",
    "src_f4staging_f4blk_140a00000_1_f4.cpp.obj",
    "src_f4staging_f4blk_140a00000_2_f4.cpp.obj",
    "src_f4staging_f4blk_140a50000_0_f4.cpp.obj",
    "src_f4staging_f4blk_140a50000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140a50000_6_f4.cpp.obj",
    "src_f4staging_f4blk_140ae0000_5_f4.cpp.obj",
    "src_f4staging_f4blk_140b70000_a_f4.cpp.obj",
    "src_f4staging_f4blk_140b80000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140d10000_a_f4.cpp.obj",
    "src_f4staging_f4blk_140d20000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140d30000_9_f4.cpp.obj",
    "src_f4staging_f4blk_140d30000_a_f4.cpp.obj",
    "src_f4staging_f4blk_140d30000_a_f5.cpp.obj",
    "src_f4staging_f4blk_140d50000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140e10000_4_f2.cpp.obj",
    "src_f4staging_f4blk_140ea0000_6_o2.cpp.obj",
    "src_f4staging_f4blk_140f00000_e_o2.cpp.obj",
    "src_f4staging_f4blk_140f30000_0_o2.cpp.obj",
    "src_f4staging_f4blk_140f30000_1_f4.cpp.obj",
    "src_f4staging_f4blk_140f30000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140f30000_2_f4.cpp.obj",
    "src_f4staging_f4blk_140f30000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140f30000_3_f4.cpp.obj",
    "src_f4staging_f4blk_140f30000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140f30000_4_f4.cpp.obj",
    "src_f4staging_f4blk_140f30000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140f30000_5_f4.cpp.obj",
    "src_f4staging_f4blk_140f30000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140f40000_2_o2_mbstarray.cpp.obj",
    "src_f4staging_f4blk_140f40000_3_f4.cpp.obj",
    "src_f4staging_f4blk_140f40000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140f90000_6_f4.cpp.obj",
    "src_f4staging_f4blk_140f90000_a_o2.cpp.obj",
    "src_f4staging_f4blk_140f90000_b_o2.cpp.obj",
    "src_f4staging_f4blk_140fc0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140fd0000_1_f4.cpp.obj",
    "src_f4staging_f4blk_141080000_4_f4.cpp.obj",
    "src_f4staging_f4blk_141080000_4_o2.cpp.obj",
    "src_f4staging_f4blk_141240000_d_o2.cpp.obj",
    "src_f4staging_f4blk_141240000_e_o2.cpp.obj",
    "src_f4staging_f4blk_141250000_e_f4.cpp.obj",
    "src_f4staging_f4blk_141260000_f_o2.cpp.obj",
    "src_f4staging_f4blk_1412a0000_7_o2.cpp.obj",
    "src_f4staging_f4blk_1412a0000_d_o2.cpp.obj",
    "src_f4staging_f4blk_1412b0000_3_f4.cpp.obj",
    "src_f4staging_f4blk_1412b0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_1412b0000_6_f4.cpp.obj",
    "src_f4staging_f4blk_1412b0000_8_f4.cpp.obj",
    "src_f4staging_f4blk_141330000_f_f4.cpp.obj",
    "src_f4staging_f4blk_141370000_2_f2.cpp.obj",
    "src_f4staging_f4blk_141370000_2_o2.cpp.obj",
    "src_f4staging_f4blk_1414a0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_141640000_d_o2.cpp.obj",
    "src_f4staging_f4blk_1416a0000_6_o2.cpp.obj",
    "src_f4staging_f4blk_141700000_1_o2.cpp.obj",
    "src_f4staging_f4blk_141ac0000_9_f4.cpp.obj",
    "src_f4staging_f4blk_141ac0000_a_f4_mbstarray.cpp.obj",
    "src_f4staging_f4blk_141b10000_3_f2.cpp.obj",
    "src_f4staging_f4blk_141b20000_d_f4.cpp.obj",
    "src_f4staging_f4blk_141b40000_a_f4.cpp.obj",
    "src_f4staging_f4blk_141b50000_3_o2.cpp.obj",
    "src_f4staging_f4blk_141b70000_2_f4_mbsfixedstring.cpp.obj",
    "src_f4staging_f4blk_141cc0000_0_o2.cpp.obj",
    "src_f4staging_f4blk_142040000_2_o2.cpp.obj",
    "src_f4staging_f4blk_142040000_3_f4_mbstarray.cpp.obj",
    "src_f4staging_f4blk_142040000_3_o2.cpp.obj",
    "src_f4staging_f4blk_142040000_c_f4.cpp.obj",
    "src_f4staging_f4blk_142110000_3_o2.cpp.obj",
    "src_f4staging_f4blk_142110000_4_o2.cpp.obj",
    "src_f4staging_f4blk_142480000_6_o2.cpp.obj",
    "src_f4staging_f4blk_1424d0000_9_f4.cpp.obj",
    "src_f4staging_f4blk_142570000_2_o2.cpp.obj",
    "src_f4staging_f4blk_1427a0000_e_o2.cpp.obj",
    "src_f4staging_f4blk_1427a0000_f_o2.cpp.obj",
    "src_f4staging_f4blk_1427d0000_1_f4.cpp.obj",
    "src_f4staging_f4blk_1427d0000_4_f4.cpp.obj",
    "src_f4staging_f4blk_1427d0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_1427d0000_6_o2.cpp.obj",
    "src_f4staging_f4blk_1427d0000_a_o2.cpp.obj",
    "src_f4staging_f4blk_142800000_9_o2.cpp.obj",
    "src_f4staging_f4blk_142800000_e_f4_mbstarray-nipoint3copy.cpp.obj",
    "src_f4staging_f4blk_142810000_9_f4.cpp.obj",
    "src_f4staging_f4blk_142820000_0_f2.cpp.obj",
    "src_f4staging_f4blk_142840000_d_o2.cpp.obj",
    "src_f4staging_f4blk_142850000_f_o2.cpp.obj",
    "src_f4staging_f4blk_142860000_0_f4.cpp.obj",
    "src_f4staging_f4blk_142880000_0_o2.cpp.obj",
    "src_f4staging_f4blk_142890000_a_o2.cpp.obj",
    "src_f4staging_f4blk_142890000_e_o2.cpp.obj",

    # p104b: close need_compile L2 traps (20 compiled units + 35 overrides)
    "src_f4staging_f4blk_140040000_6_f4.cpp.obj",
    "src_f4staging_f4blk_140060000_b_o2.cpp.obj",
    "src_f4staging_f4blk_140190000_1_f4.cpp.obj",
    "src_f4staging_f4blk_1403b0000_d_f4_mbsintrusiverefcounted-bstarray.cpp.obj",
    "src_f4staging_f4blk_1403c0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_1407f0000_8_o2.cpp.obj",
    "src_f4staging_f4blk_1409e0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140c00000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140c20000_0_f2.cpp.obj",
    "src_f4staging_f4blk_140c80000_c_f4.cpp.obj",
    "src_f4staging_f4blk_140e00000_0_o2.cpp.obj",
    "src_f4staging_f4blk_140f00000_d_o2.cpp.obj",
    "src_f4staging_f4blk_141b40000_c_o2.cpp.obj",
    "src_f4staging_f4blk_141ba0000_3_o2.cpp.obj",
    "src_f4staging_f4blk_141ca0000_3_f4.cpp.obj",
    "src_f4staging_f4blk_141d10000_6_o2.cpp.obj",
    "src_f4staging_f4blk_141d10000_8_o2.cpp.obj",
    "src_f4staging_f4blk_141d30000_7_o2.cpp.obj",
    "src_f4staging_f4blk_141d40000_9_o2.cpp.obj",
    "src_f4staging_f4blk_142920000_9_o2.cpp.obj",

    # p110: Scaleform/GFx runtime batch 1 (BSScaleformManager -> Loader/System/Renderer/Font/AS3/Translator/Allocator)
    "src_f4staging_f4blk_142040000_0_o2.cpp.obj",
    "src_f4staging_f4blk_142040000_1_o2.cpp.obj",
    "src_f4staging_f4blk_142040000_1_f4.cpp.obj",
    "src_f4staging_f4blk_142040000_d_f4.cpp.obj",
    "src_f4staging_f4blk_142040000_d_o2.cpp.obj",
    "src_f4staging_f4blk_142110000_0_o2.cpp.obj",
    "src_f4staging_f4blk_142110000_1_f4.cpp.obj",
    "src_f4staging_f4blk_142110000_1_o2.cpp.obj",
    "src_f4staging_f4blk_142110000_1_f2.cpp.obj",
    "src_f4staging_f4blk_142110000_2_o2.cpp.obj",
    "src_f4staging_f4blk_1422e0000_8_f4.cpp.obj",
    "src_f4staging_f4blk_1422e0000_4_f4.cpp.obj",
    "src_f4staging_f4blk_1422e0000_d_f4.cpp.obj",
    "src_f4global_f4g_1422e7340.cpp.obj",
    "src_f4staging_f4blk_142100000_e_o2.cpp.obj",
    "src_f4global_f4g_142110ad0.cpp.obj",
    "src_f4staging_f4blk_142970000_7_o2.cpp.obj",

    # p110: Scaleform/GFx runtime batch 2 (LoaderImpl/ResourceLib/Renderer2D/HAL-D3D1x/DrawTextManager/FontMap/IMenu/Movie)
    "src_f4global_f4g_141b4a180.cpp.obj",
    "src_f4global_f4g_141b443c0.cpp.obj",
    "src_f4global_f4g_1422ea2a0.cpp.obj",
    "src_f4staging_f4blk_140350000_d_o2.cpp.obj",
    "src_f4staging_f4blk_141b60000_d_o2.cpp.obj",
    "src_f4staging_f4blk_141d70000_0_o2.cpp.obj",
    "src_f4staging_f4blk_1420b0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_142100000_1_o2.cpp.obj",
    "src_f4staging_f4blk_142100000_7_o2.cpp.obj",
    "src_f4staging_f4blk_142100000_e_f4.cpp.obj",
    "src_f4staging_f4blk_142100000_f_o2.cpp.obj",
    "src_f4staging_f4blk_142120000_2_o2.cpp.obj",
    "src_f4staging_f4blk_142120000_3_o2.cpp.obj",
    "src_f4staging_f4blk_142120000_7_o2.cpp.obj",
    "src_f4staging_f4blk_142120000_8_o2.cpp.obj",
    "src_f4staging_f4blk_142120000_a_f4.cpp.obj",
    "src_f4staging_f4blk_142120000_a_o2.cpp.obj",
    "src_f4staging_f4blk_142120000_f_o2.cpp.obj",
    "src_f4staging_f4blk_142130000_6_o2.cpp.obj",
    "src_f4staging_f4blk_142140000_1_f4.cpp.obj",
    "src_f4staging_f4blk_142140000_6_o2.cpp.obj",
    "src_f4staging_f4blk_1422e0000_5_f4.cpp.obj",
    "src_f4staging_f4blk_1422e0000_8_o2.cpp.obj",
    "src_f4staging_f4blk_1422e0000_a_o2.cpp.obj",
    "src_f4staging_f4blk_1422e0000_c_o2.cpp.obj",
    "src_f4staging_f4blk_1422e0000_e_o2.cpp.obj",
    "src_f4staging_f4blk_142410000_8_o2.cpp.obj",

    # p110: Scaleform/GFx runtime batch 3 (FontManager/TextKeyMap/Clipboard/ContextImpl/Renderer2DImpl/UIMessage)
    "src_f4global_f4g_1420b1d20.cpp.obj",
    "src_f4global_f4g_1422f7ec0.cpp.obj",
    "src_f4staging_f4blk_142050000_0_o2.cpp.obj",
    "src_f4staging_f4blk_142050000_e_o2.cpp.obj",
    "src_f4staging_f4blk_1420a0000_f_f4.cpp.obj",
    "src_f4staging_f4blk_142110000_e_o2.cpp.obj",
    "src_f4staging_f4blk_142120000_4_o2.cpp.obj",
    "src_f4staging_f4blk_142120000_9_o2.cpp.obj",
    "src_f4staging_f4blk_142130000_e_f4.cpp.obj",
    "src_f4staging_f4blk_142130000_e_o2.cpp.obj",
    "src_f4staging_f4blk_142140000_1_o2.cpp.obj",
    "src_f4staging_f4blk_142140000_6_f4.cpp.obj",
    "src_f4staging_f4blk_1422d0000_e_f4.cpp.obj",
    "src_f4staging_f4blk_1422d0000_e_o2.cpp.obj",
    "src_f4staging_f4blk_1422e0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_1422f0000_7_o2.cpp.obj",
    "src_f4staging_f4blk_1422f0000_c_f4.cpp.obj",
    "src_f4staging_f4blk_142320000_3_f4.cpp.obj",
    "src_f4staging_f4blk_142330000_0_o2.cpp.obj",
    "src_f4staging_f4blk_142330000_6_f4.cpp.obj",
    "src_f4staging_f4blk_142330000_a_o2.cpp.obj",

    # p110: Scaleform/GFx runtime batch 4 (AS3 VM/ASString/ASValue/MovieRoot, Render GlyphCache/MeshCache/MeshGenerator)
    "src_f4global_f4g_1420c6790.cpp.obj",
    "src_f4staging_f4blk_142070000_8_f4.cpp.obj",
    "src_f4staging_f4blk_142080000_f_o2.cpp.obj",
    "src_f4staging_f4blk_142090000_8_f4.cpp.obj",
    "src_f4staging_f4blk_142090000_b_f4.cpp.obj",
    "src_f4staging_f4blk_142090000_e_f4.cpp.obj",
    "src_f4staging_f4blk_1420b0000_c_o2.cpp.obj",
    "src_f4staging_f4blk_1421a0000_b_o2.cpp.obj",
    "src_f4staging_f4blk_1421a0000_c_o2.cpp.obj",
    "src_f4staging_f4blk_142200000_5_f4.cpp.obj",
    "src_f4staging_f4blk_142320000_3_o2.cpp.obj",
    "src_f4staging_f4blk_142330000_f_o2.cpp.obj",
    "src_f4staging_f4blk_142430000_1_f4.cpp.obj",
    "src_f4staging_f4blk_142430000_5_o2.cpp.obj",
    "src_f4staging_f4blk_142430000_b_o2.cpp.obj",
    "src_f4staging_f4blk_142430000_e_o2.cpp.obj",

    # p110: Scaleform/GFx runtime batch 5 (AS3 VM error/ExecuteAndRetrieveResult, Value conversions, DisplayObject, NumberUtil)
    "src_f4global_f4g_14205fb80.cpp.obj",
    "src_f4global_f4g_142087920.cpp.obj",
    "src_f4global_f4g_1420bce60.cpp.obj",
    "src_f4global_f4g_1420d8400.cpp.obj",
    "src_f4staging_f4blk_140a00000_1_o2.cpp.obj",
    "src_f4staging_f4blk_142060000_5_o2.cpp.obj",
    "src_f4staging_f4blk_142070000_3_o2.cpp.obj",
    "src_f4staging_f4blk_142080000_0_o2.cpp.obj",
    "src_f4staging_f4blk_142080000_7_f4.cpp.obj",
    "src_f4staging_f4blk_142080000_7_o2.cpp.obj",
    "src_f4staging_f4blk_142080000_8_f4.cpp.obj",
    "src_f4staging_f4blk_142090000_3_o2.cpp.obj",
    "src_f4staging_f4blk_1420a0000_a_o2.cpp.obj",
    "src_f4staging_f4blk_1420a0000_e_f4.cpp.obj",
    "src_f4staging_f4blk_1420c0000_6_o2.cpp.obj",
    "src_f4staging_f4blk_1420c0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_1421a0000_a_o2.cpp.obj",
    "src_f4staging_f4blk_1421a0000_e_o2.cpp.obj",
    "src_f4staging_f4blk_1421e0000_6_o2.cpp.obj",

    # p110: Scaleform/GFx runtime batch 6 (FontMap HashSet node/Set/findIndexCore, SlotInfo/FindFixedSlot, BufferStream)
    "src_f4staging_f4blk_142090000_a_f4.cpp.obj",
    "src_f4staging_f4blk_1420a0000_c_f4.cpp.obj",
    "src_f4staging_f4blk_1422e0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_1422e0000_7_o2.cpp.obj",

    # p110: Scaleform/GFx runtime batch 7 (depth-8 closure: GFx render/AS3 VM/BSResource)
    "src_f4global_f4g_1400e3d80.cpp.obj",
    "src_f4global_f4g_140375120.cpp.obj",
    "src_f4global_f4g_1403bdd10.cpp.obj",
    "src_f4global_f4g_1403c4ce0.cpp.obj",
    "src_f4global_f4g_142093ff0.cpp.obj",
    "src_f4global_f4g_1421ab990.cpp.obj",
    "src_f4global_f4g_1421e5170.cpp.obj",
    "src_f4staging_f4blk_140070000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140090000_4_f4.cpp.obj",
    "src_f4staging_f4blk_140090000_5_f4.cpp.obj",
    "src_f4staging_f4blk_1400e0000_4_f4.cpp.obj",
    "src_f4staging_f4blk_1400f0000_4_f4.cpp.obj",
    "src_f4staging_f4blk_140100000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140120000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140120000_7_f4.cpp.obj",
    "src_f4staging_f4blk_140180000_f_f4_mbsfixedstring-bstarray.cpp.obj",
    "src_f4staging_f4blk_1401e0000_0_o2.cpp.obj",
    "src_f4staging_f4blk_140360000_a_o2.cpp.obj",
    "src_f4staging_f4blk_140390000_c_o2.cpp.obj",
    "src_f4staging_f4blk_1403a0000_1_o2.cpp.obj",
    "src_f4staging_f4blk_1403a0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_1403a0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_1403a0000_7_o2.cpp.obj",
    "src_f4staging_f4blk_1403a0000_f_o2.cpp.obj",
    "src_f4staging_f4blk_1403b0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_1403b0000_4_f4.cpp.obj",
    "src_f4staging_f4blk_1403b0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_1403b0000_8_o2.cpp.obj",
    "src_f4staging_f4blk_1403b0000_9_f4_mbsscraparray-bstarray.cpp.obj",
    "src_f4staging_f4blk_1403b0000_e_o2.cpp.obj",
    "src_f4staging_f4blk_1403c0000_3_f4.cpp.obj",
    "src_f4staging_f4blk_1403c0000_3_o2.cpp.obj",
    "src_f4staging_f4blk_1403c0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_1403c0000_5_f4.cpp.obj",
    "src_f4staging_f4blk_1403d0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_1403d0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_1403f0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140480000_b_o2.cpp.obj",
    "src_f4staging_f4blk_140490000_2_f4.cpp.obj",
    "src_f4staging_f4blk_140490000_2_o2.cpp.obj",
    "src_f4staging_f4blk_1404b0000_1_f4.cpp.obj",
    "src_f4staging_f4blk_140630000_2_f4.cpp.obj",
    "src_f4staging_f4blk_140670000_3_o2.cpp.obj",
    "src_f4staging_f4blk_140680000_0_f4.cpp.obj",
    "src_f4staging_f4blk_140750000_7_o2.cpp.obj",
    "src_f4staging_f4blk_1407b0000_0_f4.cpp.obj",
    "src_f4staging_f4blk_1407b0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_1407b0000_6_o2.cpp.obj",
    "src_f4staging_f4blk_1407c0000_0_f4_mbstarray-nipoint3copy.cpp.obj",
    "src_f4staging_f4blk_1407c0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_1407c0000_3_o2.cpp.obj",
    "src_f4staging_f4blk_1407c0000_5_f4.cpp.obj",
    "src_f4staging_f4blk_1407c0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_1407c0000_6_o2.cpp.obj",
    "src_f4staging_f4blk_1407c0000_7_o2.cpp.obj",
    "src_f4staging_f4blk_1407c0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140cd0000_d_f4.cpp.obj",
    "src_f4staging_f4blk_140f00000_3_f4_mbsscraparray-bstarrayheap-bstarray.cpp.obj",
    "src_f4staging_f4blk_140f00000_d_f4.cpp.obj",
    "src_f4staging_f4blk_140f00000_f_o2.cpp.obj",
    "src_f4staging_f4blk_141c80000_2_o2.cpp.obj",
    "src_f4staging_f4blk_142050000_2_o2.cpp.obj",
    "src_f4staging_f4blk_142060000_f_o2.cpp.obj",
    "src_f4staging_f4blk_142080000_1_o2.cpp.obj",
    "src_f4staging_f4blk_142080000_6_o2.cpp.obj",
    "src_f4staging_f4blk_142080000_8_o2.cpp.obj",
    "src_f4staging_f4blk_142090000_c_o2.cpp.obj",
    "src_f4staging_f4blk_1420a0000_4_f4.cpp.obj",
    "src_f4staging_f4blk_1420a0000_8_f4.cpp.obj",
    "src_f4staging_f4blk_1420a0000_e_o2.cpp.obj",
    "src_f4staging_f4blk_1420d0000_1_o2.cpp.obj",
    "src_f4staging_f4blk_142110000_8_o2.cpp.obj",
    "src_f4staging_f4blk_142110000_c_o2.cpp.obj",
    "src_f4staging_f4blk_142110000_d_o2.cpp.obj",
    "src_f4staging_f4blk_142120000_5_gs.cpp.obj",
    "src_f4staging_f4blk_1421a0000_e_f4.cpp.obj",
    "src_f4staging_f4blk_1421a0000_e_f5.cpp.obj",
    "src_f4staging_f4blk_1421a0000_f_o2.cpp.obj",
    "src_f4staging_f4blk_1421b0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_1421b0000_6_f4.cpp.obj",
    "src_f4staging_f4blk_1421b0000_7_o2.cpp.obj",
    "src_f4staging_f4blk_142260000_e_o2.cpp.obj",
    "src_f4staging_f4blk_1422f0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_142320000_f_o2.cpp.obj",
    "src_f4staging_f4blk_142370000_1_o2.cpp.obj",
    "src_f4staging_f4blk_142380000_5_o2.cpp.obj",
    "src_f4staging_f4blk_142380000_9_o2.cpp.obj",
    "src_f4staging_f4blk_142380000_f_o2.cpp.obj",
    "src_f4staging_f4blk_142430000_1_o2.cpp.obj",
    "src_f4staging_f4blk_142450000_1_o2.cpp.obj",
    "src_f4staging_f4blk_142470000_3_o2.cpp.obj",
    "src_f4staging_f4blk_142470000_6_o2.cpp.obj",
    "src_f4staging_f4blk_1427a0000_f_o2_mbstarrayheap-bstarray.cpp.obj",
    "src_f4staging_f4blk_1427b0000_6_o2.cpp.obj",
    "src_f4staging_f4blk_142850000_b_f4.cpp.obj",
    "src_f4staging_f4blk_142850000_c_o2.cpp.obj",
    "src_f4staging_f4blk_1403e0000_0_f5_mbsfixedstring-nipoint2-nipoint3copy-nipoint3.cpp.obj",
    "src_f4staging_f4blk_140090000_9_f4.cpp.obj",
    "src_f4staging_f4blk_1400f0000_8_o2.cpp.obj",
    "src_f4staging_f4blk_1403a0000_0_o2.cpp.obj",
    "src_f4staging_f4blk_141b70000_b_o2.cpp.obj",
    "src_f4staging_f4blk_142030000_f_o2.cpp.obj",
    "src_f4staging_f4blk_142130000_f_o2.cpp.obj",
    "src_f4staging_f4blk_1421b0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_1420c0000_d_f5.cpp.obj",
    "src_f4staging_f4blk_1422e0000_1_f4.cpp.obj",

    # p110: Scaleform/GFx runtime batch 7 (depth-8 closure: GFx render/AS3 VM/BSResource)
    "src_f4global_f4g_140375800.cpp.obj",
    "src_f4global_f4g_1403ce2f0.cpp.obj",
    "src_f4global_f4g_142063a30.cpp.obj",
    "src_f4global_f4g_1420dcff0.cpp.obj",
    "src_f4global_f4g_1420ddab0.cpp.obj",
    "src_f4global_f4g_1420dde10.cpp.obj",
    "src_f4global_f4g_1420de4d0.cpp.obj",
    "src_f4global_f4g_1420dec10.cpp.obj",
    "src_f4global_f4g_1420df250.cpp.obj",
    "src_f4global_f4g_1420dfd20.cpp.obj",
    "src_f4global_f4g_1420e00d0.cpp.obj",
    "src_f4global_f4g_1420e0580.cpp.obj",
    "src_f4global_f4g_1420e0780.cpp.obj",
    "src_f4global_f4g_1420e4680.cpp.obj",
    "src_f4global_f4g_1420e5420.cpp.obj",
    "src_f4global_f4g_1420ebc30.cpp.obj",
    "src_f4global_f4g_1420ec4e0.cpp.obj",
    "src_f4staging_f4blk_140050000_c_o2.cpp.obj",
    "src_f4staging_f4blk_140090000_0_o2.cpp.obj",
    "src_f4staging_f4blk_140090000_3_o2.cpp.obj",
    "src_f4staging_f4blk_1400d0000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140150000_1_f4.cpp.obj",
    "src_f4staging_f4blk_140180000_4_f4.cpp.obj",
    "src_f4staging_f4blk_140360000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140360000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140370000_4_f2.cpp.obj",
    "src_f4staging_f4blk_140370000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140370000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140370000_f_f4.cpp.obj",
    "src_f4staging_f4blk_1403a0000_1_f4.cpp.obj",
    "src_f4staging_f4blk_1403a0000_7_f2.cpp.obj",
    "src_f4staging_f4blk_1403a0000_7_f4_mbstarray.cpp.obj",
    "src_f4staging_f4blk_1403b0000_8_f4.cpp.obj",
    "src_f4staging_f4blk_1403b0000_b_o2.cpp.obj",
    "src_f4staging_f4blk_1403c0000_2_f4.cpp.obj",
    "src_f4staging_f4blk_1403c0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_1403c0000_f_f4.cpp.obj",
    "src_f4staging_f4blk_1403c0000_f_o2.cpp.obj",
    "src_f4staging_f4blk_1403d0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_1403d0000_b_o2.cpp.obj",
    "src_f4staging_f4blk_1403d0000_c_o2.cpp.obj",
    "src_f4staging_f4blk_1403d0000_d_o2.cpp.obj",
    "src_f4staging_f4blk_140400000_5_o2.cpp.obj",
    "src_f4staging_f4blk_140400000_e_o2.cpp.obj",
    "src_f4staging_f4blk_140660000_e_o2.cpp.obj",
    "src_f4staging_f4blk_140750000_b_o2.cpp.obj",
    "src_f4staging_f4blk_1407d0000_7_o2.cpp.obj",
    "src_f4staging_f4blk_140cd0000_c_f4.cpp.obj",
    "src_f4staging_f4blk_140d90000_a_f4.cpp.obj",
    "src_f4staging_f4blk_140f00000_9_f4.cpp.obj",
    "src_f4staging_f4blk_140f10000_5_f4.cpp.obj",
    "src_f4staging_f4blk_1414c0000_1_f4.cpp.obj",
    "src_f4staging_f4blk_1416a0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_142060000_b_o2.cpp.obj",
    "src_f4staging_f4blk_142070000_a_f4.cpp.obj",
    "src_f4staging_f4blk_142080000_5_o2.cpp.obj",
    "src_f4staging_f4blk_142090000_0_f4.cpp.obj",
    "src_f4staging_f4blk_1420a0000_1_o2.cpp.obj",
    "src_f4staging_f4blk_1420b0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_1420b0000_b_o2.cpp.obj",
    "src_f4staging_f4blk_1420b0000_d_o2.cpp.obj",
    "src_f4staging_f4blk_1420c0000_d_o2.cpp.obj",
    "src_f4staging_f4blk_1420c0000_e_o2.cpp.obj",
    "src_f4staging_f4blk_1420d0000_0_o2.cpp.obj",
    "src_f4staging_f4blk_1420d0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_1420d0000_3_o2.cpp.obj",
    "src_f4staging_f4blk_1420d0000_7_o2.cpp.obj",
    "src_f4staging_f4blk_1420d0000_8_o2.cpp.obj",
    "src_f4staging_f4blk_1420d0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_1420d0000_d_f4.cpp.obj",
    "src_f4staging_f4blk_1420d0000_e_f4.cpp.obj",
    "src_f4staging_f4blk_1420e0000_0_f4.cpp.obj",
    "src_f4staging_f4blk_1420e0000_1_f4.cpp.obj",
    "src_f4staging_f4blk_1420e0000_2_f4.cpp.obj",
    "src_f4staging_f4blk_1420e0000_3_f4.cpp.obj",
    "src_f4staging_f4blk_1420e0000_3_o2.cpp.obj",
    "src_f4staging_f4blk_1420e0000_4_f4.cpp.obj",
    "src_f4staging_f4blk_1420e0000_5_f4.cpp.obj",
    "src_f4staging_f4blk_1420e0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_1420e0000_6_f4.cpp.obj",
    "src_f4staging_f4blk_1420e0000_7_f4.cpp.obj",
    "src_f4staging_f4blk_1420e0000_8_f4.cpp.obj",
    "src_f4staging_f4blk_1420e0000_9_f5.cpp.obj",
    "src_f4staging_f4blk_1420e0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_1420e0000_a_f4.cpp.obj",
    "src_f4staging_f4blk_1420e0000_c_f4.cpp.obj",
    "src_f4staging_f4blk_1420e0000_c_o2.cpp.obj",
    "src_f4staging_f4blk_1420e0000_d_f4.cpp.obj",
    "src_f4staging_f4blk_1420e0000_e_f4.cpp.obj",
    "src_f4staging_f4blk_1420e0000_e_o2.cpp.obj",
    "src_f4staging_f4blk_142100000_f_f5.cpp.obj",
    "src_f4staging_f4blk_142450000_3_o2.cpp.obj",
    "src_f4staging_f4blk_142300000_6_o2.cpp.obj",
    "src_f4staging_f4blk_142060000_e_o2.cpp.obj",
    "src_f4staging_f4blk_1421b0000_6_o2.cpp.obj",
    "src_f4staging_f4blk_140470000_f_o2.cpp.obj",
    "src_f4staging_f4blk_140740000_b_o2.cpp.obj",
    "src_f4staging_f4blk_142110000_5_o2.cpp.obj",
    "src_f4staging_f4blk_142180000_0_o2.cpp.obj",
    "src_f4staging_f4blk_1421b0000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140480000_0_o2.cpp.obj",
    "src_f4staging_f4blk_1420a0000_6_o2.cpp.obj",
    "src_f4staging_f4blk_1420a0000_7_f4.cpp.obj",
    "src_f4staging_f4blk_1420d0000_9_f4.cpp.obj",
    "src_f4global_f4g_1420df880.cpp.obj",
    "src_f4staging_f4blk_1420e0000_9_f4.cpp.obj",
    "src_f4staging_f4blk_140490000_4_f4.cpp.obj",

    # p110: Scaleform/GFx runtime batch 7 (depth-8 closure: GFx render/AS3 VM/BSResource)

    # p110: Scaleform/GFx runtime batch 7 (depth-8 closure: GFx render/AS3 VM/BSResource)
    "src_f4staging_f4blk_142160000_4_o2.cpp.obj",
    "src_f4staging_f4blk_142160000_5_o2.cpp.obj",
    "src_f4staging_f4blk_1421a0000_8_o2.cpp.obj",
    "src_f4staging_f4blk_142060000_0_o2.cpp.obj",
    "src_f4staging_f4blk_142060000_1_f4.cpp.obj",
    "src_f4staging_f4blk_142160000_6_o2.cpp.obj",
    "src_f4staging_f4blk_142060000_2_o2.cpp.obj",
    "src_f4staging_f4blk_142060000_3_o2.cpp.obj",
    "src_f4staging_f4blk_142160000_8_o2.cpp.obj",
    "src_f4staging_f4blk_142060000_c_f4.cpp.obj",
    "src_f4staging_f4blk_142060000_d_f4.cpp.obj",
    "src_f4staging_f4blk_140e30000_c_f4.cpp.obj",
    "src_f4staging_f4blk_140ce0000_2_f4.cpp.obj",
    "src_f4staging_f4blk_140cf0000_c_f4_mbstarray.cpp.obj",
    "src_f4staging_f4blk_142080000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140e20000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140d70000_d_o2.cpp.obj",
    "src_f4staging_f4blk_141d00000_c_o2.cpp.obj",
    "src_f4staging_f4blk_140f10000_d_o2.cpp.obj",
    "src_f4staging_f4blk_140e10000_2_f4.cpp.obj",
    "src_f4staging_f4blk_140da0000_8_f4.cpp.obj",
    "src_f4staging_f4blk_142090000_9_f4.cpp.obj",
    "src_f4staging_f4blk_140090000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140370000_6_o2.cpp.obj",
    "src_f4staging_f4blk_1403e0000_e_o2.cpp.obj",
    "src_f4staging_f4blk_140410000_1_o2.cpp.obj",
    "src_f4staging_f4blk_140e30000_d_o2.cpp.obj",
    "src_f4staging_f4blk_140e40000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140f20000_8_o2.cpp.obj",
    "src_f4staging_f4blk_1420a0000_3_o2.cpp.obj",
    "src_f4staging_f4blk_1420a0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_1420b0000_e_o2.cpp.obj",
    "src_f4staging_f4blk_1420c0000_b_o2.cpp.obj",
    "src_f4staging_f4blk_1420c0000_c_f4.cpp.obj",
    "src_f4staging_f4blk_142110000_9_o2.cpp.obj",
    "src_f4staging_f4blk_1421a0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_140e30000_c_o2.cpp.obj",
    "src_f4staging_f4blk_1403f0000_3_o2.cpp.obj",
    "src_f4staging_f4blk_142190000_3_o2.cpp.obj",
    "src_f4staging_f4blk_1403f0000_5_o2.cpp.obj",
    "src_f4staging_f4blk_1420a0000_c_o2.cpp.obj",
    "src_f4staging_f4blk_140400000_f_o2.cpp.obj",
    "src_f4staging_f4blk_1409c0000_c_o2.cpp.obj",
    "src_f4global_f4g_140d0acf0.cpp.obj",
    "src_f4staging_f4blk_1420b0000_0_f4.cpp.obj",
    "src_f4staging_f4blk_140ea0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_140710000_c_o2.cpp.obj",
    "src_f4staging_f4blk_1420b0000_7_f4.cpp.obj",
    "src_f4global_f4g_142199ee0.cpp.obj",
    "src_f4staging_f4blk_142190000_a_o2.cpp.obj",
    "src_f4staging_f4blk_141cb0000_c_f4.cpp.obj",
    "src_f4staging_f4blk_1420c0000_3_o2.cpp.obj",
    "src_f4staging_f4blk_1420c0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_140d70000_4_f4.cpp.obj",
    "src_f4staging_f4blk_140080000_9_f4.cpp.obj",
    "src_f4staging_f4blk_140d70000_a_o2.cpp.obj",
    "src_f4global_f4g_140d09510.cpp.obj",
    "src_f4staging_f4blk_1420d0000_1_f4.cpp.obj",
    "src_f4staging_f4blk_140380000_0_o2.cpp.obj",
    "src_f4staging_f4blk_1405d0000_6_o2.cpp.obj",
    "src_f4staging_f4blk_1420d0000_5_f4.cpp.obj",
    "src_f4staging_f4blk_140f00000_9_o2.cpp.obj",
    "src_f4staging_f4blk_1420d0000_6_f4.cpp.obj",
    "src_f4staging_f4blk_1421b0000_0_o2.cpp.obj",
    "src_f4staging_f4blk_140da0000_9_f2.cpp.obj",
    "src_f4global_f4g_1420ea5a0.cpp.obj",
    "src_f4staging_f4blk_140660000_b_o2.cpp.obj",
    "src_f4staging_f4blk_1420a0000_2_o2.cpp.obj",
    "src_f4staging_f4blk_142180000_5_o2.cpp.obj",

    # p110: Scaleform/GFx runtime batch 7 (depth-8 closure: GFx render/AS3 VM/BSResource)
    "src_f4global_f4g_142180930.cpp.obj",
    "src_f4staging_f4blk_142070000_d_o2.cpp.obj",
    "src_f4staging_f4blk_142080000_3_o2.cpp.obj",
    "src_f4staging_f4blk_1420b0000_e_f4.cpp.obj",
    "src_f4staging_f4blk_142120000_4_gs.cpp.obj",
    "src_f4staging_f4blk_1421e0000_5_o2.cpp.obj",
    "src_f4global_f4g_1421740e0.cpp.obj",
    "src_f4global_f4g_1422ce0b0.cpp.obj",

    # p110: Scaleform/GFx runtime batch 7 (depth-8 closure: GFx render/AS3 VM/BSResource)
    "src_f4staging_f4blk_1420c0000_8_o2.cpp.obj",
    "src_f4staging_f4blk_142160000_7_o2.cpp.obj",

    # p110: Scaleform/GFx runtime batch 7 (depth-8 closure: GFx render/AS3 VM/BSResource)
    "src_f4global_f4g_1403c3ed0.cpp.obj",
    "src_f4global_f4g_14209ec60.cpp.obj",
    "src_f4global_f4g_142196c30.cpp.obj",
    "src_f4global_f4g_142439a60.cpp.obj",
    "src_f4staging_f4blk_140090000_0_f4.cpp.obj",
    "src_f4staging_f4blk_1400e0000_c_o2.cpp.obj",
    "src_f4staging_f4blk_140120000_2_o2.cpp.obj",
    "src_f4staging_f4blk_1401c0000_8_o2.cpp.obj",
    "src_f4staging_f4blk_140360000_0_o2.cpp.obj",
    "src_f4staging_f4blk_1407c0000_4_o2.cpp.obj",
    "src_f4staging_f4blk_141b40000_d_o2.cpp.obj",
    "src_f4staging_f4blk_141c80000_a_o2.cpp.obj",
    "src_f4staging_f4blk_142050000_4_o2.cpp.obj",
    "src_f4staging_f4blk_142080000_5_f4.cpp.obj",
    "src_f4staging_f4blk_142090000_a_o2.cpp.obj",
    "src_f4staging_f4blk_142090000_b_o2.cpp.obj",
    "src_f4staging_f4blk_142090000_f_o2.cpp.obj",
    "src_f4staging_f4blk_1420a0000_0_o2.cpp.obj",
    "src_f4staging_f4blk_1420a0000_a_f4.cpp.obj",
    "src_f4staging_f4blk_1420a0000_b_o2.cpp.obj",
    "src_f4staging_f4blk_1420a0000_d_f4.cpp.obj",
    "src_f4staging_f4blk_1420a0000_e_f5.cpp.obj",
    "src_f4staging_f4blk_1420c0000_c_o2.cpp.obj",
    "src_f4staging_f4blk_1420d0000_2_f4.cpp.obj",
    "src_f4staging_f4blk_1420d0000_c_o2.cpp.obj",
    "src_f4staging_f4blk_142120000_5_o2.cpp.obj",
    "src_f4staging_f4blk_142120000_b_f4.cpp.obj",
    "src_f4staging_f4blk_142130000_f_f4.cpp.obj",
    "src_f4staging_f4blk_142190000_2_f4.cpp.obj",
    "src_f4staging_f4blk_142190000_2_o2.cpp.obj",
    "src_f4staging_f4blk_142190000_3_f4.cpp.obj",
    "src_f4staging_f4blk_142190000_7_o2.cpp.obj",
    "src_f4staging_f4blk_1421b0000_a_o2.cpp.obj",
    "src_f4staging_f4blk_142410000_9_o2.cpp.obj",
    "src_f4staging_f4blk_142810000_7_o2.cpp.obj",
    "src_f4staging_f4blk_142820000_f_o2.cpp.obj",
    "src_f4staging_f4blk_142160000_3_o2.cpp.obj",

    # p110: Scaleform/GFx runtime batch 7 (depth-8 closure: GFx render/AS3 VM/BSResource)
    "src_f4global_f4g_1420c7750.cpp.obj",
    "src_f4staging_f4blk_140350000_c_o2.cpp.obj",
    "src_f4staging_f4blk_1414a0000_6_f4.cpp.obj",
    "src_f4staging_f4blk_142070000_9_o2.cpp.obj",
    "src_f4staging_f4blk_142070000_a_o2.cpp.obj",
    "src_f4staging_f4blk_142070000_b_o2.cpp.obj",
    "src_f4staging_f4blk_1420a0000_3_f4.cpp.obj",
    "src_f4staging_f4blk_1420a0000_6_f4.cpp.obj",
    "src_f4staging_f4blk_1420d0000_6_o2.cpp.obj",
    "src_f4staging_f4blk_142140000_0_o2.cpp.obj",
    "src_f4staging_f4blk_142160000_2_o2.cpp.obj",
    "src_f4staging_f4blk_142160000_5_f4.cpp.obj",
    "src_f4staging_f4blk_142180000_1_f4.cpp.obj",
    "src_f4staging_f4blk_142200000_0_f4.cpp.obj",
    "src_f4staging_f4blk_1422b0000_9_o2.cpp.obj",
    "src_f4staging_f4blk_142320000_c_o2.cpp.obj",
    "src_f4staging_f4blk_142430000_4_o2.cpp.obj",
    "src_f4staging_f4blk_142470000_4_o2.cpp.obj",
    "src_f4staging_f4blk_142170000_f_f4.cpp.obj",
    "src_f4staging_f4blk_142430000_3_f4.cpp.obj",
    "src_f4staging_f4blk_142130000_9_f4.cpp.obj",
    "src_f4staging_f4blk_142120000_c_f4.cpp.obj",
    "src_f4staging_f4blk_142190000_c_o2.cpp.obj",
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
    overrides["?FUN_141b80270@@YAPEAXPEAX@Z"] = "??0DevNull@fo4_anon_f4blk_141b80000_0_o2_1@BSResource@f4m_141b80270@@QEAA@XZ"
    # p075: FUN_142936d38 is memset; FUN_142936b1c is _onexit (depth-3 traps under FUN_140d3ee20)
    overrides["FUN_142936d38"] = "memset"
    overrides["?FUN_142936d38@f4m_14292c860@@YA_K_KII@Z"] = "memset"
    overrides["?FUN_142936b1c@@YAP6AHXZP6AHXZ@Z"] = "_onexit"
    overrides["FUN_140d10100"] = "?RegisterName@Manager@fo4_anon_f4blk_140d10000_0_o2_0@AppResourceCaching@f4m_140d10100@@QEAAXPEBD@Z"
    # p073: anon-ns GlobalPaths::MakeName / GlobalLocations::Unregister (real fo4_anon names)
    _mk = "?MakeName@GlobalPaths@fo4_anon_f4blk_141b80000_2_o2_0@BSResource@f4m_141b82a50@@QEAAXAEAVBSFixedString@4@PEBD@Z"
    _un = "?Unregister@GlobalLocations@fo4_anon_f4blk_141b80000_3_f4_0@BSResource@f4m_141b83860@@QEAAXPEAVLocation@34@@Z"
    overrides["?FUN_141b82a50@f4m_141b7d230@@YAXPEAUNameRegistry@1@PEAVBSFixedString@1@PEAX@Z"] = _mk
    overrides["?FUN_141b82a50@f4m_141b81460@@YAX_K00@Z"] = _mk
    overrides["?FUN_141b82a50@f4m_141b83530@@YAXPEAURegistry@1@PEAUFixedString@1@PEAURegistryEntry@1@@Z"] = _mk
    overrides["FUN_141b82a50"] = _mk
    overrides["?FUN_141b83860@f4m_141b7d1f0@@YAXPEAX0@Z"] = _un
    overrides["FUN_141b83860"] = _un
    # p084 (Stage 6): anon-ns GetBucketTable (FUN_141b42ef0) -> real fo4_anon symbol
    _gb = "?GetBucketTable@fo4_anon_f4blk_141b40000_2_o2_0@f4m_141b42ef0@@YAAEAVBucketTable@A0xa4725341@2@XZ"
    overrides["FUN_141b42ef0"] = _gb
    overrides["?FUN_141b42ef0@f4m_141b42fd0@@YAAEAUBucketTable@1@XZ"] = _gb
    overrides["?FUN_141b42ef0@@YAPEAUBucketTable_141b43db0@@XZ"] = _gb
    # p110: remaining GFx closure traps (anon-ns renames in aliases_all.rsp use ?A0x@)
    overrides["?FUN_141b42ef0@@YAPEAUBucketTable_141b443c0@@XZ"] = _gb
    overrides["?FUN_141b1d380@f4m_141b1d030@@YAPEAXPEAPEAX@Z"] = "??0Source@fo4_anon_f4blk_141b10000_d_o2_0@BSThreadEvent@f4m_141b1d380@@QEAA@XZ"
    overrides["?FUN_141b43c80@@YA_NAEAPEAUEntry@BSStringPool@@PEB_WG_N@Z"] = "?FindEntry@fo4_anon_f4blk_141b40000_3_o2_0@f4m_141b43c80@@YA_NAEAPEAVEntry@BSStringPool@2@PEB_WG_N@Z"
    overrides["?FUN_141b42ef0@f4m_141b43190@@YAPEAPEAVEntry@BSStringPool@1@XZ"] = _gb
    overrides["?FUN_141b42ef0@f4m_141b432d0@@YAPEAPEAUStringEntry_141b432d0@1@XZ"] = _gb
    # p085: GenerateCRC (FUN_141b106b0) + Main_InitStartCell (FUN_140d3f5c0) anon-ns overrides
    overrides["?FUN_141b106b0@f4m_141b6f1e0@@YAIAEAIPEBD_K1I@Z"] = "?GenerateCRC@BSCRC32@f4m_141b106b0@@YAIAEAIPEBD_K1I@Z"
    overrides["?FUN_140d3f5c0@f4m_140d360a0@@YA_NPEAPEAX@Z"] = "?Main_InitStartCell@fo4_anon_f4blk_140d30000_f_o2_mnipoint3_1@f4m_140d3f5c0@@YA_NAEAPEAVTESObjectCELL@2@@Z"
    # p086: MemoryManager::SpecifyMemoryLayout -> real f4g_140d0c160
    overrides["?SpecifyMemoryLayout@MemoryManager@f4m_141b0ee10@@IEAAXXZ"] = "?FUN_140d0c160@@YAXPEAUHeapManager@@@Z"
    # p087 (Stages 8 & 9): Main_InitRenderer + Main_InitGameData + Main_PostInitTES (recompiled w/ scope-aware anon-ns)
    overrides["?FUN_140d42310@f4m_140d360a0@@YAXPEAPEAX@Z"] = "?Main_InitRenderer@fo4_anon_f4blk_140d40000_2_o2_0@f4m_140d42310@@YAXAEAURendererInitReturn@BSGraphics@2@@Z"
    overrides["FUN_140d42310"] = "?Main_InitRenderer@fo4_anon_f4blk_140d40000_2_o2_0@f4m_140d42310@@YAXAEAURendererInitReturn@BSGraphics@2@@Z"
    overrides["?FUN_140d3eff0@f4m_140d360a0@@YAXXZ"] = "?Main_InitGameData@fo4_anon_f4blk_140d30000_e_o2_1@f4m_140d3eff0@@YAXXZ"
    overrides["FUN_140d3eff0"] = "?Main_InitGameData@fo4_anon_f4blk_140d30000_e_o2_1@f4m_140d3eff0@@YAXXZ"
    overrides["FUN_140d3e910"] = "?Main_PostInitTES@fo4_anon_f4blk_140d30000_e_o2_0@f4m_140d3e910@@YAXXZ"
    # p088 (Stage 10): Renderer::Init + PerformGameReset
    overrides["?Init@Renderer@BSGraphics@f4m_140d42310@@QEAAXAEBURendererInitOSData@23@AEBUApplicationWindowProperties@23@AEAURendererInitReturn@23@@Z"] = "?Init@Renderer@BSGraphics@@QEAAXAEBURendererInitOSData@2@AEBUApplicationWindowProperties@2@AEAURendererInitReturn@2@@Z"
    overrides["?PerformGameReset@Main@f4m_140d36d50@@QEAAXXZ"] = "?PerformGameReset@Main@f4m_140d3b800@@QEAAXXZ"
    # p089 (Stage 10): Renderer::Begin + FUN_141d0b390 + FUN_141d0b3b0
    overrides["?Begin@Renderer@BSGraphics@f4m_140d42310@@QEAAXI@Z"] = "?Begin@Renderer@BSGraphics@f4m_141d0b420@@QEAAXI@Z"
    overrides["?FUN_141d0b390@f4m_140d42310@@YAXPEAVRenderer@BSGraphics@1@@Z"] = "?FUN_141d0b390@f4m_141d0b390@@YAXPEAUObject@1@@Z"
    overrides["?FUN_141d0b3b0@f4m_140d42310@@YAXPEAVRenderer@BSGraphics@1@@Z"] = "?FUN_141d0b3b0@f4m_141d0b3b0@@YAXPEAUObject@1@@Z"
    # p092: Main ctor, Main_InitPlayerStart, InitializeStaticServices, JobSystem, FUN_141b4ec90
    overrides["?FUN_140d35c10@f4m_140d360a0@@YAPEAUGameMain_FUN@1@PEAX00@Z"] = "??0Main@f4m_140d35c10@@QEAA@PEAUHWND__@@PEAUHINSTANCE__@@@Z"
    overrides["?FUN_140d3f900@f4m_140d360a0@@YAXPEAX@Z"] = "?Main_InitPlayerStart@fo4_anon_f4blk_140d30000_f_o2_0@f4m_140d3f900@@YAXPEAVTESObjectCELL@2@@Z"
    overrides["?FUN_140d3ce10@f4m_140d360a0@@YAXXZ"] = "?InitializeStaticServices@f4m_140d3ce10@@YAXXZ"
    overrides["?FUN_140d3c5a0@f4m_140d360a0@@YAXPEAUGameMain_FUN@1@_N@Z"] = "?FUN_140d3c5a0@f4m_140d3c5a0@@YAXPEAUDebugOutput_140d3c5a0@1@E@Z"
    overrides["?FUN_141b4ec90@f4m_140d360a0@@YAXPEAX0HH@Z"] = "?FUN_141b4ec90@f4m_141b4ec90@@YAPEAXPEAX00_N@Z"
    overrides["?FUN_141b50690@f4m_140d360a0@@YAXHHH@Z"] = "?FUN_141b50690@JobSystem@f4m_141b50690@@QEAAXII@Z"
    overrides["?FUN_141b50720@f4m_140d360a0@@YAXP6AXXZ@Z"] = "?FUN_141b50720@f4m_141b50720@@YAXPEAX@Z"
    overrides["?FUN_141b50730@f4m_140d360a0@@YAXP6AXXZ@Z"] = "?FUN_141b50730@f4m_141b50730@@YAXPEAX@Z"
    overrides["?FUN_141b48000@f4m_140d360a0@@YAX_N@Z"] = "?FUN_141b48000@f4m_141b48000@@YAX_N@Z"
    # p093: final 5 GameInit units -> 126/129 (97.7%)
    overrides["?FUN_1406a2d10@f4m_140d360a0@@YAPEAXPEAX@Z"] = "?FUN_1406a2d10@f4m_1406a2d10@@YA_K_K@Z"
    overrides["?FUN_1401375a0@f4m_140d360a0@@YAXXZ"] = "?InitSDM@TESModelDB@f4m_1401375a0@@YAXXZ"
    overrides["?FUN_141b62e60@f4m_140d360a0@@YAPEAXPEAXH@Z"] = "FUN_141b62e60"
    overrides["?FUN_142860570@f4m_140d360a0@@YAX_N@Z"] = "?FUN_142860570@f4m_142860570@@YAXD@Z"
    overrides["?FUN_142485670@f4m_140d360a0@@YAXPEAURenderer_FUN@1@@Z"] = "FUN_142485670"
    overrides["?FUN_140d3e910@f4m_140d3eff0@@YAXXZ"] = "?Main_PostInitTES@fo4_anon_f4blk_140d30000_e_o2_0@f4m_140d3e910@@YAXXZ"
    # p095: Main_RegisterResourceArchives + DynamicNavmesh
    overrides["?FUN_140d3f290@f4m_140d3eff0@@YAXXZ"] = "?Main_RegisterResourceArchives@fo4_anon_f4blk_140d30000_f_f4_0@f4m_140d3f290@@YAXXZ"
    overrides["?FUN_1424d6990@f4m_140d3eff0@@YA_J_J@Z"] = "??0DynamicNavmesh@@QEAA@XZ"
    # p096: CharacterCollisionHandler ctor + MovementAvoidanceManager ctor -> Main_InitGameData 25/25
    overrides["?FUN_140f244f0@f4m_140d3eff0@@YA_J_J@Z"] = "?FUN_140f244f0@f4m_140f244f0@@YAPEAUCharacterCollisionHandler@1@PEAU21@@Z"
    overrides["?FUN_140f24d10@f4m_140d3eff0@@YA_J_J@Z"] = "??0MovementAvoidanceManager@f4m_140f24d10@@QEAA@XZ"
    # p097: MainLoop 6 traps -> real implementations
    overrides["?StopTimer@BSSystemMonitor@f4m_140d36d50@@SAXW4TIMER@12@@Z"] = "?FUN_142926de0@f4m_142926de0@@YAXH@Z"
    overrides["?StartTimer@BSSystemMonitor@f4m_140d36d50@@SAXW4TIMER@12@@Z"] = "?FUN_142926d80@f4m_142926d80@@YAXH@Z"
    overrides["?Run_WindowsMessageLoop@Main@f4m_140d36d50@@QEAAXXZ"] = "?Run_WindowsMessageLoop@Main@f4m_140d38b40@@QEAAXXZ"
    overrides["?ResetInputTime@BSIdleInputWatcher@f4m_140d36d50@@QEAAXXZ"] = "?FUN_1409e6090@f4m_1409e6090@@YAXPEAUTickStampOwner@1@@Z"
    overrides["?QGeometryListCullingProcess@DrawWorld@f4m_140d36d50@@YAPEAVBSGeometryListCullingProcess@2@XZ"] = "?FUN_142857720@f4m_142857720@@YAPEAXXZ"
    overrides["?ClearSunQueries@BSShaderAccumulator@f4m_140d36d50@@QEAAXXZ"] = "?FUN_14282ee40@f4m_14282ee40@@YAXPEAUHandleOwner_14282ee40@1@@Z"
    # p098: Main_InitStartCell 14 traps -> real implementations
    overrides["?CancelMasterFileLoads@TES@f4m_140d3f5c0@@QEAAXXZ"] = "?FUN_1400f9310@f4m_1400f9310@@YAXXZ"
    overrides["?ResumeMasterFileLoads@TES@f4m_140d3f5c0@@QEAAXXZ"] = "?FUN_1400f9340@f4m_1400f9340@@YAXXZ"
    overrides["?GetExtCellDataFromFileByEditorID@TESDataHandler@f4m_140d3f5c0@@QEAAPEAVTESWorldSpace@2@PEBDAEAH1@Z"] = "?GetExtCellDataFromFileByEditorID@TESDataHandler@f4m_140112fb0@@QEAAPEAVTESWorldSpace@2@PEBDAEAH1@Z"
    overrides["?ShowHUD@SendHUDMessage@f4m_140d3f5c0@@YAXXZ"] = "?ShowHUD@SendHUDMessage@f4m_140ae1f10@@YAXXZ"
    overrides["?RunStartUpQuests@BGSStoryTeller@f4m_140d3f5c0@@QEAAXXZ"] = "?RunStartUpQuests@BGSStoryTeller@@QEAAXXZ"
    overrides["?FUN_1400f7a90@f4m_140d3f5c0@@YAXPEAVTES@1@PEAVTESWorldSpace@1@_N@Z"] = "?FUN_1400f7a90@TES@f4m_1400f7a90@@QEAAXPEAUTESWorldSpace@2@_N@Z"
    overrides["?LeaveInterior@TES@f4m_140d3f5c0@@QEAAXPEBVNiPoint3@@@Z"] = "?LeaveInterior@TES@f4m_1400f8250@@QEAAXPEBVNiPoint3@@@Z"
    overrides["?GetCellFromCellCoord@TESDataHandler@f4m_140d3f5c0@@QEAAPEAVTESObjectCELL@2@HHPEAVTESWorldSpace@2@_N@Z"] = "?FUN_140113480@f4m_140113480@@YA_J_KHI_JD@Z"
    overrides["?GetFormOfTypeAtIndex@TESDataHandler@f4m_140d3f5c0@@QEAAPEAVTESForm@2@EI@Z"] = "?FUN_140112760@f4m_140112760@@YAPEAXPEAUOwner140112760@1@EI@Z"
    overrides["?FUN_140d43940@f4m_140d3f5c0@@YAXPEAVTESDataHandler@1@IAEAUFindStartingWorld@fo4_anon_f4blk_140d30000_f_o2_mnipoint3_0@1@@Z"] = "??$ForEachFormOfType@UFindStartingWorld@fo4_anon_f4blk_140d40000_3_f4_0@f4m_140d43940@@@TESDataHandler@f4m_140d43940@@QEAAXHAEAUFindStartingWorld@fo4_anon_f4blk_140d40000_3_f4_0@1@@Z"
    overrides["?LoadCell@TESWorldSpace@f4m_140d3f5c0@@QEAAPEAVTESObjectCELL@2@HH@Z"] = "?LoadCell@TESWorldSpace@@QEAAPEAVTESObjectCELL@@HH@Z"
    overrides["?InitGridCells@TES@f4m_140d3f5c0@@QEAAXAEBVNiPoint3@@_N@Z"] = "?InitGridCells@TES@f4m_1400f5600@@QEAAXAEBVNiPoint3@@_N@Z"
    overrides["?AttachAllLand3D@GridCellArray@f4m_140d3f5c0@@QEAAXXZ"] = "?AttachAllLand3D@GridCellArray@f4m_1401d3230@@QEAAXXZ"
    overrides["?LoadInterior@TES@f4m_140d3f5c0@@QEAAXPEAVTESObjectCELL@2@PEBVNiPoint3@@@Z"] = "?LoadInterior@TES@f4m_1400f7d50@@QEAAXPEAVTESObjectCELL@2@PEBVNiPoint3@@@Z"
    # p099: final 3 GameInit traps -> real implementations
    overrides["?RegisterBethesdaSceneObjectFactories@f4m_140d360a0@@YAXXZ"] = "?RegisterBethesdaSceneObjectFactories@f4m_141ce04b0@@YAXXZ"
    overrides["?FUN_14286e580@f4m_140d360a0@@YAXXZ"] = "?FUN_14286e580@f4m_14286e580@@YAXXZ"
    overrides["?FUN_141b670b0@f4m_140d360a0@@YAXXZ"] = "?FUN_141b670b0@f4m_141b670b0@@YAHXZ"

    # p101: L2 batch 1 (25 cached objs, 56 overrides)
    overrides["?AttachToWorld@TESObjectCELL@f4m_1400f7d50@@QEAAXPEAVNiNode@2@@Z"] = "?AttachToWorld@TESObjectCELL@f4m_1403b1af0@@QEAAXPEAVNiNode@2@@Z"
    overrides["?AttachToWorld@TESObjectCELL@f4m_1400f8250@@QEAAXPEAVNiNode@2@@Z"] = "?AttachToWorld@TESObjectCELL@f4m_1403b1af0@@QEAAXPEAVNiNode@2@@Z"
    overrides["?AttachModels@TESObjectCELL@f4m_1400f7d50@@QEAAX_N@Z"] = "?AttachModels@TESObjectCELL@f4m_1403b99d0@@QEAAX_N@Z"
    overrides["?AttachModels@TESObjectCELL@f4m_1400f8250@@QEAAX_N@Z"] = "?AttachModels@TESObjectCELL@f4m_1403b99d0@@QEAAX_N@Z"
    overrides["?GetTerrainManager@TESWorldSpace@f4m_1400f8250@@QEAAPEAVBGSTerrainManager@2@_N@Z"] = "?GetTerrainManager@TESWorldSpace@f4m_140493070@@QEAAPEAVBGSTerrainManager@2@_N@Z"
    overrides["?GetTerrainManager@TESWorldSpace@f4m_1400fb360@@QEAAPEAVBGSTerrainManager@2@_N@Z"] = "?GetTerrainManager@TESWorldSpace@f4m_140493070@@QEAAPEAVBGSTerrainManager@2@_N@Z"
    overrides["?GetSkyCell@TESWorldSpace@f4m_1400f7d50@@QEAAPEAVTESObjectCELL@2@XZ"] = "?GetSkyCell@TESWorldSpace@f4m_1404968a0@@QEAAPEAVTESObjectCELL@2@XZ"
    overrides["?GetSkyCell@TESWorldSpace@f4m_1400f8250@@QEAAPEAVTESObjectCELL@2@XZ"] = "?GetSkyCell@TESWorldSpace@f4m_1404968a0@@QEAAPEAVTESObjectCELL@2@XZ"
    overrides["?RegisterProcedureForceGreetFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureForceGreetFactory@f4m_1406e1020@@YAXXZ"
    overrides["?RegisterProcedureGuardFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureGuardFactory@f4m_1406e1ea0@@YAXXZ"
    overrides["?RegisterProcedureLockFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureLockFactory@f4m_1406e85a0@@YAXXZ"
    overrides["?RegisterProcedureUnlockFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureUnlockFactory@f4m_1406e8830@@YAXXZ"
    overrides["?RegisterProcedureSitFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureSitFactory@f4m_1406ff4f0@@YAXXZ"
    overrides["?RegisterProcedureSleepFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureSleepFactory@f4m_1406ffc70@@YAXXZ"
    overrides["?RegisterProcedureWaitFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureWaitFactory@f4m_140714120@@YAXXZ"
    overrides["?RegisterProcedureWanderFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureWanderFactory@f4m_140714f60@@YAXXZ"
    overrides["?ForceUpdateAllObstacles@NavMeshObstacleManager@f4m_1400f7d50@@QEAAXXZ"] = "?ForceUpdateAllObstacles@NavMeshObstacleManager@f4m_140757fe0@@QEAAXXZ"
    overrides["?ForceUpdateAllObstacles@NavMeshObstacleManager@f4m_1400f8250@@QEAAXXZ"] = "?ForceUpdateAllObstacles@NavMeshObstacleManager@f4m_140757fe0@@QEAAXXZ"
    overrides["?FUN_140832340@f4m_140d36e50@@YAXXZ"] = "?FUN_140832340@f4m_140832340@@YAXXZ"
    overrides["?FUN_1408323b0@f4m_140d38e60@@YAXM@Z"] = "?FUN_1408323b0@f4m_1408323b0@@YAXM@Z"
    overrides["?FUN_1409c1640@f4m_140d3e910@@YAXXZ"] = "?FUN_1409c1640@f4m_1409c1640@@YAXXZ"
    overrides["?FUN_1409c1680@f4m_140d36e50@@YAXXZ"] = "?FUN_1409c1680@f4m_1409c1680@@YAXXZ"
    overrides["?FUN_1409c43d0@f4m_140d3e910@@YAXXZ"] = "?FUN_1409c43d0@f4m_1409c43d0@@YAXXZ"
    overrides["?FUN_1409c4430@f4m_140d36e50@@YAXXZ"] = "?FUN_1409c4430@f4m_1409c4430@@YAXXZ"
    overrides["?FUN_1409dd2e0@f4m_140d3e910@@YAXXZ"] = "?FUN_1409dd2e0@f4m_1409dd2e0@@YAXXZ"
    overrides["?FUN_1409dd310@f4m_140d36e50@@YAXXZ"] = "?FUN_1409dd310@f4m_1409dd310@@YAXXZ"
    overrides["?FUN_1409fd130@f4m_140d36e50@@YAXXZ"] = "?FUN_1409fd130@f4m_1409fd130@@YAXXZ"
    overrides["?FUN_1409fd170@f4m_140d38e60@@YAXXZ"] = "?FUN_1409fd170@f4m_1409fd170@@YAXXZ"
    overrides["?ChangeProcessLevelTempList@ProcessLists@f4m_140d3b800@@QEAAXXZ"] = "?ChangeProcessLevelTempList@ProcessLists@f4m_140f03c70@@QEAAXXZ"
    overrides["?ChangeProcessLevelTempList@ProcessLists@f4m_140d3c220@@QEAAXXZ"] = "?ChangeProcessLevelTempList@ProcessLists@f4m_140f03c70@@QEAAXXZ"
    overrides["?ProcessInitPackageLocationsQueue@ProcessLists@f4m_1400f7d50@@QEAAXXZ"] = "?ProcessInitPackageLocationsQueue@ProcessLists@f4m_140f05d90@@QEAAXXZ"
    overrides["?ProcessInitPackageLocationsQueue@ProcessLists@f4m_1400f8250@@QEAAXXZ"] = "?ProcessInitPackageLocationsQueue@ProcessLists@f4m_140f05d90@@QEAAXXZ"
    overrides["?ProcessInitPackageLocationsQueue@ProcessLists@f4m_140d3b800@@QEAAXXZ"] = "?ProcessInitPackageLocationsQueue@ProcessLists@f4m_140f05d90@@QEAAXXZ"
    overrides["?ProcessInitPackageLocationsQueue@ProcessLists@f4m_140d3c220@@QEAAXXZ"] = "?ProcessInitPackageLocationsQueue@ProcessLists@f4m_140f05d90@@QEAAXXZ"
    overrides["?FUN_140f5fa80@f4m_140d3e910@@YAXXZ"] = "?FUN_140f5fa80@f4m_140f5fa80@@YAXXZ"
    overrides["?FUN_140f5fb20@f4m_140d36e50@@YAXXZ"] = "?FUN_140f5fb20@f4m_140f5fb20@@YAXXZ"
    overrides["?FUN_14125be60@f4m_140d3ce10@@YAXXZ"] = "?FUN_14125be60@f4m_14125be60@@YAXXZ"
    overrides["?FUN_14125bf90@f4m_140d38e60@@YAXXZ"] = "?FUN_14125bf90@f4m_14125bf90@@YAXXZ"
    overrides["?GetExecutableDirectory@f4m_140112fb0@@YA_NPEAD_K@Z"] = "?GetExecutableDirectory@f4m_141b3e6a0@@YA_NPEAD_K@Z"
    overrides["?RemoveDotDots@NiPath@f4m_140112fb0@@YAXPEAD@Z"] = "?RemoveDotDots@NiPath@f4m_141b3e3b0@@YAXPEAD@Z"
    overrides["?FUN_14204a950@f4m_140b04c70@@YAPEAXXZ"] = "?FUN_14204a950@f4m_14204a950@@YAPEAXXZ"
    overrides["?FUN_14204af50@f4m_140d38e60@@YAPEAXXZ"] = "?FUN_14204af50@f4m_14204af50@@YAPEAXXZ"
    overrides["?FUN_14204b6d0@f4m_140d38e60@@YAPEAXXZ"] = "?FUN_14204b6d0@f4m_14204b6d0@@YAPEAXXZ"
    overrides["?FUN_14204b970@f4m_140d38e60@@YAPEAXXZ"] = "?FUN_14204b970@f4m_14204b970@@YAPEAXXZ"
    overrides["?FUN_14204b9d0@f4m_140d38e60@@YAPEAXXZ"] = "?FUN_14204b9d0@f4m_14204b9d0@@YAPEAXXZ"
    overrides["?FUN_14204c0f0@f4m_140d38e60@@YAPEAXXZ"] = "?FUN_14204c0f0@f4m_14204c0f0@@YAPEAXXZ"
    overrides["?FUN_14204c450@f4m_140d38e60@@YAPEAXXZ"] = "?FUN_14204c450@f4m_14204c450@@YAPEAXXZ"
    overrides["?FUN_14204c4b0@f4m_140bc5fb0@@YAPEAXXZ"] = "?FUN_14204c4b0@f4m_14204c4b0@@YAPEAXXZ"
    overrides["?CancelCurrentPathsAndPause@BSPathManager@f4m_140d3b800@@QEAAXXZ"] = "?CancelCurrentPathsAndPause@BSPathManager@f4m_1424a51c0@@QEAAXXZ"
    overrides["?Resume@BSPathManager@f4m_140d3b800@@QEAAXXZ"] = "?Resume@BSPathManager@f4m_1424a5150@@QEAAXXZ"
    overrides["?SetPortalGraph@ShadowSceneNode@f4m_1400f7d50@@QEAAXPEAVBSPortalGraph@2@@Z"] = "?SetPortalGraph@ShadowSceneNode@f4m_142813310@@QEAAXPEAVBSPortalGraph@2@@Z"
    overrides["?SetPortalGraph@ShadowSceneNode@f4m_1400f8250@@QEAAXPEAVBSPortalGraph@2@@Z"] = "?SetPortalGraph@ShadowSceneNode@f4m_142813310@@QEAAXPEAVBSPortalGraph@2@@Z"
    overrides["?FUN_1428c5210@f4m_14289c2b0@@YAXXZ"] = "?FUN_1428c5210@f4m_1428c5210@@YAXXZ"
    overrides["?FUN_1428c5880@f4m_14289c2b0@@YAXXZ"] = "?FUN_1428c5880@f4m_1428c5880@@YAXXZ"
    overrides["?FUN_1428c5f40@f4m_14289c2b0@@YAXXZ"] = "?FUN_1428c5f40@f4m_1428c5f40@@YAXXZ"
    overrides["?Open@BSFile@f4m_140112fb0@@UEAA_N_N0@Z"] = "?Open@BSFile@f4m_141b55170@@UEAA_N_N0@Z"
    # p102: L2 batch 2 (110 cached objs, 107 overrides)
    overrides["?RegisterProcedureRangeFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureRangeFactory@f4m_140017a80@@YAXXZ"
    overrides["??0BGSAnimationSubGraphDataSingleton@f4m_140802eb0@@QEAA@XZ"] = "??0BGSAnimationSubGraphDataSingleton@f4m_140030140@@QEAA@XZ"
    overrides["?FormatBSString@f4m_14061ad70@@YAHPEAVBSString@1@PEBDZZ"] = "?FormatBSString@f4m_14006e490@@YAHPEAVBSString@1@PEBDZZ"
    overrides["?IsFileQueuedForCell@ModelLoader@f4m_1400f8250@@QEAA_NPEAVTESObjectCELL@2@_N@Z"] = "?IsFileQueuedForCell@ModelLoader@f4m_1400e51a0@@QEAA_NPEAVTESObjectCELL@2@_N@Z"
    overrides["?ClearTransitionCells@TES@f4m_140d3b800@@QEAAXXZ"] = "?ClearTransitionCells@TES@f4m_1400f6fc0@@QEAAXXZ"
    overrides["?UpdateGridLights@TES@f4m_1400f8250@@QEAAXXZ"] = "?UpdateGridLights@TES@f4m_1400fad80@@QEAAXXZ"
    overrides["?PreloadDefaultModels@TES@f4m_140d3c220@@QEAAXXZ"] = "?PreloadDefaultModels@TES@f4m_1400fd390@@QEAAXXZ"
    overrides["?UpdateAutoCalcNPCs@TESDataHandler@f4m_140d3b800@@QEAAXXZ"] = "?UpdateAutoCalcNPCs@TESDataHandler@f4m_14010efa0@@QEAAXXZ"
    overrides["?ClearData@TESDataHandler@f4m_140d3b800@@QEAA_NXZ"] = "?ClearData@TESDataHandler@f4m_1401170b0@@QEAA_NXZ"
    overrides["?NextForm@TESFile@f4m_140112fb0@@QEAA_N_N@Z"] = "?NextForm@TESFile@f4m_140130f70@@QEAA_N_N@Z"
    overrides["?FUN_1401d4bf0@f4m_140d36e50@@YAXXZ"] = "?FUN_1401d4bf0@f4m_1401d4bf0@@YAXXZ"
    overrides["?FUN_1401e1120@f4m_140d3e910@@YAXXZ"] = "?FUN_1401e1120@f4m_1401e1120@@YAXXZ"
    overrides["?FUN_1401e8120@f4m_140d36e50@@YAXXZ"] = "?FUN_1401e8120@f4m_1401e8120@@YAXXZ"
    overrides["?InitDebris@NVFlex@f4m_140267d70@@YAXXZ"] = "?InitDebris@NVFlex@f4m_14025e360@@YAXXZ"
    overrides["?FUN_1402681b0@f4m_140d38e60@@YAXXZ"] = "?FUN_1402681b0@f4m_1402681b0@@YAXXZ"
    overrides["??0FlexThread@NVFlex@f4m_140267d70@@QEAA@XZ"] = "??0FlexThread@NVFlex@f4m_140269db0@@QEAA@XZ"
    overrides["??0Simulation@NVFlex@f4m_140267d70@@QEAA@XZ"] = "??0Simulation@NVFlex@f4m_14026b220@@QEAA@XZ"
    overrides["?FUN_14037a170@f4m_140d36e50@@YAXXZ"] = "?FUN_14037a170@f4m_14037a170@@YAXXZ"
    overrides["?FUN_1403a61c0@f4m_140d36e50@@YAXXZ"] = "?FUN_1403a61c0@f4m_1403a61c0@@YAXXZ"
    overrides["?GetEncounterZone@TESObjectCELL@f4m_1400f7d50@@QEAAPEAVBGSEncounterZone@2@XZ"] = "?GetEncounterZone@TESObjectCELL@f4m_1403b3400@@QEAAPEAVBGSEncounterZone@2@XZ"
    overrides["?RegisterCombinedObjectVisibility@TESObjectCELL@f4m_1400f8250@@QEAAXXZ"] = "?RegisterCombinedObjectVisibility@TESObjectCELL@f4m_1403b46b0@@QEAAXXZ"
    overrides["?RemoveReference@TESObjectCELL@f4m_140d3b800@@QEAAXPEAVTESObjectREFR@2@@Z"] = "?RemoveReference@TESObjectCELL@f4m_1403b6420@@QEAAXPEAVTESObjectREFR@2@@Z"
    overrides["?LoadAllTempData@TESObjectCELL@f4m_1400f7d50@@QEAA_NXZ"] = "?LoadAllTempData@TESObjectCELL@f4m_1403bd6a0@@QEAA_NXZ"
    overrides["?SkipVisibleDistantFadeForLoadedCells@TESObjectCELL@f4m_1400fb360@@SAXXZ"] = "?SkipVisibleDistantFadeForLoadedCells@TESObjectCELL@f4m_1403be790@@SAXXZ"
    overrides["?FUN_1403de9e0@f4m_140d38e60@@YAX_N@Z"] = "?FUN_1403de9e0@f4m_1403de9e0@@YAX_N@Z"
    overrides["?InitScripts@TESObjectREFR@f4m_140d3b800@@QEAAXXZ"] = "?InitScripts@TESObjectREFR@f4m_1403fda00@@QEAAXXZ"
    overrides["?FUN_1404e1630@f4m_140d38e60@@YAXXZ"] = "?FUN_1404e1630@f4m_1404e1630@@YAXXZ"
    overrides["?SetText@Script@f4m_14125b4a0@@QEAAXPEBD@Z"] = "?SetText@Script@f4m_1404e2250@@QEAAXPEBD@Z"
    overrides["?FUN_1404e5190@f4m_140d38e60@@YAXXZ"] = "?FUN_1404e5190@f4m_1404e5190@@YAXXZ"
    overrides["?FUN_1405687d0@f4m_140d36e50@@YAXXZ"] = "?FUN_1405687d0@f4m_1405687d0@@YAXXZ"
    overrides["?FUN_14057aaf0@f4m_140d36e50@@YAXXZ"] = "?FUN_14057aaf0@f4m_14057aaf0@@YAXXZ"
    overrides["??0TESIdleManager@f4m_1400fdfd0@@QEAA@XZ"] = "??0TESIdleManager@f4m_1405aa120@@QEAA@XZ"
    overrides["?FUN_14061afb0@f4m_140d36e50@@YAXXZ"] = "?FUN_14061afb0@f4m_14061afb0@@YAXXZ"
    overrides["?SetMode@Sky@f4m_1400f8250@@QEAAXW4SKY_MODE@12@@Z"] = "?SetMode@Sky@f4m_14064d320@@QEAAXW4SKY_MODE@12@@Z"
    overrides["??0PendingCustomizationPool@f4m_140678580@@QEAA@XZ"] = "??0PendingCustomizationPool@f4m_14067caf0@@QEAA@XZ"
    overrides["??0BSFaceGenModelMap@f4m_140678580@@QEAA@XZ"] = "??0BSFaceGenModelMap@f4m_14067fec0@@QEAA@XZ"
    overrides["?FUN_1406b54b0@f4m_140d36e50@@YAXXZ"] = "?FUN_1406b54b0@f4m_1406b54b0@@YAXXZ"
    overrides["?RegisterProcedureDoneFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureDoneFactory@f4m_1406c0d90@@YAXXZ"
    overrides["?RegisterProcedureAcquireFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureAcquireFactory@f4m_1406c1df0@@YAXXZ"
    overrides["?RegisterProcedureActivateFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureActivateFactory@f4m_1406c3b90@@YAXXZ"
    overrides["?RegisterProcedureDialogueFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureDialogueFactory@f4m_1406c8330@@YAXXZ"
    overrides["?RegisterProcedureDialogueActivateFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureDialogueActivateFactory@f4m_1406c99d0@@YAXXZ"
    overrides["?RegisterProcedureEatFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureEatFactory@f4m_1406cbdf0@@YAXXZ"
    overrides["?RegisterProcedureEscortFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureEscortFactory@f4m_1406cd690@@YAXXZ"
    overrides["?RegisterProcedureFindFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureFindFactory@f4m_1406d2260@@YAXXZ"
    overrides["?RegisterProcedureFleeFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureFleeFactory@f4m_1406d3dd0@@YAXXZ"
    overrides["?RegisterProcedureFlightGrabFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureFlightGrabFactory@f4m_1406d8a70@@YAXXZ"
    overrides["?RegisterProcedureFollowFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureFollowFactory@f4m_1406daa00@@YAXXZ"
    overrides["?RegisterProcedureFollowToFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureFollowToFactory@f4m_1406db000@@YAXXZ"
    overrides["?RegisterProcedureGuardAreaFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureGuardAreaFactory@f4m_1406e2290@@YAXXZ"
    overrides["?RegisterProcedureHoldPositionFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureHoldPositionFactory@f4m_1406e4040@@YAXXZ"
    overrides["?RegisterProcedureHoverFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureHoverFactory@f4m_1406e5520@@YAXXZ"
    overrides["?RegisterProcedureKeepAnEyeOnFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureKeepAnEyeOnFactory@f4m_1406e7040@@YAXXZ"
    overrides["?RegisterProcedureOrbitFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureOrbitFactory@f4m_1406ea5a0@@YAXXZ"
    overrides["?RegisterProcedurePatrolFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedurePatrolFactory@f4m_1406ec650@@YAXXZ"
    overrides["?FUN_1406f25b0@f4m_1406b2eb0@@YAXXZ"] = "?FUN_1406f25b0@f4m_1406f25b0@@YAXXZ"
    overrides["?RegisterProcedureSandboxFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureSandboxFactory@f4m_1406f40b0@@YAXXZ"
    overrides["?RegisterProcedureSayFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureSayFactory@f4m_1406fe100@@YAXXZ"
    overrides["?RegisterProcedureTravelFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureTravelFactory@f4m_140702510@@YAXXZ"
    overrides["?RegisterProcedureUseIdleMarkerFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureUseIdleMarkerFactory@f4m_140709700@@YAXXZ"
    overrides["?RegisterProcedureUseMagicFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureUseMagicFactory@f4m_14070bb60@@YAXXZ"
    overrides["?RegisterProcedureUseWeaponFactory@f4m_1406b2eb0@@YAXXZ"] = "?RegisterProcedureUseWeaponFactory@f4m_14070f1d0@@YAXXZ"
    overrides["?UnloadAll@BGSTerrainManager@f4m_140d3b800@@QEAAX_N0@Z"] = "?UnloadAll@BGSTerrainManager@f4m_1407c2490@@QEAAX_N0@Z"
    overrides["?DisableWaterSystem@TESWaterSystem@f4m_140d3b800@@QEAA_N_N0@Z"] = "?DisableWaterSystem@TESWaterSystem@f4m_1407e0260@@QEAA_N_N0@Z"
    overrides["??0BGSSynchronizedAnimationManager@f4m_140802eb0@@QEAA@XZ"] = "??0BGSSynchronizedAnimationManager@f4m_140810500@@QEAA@XZ"
    overrides["?FUN_1408411a0@f4m_140d36e50@@YAXXZ"] = "?FUN_1408411a0@f4m_1408411a0@@YAXXZ"
    overrides["?FUN_140c8c570@f4m_140d38e60@@YAXXZ"] = "?FUN_140c8c570@f4m_140c8c570@@YAXXZ"
    overrides["?InitSky@Main@f4m_140d3c220@@SAXXZ"] = "?InitSky@Main@f4m_140d3c380@@SAXXZ"
    overrides["?Instantiate@TaskQueueInterface@f4m_140d35c10@@SAXAEAVBSPackedTaskQueue@2@0@Z"] = "?Instantiate@TaskQueueInterface@f4m_140d60200@@SAXAEAVBSPackedTaskQueue@2@0@Z"
    overrides["?ReAddLights@PlayerCharacter@f4m_1400f8250@@QEAAXXZ"] = "?ReAddLights@PlayerCharacter@f4m_140eb12e0@@QEAAXXZ"
    overrides["?FUN_140f99270@f4m_140f90350@@YAXXZ"] = "?FUN_140f99270@f4m_140f99270@@YAXXZ"
    overrides["??0VATSCommand@f4m_140fdfb40@@QEAA@XZ"] = "??0VATSCommand@f4m_140fdf800@@QEAA@XZ"
    overrides["?SetMode@VATS@f4m_140d3b800@@QEAAXW4VATS_MODE_ENUM@12@@Z"] = "?SetMode@VATS@f4m_140fe0780@@QEAAXW4VATS_MODE_ENUM@12@@Z"
    overrides["?ClearVATSActors@VATS@f4m_140d3b800@@QEAAXXZ"] = "?ClearVATSActors@VATS@f4m_140fe06c0@@QEAAXXZ"
    overrides["?FUN_1412a7e40@f4m_140d3c5a0@@YAXPEAX@Z"] = "?FUN_1412a7e40@f4m_1412a7e40@@YAXPEAX@Z"
    overrides["?ShowFaderMenu@SendUIMessage@f4m_1400fb360@@YAX_N0M0MPEAVIFadeDoneCallback@2@0I@Z"] = "?ShowFaderMenu@SendUIMessage@f4m_1412b9410@@YAX_N0M0MPEAVIFadeDoneCallback@2@0I@Z"
    overrides["??0GameVM@f4m_140d3b800@@QEAA@XZ"] = "??0GameVM@f4m_141370d60@@QEAA@XZ"
    overrides["??0AnimationClipDataSingleton@f4m_140802eb0@@QEAA@XZ"] = "??0AnimationClipDataSingleton@f4m_14160e050@@QEAA@XZ"
    overrides["?InitSDM@AnimationSpeedInformationConcreteClasses@f4m_140802eb0@@YAXXZ"] = "?InitSDM@AnimationSpeedInformationConcreteClasses@f4m_1416eecb0@@YAXXZ"
    overrides["?SharedObject_EnsureCreated@f4m_140802eb0@@YAXXZ"] = "?SharedObject_EnsureCreated@f4m_141717820@@YAXXZ"
    overrides["?BShkVisibilityControllerForceRef@f4m_140802eb0@@YAXXZ"] = "?BShkVisibilityControllerForceRef@f4m_14171c1b0@@YAXXZ"
    overrides["?FUN_141ac9a70@f4m_140d36e50@@YAPEAXXZ"] = "?FUN_141ac9a70@f4m_141ac9a70@@YAPEAXXZ"
    overrides["?KillAll@BSAudioManager@f4m_140d3b800@@QEAAX_N_K@Z"] = "?KillAll@BSAudioManager@f4m_141aca9c0@@QEAAX_N_K@Z"
    overrides["?Initialize@BSTaskJobber@f4m_141cf6190@@QEAA_NAEBVBSFixedString@2@0EI_N@Z"] = "?Initialize@BSTaskJobber@f4m_141b60c80@@QEAA_NAEBVBSFixedString@2@0EI_N@Z"
    overrides["?SetPerFrameConstants@Renderer@BSGraphics@f4m_141d0b420@@QEAAXXZ"] = "?SetPerFrameConstants@Renderer@BSGraphics@f4m_141d11160@@QEAAXXZ"
    overrides["?UnregisterCharacterForNextUpdate@bhkWorld@f4m_140d3b800@@QEAA_NAEAVbhkCharacterController@2@@Z"] = "?UnregisterCharacterForNextUpdate@bhkWorld@f4m_141d72370@@QEAA_NAEAVbhkCharacterController@2@@Z"
    overrides["?InitializeHavokSystem@f4m_140633270@@YAXXZ"] = "?InitializeHavokSystem@f4m_141dbacf0@@YAXXZ"
    overrides["?ProcessMessages@UI@f4m_1400fb360@@QEAAXXZ"] = "?ProcessMessages@UI@f4m_142042430@@QEAAXXZ"
    overrides["??0MoviePlayer@f4m_140d1d310@@QEAA@XZ"] = "??0MoviePlayer@f4m_142483c00@@QEAA@XZ"
    overrides["?InitSDM@BSMusicManager@f4m_140d35c10@@YAXXZ"] = "?InitSDM@BSMusicManager@f4m_142486d60@@YAXXZ"
    overrides["?FUN_1424c2210@f4m_140767f70@@YAXXZ"] = "?FUN_1424c2210@f4m_1424c2210@@YAXXZ"
    overrides["??1DynamicNavmesh@f4m_140d3b800@@QEAA@XZ"] = "??1DynamicNavmesh@f4m_1424d6ab0@@QEAA@XZ"
    overrides["?FUN_1427acf10@f4m_14289c2b0@@YAXXZ"] = "?FUN_1427acf10@f4m_1427acf10@@YAXXZ"
    overrides["?Update@MultiCellVisibilityData@BSPrecomputedVisibility@f4m_1400f7d50@@QEAAX_N@Z"] = "?Update@MultiCellVisibilityData@BSPrecomputedVisibility@f4m_1427af6c0@@QEAAX_N@Z"
    overrides["?FUN_1427d70e0@f4m_140d38e60@@YAXM@Z"] = "?FUN_1427d70e0@f4m_1427d70e0@@YAXM@Z"
    overrides["?ProcessQueuedLights@ShadowSceneNode@f4m_1400f7d50@@QEAAXPEAVBSCullingProcess@2@@Z"] = "?ProcessQueuedLights@ShadowSceneNode@f4m_1428101e0@@QEAAXPEAVBSCullingProcess@2@@Z"
    overrides["?RemoveAllLights@ShadowSceneNode@f4m_1400f8250@@QEAAXXZ"] = "?RemoveAllLights@ShadowSceneNode@f4m_142810740@@QEAAXXZ"
    overrides["?FUN_142819450@f4m_140d36e50@@YAXXZ"] = "?FUN_142819450@f4m_142819450@@YAXXZ"
    overrides["?FUN_1428273a0@f4m_14289c2b0@@YAXXZ"] = "?FUN_1428273a0@f4m_1428273a0@@YAXXZ"
    overrides["??0BSShaderAccumulator@f4m_1401e8040@@QEAA@W4BATCHRENDERER_CREATION_MODE@1@@Z"] = "??0BSShaderAccumulator@f4m_14282cc00@@QEAA@W4BATCHRENDERER_CREATION_MODE@1@@Z"
    overrides["?FUN_14283ae00@f4m_14289c2b0@@YAXXZ"] = "?FUN_14283ae00@f4m_14283ae00@@YAXXZ"
    overrides["?Init@DrawWorld@f4m_140d35c10@@YAXXZ"] = "?Init@DrawWorld@f4m_14284d1a0@@YAXXZ"
    overrides["?FUN_14287d620@f4m_14289c2b0@@YAXXZ"] = "?FUN_14287d620@f4m_14287d620@@YAXXZ"
    overrides["?FUN_142884fd0@f4m_14289c2b0@@YAXXZ"] = "?FUN_142884fd0@f4m_142884fd0@@YAXXZ"
    overrides["?FUN_14289c380@f4m_140d36e50@@YAXXZ"] = "?FUN_14289c380@f4m_14289c380@@YAXXZ"
    overrides["?FUN_1428c4b50@f4m_14289c2b0@@YAXXZ"] = "?FUN_1428c4b50@f4m_1428c4b50@@YAXXZ"
    overrides["?FUN_1428c6560@f4m_14289c2b0@@YAXXZ"] = "?FUN_1428c6560@f4m_1428c6560@@YAXXZ"
    # p103: compile 8 source units for 10 source_uncompiled L2 traps
    overrides["??0BSFile@f4m_140112fb0@@QEAA@PEBDW4OpenMode@NiFile@1@_K_N@Z"] = "??0BSFile@f4m_141b54c50@@QEAA@PEBDW4OpenMode@NiFile@1@_K_N@Z"
    overrides["?DoLoadControlMapFile@ControlMap@f4m_141b27830@@IEAAXPEBD@Z"] = "?DoLoadControlMapFile@ControlMap@f4m_141b2a1d0@@IEAAXPEBD@Z"
    overrides["?FUN_141b63170@f4m_140d38e60@@YAXH@Z"] = "?FUN_141b63170@f4m_141b63170@@YAXH@Z"
    overrides["?FUN_141d11c50@f4m_14282ee40@@YAXPEAX0@Z"] = "?FUN_141d11c50@f4m_141d11c50@@YAXPEAX0@Z"
    overrides["?GetChunkData@TESFile@f4m_140112fb0@@QEAA_NPEAXI@Z"] = "?GetChunkData@TESFile@f4m_1401317f0@@QEAA_NPEAXI@Z"
    overrides["?NextChunk@TESFile@f4m_140112fb0@@QEAA_NXZ"] = "?NextChunk@TESFile@f4m_140131730@@QEAA_NXZ"
    overrides["?Update@BGSTerrainManager@f4m_1400f8250@@QEAAXAEBVNiPoint3@@AEBW4UPDATE_TYPE@12@_N@Z"] = "?Update@BGSTerrainManager@f4m_1407c1800@@QEAAXAEBVNiPoint3@@AEBW4UPDATE_TYPE@12@_N@Z"
    overrides["?Update@BGSTerrainManager@f4m_1400fb360@@QEAAXAEBVNiPoint3@@AEBW4UPDATE_TYPE@12@_N@Z"] = "?Update@BGSTerrainManager@f4m_1407c1800@@QEAAXAEBVNiPoint3@@AEBW4UPDATE_TYPE@12@_N@Z"
    overrides["?WindowSizeChanged@Renderer@BSGraphics@f4m_141d0b420@@QEAAXI@Z"] = "?WindowSizeChanged@Renderer@BSGraphics@f4m_141d0ac00@@QEAAXI@Z"
    # p104: close no_definition L2 traps via 171 cached objs + 2 compiled units + 231 overrides
    overrides["FUN_14204cb90"] = "?AddMessage@UIMessageQueue@f4m_14204cb90@@QEAAXAEBVBSFixedString@2@W4UI_MESSAGE_TYPE@2@@Z"
    overrides["??0BSBethesdaPlatform@BSPlatform@f4m_142571ec0@@QEAA@XZ"] = "??0BSBethesdaPlatform@BSPlatform@@QEAA@XZ"
    overrides["??0BuildThread@DynamicNavmesh@@QEAA@XZ"] = "??0BuildThread@DynamicNavmesh@f4m_1424d94f0@@QEAA@XZ"
    overrides["??0PathManagerImpl@f4m_1424a48e0@@QEAA@XZ"] = "??0PathManagerImpl@@QEAA@XZ"
    overrides["??0TESObjectCELL@@QEAA@XZ"] = "??0TESObjectCELL@f4m_1403acbd0@@QEAA@XZ"
    overrides["?AddMessage@UIMessageQueue@f4m_1400fb360@@QEAAXAEBVBSFixedString@@W4UI_MESSAGE_TYPE@2@@Z"] = "?AddMessage@UIMessageQueue@f4m_14204cb90@@QEAAXAEBVBSFixedString@2@W4UI_MESSAGE_TYPE@2@@Z"
    overrides["?AssignPersistentRefsToCell@TESWorldSpace@@QEAAXPEAVTESObjectCELL@@@Z"] = "?AssignPersistentRefsToCell@TESWorldSpace@f4m_140495b00@@QEAAXPEAVTESObjectCELL@2@@Z"
    overrides["?AttachCombinedObjectArt@TESObjectCELL@f4m_1400f7d50@@QEAAXXZ"] = "?AttachCombinedObjectArt@TESObjectCELL@@QEAAXXZ"
    overrides["?ClearPreCalcedData@TESObjectCELL@@QEAAXXZ"] = "?ClearPreCalcedData@TESObjectCELL@f4m_1403bcfc0@@QEAAXXZ"
    overrides["?CreateCellData@TESObjectCELL@@QEAAXXZ"] = "?CreateCellData@TESObjectCELL@f4m_1403aff30@@QEAAXXZ"
    overrides["?Detach@TESObjectCELL@f4m_1400f7d50@@QEAAX_N0@Z"] = "?Detach@TESObjectCELL@@QEAAX_N0@Z"
    overrides["?Detach@TESObjectCELL@f4m_1400f8250@@QEAAX_N0@Z"] = "?Detach@TESObjectCELL@@QEAAX_N0@Z"
    overrides["?FindCellInFile@TESWorldSpace@@QEAA_NPEAVTESFile@@HH@Z"] = "?FindCellInFile@TESWorldSpace@f4m_140491ef0@@QEAA_NPEAVTESFile@2@HH@Z"
    overrides["?FormatFixedString260@f4m_140112fb0@@YAHPEAUFixedStringBuffer260@1@PEBDZZ"] = "?FormatFixedString260@f4m_140046b70@@YAHPEAVFixedStringBuffer260@1@PEBDZZ"
    overrides["?HandleExpiredReferences@TESObjectCELL@@QEAAXXZ"] = "?HandleExpiredReferences@TESObjectCELL@f4m_1403bbb30@@QEAAXXZ"
    overrides["?InitSDM@BSBehaviorGraphSwapSingleton@f4m_140802eb0@@SAXXZ"] = "?InitSDM@BSBehaviorGraphSwapSingleton@@SAXXZ"
    overrides["?ProcessCommand@?A0x40C95CBB@f4m_14125b4a0@@YA_NPEBDPEADI@Z"] = "?ProcessCommand@fo4_anon_f4blk_141250000_e_f4_0@f4m_14125eb80@@YA_NPEBDPEADI@Z"
    overrides["?ReplicateDirTo@SDirectory2@BSResource@@YAXAEBUID@2@0_NI@Z"] = "?ReplicateDirTo@SDirectory2@BSResource@f4m_141b721a0@@YAXAEBUID@23@0_NI@Z"
    overrides["?ResetWindow@Renderer@BSGraphics@f4m_141d0b420@@QEAAXI@Z"] = "?ResetWindow@Renderer@BSGraphics@@QEAAXI@Z"
    overrides["FUN_140152150"] = "?FUN_140152150@TESForm@f4m_140152150@@QEAAXXZ"
    overrides["FUN_140172010"] = "?FUN_140172010@f4m_140172010@@YAXXZ"
    overrides["FUN_140172100"] = "?FUN_140172100@f4m_140172100@@YA_NXZ"
    overrides["FUN_1401751c0"] = "?FUN_1401751c0@f4m_1401751c0@@YAXXZ"
    overrides["FUN_1401ef280"] = "?FUN_1401ef280@f4m_1401ef280@@YAXXZ"
    overrides["FUN_1402ada70"] = "?FUN_1402ada70@f4m_1402ada70@@YAPEAUBGSDismembermentManager@1@PEAU21@@Z"
    overrides["FUN_140654a10"] = "?FUN_140654a10@f4m_140654a10@@YAXPEAUSelf@1@@Z"
    overrides["FUN_140694e90"] = "??0BSTreeManager_140694e90@f4m_140694e90@@QEAA@XZ"
    overrides["FUN_140694ff0"] = "?FUN_140694ff0@f4m_140694ff0@@YAXPEAUUnkObject@1@PEAX@Z"
    overrides["FUN_1407ee5b0"] = "??0BGSStoryManager@f4m_1407ee5b0@@QEAA@XZ"
    overrides["FUN_140d3e7d0"] = "?Main_InitPlayerCharacter@fo4_anon_f4g_140d3e7d0_0@@YAXXZ"
    overrides["FUN_1410840e0"] = "??0CombatManager@f4m_1410840e0@@QEAA@XZ"
    overrides["FUN_1412b3310"] = "?KillSubtitles@SubtitleManager@f4m_1412b3310@@QEAAXXZ"
    overrides["FUN_1412b9b70"] = "?SendLoadingMenuMessage@@YAXW4UI_MESSAGE_TYPE@@AEBVBSFixedString@@PEAVBGSLocation@@_N@Z"
    overrides["FUN_141cc0b30"] = "?Register@BSAttachTechniques@f4m_141cc0b30@@YA_NAEAVBSFixedString@@PEAVBSAttachTechnique@12@@Z"
    overrides["FUN_142043f30"] = "?CloseAllMenus@UI@f4m_142043f30@@QEAAXXZ"
    overrides["FUN_1427daa90"] = "?FUN_1427daa90@f4m_1427daa90@@YAXPEAUUnkObject@1@PEAX@Z"
    overrides["?FUN_140066950@f4m_140113480@@YA_K_KI@Z"] = "?FUN_140066950@TESWorldSpace_140066950@f4m_140066950@@QEBAPEAUTESObjectCELL_140066950@2@I@Z"
    overrides["?FUN_1400ff970@f4m_1400f5600@@YAXPEAX_N@Z"] = "?ReloadGridCells@TES@f4m_1400ff970@@QEAAX_N@Z"
    overrides["?FUN_140113b30@f4m_1400f7a90@@YAXPEAX0@Z"] = "?LoadCell@TES@f4m_140113b30@@QEAAXPEAVTESObjectCELL@2@@Z"
    overrides["?FUN_140152eb0@f4m_140112fb0@@YAPEAVTESForm@@PEBD@Z"] = "FUN_140152eb0"
    overrides["?FUN_1401819f0@f4m_140d38e60@@YAXPEAX@Z"] = "?FUN_1401819f0@f4m_1401819f0@@YAXPEAUObject_1401819f0@1@@Z"
    overrides["?FUN_14018c890@f4m_1400f9340@@YAXPEAX@Z"] = "?FUN_14018c890@FUN_14018c890_Object@f4m_14018c890@@QEAAXXZ"
    overrides["?FUN_1401c9f70@f4m_140fc8fa0@@YAPEAVBSClonePools@1@PEAV21@@Z"] = "??0BSClonePools@f4m_1401c9f70@@QEAA@XZ"
    overrides["?FUN_1401d2d00@f4m_140d3f900@@YAPEAUGridCell_140d3f900@1@PEAUGridCellArray@1@II@Z"] = "?FUN_1401d2d00@GridCellArray@f4m_1401d2d00@@QEBAPEAPEAVTESObjectCELL@2@II@Z"
    overrides["?FUN_1401d38a0@f4m_1400f7a90@@YAXPEAX_N@Z"] = "?FUN_1401d38a0@f4m_1401d38a0@@YAXPEAUObject@1@E@Z"
    overrides["?FUN_1401d8720@f4m_1401d6af0@@YAPEAUEntryDB1401d6af0@1@PEAX@Z"] = "??0_1401d8720_Derived@f4m_1401d8720@@QEAA@XZ"
    overrides["?FUN_1401e1130@f4m_140d36e50@@YAXXZ"] = "?KillSDM@MiscStatManager@f4m_1401e1130@@YAXXZ"
    overrides["?FUN_1401e4b30@f4m_140d38e60@@YAXXZ"] = "?Update@ScreenSplatter@f4m_1401e4b30@@SAXXZ"
    overrides["?FUN_1401e4f10@f4m_140d3e910@@YAXXZ"] = "?Init@ScreenSplatter@f4m_1401e4f10@@SAXXZ"
    overrides["?FUN_1401e51c0@f4m_140d36e50@@YAXXZ"] = "?Shutdown@ScreenSplatter@f4m_1401e51c0@@SAXXZ"
    overrides["?FUN_1401ef270@f4m_140d38e60@@YA_NXZ"] = "?FUN_1401ef270@f4m_1401ef270@@YAIXZ"
    overrides["?FUN_1402498d0@f4m_140d3e910@@YAXPEAX0@Z"] = "?FUN_1402498d0@f4m_1402498d0@@YAXPEAURegistrationLists@1@PEAX@Z"
    overrides["?FUN_1402680c0@f4m_140d38e60@@YAXM@Z"] = "?BeginFrame@NVFlex@f4m_1402680c0@@YAXM@Z"
    overrides["?FUN_1402816e0@f4m_1409c2e90@@YA_NAEAUMovementAgentFactoryTable@1@PEAUMovementAgentFactoryEntry@1@IAEBVBSFixedString@1@AEBQEBUMovementAgentCreator@1@AEAUNoOpPreviousValueFunctor@1@@Z"] = "?FUN_1402816e0@ScatterTable_1402816e0@f4m_1402816e0@@QEAA_NPEAUScatterEntry_1402816e0@2@IAEBVBSFixedString@2@AEBQEAX@Z"
    overrides["?FUN_140282470@f4m_1409c2e90@@YAAEAUMovementAgentFactory@1@XZ"] = "?QInstance@?$BSTSingletonImplicit@V?$BSTFactoryManager@VBSFixedString@f4m_140282470@@U?$IBSTCreator@VMovementAgent@f4m_140282470@@@2@$0EA@VBSTSingletonImplicit@2@@f4m_140282470@@@f4m_140282470@@SAAEAV?$BSTFactoryManager@VBSFixedString@f4m_140282470@@U?$IBSTCreator@VMovementAgent@f4m_140282470@@@2@$0EA@VBSTSingletonImplicit@2@@2@XZ"
    overrides["?FUN_140282630@f4m_1409c2e90@@YAXAEAUMovementAgentFactoryTable@1@@Z"] = "?FUN_140282630@f4m_140282630@@YAXPEAX@Z"
    overrides["?FUN_1402adad0@f4m_140d36e50@@YAXPEAX@Z"] = "?FUN_1402adad0@f4m_1402adad0@@YAXPEAUObject@1@@Z"
    overrides["?FUN_14036d3e0@f4m_141c95d60@@YAPEAEXZ"] = "?QInstance@?$BSTSingletonImplicit@VTextureIDs@BSTextureDB@f4m_14036d3e0@@@f4m_14036d3e0@@SAAEAVTextureIDs@BSTextureDB@2@XZ"
    overrides["?FUN_140372df0@f4m_1400f7a90@@YAXPEAX@Z"] = "FUN_140372df0"
    overrides["?FUN_14038ad70@f4m_140d38e60@@YAPEAXXZ"] = "?FUN_14038ad70@Factory@f4m_14038ad70@@QEAAPEAXXZ"
    overrides["?FUN_140392290@f4m_1400f9310@@YAXPEAX@Z"] = "?FUN_140392290@f4m_140392290@@YAXXZ"
    overrides["?FUN_1403bafb0@f4m_140d3f900@@YAXPEAVTESObjectCELL@1@PEAUNiPoint3_140d3f900@1@1_N@Z"] = "?UpdateWorldPosition@f4m_1403bafb0@@YAXPEAUReference@1@PEAUVector3@1@1_N@Z"
    overrides["?FUN_1403bb660@f4m_1400f7a90@@YAXPEAXPEAUTESWorldSpace@1@@Z"] = "?ChangeWorldSpace@TESObjectCELL@f4m_1403bb660@@QEAAXPEAVTESWorldSpace@2@@Z"
    overrides["?FUN_1403bfe60@f4m_1400f7a90@@YAXPEAX_NH@Z"] = "?Detach@TESObjectCELL@@QEAAX_N0@Z"
    overrides["?FUN_1403c1ff0@f4m_1400f7a90@@YADPEAX@Z"] = "?FUN_1403c1ff0@FUN_1403c1ff0_Object@f4m_1403c1ff0@@QEBA_NXZ"
    overrides["?FUN_1403de4c0@f4m_140d37db0@@YAXPEAXH@Z"] = "?SetSize@?$NiTArray@V?$NiPointer@VNiAVObject@f4m_1403de4c0@@@f4m_1403de4c0@@V?$NiTNewInterface@V?$NiPointer@VNiAVObject@f4m_1403de4c0@@@f4m_1403de4c0@@@2@@f4m_1403de4c0@@QEAAXI@Z"
    overrides["?FUN_1403df920@f4m_140d3f900@@YAXPEAVTESObjectCELL@1@PEAUPlayerCharacter@1@_N@Z"] = "?AddReference@TESObjectCELL@@QEAAXPEAVTESObjectREFR@@_N@Z"
    overrides["?FUN_1403eb360@f4m_140d36e50@@YAXXZ"] = "?FUN_1403eb360@f4m_1403eb360@@YA_K_K000@Z"
    overrides["?FUN_140436ad0@f4m_140d3e910@@YAXPEAX@Z"] = "?FUN_140436ad0@f4m_140436ad0@@YAXPEAUObject@1@@Z"
    overrides["?FUN_140437560@f4m_140d3e910@@YAXPEAX@Z"] = "?FUN_140437560@f4m_140437560@@YAXPEAUObject@1@@Z"
    overrides["?FUN_140437660@f4m_140d3e910@@YAXPEAX@Z"] = "?FUN_140437660@f4m_140437660@@YAXPEAUObject@1@@Z"
    overrides["?FUN_140437f60@f4m_140d3e910@@YAXPEAX@Z"] = "?FUN_140437f60@f4m_140437f60@@YAXPEAUObject@1@@Z"
    overrides["?FUN_140437ff0@f4m_140d3e910@@YAXPEAX@Z"] = "?FUN_140437ff0@f4m_140437ff0@@YAXPEAUObject@1@@Z"
    overrides["?FUN_140493450@f4m_1400f7a90@@YAPEAXPEAX@Z"] = "?ResolveCachedOrCreatedData@f4m_140493450@@YAPEAXPEAX@Z"
    overrides["?FUN_1404949c0@f4m_1400f7a90@@YAPEAUBSPortalGraph@1@PEAX@Z"] = "?FUN_1404949c0@f4m_1404949c0@@YAPEAXPEAUObj@1@@Z"
    overrides["?FUN_1404949d0@f4m_1400f7a90@@YAXPEAX@Z"] = "?FUN_1404949d0@f4m_1404949d0@@YAPEAUBSPortalGraph@1@PEAUTESWorldSpace@1@@Z"
    overrides["?FUN_140497150@f4m_1400f7a90@@YAXPEAX@Z"] = "?LoadLowResMaxHeightData@TESWorldSpace@f4m_140497150@@QEAAXXZ"
    overrides["?FUN_1404972a0@f4m_1400f7a90@@YAXPEAX@Z"] = "FUN_1404972a0"
    overrides["?FUN_1404e4d40@f4m_140d38e60@@YAXXZ"] = "?RunDelayedScriptActionsOnReferences@Script@f4m_1404e4d40@@SAXXZ"
    overrides["?FUN_14058a7e0@f4m_140d36e50@@YAXXZ"] = "?KillSDM@BGSScene@f4m_14058a7e0@@SAXXZ"
    overrides["?FUN_1405d12a0@f4m_140ca2560@@YAXPEAX0@Z"] = "?FUN_1405d12a0@BSTEventSource@f4m_1405d12a0@@QEAAXPEAUBSTEventSink@2@@Z"
    overrides["?FUN_14061f6b0@f4m_140d36e50@@YAXXZ"] = "?KillSDM@TESTopicInfo@f4m_14061f6b0@@SAXXZ"
    overrides["?FUN_1406372c0@f4m_140d36e50@@YAXXZ"] = "?KillSDM@LoadedAreaBound@f4m_1406372c0@@SAXXZ"
    overrides["?FUN_14064c980@f4m_1400f7a90@@YAXPEAXAEBVBSFixedString@@@Z"] = "?FUN_14064c980@FUN_14064c980_Owner@f4m_14064c980@@QEAAXXZ"
    overrides["?FUN_140678780@f4m_140d36e50@@YAXPEAX@Z"] = "?FUN_140678780@f4m_140678780@@YAPEAXPEAUBSFaceGenManager@1@@Z"
    overrides["?FUN_140685a60@f4m_140d38e60@@YAXPEAX_N@Z"] = "?UpdateAllChildrenMorphData@BSFaceGenNiNode@f4m_140685a60@@QEAAX_N@Z"
    overrides["?FUN_140689ba0@f4m_140678580@@YAIXZ"] = "?FUN_140689ba0@f4m_140689ba0@@YAHXZ"
    overrides["?FUN_140694f80@f4m_140d36e50@@YAXPEAX@Z"] = "??1BSTreeManager@f4m_140694f80@@QEAA@XZ"
    overrides["?FUN_1406bf130@f4m_1406b2eb0@@YAPEAU?$FactoryRegistry@$0BAA@@1@XZ"] = "?QInstance@?$BSTSingletonImplicit@V?$BSTFactoryManager@VBSFixedString@f4m_1406bf130@@U?$IBSTCreator@VIProcedureTreeExecState@f4m_1406bf130@@@2@$0BAA@VBSTSingletonImplicit@2@@f4m_1406bf130@@@f4m_1406bf130@@SAAEAV?$BSTFactoryManager@VBSFixedString@f4m_1406bf130@@U?$IBSTCreator@VIProcedureTreeExecState@f4m_1406bf130@@@2@$0BAA@VBSTSingletonImplicit@2@@2@XZ"
    overrides["?FUN_1406bf210@f4m_1406b2eb0@@YAPEAU?$FactoryRegistry@$0CA@@1@XZ"] = "?QInstance@?$BSTSingletonImplicit@V?$BSTFactoryManager@VBSFixedString@f4m_1406bf210@@U?$IBSTCreator@VIProcedureTreeItem@f4m_1406bf210@@@2@$0CA@VBSTSingletonImplicit@2@@f4m_1406bf210@@@f4m_1406bf210@@SAAEAV?$BSTFactoryManager@VBSFixedString@f4m_1406bf210@@U?$IBSTCreator@VIProcedureTreeItem@f4m_1406bf210@@@2@$0CA@VBSTSingletonImplicit@2@@2@XZ"
    overrides["?FUN_1406bf980@f4m_1406b2eb0@@YAXPEAU?$FactoryMap@$0BA@@1@@Z"] = "?FUN_1406bf980@f4m_1406bf980@@YAXPEAX@Z"
    overrides["?FUN_1406bfa30@f4m_1406b2eb0@@YAXPEAU?$FactoryMap@$0BAA@@1@@Z"] = "?FUN_1406bfa30@f4m_1406bfa30@@YAXPEAX@Z"
    overrides["?FUN_1406bfae0@f4m_1406b2eb0@@YAXPEAU?$FactoryMap@$0CA@@1@@Z"] = "?FUN_1406bfae0@f4m_1406bfae0@@YAXPEAX@Z"
    overrides["?FUN_1407391d0@f4m_140d36e50@@YAXXZ"] = "?ClearAllEffects@BSTempEffectWeaponBlood@f4m_1407391d0@@SAXXZ"
    overrides["?FUN_14073d4e0@f4m_140d3e910@@YAXPEAX0@Z"] = "?FUN_14073d4e0@f4m_14073d4e0@@YAXPEAURegistrationLists@1@PEAX@Z"
    overrides["?FUN_1407c27c0@f4m_140d36e50@@YAXXZ"] = "?KillSDM@BGSTerrainManager@f4m_1407c27c0@@SAXXZ"
    overrides["?FUN_1407cd060@f4m_1407cbd30@@YAPEAUEntryDB1407cbd30@1@PEAX@Z"] = "??0_1407cd060_Derived@f4m_1407cd060@@QEAA@XZ"
    overrides["?FUN_1407ed610@f4m_140d38e60@@YAXPEAX@Z"] = "?ProcessEvents@BGSStoryEventManager@f4m_1407ed610@@QEAAXXZ"
    overrides["?FUN_1407fc4c0@@YAE_K0PEAPEAE@Z"] = "??$ForEachFormOfType@URunQuestsFunctor@fo4_anon_f4blk_1407f0000_c_o2_0@f4m_1407fc4c0@@@TESDataHandler@f4m_1407fc4c0@@QEAAXW4ENUM_FORM_ID@1@AEAURunQuestsFunctor@fo4_anon_f4blk_1407f0000_c_o2_0@1@@Z"
    overrides["?FUN_140803230@f4m_140d36e50@@YAXXZ"] = "?KillSDM@AnimationSystemUtils@f4m_140803230@@YAXXZ"
    overrides["?FUN_140833330@f4m_140f90350@@YA_JPEAE@Z"] = "?FUN_140833330@f4m_140833330@@YAPEAULimbIKUtility_140833330@1@PEAU21@@Z"
    overrides["?FUN_1408348e0@f4m_140f90350@@YA_JPEAE@Z"] = "FUN_1408348e0"
    overrides["?FUN_140834ec0@f4m_140d3e910@@YAPEAXPEAX@Z"] = "??0AttractionObjectLOSManager@f4m_140834ec0@@QEAA@XZ"
    overrides["?FUN_140834f30@f4m_140d36e50@@YAXPEAX@Z"] = "?FUN_140834f30@f4m_140834f30@@YAXPEAUObject@1@@Z"
    overrides["?FUN_140840c00@f4m_140d36e50@@YAXXZ"] = "FUN_140840c00"
    overrides["?FUN_1409bf960@f4m_140d3e910@@YAXXZ"] = "?fn_1409bf960@f4m_1409bf960@@YAXXZ"
    overrides["?FUN_1409bfa90@f4m_140d36e50@@YAXXZ"] = "?KillSDM@EyeTrackingService@f4m_1409bfa90@@SAXXZ"
    overrides["?FUN_1409c0410@f4m_140d38e60@@YAXM@Z"] = "?UpdateEyeTracking@EyeTrackingService@f4m_1409c0410@@YAXM@Z"
    overrides["?FUN_1409c4630@f4m_140d38e60@@YAXM@Z"] = "?Update@NonMorphFaceManagement@f4m_1409c4630@@YAXM@Z"
    overrides["?FUN_1409e5f40@f4m_140d3ce10@@YAPEAUService@1@PEAUServiceStorage@1@@Z"] = "??0BSIdleInputWatcher@f4m_1409e5f40@@QEAA@XZ"
    overrides["?FUN_1409fd380@f4m_140d38e60@@YAXPEAUPipboyCompanionService@1@@Z"] = "?SendDataUpdate@PipboyCompanionService@f4m_1409fd380@@QEAAXXZ"
    overrides["?FUN_140a01d00@f4m_140d3ce10@@YAPEAUService@1@PEAUServiceStorage@1@@Z"] = "??0FlatScreenModel@f4m_140a01d00@@QEAA@XZ"
    overrides["?FUN_140a02df0@f4m_140d3ce10@@YAPEAUService@1@PEAUServiceStorage@1@@Z"] = "??0HUDScreenModel@f4m_140a02df0@@QEAA@XZ"
    overrides["?FUN_140a50d30@f4m_140d3ce10@@YAPEAUService@1@PEAUServiceStorage@1@@Z"] = "??0GameUIModel@f4m_140a50d30@@QEAA@XZ"
    overrides["?FUN_140a51170@f4m_140d38e60@@YAXPEAX@Z"] = "?FUN_140a51170@f4m_140a51170@@YAXXZ"
    overrides["?FUN_140a51200@f4m_140d38e60@@YAXPEAX@Z"] = "?FUN_140a51200@f4m_140a51200@@YAXPEAUTimer_140a51200@1@@Z"
    overrides["?FUN_140a56e00@?$EventSource@UDoBeforeNewOrLoadCompletedEvent@f4m_140d3c220@@@BSTGlobalEvent@f4m_140d3c220@@QEAAPEAV123@PEAX@Z"] = "??0?$EventSource@UDoBeforeNewOrLoadCompletedEvent@f4m_140a56e00@@@BSTGlobalEvent@f4m_140a56e00@@QEAA@PEAX@Z"
    overrides["?FUN_140ae57c0@f4m_140d3ce10@@YAXXZ"] = "?InitSDM@Renderer@Interface3D@f4m_140ae57c0@@SAXXZ"
    overrides["?FUN_140b7a8a0@f4m_140d3ce10@@YAPEAUService@1@PEAUServiceStorage@1@@Z"] = "??0MultiActivateManager@f4m_140b7a8a0@@QEAA@XZ"
    overrides["?FUN_140b81da0@f4m_140d3ce10@@YAPEAUService@1@PEAUServiceStorage@1@@Z"] = "??0HolotapeDataManager@f4m_140b81da0@@QEAA@XZ"
    overrides["?FUN_140cbcc90@f4m_140d36e50@@YAXXZ"] = "?Kill@JobListManager@@YAXXZ"
    overrides["?FUN_140d0de70@f4m_140d0cbc0@@YAPEAXPEAX@Z"] = "??0Manager@fo4_anon_f4blk_140d00000_d_o2_0@AppResourceCaching@f4m_140d0de70@@QEAA@XZ"
    overrides["?FUN_140d1a050@f4m_140d38e60@@YAXPEAX0@Z"] = "?CleanCollisionSoundHistory@BGSImpactManager@f4m_140d1a050@@QEAAX_K@Z"
    overrides["?FUN_140d26480@f4m_140d246c0@@YAPEADPEAD@Z"] = "??0?$CleanupQueue@UMovieResourceQueuePolicy@fo4_anon_f4blk_140d20000_6_o2_0@f4m_140d26480@@VMovieResourceCleanupPolicy@23@VDoNothingProcessPolicy@3@VQueuePostCleanupPolicy@23@@f4m_140d26480@@QEAA@XZ"
    overrides["?FUN_140d26570@f4m_140d246c0@@YAPEADPEAD@Z"] = "??0?$CleanupQueue@UMuzzleFlashQueuePolicy@fo4_anon_f4blk_140d20000_6_o2_1@f4m_140d26570@@VPointerCleanupPolicy@23@VDoNothingProcessPolicy@3@VDoNothingPostCleanupPolicy@3@@f4m_140d26570@@QEAA@XZ"
    overrides["?FUN_140d267e0@f4m_140d246c0@@YAPEADPEAD@Z"] = "??0?$CleanupQueue@UTempEffectQueuePolicy@fo4_anon_f4g_140d267e0_0@@VDoNothingCleanupPolicy@@VTempEffectProcessPolicy@2@VDoNothingPostCleanupPolicy@@@@QEAA@XZ"
    overrides["?FUN_140d28ae0@f4m_140d246c0@@YAPEADPEAD@Z"] = "??0DDQueueCollection@fo4_anon_f4blk_140d20000_8_o2_0@f4m_140d28ae0@@QEAA@XZ"
    overrides["?FUN_140d39a60@f4m_140d38e60@@YAXPEAUMain@1@@Z"] = "?OnIdle_MultiBoundCulling@Main@f4m_140d39a60@@QEAAXXZ"
    overrides["?FUN_140d3a5a0@f4m_140d38e60@@YAXPEAUMain@1@@Z"] = "?OnIdle_UpdateVegetationCollisions@Main@f4m_140d3a5a0@@QEAAXXZ"
    overrides["?FUN_140d3a9c0@f4m_140d38e60@@YAXPEAUMain@1@M@Z"] = "?OnIdle_UpdateHighActorsArraySorted@Main@f4m_140d3a9c0@@QEAAXM@Z"
    overrides["?FUN_140d414f0@f4m_140d38e60@@YA_NXZ"] = "?UpdateCurrentGridCell_PlayerOnFlyingMount@fo4_anon_f4g_140d414f0_0@@YA_NXZ"
    overrides["?FUN_140d57fa0@f4m_140d38e60@@YAXPEAXMH@Z"] = "?ProcessQueues@TaskQueueInterface@f4m_140d57fa0@@QEAA_NMI@Z"
    overrides["?FUN_140de1f80@f4m_140db0f40@@YAPEAUSingleton@1@PEAUSingletonSource@1@@Z"] = "??0DefaultMessageMap@fo4_anon_f4blk_140de0000_1_o2_0@f4m_140de1f80@@QEAA@XZ"
    overrides["?FUN_140e147e0@f4m_140d38e60@@YAXPEAUPlayer@1@M@Z"] = "?UpdateMagic@Actor@f4m_140e147e0@@QEAAXM@Z"
    overrides["?FUN_140ea6590@f4m_140d38e60@@YAXPEAUPlayer@1@@Z"] = "?FUN_140ea6590@f4m_140ea6590@@YAXXZ"
    overrides["?FUN_140f0e380@f4m_140d36e50@@YAXPEAX_N@Z"] = "?FUN_140f0e380@ProcessLists@f4m_140f0e380@@QEAAX_N@Z"
    overrides["?FUN_140f30bb0@f4m_140d45af0@@YAXPEAD@Z"] = "??0MovementNameRegistry@f4m_140f30bb0@@QEAA@XZ"
    overrides["?FUN_140f30e30@f4m_140d45af0@@YAXPEAD@Z"] = "?FUN_140f30e30@f4m_140f30e30@@YAPEAURegistry_140f30e30@1@PEAU21@@Z"
    overrides["?FUN_140f310e0@f4m_140d45af0@@YAXPEAD@Z"] = "FUN_140f310e0"
    overrides["?FUN_140f31180@f4m_140d45af0@@YAXPEAD@Z"] = "??0Registry@f4m_140f31180@@QEAA@XZ"
    overrides["?FUN_140f31230@f4m_140d45af0@@YAXPEAD@Z"] = "?FUN_140f31230@f4m_140f31230@@YAPEAURegistry@1@PEAU21@@Z"
    overrides["?FUN_140f31840@f4m_140d45af0@@YAXPEAD@Z"] = "??0ActiveSetForMotionDrivenFlightActorDescription@f4m_140f31840@@QEAA@XZ"
    overrides["?FUN_140f31c30@f4m_140d45af0@@YAXPEAD@Z"] = "?FUN_140f31c30@f4m_140f31c30@@YAPEAURegistry@1@PEAU21@@Z"
    overrides["?FUN_140f32110@f4m_140d45af0@@YAXPEAD@Z"] = "?FUN_140f32110@f4m_140f32110@@YAPEAURegistry@1@PEAU21@@Z"
    overrides["?FUN_140f325f0@f4m_140d45af0@@YAXPEAD@Z"] = "?FUN_140f325f0@f4m_140f325f0@@YAPEAURegistry@1@PEAU21@@Z"
    overrides["?FUN_140f32aa0@f4m_140d45af0@@YAXPEAD@Z"] = "??0ActiveSetForGraphDrivenAnimationDrivenActorWithControlsDescription@f4m_140f32aa0@@QEAA@XZ"
    overrides["?FUN_140f32e70@f4m_140d45af0@@YAXPEAD@Z"] = "??0ActiveSetForNodeFollowingActorDescription@f4m_140f32e70@@QEAA@XZ"
    overrides["?FUN_140f33090@f4m_140d45af0@@YAXPEAD@Z"] = "??0ActiveSetForDirectControlActorDescription@f4m_140f33090@@QEAA@XZ"
    overrides["?FUN_140f33300@f4m_140d45af0@@YAXPEAD@Z"] = "?FUN_140f33300@f4m_140f33300@@YAPEAURegistry@1@PEAU21@@Z"
    overrides["?FUN_140f33750@f4m_140d45af0@@YAXPEAD@Z"] = "??0ActiveSetForMotionDrivenControlsActorDescription@f4m_140f33750@@QEAA@XZ"
    overrides["?FUN_140f33a60@f4m_140d45af0@@YAXPEAD@Z"] = "??0ActiveSetForMotionDrivenControlsWithTweenerActorDescription@f4m_140f33a60@@QEAA@XZ"
    overrides["?FUN_140f33d90@f4m_140d45af0@@YAXPEAD@Z"] = "?FUN_140f33d90@f4m_140f33d90@@YAPEAURegistry@1@PEAU21@@Z"
    overrides["?FUN_140f343c0@f4m_140d45af0@@YAXPEAD@Z"] = "?FUN_140f343c0@f4m_140f343c0@@YAPEAURegistry@1@PEAU21@@Z"
    overrides["?FUN_140f349f0@f4m_140d45af0@@YAXPEAD@Z"] = "??0ActiveSetForAnimationDrivenAllowControlsRotationActorDescription@f4m_140f349f0@@QEAA@XZ"
    overrides["?FUN_140f34da0@f4m_140d45af0@@YAXPEAD@Z"] = "??0ActiveSetForGraphDrivenAnimationDrivenAllowControlsRotationActorDescription@f4m_140f34da0@@QEAA@XZ"
    overrides["?FUN_140f35150@f4m_140d45af0@@YAXPEAD@Z"] = "??0ActiveSetForAnimationDrivenAllowDirectControlRotationActorDescription@f4m_140f35150@@QEAA@XZ"
    overrides["?FUN_140f35460@f4m_140d45af0@@YAXPEAD@Z"] = "??0ActiveSetForGraphDrivenAnimationDrivenAllowDirectControlRotationActorDescription@f4m_140f35460@@QEAA@XZ"
    overrides["?FUN_140f35770@f4m_140d45af0@@YAXPEAD@Z"] = "FUN_140f35770"
    overrides["?FUN_140f35830@f4m_140d45af0@@YAXPEAD@Z"] = "FUN_140f35830"
    overrides["?FUN_140f358f0@f4m_140d45af0@@YAXPEAD@Z"] = "??0ActiveSetForStaticPathDescription@f4m_140f358f0@@QEAA@XZ"
    overrides["?FUN_140f42370@f4m_140d3ce10@@YAPEAUService@1@PEAUServiceStorage@1@@Z"] = "??0PlayerControls@f4m_140f42370@@QEAA@XZ"
    overrides["?FUN_140f435a0@f4m_140d3c5a0@@YAXPEAX@Z"] = "?FUN_140f435a0@f4m_140f435a0@@YAXPEAUPendingOwner@1@@Z"
    overrides["?FUN_140f43620@f4m_140d3c5a0@@YAXPEAX@Z"] = "?ForceReleaseHeldStateHandlers@PlayerControls@f4m_140f43620@@QEAAXXZ"
    overrides["?FUN_140f96790@f4m_140f90350@@YA_JPEAE@Z"] = "??0?$BSTObjectDictionary@V?$BSTSmartPointer@V?$BSResponse@VBSFixedString@f4m_140f96790@@VActor@2@V12@VDoNothingUnhandledPolicy@2@@f4m_140f96790@@UBSTSmartPointerIntrusiveRefCount@2@@f4m_140f96790@@VBSFixedString@2@VResponseDefinitionMissPolicy@2@VPreloadResponsesInitializationPolicy@2@@f4m_140f96790@@QEAA@XZ"
    overrides["?FUN_140f9abd0@f4m_140f90350@@YA_JPEAE@Z"] = "FUN_140f9abd0"
    overrides["?FUN_140f9b630@f4m_140f90350@@YA_JPEAE@Z"] = "?FUN_140f9b630@BSPassByTargetTriggerModifierInterface@f4m_140f9b630@@QEAAPEAV12@XZ"
    overrides["?FUN_140f9bc80@f4m_140f90350@@YA_JPEAE@Z"] = "?FUN_140f9bc80@BSRagdollContactListenerModifierInterface@f4m_140f9bc80@@QEAAPEAV12@XZ"
    overrides["?FUN_140fc9120@f4m_140d36e50@@YAXPEAX@Z"] = "?FUN_140fc9120@Owner_140fc9120@f4m_140fc9120@@QEAAXXZ"
    overrides["?FUN_140fd1ee0@f4m_140fc8fa0@@YAXXZ"] = "?PreCacheCollisionShapes@Projectile@f4m_140fd1ee0@@SAXXZ"
    overrides["?FUN_141084190@f4m_140d36e50@@YAXPEAX@Z"] = "?FUN_141084190@f4m_141084190@@YA_K_K@Z"
    overrides["?FUN_141084740@f4m_140d38e60@@YAXPEAX_N@Z"] = "?UpdateMainThread@CombatManager@f4m_141084740@@QEAAX_N@Z"
    overrides["?FUN_14124d1e0@f4m_140d38e60@@YAMPEAX@Z"] = "FUN_14124d1e0"
    overrides["?FUN_14124e7f0@f4m_140d38e60@@YA_NPEAXH@Z"] = "?FUN_14124e7f0@TargetSlots@f4m_14124e7f0@@QEBA_NI@Z"
    overrides["?FUN_14125b780@f4m_140d38e60@@YAXXZ"] = "?ExecuteQueuedCommand@Console@@SAXXZ"
    overrides["?FUN_14126f2c0@f4m_140d3ce10@@YAPEAUService@1@PEAUServiceStorage@1@@Z"] = "??0FavoritesManager@f4m_14126f2c0@@QEAA@XZ"
    overrides["?FUN_1412a7af0@f4m_140d3ce10@@YAPEAUService@1@PEAUServiceStorage@1@@Z"] = "??0MenuControls@f4m_1412a7af0@@QEAA@XZ"
    overrides["?FUN_1412a7c50@f4m_140d3c5a0@@YAXPEAX@Z"] = "?FUN_1412a7c50@f4m_1412a7c50@@YA_J_J@Z"
    overrides["?FUN_1412ad040@f4m_140d3ce10@@YAPEAUService@1@PEAUServiceStorage@1@@Z"] = "??0MessageMenuManager@f4m_1412ad040@@QEAA@XZ"
    overrides["?FUN_1412b5fd0@f4m_140d3ce10@@YAPEAUService@1@PEAUServiceStorage@1@@Z"] = "??0UI3DSceneManager@f4m_1412b5fd0@@QEAA@XZ"
    overrides["?FUN_1412b6330@f4m_140d3ce10@@YAXPEAUService@1@@Z"] = "?CreateUICamera@UI3DSceneManager@f4m_1412b6330@@QEAAXXZ"
    overrides["?FUN_1412b8240@f4m_140d3ce10@@YAPEAUService@1@PEAUServiceStorage@1@@Z"] = "??0UIBlurManager@f4m_1412b8240@@QEAA@XZ"
    overrides["?FUN_14133fd50@f4m_141371d90@@YAPEAUSingleton@1@PEAUSingletonSource@1@@Z"] = "??0PathingCallbackMgr@GameScript@f4m_14133fd50@@QEAA@XZ"
    overrides["?FUN_141372150@f4m_140d38e60@@YAXPEAXM@Z"] = "?Update@GameVM@f4m_141372150@@QEAAXM@Z"
    overrides["?FUN_1413723b0@f4m_140d38e60@@YAXPEAXM@Z"] = "?FUN_1413723b0@Menu@f4m_1413723b0@@QEAAXM@Z"
    overrides["?FUN_1413724f0@f4m_140d38e60@@YAXPEAXM@Z"] = "?FUN_1413724f0@f4m_1413724f0@@YAXPEAUObj@1@M@Z"
    overrides["?FUN_1414a94a0@f4m_1414a69f0@@YAPEAVIEntryDB@BSResource@1@PEAX@Z"] = "??0_1414a94a0_Derived@f4m_1414a94a0@@QEAA@XZ"
    overrides["?FUN_14164d0f0@f4m_1406371f0@@YAPEAUBuildConfig_1406371f0@1@PEAU21@@Z"] = "??0BuildConfig@hknpConvexShape@f4m_14164d0f0@@QEAA@XZ"
    overrides["?FUN_14164de00@f4m_1406371f0@@YAPEAUhknpConvexShape_1406371f0@1@AEBUhkVector4f_1406371f0@1@MAEBUBuildConfig_1406371f0@1@@Z"] = "?FUN_14164de00@f4m_14164de00@@YAPEAVhknpConvexShape@1@AEBVhkVector4f@1@MAEBUBuildConfig@21@@Z"
    overrides["?FUN_1416a65b0@f4m_140f90350@@YA_JPEAE@Z"] = "?FUN_1416a65b0@f4m_1416a65b0@@YAPEAUMgr@1@PEAU21@@Z"
    overrides["?FUN_141701a40@f4m_140f90350@@YAEPEAE@Z"] = "?FUN_141701a40@f4m_141701a40@@YAPEAUDispatchObject141701a40@1@PEAU21@@Z"
    overrides["?FUN_141ac9b60@f4m_140d36e50@@YAXXZ"] = "?KillSDM@BSAudioManager@f4m_141ac9b60@@SAXXZ"
    overrides["?FUN_141aca190@f4m_140d36e50@@YAXPEAX@Z"] = "?Shutdown@BSAudioManager@f4m_141aca190@@QEAAXXZ"
    overrides["?FUN_141b138d0@f4m_140d3c5a0@@YAXPEA_K_K@Z"] = "?Update@BSTimer@f4m_141b138d0@@QEAAXI@Z"
    overrides["?FUN_141b2d300@f4m_140d38e60@@YAXPEAX0@Z"] = "?fn_141b2d300@f4m_141b2d300@@YAXPEAUBSInputEventQueue@1@AEAUBSInputEventReceiver@1@@Z"
    overrides["?FUN_141b4af70@f4m_141b48000@@YAXPEAX_N@Z"] = "?Enable@Streamer@BSSystemFileStreamer@f4m_141b4af70@@QEAAX_N@Z"
    overrides["?FUN_141b53120@JobSystem@f4m_141b50690@@QEAAXII@Z"] = "?FUN_141b53120@f4m_141b53120@@YAXPEAUTriple@1@II@Z"
    overrides["?FUN_142042160@UI@f4m_140d38e60@@QEAA_NPEAX@Z"] = "?FUN_142042160@f4m_142042160@@YAHPEAUOwner@1@PEA_J@Z"
    overrides["?FUN_142043530@f4m_140d38e60@@YAXPEAUUI@1@@Z"] = "?AdvanceMenus@UI@f4m_142043530@@QEAAXXZ"
    overrides["?FUN_14204cb90@UIMessageQueue@f4m_140ae1f10@@QEAAXAEAVBSFixedString@2@W4UI_MESSAGE_TYPE@2@@Z"] = "?AddMessage@UIMessageQueue@f4m_14204cb90@@QEAAXAEBVBSFixedString@2@W4UI_MESSAGE_TYPE@2@@Z"
    overrides["?FUN_14204cb90@f4m_140b04c70@@YAXPEAX0H@Z"] = "?AddMessage@UIMessageQueue@f4m_14204cb90@@QEAAXAEBVBSFixedString@2@W4UI_MESSAGE_TYPE@2@@Z"
    overrides["?FUN_14204cb90@f4m_140bc5fb0@@YAXPEAX0H@Z"] = "?AddMessage@UIMessageQueue@f4m_14204cb90@@QEAAXAEBVBSFixedString@2@W4UI_MESSAGE_TYPE@2@@Z"
    overrides["?FUN_142110430@f4m_140d3ce10@@YAPEAUService@1@PEAUServiceStorage@1@@Z"] = "??0BSScaleformManager@@QEAA@XZ"
    overrides["?FUN_142113b00@f4m_140d3ce10@@YAPEAUService@1@PEAUServiceStorage@1@@Z"] = "??0MenuCursor@f4m_142113b00@@QEAA@XZ"
    overrides["?FUN_142113c20@f4m_140d3ce10@@YAXPEAUService@1@IIII@Z"] = "?FUN_142113c20@Object_142113c20@f4m_142113c20@@QEAAXIIII@Z"
    overrides["?FUN_142114aa0@f4m_140d3ce10@@YAXXZ"] = "?InitSDM@BSScaleformFileOpener@f4m_142114aa0@@SAXXZ"
    overrides["?FUN_142486e40@f4m_140d36e50@@YAXXZ"] = "FUN_142486e40"
    overrides["?FUN_142486f30@f4m_140d38e60@@YAXXZ"] = "?Update@BSMusicManager@@YAXXZ"
    overrides["?FUN_1425728f0@f4m_140d38e60@@YAXPEAX@Z"] = "?FUN_1425728f0@f4m_1425728f0@@YAXPEAUObject@1@@Z"
    overrides["?FUN_1427ae2d0@f4m_140d38e60@@YA_NPEAX@Z"] = "?FUN_1427ae2d0@FUN_1427ae2d0_Owner@f4m_1427ae2d0@@QEBA_NXZ"
    overrides["?FUN_1427afbe0@f4m_140d38e60@@YA_NPEAXI@Z"] = "?FUN_1427afbe0@f4m_1427afbe0@@YAEPEAUObject@1@I@Z"
    overrides["?FUN_1427d1f80@f4m_14289c2b0@@YAXXZ"] = "?InitSDM@BSFadeNode@f4m_1427d1f80@@SAXXZ"
    overrides["?FUN_1427d4df0@f4m_140d36e50@@YAX_N@Z"] = "?FUN_1427d4df0@f4m_1427d4df0@@YAXE@Z"
    overrides["?FUN_1427d4f90@f4m_140d37db0@@YAXXZ"] = "?Initialize@BSShaderManager@f4m_1427d4f90@@SAXXZ"
    overrides["?FUN_1427d6190@f4m_140d37db0@@YAXHPEAUSceneObj@1@@Z"] = "?FUN_1427d6190@f4m_1427d6190@@YAXHPEAX@Z"
    overrides["?FUN_1427d61b0@f4m_140d37db0@@YAXHPEAUSceneObj@1@@Z"] = "?FUN_1427d61b0@f4m_1427d61b0@@YAXH@Z"
    overrides["?FUN_142809ea0@f4m_140d38e60@@YA_NXZ"] = "?FUN_142809ea0@f4m_142809ea0@@YAIXZ"
    overrides["?FUN_14280e5b0@f4m_140d37db0@@YAPEAUSceneObj@1@PEAXHH@Z"] = "??0ShadowSceneNode@f4m_14280e5b0@@QEAA@II@Z"
    overrides["?FUN_1428192e0@f4m_140d3e910@@YAXXZ"] = "?InitLensFlare@BSImagespaceShaderLensFlare@f4m_1428192e0@@SAXXZ"
    overrides["?FUN_14281a8f0@f4m_14289c2b0@@YAXXZ"] = "?InitSDM@BSShaderUtil@@SAXXZ"
    overrides["?FUN_1428201f0@f4m_140d38e60@@YAXPEAUWorldRoot@1@MHH_N@Z"] = "?SetCameraFOV@BSShaderUtil@f4m_1428201f0@@SAXPEAVBSSceneGraph@2@M_NPEAVNiCamera@2@1@Z"
    overrides["?FUN_14284d790@f4m_140d37db0@@YAXPEAUSceneObj@1@@Z"] = "?FUN_14284d790@f4m_14284d790@@YAXPEAX@Z"
    overrides["?FUN_14285fa50@f4m_14289c2b0@@YAPEAXPEAX@Z"] = "??0BSMaterialManager@f4m_14285fa50@@QEAA@XZ"
    overrides["?FUN_14285fae0@f4m_140d36e50@@YAXPEAX@Z"] = "?FUN_14285fae0@f4m_14285fae0@@YAXXZ"
    overrides["?FUN_142860790@f4m_140d36e50@@YAXXZ"] = "?KillSDM@BSMTAManager@f4m_142860790@@SAXXZ"
    overrides["?FUN_1428804e0@f4m_140d36e50@@YAXXZ"] = "FUN_1428804e0"
    overrides["?FUN_14289a540@f4m_140d37db0@@YAPEAUSceneObj@1@PEAX@Z"] = "??0BSClearZNode@f4m_14289a540@@QEAA@XZ"
    overrides["?FUN_14289a6f0@f4m_140d37db0@@YAPEAUSceneObj@1@PEAX@Z"] = "?FUN_14289a6f0@f4m_14289a6f0@@YAPEAXPEAUObject@1@@Z"
    overrides["?FUN_14289a7b0@f4m_140d37db0@@YAXPEAUSceneObj@1@M@Z"] = "?FUN_14289a7b0@f4m_14289a7b0@@YAXPEAUObject@1@M@Z"
    overrides["?FUN_14289a860@f4m_140d3ce10@@YAPEAUService@1@PEAUServiceStorage@1@@Z"] = "?FUN_14289a860@f4m_14289a860@@YA_KPEAE@Z"
    overrides["?FUN_14289a9e0@f4m_140d38e60@@YAXPEAX0@Z"] = "?FUN_14289a9e0@f4m_14289a9e0@@YAXXZ"
    overrides["?FUN_14289e6e0@f4m_140d38e60@@YAXPEAX@Z"] = "?FUN_14289e6e0@f4m_14289e6e0@@YAXPEAX0@Z"
    # p104b: close need_compile L2 traps (20 compiled units + 35 overrides)
    overrides["?FrameUpdate@BSD3DResourceCreator@f4m_141d0b420@@QEAAXPEAUID3D11DeviceContext@@@Z"] = "?FrameUpdate@BSD3DResourceCreator@f4m_141d49e90@@QEAAXPEAUID3D11DeviceContext@2@@Z"
    overrides["?InitEventQueries@BSGraphics@@YAXXZ"] = "?InitEventQueries@BSGraphics@f4m_141d16600@@YAXXZ"
    overrides["?InitImagespaceLUT@BSGraphics@@YAXXZ"] = "?InitImagespaceLUT@BSGraphics@f4m_141d37990@@YAXXZ"
    overrides["?InitOcclusionQueries@BSGraphics@@YAXXZ"] = "?InitOcclusionQueries@BSGraphics@f4m_141d18b20@@YAXXZ"
    overrides["?LoadTempDataFromFile@TESObjectCELL@@QEAA_NPEAVTESFile@@@Z"] = "?LoadTempDataFromFile@TESObjectCELL@f4m_1403bd910@@QEAA_NPEAVTESFile@2@@Z"
    overrides["FUN_1407f8980"] = "?FUN_1407f8980@f4m_1407f8980@@YAPEAVBGSStoryTeller@1@PEAV21@@Z"
    overrides["FUN_141ba3be0"] = "?ProcessForwardableRequest@f4m_141ba3be0@@YAXPEAX0@Z"
    overrides["?FUN_140046610@f4m_140d41cb0@@YAXPEAX_N@Z"] = "?CollectFiles@PluginsFile@f4m_140046610@@YAXAEAV?$BSTArray@VBSFixedString@f4m_140046610@@VBSTArrayHeapAllocator@@@2@_N@Z"
    overrides["?FUN_14006b2a0@f4m_140d3f900@@YAAEAUBGSDefaultObjectManager@1@XZ"] = "FUN_14006b2a0"
    overrides["?FUN_140191b20@f4m_1400f7a90@@YAXPEAX@Z"] = "?Clear@BGSGrassManager@f4m_140191b20@@QEAAXXZ"
    overrides["?FUN_1403c2110@TESObjectCELL@f4m_1400f7d50@@QEAAIXZ"] = "FUN_1403c2110"
    overrides["?FUN_1403c29c0@f4m_1400f7a90@@YAXPEAXPEAUBSPortalGraph@1@@Z"] = "?FUN_1403c29c0@f4m_1403c29c0@@YAXPEAUOwner_1403c29c0@1@PEAURefCounted_1403c29c0@1@@Z"
    overrides["?FUN_1407f8de0@f4m_140d38e60@@YAXPEAXH@Z"] = "?FUN_1407f8de0@f4m_1407f8de0@@YAXPEAX0@Z"
    overrides["?FUN_1409e5950@f4m_140d3ce10@@YAPEAUService@1@PEAUServiceStorage@1@@Z"] = "?FUN_1409e5950@f4m_1409e5950@@YAPEAUScreen_1409e5950@1@PEAU21@@Z"
    overrides["?FUN_140c05b80@f4m_140d3ce10@@YAPEAUService@1@PEAUServiceStorage@1@@Z"] = "?FUN_140c05b80@f4m_140c05b80@@YAPEAUDataManager@1@PEAU21@@Z"
    overrides["?FUN_140c20420@f4m_140d38e60@@YAXPEAX@Z"] = "?match_140c20420@f4m_140c20420@@YAXPEAUTarget0C20420@1@@Z"
    overrides["?FUN_140c8c030@f4m_140d36e50@@YAXXZ"] = "?KillSDM@TESAudio@f4m_140c8c030@@YAXXZ"
    overrides["?FUN_140e00bc0@f4m_140d38e60@@YA_NPEAUPlayer@1@@Z"] = "?FUN_140e00bc0@f4m_140e00bc0@@YA_NPEAUObject@1@@Z"
    overrides["?FUN_140f0dd80@f4m_140d38e60@@YAXPEAXM@Z"] = "FUN_140f0dd80"
    overrides["?FUN_141b4c170@f4m_141b48000@@YAPEAXXZ"] = "?FUN_141b4c170@Factory@f4m_141b4c170@@QEAAPEAXXZ"
    overrides["?FUN_141ba3be0@f4m_140d37db0@@YAXPEAUSceneObj@1@PEAUUpdateData@1@@Z"] = "?ProcessForwardableRequest@f4m_141ba3be0@@YAXPEAX0@Z"
    overrides["?FUN_141ca3080@f4m_140d36e50@@YAXPEAX@Z"] = "?Shutdown@IOManager@f4m_141ca3080@@QEAAXXZ"
    overrides["?FUN_141ca37d0@f4m_141ca3a10@@YA_NPEAVIOManager@1@@Z"] = "?UpdateQueue@IOManager@f4m_141ca37d0@@QEAA_NXZ"
    overrides["?FUN_141ca3d20@f4m_141ca3a10@@YAXPEAVIOManager@1@W4IO_TASK_PRIORITY@1@1@Z"] = "?RequeuePrioritiesToNewPriority@IOManager@f4m_141ca3d20@@QEAAXW4IO_TASK_PRIORITY@2@0@Z"
    overrides["?FUN_1429296a0@f4m_142926de0@@YAXPEAXPEAM@Z"] = "?FUN_1429296a0@Unknown1429296a0@f4m_1429296a0@@QEAAXPEBVUnknownEvent1429296a0@2@@Z"
    # p105: live game draw path (Renderer::DrawTriShape -> DX11 shim -> deko3d)
    overrides["?WaitBufferUntilReady@BSGraphics@f4m_141d0bfb0@@YAXPEBVBuffer@12@PEAUID3D11DeviceContext@@@Z"] = "f4nx_wait_buffer_ready"
    # p106: real Renderer::Begin frame path (L2 no_definition trap callees)
    overrides["?UpdatePendingBufferStatus@Renderer@BSGraphics@f4m_141d0b420@@QEAAXXZ"] = "f4nx_update_pending_buffer_status"
    overrides["?Invalidate@RendererShadowState@BSGraphics@f4m_141d0b420@@QEAAXXZ"] = "f4nx_shadow_state_invalidate"
    overrides["?SetFrameBufferProperties@RenderTargetManager@BSGraphics@f4m_141d0b420@@QEAAXAEBURenderTargetProperties@23@@Z"] = "f4nx_rt_set_framebuffer_props"
    overrides["?FlushCommands@BSD3DResourceCreator@f4m_141d49e90@@AEAAXPEAVBuffer@BSGraphics@2@PEAUID3D11DeviceContext@2@@Z"] = "f4nx_flush_commands"
    overrides["?ProcessDeferredTextureCopies@BSD3DResourceCreator@f4m_141d49e90@@AEAAXPEAUID3D11DeviceContext@2@@Z"] = "f4nx_process_deferred_texture_copies"
    # p107: real swapchain/backbuffer/present bridge (CreateSwapChainRenderTarget + RT props)
    overrides["?CreateSwapChainRenderTarget@BSGraphics@f4m_141d0b1b0@@YAXI@Z"] = "?CreateSwapChainRenderTarget@BSGraphics@f4m_141d17be0@@YAXI@Z"
    overrides["?CreateSwapChainRenderTarget@BSGraphics@f4m_141d0ac00@@YAXI@Z"] = "?CreateSwapChainRenderTarget@BSGraphics@f4m_141d17be0@@YAXI@Z"
    overrides["?SetFrameBufferProperties@RenderTargetManager@BSGraphics@f4m_141d17be0@@QEAAXAEBURenderTargetProperties@23@@Z"] = "f4nx_rt_set_framebuffer_props"
    # p109: RenderTargetManager current platform target index (0 = main swapchain color / depth target)
    overrides["?QCurrentPlatformRenderTarget@RenderTargetManager@BSGraphics@f4m_141d0b8b0@@QEBAHXZ"] = "f4nx_current_render_target"
    overrides["?QCurrentPlatformDepthStencilTarget@RenderTargetManager@BSGraphics@f4m_141d0b970@@QEBAHXZ"] = "f4nx_current_depth_target"
    # p110: Scaleform/GFx runtime (BSScaleformManager dependencies)
    overrides["??0BSScaleformAllocatorPaged@fo4_anon_f4g_142110430_0@@QEAA@XZ"] = "??0BSScaleformAllocatorPaged@f4m_1421120c0@@QEAA@XZ"
    overrides["??0?$Rect@M@Render@Scaleform@@QEAA@XZ"] = "f4nx_gfx_rectf_ctor"
    overrides["??0Color@Render@Scaleform@@QEAA@XZ"] = "f4nx_gfx_color_ctor"
    overrides["??0Viewport@Render@Scaleform@@QEAA@XZ"] = "f4nx_gfx_viewport_ctor"
    overrides["??0EntryData@ContextImpl@Render@Scaleform@@QEAA@W4EntryType@0123@G@Z"] = "f4nx_gfx_entrydata_ctor"
    overrides["?GetStream@BSResourceStreamParser@@UEBAPEAVNiBinaryStream@@XZ"] = "f4nx_gfx_streamparser_getstream"
    overrides["?BufferStream@?$BSStreamParser@D@f4m_1421113e0@@QEAA_NXZ"] = "?FUN_142112f20@f4m_142112f20@@YA_NPEAUOwner_142112f20@1@@Z"
    overrides["?BufferStream@?$BSStreamParser@_W@@AEAA_NXZ"] = "?BufferStream@?$BSStreamParser@_W@f4m_1422e7870@@QEAA_NXZ"

    # p110: auto-resolved Scaleform/AS3 alias + shape matches
    overrides["??0Array@fl@Instances@AS3@GFx@Scaleform@@IEAA@AEAVTraits@InstanceTraits@345@@Z"] = "??0Array@fl@Instances@AS3@GFx@Scaleform@f4m_142164f00@@IEAA@AEAVTraits@InstanceTraits@3456@@Z"
    overrides["??0Array@fl@Instances@AS3@GFx@Scaleform@f4m_142098020@@IEAA@AEAVTraits@InstanceTraits@3456@@Z"] = "??0Array@fl@Instances@AS3@GFx@Scaleform@f4m_142164f00@@IEAA@AEAVTraits@InstanceTraits@3456@@Z"
    overrides["??0Array@fl@Instances@AS3@GFx@Scaleform@f4m_1420e90b0@@IEAA@AEAVTraits@InstanceTraits@3456@@Z"] = "??0Array@fl@Instances@AS3@GFx@Scaleform@f4m_142164f00@@IEAA@AEAVTraits@InstanceTraits@3456@@Z"
    overrides["??0Catch@fl@Instances@AS3@GFx@Scaleform@f4m_1420e9230@@IEAA@AEAVTraits@InstanceTraits@3456@@Z"] = "?FUN_1421652a0@f4m_1421652a0@@YAPEAXPEAUObject@1@@Z"
    overrides["??0ExceptionInfo@MethodBodyInfo@Abc@AS3@GFx@Scaleform@f4m_142090720@@QEAA@KKKKK@Z"] = "??0ExceptionInfo@MethodBodyInfo@Abc@AS3@GFx@Scaleform@f4m_1421a89e0@@QEAA@KKKKK@Z"
    overrides["??0Instance@AS3@GFx@Scaleform@f4m_1420e8f00@@QEAA@AEAVTraits@InstanceTraits@1234@@Z"] = "??0Instance@f4m_142060270@@QEAA@AEAUTraits@1@@Z"
    overrides["??0Multiname@AS3@GFx@Scaleform@@QEAA@AEAVVMFile@123@AEBV0Abc@123@@Z"] = "??0Multiname@AS3@GFx@Scaleform@f4m_1420614a0@@QEAA@AEAVVMFile@1234@AEBV0Abc@1234@@Z"
    overrides["??0Multiname@AS3@GFx@Scaleform@f4m_1420e12c0@@QEAA@AEAVVMFile@1234@AEBV0Abc@1234@@Z"] = "??0Multiname@AS3@GFx@Scaleform@f4m_1420614a0@@QEAA@AEAVVMFile@1234@AEBV0Abc@1234@@Z"
    overrides["??0Multiname@AS3@GFx@Scaleform@f4m_1420e26e0@@QEAA@AEAVVMFile@1234@AEBV0Abc@1234@@Z"] = "??0Multiname@AS3@GFx@Scaleform@f4m_1420614a0@@QEAA@AEAVVMFile@1234@AEBV0Abc@1234@@Z"
    overrides["??0Multiname@AS3@GFx@Scaleform@f4m_1420e3700@@QEAA@AEAVVMFile@1234@AEBV0Abc@1234@@Z"] = "??0Multiname@AS3@GFx@Scaleform@f4m_1420614a0@@QEAA@AEAVVMFile@1234@AEBV0Abc@1234@@Z"
    overrides["??0Multiname@AS3@GFx@Scaleform@f4m_1420e3b10@@QEAA@AEAVVMFile@1234@AEBV0Abc@1234@@Z"] = "??0Multiname@AS3@GFx@Scaleform@f4m_1420614a0@@QEAA@AEAVVMFile@1234@AEBV0Abc@1234@@Z"
    overrides["??0Multiname@AS3@GFx@Scaleform@f4m_1420e41d0@@QEAA@AEAVVMFile@1234@AEBV0Abc@1234@@Z"] = "??0Multiname@AS3@GFx@Scaleform@f4m_1420614a0@@QEAA@AEAVVMFile@1234@AEBV0Abc@1234@@Z"
    overrides["??0Multiname@AS3@GFx@Scaleform@f4m_1420e48c0@@QEAA@AEAVVMFile@1234@AEBV0Abc@1234@@Z"] = "??0Multiname@AS3@GFx@Scaleform@f4m_1420614a0@@QEAA@AEAVVMFile@1234@AEBV0Abc@1234@@Z"
    overrides["??0Multiname@AS3@GFx@Scaleform@f4m_1420e51c0@@QEAA@AEAVVMFile@1234@AEBV0Abc@1234@@Z"] = "??0Multiname@AS3@GFx@Scaleform@f4m_1420614a0@@QEAA@AEAVVMFile@1234@AEBV0Abc@1234@@Z"
    overrides["??0Multiname@AS3@GFx@Scaleform@f4m_1420e5ae0@@QEAA@AEAVVMFile@1234@AEBV0Abc@1234@@Z"] = "??0Multiname@AS3@GFx@Scaleform@f4m_1420614a0@@QEAA@AEAVVMFile@1234@AEBV0Abc@1234@@Z"
    overrides["??0Multiname@AS3@GFx@Scaleform@f4m_1420e7d20@@QEAA@AEAVVMFile@1234@AEBV0Abc@1234@@Z"] = "??0Multiname@AS3@GFx@Scaleform@f4m_1420614a0@@QEAA@AEAVVMFile@1234@AEBV0Abc@1234@@Z"
    overrides["??0Multiname@AS3@GFx@Scaleform@f4m_1420ed190@@QEAA@AEAVVMFile@1234@AEBV0Abc@1234@@Z"] = "??0Multiname@AS3@GFx@Scaleform@f4m_1420614a0@@QEAA@AEAVVMFile@1234@AEBV0Abc@1234@@Z"
    overrides["??0Multiname@AS3@GFx@Scaleform@f4m_1420ed560@@QEAA@AEAVVMFile@1234@AEBV0Abc@1234@@Z"] = "??0Multiname@AS3@GFx@Scaleform@f4m_1420614a0@@QEAA@AEAVVMFile@1234@AEBV0Abc@1234@@Z"
    overrides["??0Object@fl@Instances@AS3@GFx@Scaleform@f4m_1420e9c90@@IEAA@AEAVTraits@InstanceTraits@3456@@Z"] = "?FUN_142166f40@f4m_142166f40@@YAPEAXPEAUObject@1@@Z"
    overrides["??0ReadArgs@AS3@GFx@Scaleform@@QEAA@AEAVVM@123@K@Z"] = "??0ReadArgs@AS3@GFx@Scaleform@f4m_142062230@@QEAA@AEAVVM@1234@K@Z"
    overrides["??0ReadArgs@AS3@GFx@Scaleform@f4m_1420de180@@QEAA@AEAVVM@1234@K@Z"] = "??0ReadArgs@AS3@GFx@Scaleform@f4m_142062230@@QEAA@AEAVVM@1234@K@Z"
    overrides["??0ReadArgs@AS3@GFx@Scaleform@f4m_1420de360@@QEAA@AEAVVM@1234@K@Z"] = "??0ReadArgs@AS3@GFx@Scaleform@f4m_142062230@@QEAA@AEAVVM@1234@K@Z"
    overrides["??0ReadArgs@AS3@GFx@Scaleform@f4m_1420e1110@@QEAA@AEAVVM@1234@K@Z"] = "??0ReadArgs@AS3@GFx@Scaleform@f4m_142062230@@QEAA@AEAVVM@1234@K@Z"
    overrides["??0ReadArgs@AS3@GFx@Scaleform@f4m_1420e12c0@@QEAA@AEAVVM@1234@K@Z"] = "??0ReadArgs@AS3@GFx@Scaleform@f4m_142062230@@QEAA@AEAVVM@1234@K@Z"
    overrides["??0ReadArgs@AS3@GFx@Scaleform@f4m_1420e1900@@QEAA@AEAVVM@1234@K@Z"] = "??0ReadArgs@AS3@GFx@Scaleform@f4m_142062230@@QEAA@AEAVVM@1234@K@Z"
    overrides["??0State@TR@AS3@GFx@Scaleform@@QEAA@AEAVTracer@234@_K@Z"] = "??0State@TR@AS3@GFx@Scaleform@f4m_142063670@@QEAA@AEAVTracer@2345@_K@Z"
    overrides["??0State@TR@AS3@GFx@Scaleform@f4m_14207ad30@@QEAA@AEBV012345@@Z"] = "?FUN_142063730@f4m_142063730@@YAPEAUObject@1@PEAU21@PEAUArg1@1@@Z"
    overrides["??0XMLList@fl@Instances@AS3@GFx@Scaleform@f4m_1420e41d0@@IEAA@AEAVTraits@InstanceTraits@3456@@Z"] = "?FUN_142168410@f4m_142168410@@YAPEAXPEAUObject@1@@Z"
    overrides["??1Multiname@AS3@GFx@Scaleform@f4m_1420e12c0@@QEAA@XZ"] = "??1Multiname@AS3@GFx@Scaleform@f4m_14206ccf0@@QEAA@XZ"
    overrides["??1Multiname@AS3@GFx@Scaleform@f4m_1420e26e0@@QEAA@XZ"] = "??1Multiname@AS3@GFx@Scaleform@f4m_14206ccf0@@QEAA@XZ"
    overrides["??1Multiname@AS3@GFx@Scaleform@f4m_1420e3700@@QEAA@XZ"] = "??1Multiname@AS3@GFx@Scaleform@f4m_14206ccf0@@QEAA@XZ"
    overrides["??1Multiname@AS3@GFx@Scaleform@f4m_1420e3b10@@QEAA@XZ"] = "??1Multiname@AS3@GFx@Scaleform@f4m_14206ccf0@@QEAA@XZ"
    overrides["??1Multiname@AS3@GFx@Scaleform@f4m_1420e41d0@@QEAA@XZ"] = "??1Multiname@AS3@GFx@Scaleform@f4m_14206ccf0@@QEAA@XZ"
    overrides["??1Multiname@AS3@GFx@Scaleform@f4m_1420e51c0@@QEAA@XZ"] = "??1Multiname@AS3@GFx@Scaleform@f4m_14206ccf0@@QEAA@XZ"
    overrides["??1Multiname@AS3@GFx@Scaleform@f4m_1420e5ae0@@QEAA@XZ"] = "??1Multiname@AS3@GFx@Scaleform@f4m_14206ccf0@@QEAA@XZ"
    overrides["??1Multiname@AS3@GFx@Scaleform@f4m_1420e7660@@QEAA@XZ"] = "??1Multiname@AS3@GFx@Scaleform@f4m_14206ccf0@@QEAA@XZ"
    overrides["??1Multiname@AS3@GFx@Scaleform@f4m_1420e7d20@@QEAA@XZ"] = "??1Multiname@AS3@GFx@Scaleform@f4m_14206ccf0@@QEAA@XZ"
    overrides["??1Multiname@AS3@GFx@Scaleform@f4m_1420e95a0@@QEAA@XZ"] = "??1Multiname@AS3@GFx@Scaleform@f4m_14206ccf0@@QEAA@XZ"
    overrides["??1Multiname@AS3@GFx@Scaleform@f4m_1420ed190@@QEAA@XZ"] = "??1Multiname@AS3@GFx@Scaleform@f4m_14206ccf0@@QEAA@XZ"
    overrides["??1Multiname@AS3@GFx@Scaleform@f4m_1420ed560@@QEAA@XZ"] = "??1Multiname@AS3@GFx@Scaleform@f4m_14206ccf0@@QEAA@XZ"
    overrides["??1ReadArgs@AS3@GFx@Scaleform@f4m_1420de180@@QEAA@XZ"] = "??1SmallValueList@AS3@GFx@Scaleform@f4m_14206d050@@QEAA@XZ"
    overrides["??1ReadArgs@AS3@GFx@Scaleform@f4m_1420de360@@QEAA@XZ"] = "??1SmallValueList@AS3@GFx@Scaleform@f4m_14206d050@@QEAA@XZ"
    overrides["??1ReadArgs@AS3@GFx@Scaleform@f4m_1420e1110@@QEAA@XZ"] = "??1SmallValueList@AS3@GFx@Scaleform@f4m_14206d050@@QEAA@XZ"
    overrides["??1ReadArgs@AS3@GFx@Scaleform@f4m_1420e12c0@@QEAA@XZ"] = "??1SmallValueList@AS3@GFx@Scaleform@f4m_14206d050@@QEAA@XZ"
    overrides["??1ReadArgs@AS3@GFx@Scaleform@f4m_1420e1900@@QEAA@XZ"] = "??1SmallValueList@AS3@GFx@Scaleform@f4m_14206d050@@QEAA@XZ"
    overrides["??1ReadValueObject@AS3@GFx@Scaleform@f4m_1420e7b90@@QEAA@XZ"] = "??1ReadValueObject@AS3@GFx@Scaleform@f4m_14206d950@@QEAA@XZ"
    overrides["??1ReadValueObject@AS3@GFx@Scaleform@f4m_1420eca10@@QEAA@XZ"] = "??1ReadValueObject@AS3@GFx@Scaleform@f4m_14206d950@@QEAA@XZ"
    overrides["?ActivateLastDoor@AIProcess@f4m_140d9a9f0@@QEAA_NPEAVActor@2@@Z"] = "?ActivateLastDoor@AIProcess@f4m_140e3cd00@@QEAA_NPEAVActor@2@@Z"
    overrides["?AddMovedReference@BGSSaveLoadReferencesMap@f4m_140cdc9d0@@QEAAXI@Z"] = "?FUN_140ce2ca0@f4m_140ce2ca0@@YAXPEAUSaveLoadReferencesMap@1@I@Z"
    overrides["?AddReference@BGSSaveLoadReferencesMap@f4m_140cdc9d0@@QEAAXII@Z"] = "?FUN_140ce2d70@DetectionManager@f4m_140ce2d70@@QEAAXII@Z"
    overrides["?AddReference@BGSSaveLoadReferencesMap@f4m_140cdc9d0@@QEAAXIIAEBVNiPoint3@@@Z"] = "?AddReference@BGSSaveLoadReferencesMap@f4m_140cfce60@@QEAAXIIAEBVNiPoint3@@@Z"
    overrides["?CanBeNull@Tracer@AS3@GFx@Scaleform@f4m_142090720@@QEBA?AW4TraceNullType@Value@2345@AEBVTraits@InstanceTraits@2345@@Z"] = "?FUN_142082bd0@f4m_142082bd0@@YAHPEAUObject@1@PEAURef@1@@Z"
    overrides["?CheckforNewPackage@AIProcess@f4m_140d9a9f0@@QEAA_NPEAVActor@2@_N@Z"] = "?CheckforNewPackage@AIProcess@f4m_140e28f80@@QEAA_NPEAVActor@2@_N@Z"
    overrides["?ClearAnimationStates@Actor@f4m_140d9a9f0@@QEAAXXZ"] = "?FUN_140d7dfe0@f4m_140d7dfe0@@YAXPEAUActorStub@1@@Z"
    overrides["?DecRef@Renderer@BSGraphics@f4m_1403a1fe0@@QEAAXPEAVTriShape@23@@Z"] = "?FUN_141d0c5d0@f4m_141d0c5d0@@YAXPEAUObject@1@PEAUArg1@1@@Z"
    overrides["?Desync@RefrInteraction@f4m_140d9a9f0@@SAXAEBVTESObjectREFR@2@_N@Z"] = "?Desync@RefrInteraction@f4m_140f1d2d0@@SAXAEBVTESObjectREFR@2@_N@Z"
    overrides["?DispelPermanentMagic@Actor@f4m_140d9a9f0@@QEAAX_N0000@Z"] = "?DispelPermanentMagic@Actor@f4m_140e12c50@@QEAAX_N0000@Z"
    overrides["?DoDeathStuff@Actor@f4m_140d9a9f0@@QEAAXXZ"] = "?DoDeathStuff@Actor@f4m_140da8870@@QEAAXXZ"
    overrides["?ExecuteVTableIndUnsafe@VM@AS3@GFx@Scaleform@@AEAAXKAEBVTraits@234@AEAVValue@234@IPEBV6234@@Z"] = "?ExecuteVTableIndUnsafe@VM@AS3@GFx@Scaleform@f4m_1420995d0@@AEAAXKAEBVTraits@2345@AEAVValue@2345@IPEBV72345@@Z"
    overrides["?ExecuteVTableIndUnsafe@VM@AS3@GFx@Scaleform@f4m_1420de180@@AEAAXKAEBVTraits@2345@AEAVValue@2345@IPEBV72345@@Z"] = "?ExecuteVTableIndUnsafe@VM@AS3@GFx@Scaleform@f4m_1420995d0@@AEAAXKAEBVTraits@2345@AEAVValue@2345@IPEBV72345@@Z"
    overrides["?FUN_140094c80@ExtraDataList@f4m_140d9a9f0@@QEAAXXZ"] = "?RemoveSayToTopicInfoExtraData@f4m_140094c80@@YA_NPEAVExtraDataList@1@@Z"
    overrides["?FUN_140376060@@YA_NPEAUKernel@?$CellMap@UTaskPtr@@@@PEAUEntry@2@IAEBIAEAUAlwaysMatchFunctor@@@Z"] = "?ConditionalRemoveAt@ScatterTable_140376060@f4m_140376060@@QEAA_NPEAUScatterEntry_140376060@2@IPEBIPEAUAlwaysMatch_140376060@2@@Z"
    overrides["?FUN_1403ee090@f4m_1403c93b0@@YA_NPEAVObject_1403c93b0@1@PEAXI@Z"] = "?MoveToEditorLocation@TESObjectREFR@f4m_1403ee090@@QEAA_NPEAVTESForm@2@_N@Z"
    overrides["?FUN_140411410@f4m_1403c93b0@@YAPEAXPEAVObject_1403c93b0@1@PEAX@Z"] = "FUN_140411410"
    overrides["?FUN_140e3d0a0@AIProcess@f4m_140d9a9f0@@QEBA_NXZ"] = "?HasOptionalByteAt10Offset577@f4m_140e3d0a0@@YA_NPEBQEBE@Z"
    overrides["?FUN_140e447f0@AIProcess@f4m_140d9a9f0@@QEBA_NXZ"] = "?HasOptionalByteAt10Offset581@f4m_140e447f0@@YA_NPEBQEBE@Z"
    overrides["?FUN_140f287d0@MovementControllerNPC@f4m_140d9a9f0@@QEAAXXZ"] = "?RefreshState@RefreshableObject@f4m_140f287d0@@QEAAXXZ"
    overrides["?FUN_1420a3550@AS3@GFx@Scaleform@f4m_1420bb4f0@@YAPEAUClassTraits@1234@PEAVVM@1234@PEAUValue@1234@@Z"] = "?GetClassTraits@VM@AS3@GFx@Scaleform@f4m_1420a3550@@QEBAAEBVTraits@ClassTraits@2345@AEBVValue@2345@@Z"
    overrides["?FUN_1420a9d40@f4m_1420ee130@@YAPEAUSlotTable@1@PEAXPEAUTraits@1@@Z"] = "?FUN_1420a9d40@f4m_1420a9d40@@YA_J_J0@Z"
    overrides["?FUN_1420bebb0@AS3@GFx@Scaleform@f4m_1420bb4f0@@YAXPEAUValueStack@1234@PEAUValue@1234@_N@Z"] = "?PopReserved@ValueStack@AS3@GFx@Scaleform@f4m_1420bebb0@@QEAAXPEAVValue@2345@_N@Z"
    overrides["?FUN_1420cbf50@@YAXPEAXPEBX_K@Z"] = "?ResizeNoConstruct@?$ArrayDataBase@VValue@AS3@GFx@Scaleform@f4m_1420cbf50@@U?$AllocatorDH@VValue@AS3@GFx@Scaleform@f4m_1420cbf50@@$01@45@UArrayDefaultPolicy@45@@Scaleform@f4m_1420cbf50@@QEAAXPEBX_K@Z"
    overrides["?FUN_1420cc3a0@AS3@GFx@Scaleform@f4m_1420bb4f0@@YAPEAUClassTraits@1234@PEAVVM@1234@PEAUVMFile@1234@PEAUMultiname@1234@@Z"] = "?Resolve2ClassTraits@VM@AS3@GFx@Scaleform@f4m_1420cc3a0@@QEAAPEBVTraits@ClassTraits@2345@AEAVVMFile@2345@AEBVMultiname@Abc@2345@@Z"
    overrides["?FUN_1421192b0@EntryDBBase_140d54b60@f4m_142115480@@QEAAXPEAUEntry_140d54b60@2@I@Z"] = "?ReleaseEntry@EntryDBBase_1421192b0@BSResource@f4m_1421192b0@@QEAAXPEAUEntry_1421192b0@23@I@Z"
    overrides["?FUN_1421a9920@AS3@GFx@Scaleform@f4m_1420bb4f0@@YA_NPEAUHandlerTable@1234@_KAEA_K@Z"] = "?FindExceptionInfo@Exception@MethodBodyInfo@Abc@AS3@GFx@Scaleform@f4m_1421a9920@@QEBA_N_KAEA_K@Z"
    overrides["?FinishDying@AIProcess@f4m_140d9a9f0@@QEAAXPEAVActor@2@@Z"] = "?FinishDying@AIProcess@f4m_140e3c000@@QEAAXPEAVActor@2@@Z"
    overrides["?GetClassTraits@VM@AS3@GFx@Scaleform@f4m_1420dd220@@QEBAAEBVTraits@ClassTraits@2345@AEBVValue@2345@@Z"] = "?GetClassTraits@VM@AS3@GFx@Scaleform@f4m_1420a3550@@QEBAAEBVTraits@ClassTraits@2345@AEBVValue@2345@@Z"
    overrides["?GetEditorDead@TESObjectREFR@f4m_140d9a9f0@@QEBA_NXZ"] = "?FUN_1403f3ae0@f4m_1403f3ae0@@YA_NPEAUTaggedForm@1@@Z"
    overrides["?GetNextPropIndex@Namespace@fl@Instances@AS3@GFx@Scaleform@f4m_1420e5ea0@@QEBA?AVGlobalSlotIndex@4567@V84567@@Z"] = "?GetNextPropIndex@Namespace@fl@Instances@AS3@GFx@Scaleform@f4m_1421931f0@@QEBA?AVGlobalSlotIndex@4567@V84567@@Z"
    overrides["?GetNull@Value@AS3@GFx@Scaleform@f4m_1420e5ea0@@SAAEBV12345@XZ"] = "?FUN_1420a95a0@f4m_1420a95a0@@YAPEAXXZ"
    overrides["?GetQuestObject@TESObjectREFR@f4m_140d9a9f0@@QEBA_NXZ"] = "?FUN_1403f5d50@f4m_1403f5d50@@YAEPEAX@Z"
    overrides["?GetSlotInfo@Slots@AS3@GFx@Scaleform@f4m_1420ecc10@@QEBAAEBVSlotInfo@2345@VAbsoluteIndex@2345@@Z"] = "?GetSlotInfo@Slots@f4m_1420ac520@@QEBAAEBUSlotInfo@2@UAbsoluteIndex@2@@Z"
    overrides["?GetWorldspace@TESObjectREFR@f4m_140cdc9d0@@QEAAPEAVTESWorldSpace@2@XZ"] = "?GetWorldspace@TESObjectREFR@f4m_14040f290@@QEAAPEAVTESWorldSpace@2@XZ"
    overrides["?HandleLeaveHigh@PowerArmor@f4m_140d9a9f0@@YAXAEAVActor@2@W4PROCESS_TYPE@2@@Z"] = "?HandleLeaveHigh@PowerArmor@f4m_1409cc7d0@@YAXAEAVActor@2@W4PROCESS_TYPE@2@@Z"
    overrides["?Initialize@BGSUnloadedFormBuffer@f4m_140cdc9d0@@QEAAXPEAVBGSSaveFormBuffer@2@@Z"] = "?Initialize@BGSUnloadedFormBuffer@@QEAAXPEAVBGSSaveFormBuffer@@@Z"
    overrides["?InitializeBlock@Tracer@AS3@GFx@Scaleform@f4m_1420d9a00@@QEAAXAEAVBlock@TR@2345@AEBV672345@@Z"] = "?InitializeBlock@Tracer@AS3@GFx@Scaleform@f4m_1420b08e0@@QEAAXAEAVBlock@TR@2345@AEBV672345@@Z"
    overrides["?IsActorFollowingEscortingPlayer@PlayerCharacter@f4m_140d9a9f0@@QEAA_NPEAVActor@2@@Z"] = "?IsActorFollowingEscortingPlayer@PlayerCharacter@f4m_140ea2040@@QEAA_NPEAVActor@2@@Z"
    overrides["?IsInterruptPackage@TESPackage@f4m_140d9a9f0@@QEAA_NXZ"] = "?IsInterruptPackage@TESPackage@f4m_14071c7d0@@QEAA_NXZ"
    overrides["?MergeBlock@Tracer@AS3@GFx@Scaleform@f4m_1420d9a00@@QEAA?AVCheckResult@2345@AEAVBlock@TR@2345@AEBV782345@@Z"] = "?MergeBlock@Tracer@AS3@GFx@Scaleform@f4m_1420b7f90@@QEAA?AVCheckResult@2345@AEAVBlock@TR@2345@AEBV782345@@Z"
    overrides["?Pick@SparseArray@Impl@AS3@GFx@Scaleform@f4m_1420e90b0@@QEAAXAEAVValueStack@3456@_K@Z"] = "?Pick@SparseArray@Impl@AS3@GFx@Scaleform@@QEAAXAEAVValueStack@345@_K@Z"
    overrides["?Pick@Value@AS3@GFx@Scaleform@f4m_1420e41d0@@QEAAXPEAVObject@2345@@Z"] = "?FUN_1420be0d0@f4m_1420be0d0@@YAXPEAVValue@AS3@GFx@Scaleform@1@PEAVObject@3451@@Z"
    overrides["?Pick@Value@AS3@GFx@Scaleform@f4m_1420e95a0@@QEAAXPEAVClass@2345@@Z"] = "?Pick@Value@AS3@GFx@Scaleform@f4m_1420be050@@QEAAXPEAVClass@2345@@Z"
    overrides["?PickUnsafe@Value@AS3@GFx@Scaleform@f4m_1420e99e0@@QEAAXPEAVFunctionBase@Instances@2345@@Z"] = "?PickUnsafe@Value@AS3@GFx@Scaleform@f4m_14219a1d0@@QEAAXPEAVFunctionBase@Instances@2345@@Z"
    overrides["?ProcessQueue@BSPortalGraph@f4m_142813310@@QEAAXXZ"] = "?ProcessQueue@BSPortalGraph@f4m_141cbcf00@@QEAAXXZ"
    overrides["?PushBack@SparseArray@Impl@AS3@GFx@Scaleform@@QEAAXAEBVValue@345@@Z"] = "?FUN_14219ad70@f4m_14219ad70@@YAXPEAUNode_14219ad70@1@PEAX@Z"
    overrides["?Read@StackReader@AS3@GFx@Scaleform@@IEAAXAEAVMultiname@234@@Z"] = "?Read@StackReader@AS3@GFx@Scaleform@f4m_1420c38d0@@IEAAXAEAVMultiname@2345@@Z"
    overrides["?Read@StackReader@AS3@GFx@Scaleform@f4m_1420e12c0@@IEAAXAEAVMultiname@2345@@Z"] = "?Read@StackReader@AS3@GFx@Scaleform@f4m_1420c38d0@@IEAAXAEAVMultiname@2345@@Z"
    overrides["?Read@StackReader@AS3@GFx@Scaleform@f4m_1420e26e0@@IEAAXAEAVMultiname@2345@@Z"] = "?Read@StackReader@AS3@GFx@Scaleform@f4m_1420c38d0@@IEAAXAEAVMultiname@2345@@Z"
    overrides["?Read@StackReader@AS3@GFx@Scaleform@f4m_1420e3700@@IEAAXAEAVMultiname@2345@@Z"] = "?Read@StackReader@AS3@GFx@Scaleform@f4m_1420c38d0@@IEAAXAEAVMultiname@2345@@Z"
    overrides["?Read@StackReader@AS3@GFx@Scaleform@f4m_1420e3b10@@IEAAXAEAVMultiname@2345@@Z"] = "?Read@StackReader@AS3@GFx@Scaleform@f4m_1420c38d0@@IEAAXAEAVMultiname@2345@@Z"
    overrides["?Read@StackReader@AS3@GFx@Scaleform@f4m_1420e41d0@@IEAAXAEAVMultiname@2345@@Z"] = "?Read@StackReader@AS3@GFx@Scaleform@f4m_1420c38d0@@IEAAXAEAVMultiname@2345@@Z"
    overrides["?Read@StackReader@AS3@GFx@Scaleform@f4m_1420e51c0@@IEAAXAEAVMultiname@2345@@Z"] = "?Read@StackReader@AS3@GFx@Scaleform@f4m_1420c38d0@@IEAAXAEAVMultiname@2345@@Z"
    overrides["?Read@StackReader@AS3@GFx@Scaleform@f4m_1420e5ae0@@IEAAXAEAVMultiname@2345@@Z"] = "?Read@StackReader@AS3@GFx@Scaleform@f4m_1420c38d0@@IEAAXAEAVMultiname@2345@@Z"
    overrides["?Read@StackReader@AS3@GFx@Scaleform@f4m_1420e7d20@@IEAAXAEAVMultiname@2345@@Z"] = "?Read@StackReader@AS3@GFx@Scaleform@f4m_1420c38d0@@IEAAXAEAVMultiname@2345@@Z"
    overrides["?Read@StackReader@AS3@GFx@Scaleform@f4m_1420ed190@@IEAAXAEAVMultiname@2345@@Z"] = "?Read@StackReader@AS3@GFx@Scaleform@f4m_1420c38d0@@IEAAXAEAVMultiname@2345@@Z"
    overrides["?Read@StackReader@AS3@GFx@Scaleform@f4m_1420ed560@@IEAAXAEAVMultiname@2345@@Z"] = "?Read@StackReader@AS3@GFx@Scaleform@f4m_1420c38d0@@IEAAXAEAVMultiname@2345@@Z"
    overrides["?RegisterOrigOpCode@Tracer@AS3@GFx@Scaleform@f4m_1420d9a00@@AEAAX_K@Z"] = "?RegisterOrigOpCode@Tracer@AS3@GFx@Scaleform@f4m_1420c4f50@@AEAAX_K@Z"
    overrides["?RemoveFarSkinObject@Actor@f4m_140d9a9f0@@QEAAXXZ"] = "?RemoveFarSkinObject@Actor@f4m_140d74b70@@QEAAXXZ"
    overrides["?RemoveLargeRefOwnerCell@ExtraDataList@@QEAAXPEAVTESObjectCELL@@@Z"] = "?RemoveLargeRefOwnerCell@ExtraDataList@f4m_140089910@@QEAAXPEAVTESObjectCELL@2@@Z"
    overrides["?Resolve2ClassTraits@VM@AS3@GFx@Scaleform@@QEAAPEBVTraits@ClassTraits@234@AEAVVMFile@234@AEBVMultiname@Abc@234@@Z"] = "?Resolve2ClassTraits@VM@AS3@GFx@Scaleform@f4m_1420cc3a0@@QEAAPEBVTraits@ClassTraits@2345@AEAVVMFile@2345@AEBVMultiname@Abc@2345@@Z"
    overrides["?RestoreFullHealthAndConditions@Actor@f4m_140d9a9f0@@QEAAXXZ"] = "?RestoreFullHealthAndConditions@Actor@f4m_140d7a370@@QEAAXXZ"
    overrides["?SetHeader@BGSSaveFormBuffer@f4m_140cdc9d0@@QEAAXIVBGSChangeFlags@2@W4ENUM_FORM_ID@@E@Z"] = "?FUN_140d09510@@YAXPEAVBGSSaveFormBuffer@@IVBGSChangeFlags@@W4ENUM_FORM_ID@@E@Z"
    overrides["?SetProperty@AS3@GFx@Scaleform@f4m_1420e7d20@@YA?AVCheckResult@1234@AEAVVM@1234@AEBVValue@1234@AEBVMultiname@1234@1@Z"] = "?FUN_1420d1140@f4m_1420d1140@@YA?AUCheckResult@AS3@GFx@Scaleform@1@AEAVVM@3451@AEBVValue@3451@AEBVMultiname@3451@1@Z"
    overrides["?SetProperty@AS3@GFx@Scaleform@f4m_1420ed190@@YA?AVCheckResult@1234@AEAVVM@1234@AEBVValue@1234@AEBVMultiname@1234@1@Z"] = "?FUN_1420d1140@f4m_1420d1140@@YA?AUCheckResult@AS3@GFx@Scaleform@1@AEAVVM@3451@AEBVValue@3451@AEBVMultiname@3451@1@Z"
    overrides["?SetRTNameUnsafe@Multiname@AS3@GFx@Scaleform@f4m_1420e7660@@IEAAXAEBVValue@2345@@Z"] = "?SetRTNameUnsafe@Multiname@AS3@GFx@Scaleform@f4m_1420d1dc0@@QEAAXAEBVValue@2345@@Z"
    overrides["?SetRefMetaDataSeenTime@BGSLocation@f4m_140d9a9f0@@SAXII@Z"] = "?FUN_140380de0@f4m_140380de0@@YAXHH@Z"
    overrides["?SetWantDormant@TESQuest@f4m_14037f900@@QEAAX_N@Z"] = "?FUN_1405d6600@f4m_1405d6600@@YAX_K0@Z"
    overrides["?SkipDeadCode@Tracer@AS3@GFx@Scaleform@f4m_1420d9a00@@AEAAXAEA_K@Z"] = "?SkipDeadCode@Tracer@AS3@GFx@Scaleform@f4m_1420d5d50@@AEAAXAEA_K@Z"
    overrides["?StopCombatandAlarmonActor@ProcessLists@f4m_140d9a9f0@@QEAAXPEAVActor@2@_N@Z"] = "?FUN_140f094e0@f4m_140f094e0@@YAX_K0E@Z"
    overrides["?SubstituteOpCode@Tracer@AS3@GFx@Scaleform@f4m_1420d9a00@@AEAA_NW4OpCode@Code@Abc@2345@AEA_KAEAVState@TR@2345@@Z"] = "?SubstituteOpCode@Tracer@AS3@GFx@Scaleform@f4m_1420d68a0@@AEAA_NW4OpCode@Code@Abc@2345@AEA_KAEAVState@TR@2345@@Z"
    overrides["?ToStringDataPtr@StringView@Abc@AS3@GFx@Scaleform@@QEBA?AVStringDataPtr@5@XZ"] = "?FUN_1421b0770@f4m_1421b0770@@YAPEAXPEAUObject@1@PEIAUObject2@1@@Z"
    overrides["?UpdateVoiceTimer@Actor@f4m_140d9a9f0@@QEAAX_N@Z"] = "?UpdateVoiceTimer@Actor@f4m_140da9af0@@QEAAX_N@Z"
    overrides["?exec_opcode@State@TR@AS3@GFx@Scaleform@f4m_1420d9a00@@QEAAXW4OpCode@Code@Abc@3456@AEA_K@Z"] = "?FUN_1420ea5a0@Tracer@@QEAAXHPEA_K@Z"
    overrides["FUN_14066b6c0"] = "?FUN_14066b6c0@f4m_14066b6c0@@YA_N_K0@Z"
    overrides["FUN_1420a2e70"] = "?FUN_1420a2e70@f4m_1420a2e70@@YAPEAXPEAUCacheOwner_1420a2e70@1@@Z"
    overrides["FUN_1420a3550"] = "?GetClassTraits@VM@AS3@GFx@Scaleform@f4m_1420a3550@@QEBAAEBVTraits@ClassTraits@2345@AEBVValue@2345@@Z"
    overrides["FUN_142185e50"] = "?EscapeElementValue@XML@fl@Instances@AS3@GFx@Scaleform@f4m_142185e50@@SAXAEAVStringBuffer@67@AEBVASString@567@@Z"

    # p110: auto-resolved Scaleform/AS3 alias + shape matches
    overrides["?Append@SparseArray@Impl@AS3@GFx@Scaleform@@QEAAXIPEBVValue@345@@Z"] = "?Append@SparseArray@Impl@AS3@GFx@Scaleform@@QEAAXIPEBVValue@345@@Z"
    overrides["?Append@SparseArray@Impl@AS3@GFx@Scaleform@f4m_142098020@@QEAAXIPEBVValue@3456@@Z"] = "?Append@SparseArray@Impl@AS3@GFx@Scaleform@@QEAAXIPEBVValue@345@@Z"
    overrides["?AppendChar@StringBuffer@Scaleform@f4m_142185e50@@QEAAXK@Z"] = "?FUN_1421240c0@f4m_1421240c0@@YAXPEA_JI@Z"
    overrides["?CheckObject@StackReader@AS3@GFx@Scaleform@f4m_1420c38d0@@QEBAXAEBVValue@2345@@Z"] = "?FUN_1420835b0@f4m_1420835b0@@YAXPEAUContext_1420835b0@1@PEAUInfo_1420835b0@1@@Z"
    overrides["?GetAbsolutePath@DisplayObject@GFx@Scaleform@@QEBAPEBDPEAVString@23@@Z"] = "?GetAbsolutePath@DisplayObject@GFx@Scaleform@f4m_1421e56d0@@QEBAPEBDPEAVString@34@@Z"
    overrides["?PickRTNameUnsafe@Multiname@AS3@GFx@Scaleform@f4m_1420c38d0@@IEAAXAEAVVSBase@2345@@Z"] = "?PickRTNameUnsafe@Multiname@AS3@GFx@Scaleform@f4m_1420be180@@QEAAXAEAVVSBase@2345@@Z"
    overrides["?PushBack@SparseArray@Impl@AS3@GFx@Scaleform@f4m_142098020@@QEAAXAEBVValue@3456@@Z"] = "?PushBack@SparseArray@Impl@AS3@GFx@Scaleform@@QEAAXAEBVValue@345@@Z"
    overrides["FUN_14207dae0"] = "?AddRefInternal@Value@AS3@GFx@Scaleform@f4m_14207dae0@@QEBAXXZ"
    overrides["FUN_14207db50"] = "?AddRefWeakRef@Value@AS3@GFx@Scaleform@f4m_14207db50@@AEBAXXZ"
    # p110: CRT/math tail from GFx closure (fo4_crt_abi.c _WIN32 implementations)
    overrides["_mm_prefetch"] = "fo4_mm_prefetch"
    overrides["FUN_14293764e"] = "modf"

    # p110: auto-resolved Scaleform/AS3 alias + shape matches
    overrides["?Assign@Value@AS3@GFx@Scaleform@f4m_1420e7660@@QEAAXAEBV12345@@Z"] = "?Assign@Value@AS3@GFx@Scaleform@f4m_142078dc0@@QEAAXAEBV12345@@Z"
    overrides["?AssignUnsafe@Value@AS3@GFx@Scaleform@f4m_142078590@@QEAAXPEAUASStringNode@345@@Z"] = "?AssignUnsafe@Value@AS3@GFx@Scaleform@@QEAAXPEAUASStringNode@34@@Z"
    overrides["?AssignUnsafe@Value@AS3@GFx@Scaleform@f4m_14207a290@@QEAAXPEAUASStringNode@345@@Z"] = "?AssignUnsafe@Value@AS3@GFx@Scaleform@@QEAAXPEAUASStringNode@34@@Z"
    overrides["?ContainsNamespace@Multiname@AS3@GFx@Scaleform@f4m_1420e7660@@QEBA_NAEBVNamespace@fl@Instances@2345@@Z"] = "?ContainsNamespace@Multiname@AS3@GFx@Scaleform@f4m_142086ea0@@QEBA_NAEBVNamespace@fl@Instances@2345@@Z"
    overrides["?Convert2PrimitiveValueUnsafeHintNumber@Value@AS3@GFx@Scaleform@@QEBA?AVCheckResult@234@AEAV1234@@Z"] = "?Convert2PrimitiveValueUnsafeHintNumber@Value@AS3@GFx@Scaleform@f4m_142078dc0@@QEBA?AVCheckResult@2345@AEAV12345@@Z"
    overrides["?CreateConstStringNode@ASStringManager@GFx@Scaleform@f4m_142078590@@QEAAPEAUASStringNode@234@PEBD_KK@Z"] = "?CreateConstStringNode@ASStringManager@GFx@Scaleform@f4m_1421abe60@@QEAAPEAUASStringNode@234@PEBD_KK@Z"
    overrides["?CreateConstStringNode@ASStringManager@GFx@Scaleform@f4m_14207a290@@QEAAPEAUASStringNode@234@PEBD_KK@Z"] = "?CreateConstStringNode@ASStringManager@GFx@Scaleform@f4m_1421abe60@@QEAAPEAUASStringNode@234@PEBD_KK@Z"
    overrides["?CreateConstStringNode@ASStringManager@GFx@Scaleform@f4m_142098020@@QEAAPEAUASStringNode@234@PEBD_KK@Z"] = "?CreateConstStringNode@ASStringManager@GFx@Scaleform@f4m_1421abe60@@QEAAPEAUASStringNode@234@PEBD_KK@Z"
    overrides["?FindProperty@Object@AS3@GFx@Scaleform@f4m_1420e7660@@QEAAXAEAVPropRef@2345@AEBVMultiname@2345@W4FindPropAttr@2345@@Z"] = "?FindProperty@Object@AS3@GFx@Scaleform@f4m_14209bba0@@QEAAXAEAVPropRef@2345@AEBVMultiname@2345@W4FindPropAttr@2345@@Z"
    overrides["?GetDetailValue@VMAbcFile@AS3@GFx@Scaleform@f4m_142098020@@QEAA?AVValue@2345@AEBVValueDetail@Abc@2345@@Z"] = "?GetDetailValue@VMAbcFile@AS3@GFx@Scaleform@f4m_1420a4f30@@QEAA?AVValue@2345@AEBVValueDetail@Abc@2345@@Z"
    overrides["?IsNEGATIVE_ZERO@NumberUtil@GFx@Scaleform@f4m_142088350@@YA_NN@Z"] = "?IsNEGATIVE_ZERO@NumberUtil@GFx@Scaleform@f4m_1421ae800@@YA_NN@Z"
    overrides["?IsNaN@Value@AS3@GFx@Scaleform@@QEBA_NXZ"] = "?IsNaN@Value@AS3@GFx@Scaleform@f4m_1420b42e0@@QEBA_NXZ"
    overrides["?IsPOSITIVE_ZERO@NumberUtil@GFx@Scaleform@f4m_142088350@@YA_NN@Z"] = "?IsPOSITIVE_ZERO@NumberUtil@GFx@Scaleform@f4m_1421ae820@@YA_NN@Z"
    overrides["?IsXMLObject@AS3@GFx@Scaleform@f4m_1420e7660@@YA_NPEAVObject@1234@@Z"] = "?IsXMLObject@AS3@GFx@Scaleform@f4m_142078590@@YA_NPEAVObject@1234@@Z"
    overrides["?ReleaseInternal@?$RefCountBaseGC@$0BEI@@AS3@GFx@Scaleform@f4m_142088350@@AEBAXXZ"] = "?ReleaseInternal@?$RefCountBaseGC@$0BEI@@AS3@GFx@Scaleform@@AEBAXXZ"
    overrides["?ReleaseInternal@Value@AS3@GFx@Scaleform@f4m_1420614a0@@AEAAXXZ"] = "?ReleaseInternal@Value@AS3@GFx@Scaleform@f4m_142078dc0@@AEAAXXZ"
    overrides["?ReleaseInternal@Value@AS3@GFx@Scaleform@f4m_1420ed3e0@@AEAAXXZ"] = "?ReleaseInternal@Value@AS3@GFx@Scaleform@f4m_142078dc0@@AEAAXXZ"
    overrides["?ReleaseReserved@ValueRegisterFile@AS3@GFx@Scaleform@@QEAAXG@Z"] = "?ReleaseReserved@ValueRegisterFile@AS3@GFx@Scaleform@f4m_1420c6950@@QEAAXG@Z"
    overrides["?ReleaseReserved@ValueRegisterFile@AS3@GFx@Scaleform@f4m_142098020@@QEAAXG@Z"] = "?ReleaseReserved@ValueRegisterFile@AS3@GFx@Scaleform@f4m_1420c6950@@QEAAXG@Z"
    overrides["?ReleaseReserved@ValueStack@AS3@GFx@Scaleform@@QEAAXPEAVValue@234@@Z"] = "?ReleaseReserved@ValueStack@AS3@GFx@Scaleform@f4m_1420c6a90@@QEAAXPEAVValue@2345@@Z"
    overrides["?ReleaseReserved@ValueStack@AS3@GFx@Scaleform@f4m_142098020@@QEAAXPEAVValue@2345@@Z"] = "?ReleaseReserved@ValueStack@AS3@GFx@Scaleform@f4m_1420c6a90@@QEAAXPEAVValue@2345@@Z"
    overrides["?ToNumberValueInline@Value@AS3@GFx@Scaleform@@QEAA?AVCheckResult@234@XZ"] = "?ToNumberValueInline@Value@AS3@GFx@Scaleform@f4m_1420d8e40@@QEAA?AVCheckResult@2345@XZ"

    # p110: auto-resolved Scaleform/AS3 alias + shape matches
    overrides["?FUN_1420c8930@f4m_1420cb580@@YAXPEAUPointerArray_1420cb580@1@PEAX_K@Z"] = "?Reserve@?$ArrayDataBase@V?$SPtr@UASStringNode@GFx@Scaleform@f4m_1420c8930@@@AS3@GFx@Scaleform@f4m_1420c8930@@U?$AllocatorLH@V?$SPtr@UASStringNode@GFx@Scaleform@f4m_1420c8930@@@AS3@GFx@Scaleform@f4m_1420c8930@@$0BFE@@45@UArrayDefaultPolicy@45@@Scaleform@f4m_1420c8930@@QEAAXPEBX_K@Z"
    overrides["?FUN_142167f10@Value@AS3@GFx@Scaleform@f4m_1420a4f30@@SA?AV12345@PEAVNamespace@fl@Instances@2345@@Z"] = "?FUN_142167f10@f4m_142167f10@@YAPEAIPEAI_J@Z"

    # p110: auto-resolved Scaleform/AS3 alias + shape matches
    overrides["??$Set@UNodeRef@?$HashNode@UDynAttrsKey@Object@AS3@GFx@Scaleform@@VValue@345@UHashFunctor@12345@@Scaleform@@@?$HashSetBase@U?$HashNode@UDynAttrsKey@Object@AS3@GFx@Scaleform@@VValue@345@UHashFunctor@12345@@Scaleform@@UNodeHashF@12@UNodeAltHashF@12@U?$AllocatorLH@UDynAttrsKey@Object@AS3@GFx@Scaleform@@$01@2@V?$HashsetCachedNodeEntry@U?$HashNode@UDynAttrsKey@Object@AS3@GFx@Scaleform@@VValue@345@UHashFunctor@12345@@Scaleform@@UNodeHashF@12@@2@@Scaleform@@QEAAXPEAXAEBUNodeRef@?$HashNode@UDynAttrsKey@Object@AS3@GFx@Scaleform@@VValue@345@UHashFunctor@12345@@1@@Z"] = "?FUN_1420543a0@HashSet_1420543a0@f4m_1420543a0@@QEAAXPEAXAEBUNodeRef_1420543a0@2@@Z"
    overrides["??$Set@UNodeRef@?$HashNode@UDynAttrsKey@Object@AS3@GFx@Scaleform@f4m_142098020@@VValue@3456@UHashFunctor@123456@@Scaleform@f4m_142098020@@@?$HashSetBase@U?$HashNode@UDynAttrsKey@Object@AS3@GFx@Scaleform@f4m_142098020@@VValue@3456@UHashFunctor@123456@@Scaleform@f4m_142098020@@UNodeHashF@123@UNodeAltHashF@123@U?$AllocatorLH@UDynAttrsKey@Object@AS3@GFx@Scaleform@f4m_142098020@@$01@23@V?$HashsetCachedNodeEntry@U?$HashNode@UDynAttrsKey@Object@AS3@GFx@Scaleform@f4m_142098020@@VValue@3456@UHashFunctor@123456@@Scaleform@f4m_142098020@@UNodeHashF@123@@23@@Scaleform@f4m_142098020@@QEAAXPEAXAEBUNodeRef@?$HashNode@UDynAttrsKey@Object@AS3@GFx@Scaleform@f4m_142098020@@VValue@3456@UHashFunctor@123456@@12@@Z"] = "??$Set@UNodeRef@?$HashNode@UDynAttrsKey@Object@AS3@GFx@Scaleform@f4m_1420e9c90@@VValue@3456@UHashFunctor@123456@@Scaleform@f4m_1420e9c90@@@?$HashSetBase@U?$HashNode@UDynAttrsKey@Object@AS3@GFx@Scaleform@f4m_1420e9c90@@VValue@3456@UHashFunctor@123456@@Scaleform@f4m_1420e9c90@@UNodeHashF@123@UNodeAltHashF@123@U?$AllocatorLH@UDynAttrsKey@Object@AS3@GFx@Scaleform@f4m_1420e9c90@@$01@23@V?$HashsetCachedNodeEntry@U?$HashNode@UDynAttrsKey@Object@AS3@GFx@Scaleform@f4m_1420e9c90@@VValue@3456@UHashFunctor@123456@@Scaleform@f4m_1420e9c90@@UNodeHashF@123@@23@@Scaleform@f4m_1420e9c90@@QEAAXPEAXAEBUNodeRef@?$HashNode@UDynAttrsKey@Object@AS3@GFx@Scaleform@f4m_1420e9c90@@VValue@3456@UHashFunctor@123456@@12@@Z"
    overrides["??0?$HashsetCachedNodeEntry@U?$HashNode@_KVValue@AS3@GFx@Scaleform@@V?$FixedSizeHash@_K@4@@Scaleform@@UNodeHashF@12@@Scaleform@@QEAA@AEBU?$HashNode@_KVValue@AS3@GFx@Scaleform@@V?$FixedSizeHash@_K@4@@1@_J@Z"] = "??0?$HashsetCachedNodeEntry@U?$HashNode@_KVValue@AS3@GFx@Scaleform@f4m_142163500@@V?$FixedSizeHash@_K@45@@Scaleform@f4m_142163500@@UNodeHashF@123@@Scaleform@f4m_142163500@@QEAA@AEBU?$HashNode@_KVValue@AS3@GFx@Scaleform@f4m_142163500@@V?$FixedSizeHash@_K@45@@12@_J@Z"
    overrides["?Compact@?$NiTArray@V?$NiPointer@VNiAVObject@f4m_1407c2490@@@f4m_1407c2490@@V?$NiTNewInterface@V?$NiPointer@VNiAVObject@f4m_1407c2490@@@f4m_1407c2490@@@2@@f4m_1407c2490@@QEAAXXZ"] = "?Compact@?$NiTArray@V?$NiPointer@VNiAVObject@f4m_1401c8680@@@f4m_1401c8680@@V?$NiTNewInterface@V?$NiPointer@VNiAVObject@f4m_1401c8680@@@f4m_1401c8680@@@2@@f4m_1401c8680@@QEAAXXZ"
    overrides["?FUN_1400909d0@f4m_140480910@@YAX_KI@Z"] = "?SetMultiBound@ExtraDataList@f4m_1400909d0@@QEAAXPEAVBSMultiBound@2@@Z"
    overrides["?FUN_1401223b0@f4m_140128780@@YAXPEAUEntryBucketQueue@1@PEAX@Z"] = "?FUN_1401223b0@f4m_1401223b0@@YAXPEAUSlotRing@1@PEAUNodeSink@1@@Z"
    overrides["?FUN_1403c3ed0@TESObjectCELL@@QEBAXAEBV?$NiPointer@VTESObjectREFR@@@@AEAV?$BSTObjectArena@V?$NiPointer@VTESObjectREFR@@@@UBSTObjectArenaScrapAlloc@@$0CA@@@1@Z"] = "?FUN_1403c3ed0@@YAXPEAE000@Z"
    overrides["?FUN_1407c41e0@f4m_1407c2490@@YAXPEAXPEAPEAU?$LODBlock@$0EEM@@1@@Z"] = "?FUN_1407c41e0@f4m_1407c41e0@@YAXPEAUSlotRing@1@PEAUOwner@1@@Z"
    overrides["?FUN_1407c42d0@f4m_1407c2490@@YAXPEAXPEAPEAU?$LODBlock@$0CGM@@1@@Z"] = "?FUN_1407c42d0@f4m_1407c42d0@@YAXPEAUSlotRing@1@PEAUOwner@1@@Z"
    overrides["?FUN_1407c43c0@f4m_1407c2490@@YAXPEAXPEAPEAU?$LODBlock@$0CIM@@1@@Z"] = "?FUN_1407c43c0@f4m_1407c43c0@@YAXPEAUSlotRing@1@PEAUOwner@1@@Z"
    overrides["?FUN_141b4d330@f4m_141b48090@@YAXPEAVBSSystemFileStreamerManager@1@_N@Z"] = "?RequestUncache@Streamer@BSSystemFileStreamer@f4m_141b4d330@@QEAAX_N@Z"
    overrides["?FUN_141c8a8c0@f4m_141c82350@@YAXPEAXI@Z"] = "?FlushRange_141c8a8c0@f4m_141c8a8c0@@YAXPEAU_141c8a8c0_Obj@1@_N@Z"
    overrides["?FUN_1420851c0@f4m_1420ec710@@YAXPEAUMachine_1420ec710@1@PEAUValue_1420ec710@1@1@Z"] = "?Coerce2ReturnType@VM@AS3@GFx@Scaleform@f4m_1420851c0@@QEAAXAEBVValue@2345@AEAV62345@@Z"
    overrides["?FUN_1420ae2b0@AS3@GFx@Scaleform@f4m_1420e95a0@@YAAEAVUserDefined@ClassTraits@1234@PEAVVM@1234@AEAVVMFile@1234@AEBVClassInfo@Abc@1234@@Z"] = "?FUN_1420ae2b0@VM@AS3@GFx@Scaleform@f4m_1420ae2b0@@QEAAPEBVTraits@ClassTraits@2345@AEAVVMFile@2345@AEBVClassInfo@Abc@2345@@Z"
    overrides["?FUN_1420d2630@SlotInfo@AS3@GFx@Scaleform@f4m_1420d1140@@QEBA?AUCheckResult@2345@AEAVVM@2345@AEBVValue@2345@1PEBVVTable@2345@@Z"] = "?SetSlotValue@SlotInfo@AS3@GFx@Scaleform@f4m_1420d2630@@QEBA?AVCheckResult@2345@AEAVVM@2345@AEBVValue@2345@1PEBVVTable@2345@@Z"
    overrides["?FUN_142125710@f4m_142124340@@YAX_K0@Z"] = "?Resize@StringBuffer@Scaleform@f4m_142125710@@QEAAX_K@Z"
    overrides["?FUN_14212bf90@f4m_142041120@@YAPEAVMovieDef@GFx@Scaleform@1@PEAVLoaderImpl@341@PEBDI_K@Z"] = "?CreateMovie@LoaderImpl@GFx@Scaleform@f4m_14212bf90@@QEAAPEAVMovieDef@234@PEBDI_K@Z"
    overrides["?FUN_14213f760@f4m_14213f6f0@@YAXPEAUListOwner_14213f6f0@1@PEAUHeapRegion_14213f6f0@1@@Z"] = "?FreeEntryPage@EntryTable@ContextImpl@Render@Scaleform@f4m_14213f760@@AEAAXPEAUEntryPage@2345@@Z"
    overrides["?FUN_142419610@f4m_142418d80@@YAXPEAX@Z"] = "?FUN_142419610@f4m_142419610@@YAXPEAUHashMap_142419610@1@PEAPEAX1@Z"
    overrides["?FUN_142439a60@f4m_1424352d0@@YA_K_K@Z"] = "?initialize@GlyphCache@Render@Scaleform@@QEAAXXZ"
    overrides["?FUN_14282fb00@f4m_1401e09a0@@YAPEAVEffectManager@1@PEAX@Z"] = "??0BSDistantObjectInstanceRenderer@f4m_14282fb00@@QEAA@XZ"
    overrides["?FindFixedSlot@AS3@GFx@Scaleform@f4m_14209a7c0@@YAPEBVSlotInfo@1234@AEBVTraits@1234@AEBVASString@234@AEBVNamespace@fl@Instances@1234@AEA_KPEAVObject@1234@@Z"] = "?FindFixedSlot@AS3@GFx@Scaleform@f4m_14209a9f0@@YAPEBVSlotInfo@1234@AEBVTraits@1234@AEBVASString@234@AEBVNamespace@fl@Instances@1234@AEA_KPEAVObject@1234@@Z"
    overrides["?FindFixedSlot@AS3@GFx@Scaleform@f4m_1420e7660@@YAPEBVSlotInfo@1234@AEAVVM@1234@AEBVTraits@1234@AEBVMultiname@1234@AEA_KPEAVObject@1234@@Z"] = "?FindFixedSlot@AS3@GFx@Scaleform@f4m_14209a7c0@@YAPEBVSlotInfo@1234@AEAVVM@1234@AEBVTraits@1234@AEBVMultiname@1234@AEA_KPEAVObject@1234@@Z"
    overrides["?FindProperty@VM@AS3@GFx@Scaleform@f4m_1420e3700@@AEAAXAEAVPropRef@2345@AEBVMultiname@2345@AEBV?$ArrayDH@VValue@AS3@GFx@Scaleform@f4m_1420e3700@@$01UArrayDefaultPolicy@45@@45@AEAVVMAppDomain@2345@@Z"] = "?FindProperty@VM@AS3@GFx@Scaleform@f4m_14209bdd0@@QEAAXAEAVPropRef@2345@AEBVMultiname@2345@AEBV?$ArrayDH@VValue@AS3@GFx@Scaleform@f4m_14209bdd0@@$01UArrayDefaultPolicy@45@@45@AEAVVMAppDomain@2345@@Z"
    overrides["?FindProperty@VM@AS3@GFx@Scaleform@f4m_1420e3b10@@AEAAXAEAVPropRef@2345@AEBVMultiname@2345@AEBV?$ArrayDH@VValue@AS3@GFx@Scaleform@f4m_1420e3b10@@$01UArrayDefaultPolicy@45@@45@AEAVVMAppDomain@2345@@Z"] = "?FindProperty@VM@AS3@GFx@Scaleform@f4m_14209bdd0@@QEAAXAEAVPropRef@2345@AEBVMultiname@2345@AEBV?$ArrayDH@VValue@AS3@GFx@Scaleform@f4m_14209bdd0@@$01UArrayDefaultPolicy@45@@45@AEAVVMAppDomain@2345@@Z"
    overrides["?FindProperty@VM@AS3@GFx@Scaleform@f4m_1420e48c0@@AEAAXAEAVPropRef@2345@AEBVMultiname@2345@AEBV?$ArrayDH@VValue@AS3@GFx@Scaleform@f4m_1420e48c0@@$01UArrayDefaultPolicy@45@@45@AEAVVMAppDomain@2345@@Z"] = "?FindProperty@VM@AS3@GFx@Scaleform@f4m_14209bdd0@@QEAAXAEAVPropRef@2345@AEBVMultiname@2345@AEBV?$ArrayDH@VValue@AS3@GFx@Scaleform@f4m_14209bdd0@@$01UArrayDefaultPolicy@45@@45@AEAVVMAppDomain@2345@@Z"
    overrides["?Get@?$AbcMultinameHash@V?$SPtr@VNamespace@fl@Instances@AS3@GFx@Scaleform@f4m_1420a78f0@@@AS3@GFx@Scaleform@f4m_1420a78f0@@$0BFE@@AS3@GFx@Scaleform@f4m_1420a78f0@@QEAAPEAV?$SPtr@VNamespace@fl@Instances@AS3@GFx@Scaleform@f4m_1420a78f0@@@2345@_KJ@Z"] = "?Get@?$AbcMultinameHash@V?$SPtr@VNamespace@fl@Instances@AS3@GFx@Scaleform@f4m_14209fe30@@@AS3@GFx@Scaleform@f4m_14209fe30@@$0BFE@@AS3@GFx@Scaleform@f4m_14209fe30@@QEAAPEAV?$SPtr@VNamespace@fl@Instances@AS3@GFx@Scaleform@f4m_14209fe30@@@2345@_KJ@Z"
    overrides["?GetClassTraits@GlobalObjectCPP@fl@Instances@AS3@GFx@Scaleform@@QEAAPEAVTraits@ClassTraits@456@AEBVASString@56@AEBVNamespace@23456@@Z"] = "?GetClassTraits@GlobalObjectCPP@fl@Instances@AS3@GFx@Scaleform@f4m_142192110@@QEAAPEAVTraits@ClassTraits@4567@AEBVASString@567@AEBVNamespace@234567@@Z"
    overrides["?GetClassTraits@GlobalObjectCPP@fl@Instances@AS3@GFx@Scaleform@f4m_1420cc820@@QEAAPEAVTraits@ClassTraits@4567@AEBVASString@567@AEBVNamespace@234567@@Z"] = "?GetClassTraits@GlobalObjectCPP@fl@Instances@AS3@GFx@Scaleform@f4m_142192110@@QEAAPEAVTraits@ClassTraits@4567@AEBVASString@567@AEBVNamespace@234567@@Z"
    overrides["?GetInternedInstance@Namespace@fl@InstanceTraits@AS3@GFx@Scaleform@@QEAAAEAV12Instances@456@W4NamespaceKind@Abc@456@AEBVASString@56@AEBVValue@456@@Z"] = "?FUN_142192a20@f4m_142192a20@@YAXPEAUObject@1@@Z"
    overrides["?GetNextPropertyName@Namespace@fl@Instances@AS3@GFx@Scaleform@f4m_1420ea1f0@@QEBAXAEAVValue@4567@VGlobalSlotIndex@4567@@Z"] = "?GetNextPropertyName@Namespace@fl@Instances@AS3@GFx@Scaleform@f4m_142193280@@QEBAXAEAVValue@4567@VGlobalSlotIndex@4567@@Z"
    overrides["?GetPropertyUnsafe@AS3@GFx@Scaleform@f4m_1420e51c0@@YA?AVCheckResult@1234@AEAVVM@1234@AEBVValue@1234@AEBVMultiname@1234@AEAV71234@@Z"] = "?FUN_1420aa950@f4m_1420aa950@@YA?AUCheckResult@AS3@GFx@Scaleform@1@AEAVVM@3451@AEBVValue@3451@AEBVMultiname@3451@AEAV73451@@Z"
    overrides["?GetRegisteredClassTraits@VM@AS3@GFx@Scaleform@f4m_1420cc820@@QEAAPEBVTraits@ClassTraits@2345@AEBVMultiname@2345@AEAVVMAppDomain@2345@@Z"] = "?FUN_1420ab870@f4m_1420ab870@@YAPEAXPEAUObject_1420ab870@1@PEAUKey_1420ab870@1@PEAUContext_1420ab870@1@@Z"
    overrides["?GetSuperProperty@AS3@GFx@Scaleform@@YA?AVCheckResult@123@AEAVVM@123@PEBVTraits@123@AEAVValue@123@AEBV7123@AEBVMultiname@123@W4ValTarget@SlotInfo@123@@Z"] = "?GetSuperProperty@AS3@GFx@Scaleform@f4m_1420ad6c0@@YA?AVCheckResult@1234@AEAVVM@1234@PEBVTraits@1234@AEAVValue@1234@AEBV81234@AEBVMultiname@1234@W4ValTarget@SlotInfo@1234@@Z"
    overrides["?GetSuperProperty@AS3@GFx@Scaleform@f4m_1420e5ae0@@YA?AVCheckResult@1234@AEAVVM@1234@PEBVTraits@1234@AEAVValue@1234@AEBV81234@AEBVMultiname@1234@W4ValTarget@SlotInfo@1234@@Z"] = "?GetSuperProperty@AS3@GFx@Scaleform@f4m_1420ad6c0@@YA?AVCheckResult@1234@AEAVVM@1234@PEBVTraits@1234@AEAVValue@1234@AEBV81234@AEBVMultiname@1234@W4ValTarget@SlotInfo@1234@@Z"
    overrides["?MakeClass@UserDefined@ClassTraits@AS3@GFx@Scaleform@f4m_1420e95a0@@QEAA?AV?$Pickable@VUserDefined@Classes@AS3@GFx@Scaleform@f4m_1420e95a0@@@56@XZ"] = "?MakeClass@UserDefined@ClassTraits@AS3@GFx@Scaleform@@QEAA?AV?$Pickable@VUserDefined@Classes@AS3@GFx@Scaleform@@@5@XZ"
    overrides["?MakeInstance@Function@Classes@AS3@GFx@Scaleform@f4m_1420e99e0@@QEBA?AV?$Pickable@VFunction@Instances@AS3@GFx@Scaleform@f4m_1420e99e0@@@56@AEAVVMAbcFile@3456@KAEBV?$ArrayDH@VValue@AS3@GFx@Scaleform@f4m_1420e99e0@@$01UArrayDefaultPolicy@45@@56@AEAVGlobalObjectScript@fl@Instances@3456@@Z"] = "?FUN_142197360@f4m_142197360@@YAPEAXPEAXPEAUObject@1@0H00@Z"
    overrides["?MakeInstanceTraits@Catch@fl@Classes@AS3@GFx@Scaleform@f4m_1420e9230@@QEAA?AV?$SPtr@VCatch@fl@InstanceTraits@AS3@GFx@Scaleform@f4m_1420e9230@@@4567@AEAVVMAbcFile@4567@AEBVExceptionInfo@MethodBodyInfo@Abc@4567@@Z"] = "?FUN_142197f10@f4m_142197f10@@YAPEAUResult_142197f10@1@PEAUSource_142197f10@1@PEAU21@PEAX2@Z"
    overrides["?ReleaseInternal@?$RefCountBaseGC@$0BEI@@AS3@GFx@Scaleform@f4m_142078dc0@@AEBAXXZ"] = "?ReleaseInternal@?$RefCountBaseGC@$0BEI@@AS3@GFx@Scaleform@@AEBAXXZ"
    overrides["?ReleaseInternal@?$RefCountBaseGC@$0BEI@@AS3@GFx@Scaleform@f4m_14209b410@@AEBAXXZ"] = "?ReleaseInternal@?$RefCountBaseGC@$0BEI@@AS3@GFx@Scaleform@@AEBAXXZ"
    overrides["?ReleaseInternal@?$RefCountBaseGC@$0BEI@@AS3@GFx@Scaleform@f4m_14209ed00@@AEBAXXZ"] = "?ReleaseInternal@?$RefCountBaseGC@$0BEI@@AS3@GFx@Scaleform@@AEBAXXZ"
    overrides["?ReleaseInternal@?$RefCountBaseGC@$0BEI@@AS3@GFx@Scaleform@f4m_1420a85d0@@AEBAXXZ"] = "?ReleaseInternal@?$RefCountBaseGC@$0BEI@@AS3@GFx@Scaleform@@AEBAXXZ"
    overrides["?ReleaseInternal@?$RefCountBaseGC@$0BEI@@AS3@GFx@Scaleform@f4m_1420e3ec0@@AEBAXXZ"] = "?ReleaseInternal@?$RefCountBaseGC@$0BEI@@AS3@GFx@Scaleform@@AEBAXXZ"
    overrides["?ReleaseInternal@?$RefCountBaseGC@$0BEI@@AS3@GFx@Scaleform@f4m_1420e5980@@AEBAXXZ"] = "?ReleaseInternal@?$RefCountBaseGC@$0BEI@@AS3@GFx@Scaleform@@AEBAXXZ"
    overrides["?ReleaseInternal@?$RefCountBaseGC@$0BEI@@AS3@GFx@Scaleform@f4m_1420e7f00@@AEBAXXZ"] = "?ReleaseInternal@?$RefCountBaseGC@$0BEI@@AS3@GFx@Scaleform@@AEBAXXZ"
    overrides["?ReleaseInternal@?$RefCountBaseGC@$0BEI@@AS3@GFx@Scaleform@f4m_1420e95a0@@AEBAXXZ"] = "?ReleaseInternal@?$RefCountBaseGC@$0BEI@@AS3@GFx@Scaleform@@AEBAXXZ"
    overrides["?ReleaseNode@ASStringNode@GFx@Scaleform@f4m_142088350@@QEAAXXZ"] = "?ReleaseNode@ASStringNode@GFx@Scaleform@f4m_1421aca00@@QEAAXXZ"
    overrides["?ReleaseNode@ASStringNode@GFx@Scaleform@f4m_14209b410@@QEAAXXZ"] = "?ReleaseNode@ASStringNode@GFx@Scaleform@f4m_1421aca00@@QEAAXXZ"
    overrides["?ReleaseNode@ASStringNode@GFx@Scaleform@f4m_1420a85d0@@QEAAXXZ"] = "?ReleaseNode@ASStringNode@GFx@Scaleform@f4m_1421aca00@@QEAAXXZ"
    overrides["?Remove@?$BSTArray@V?$NiPointer@VBSLight@f4m_142810020@@@f4m_142810020@@VBSTArrayHeapAllocator@@@f4m_142810020@@QEAAXII@Z"] = "?Remove@NiPointerBSLightArray@f4m_142817d40@@QEAAXII@Z"
    overrides["?Reserve@?$ArrayDataBase@Vfmt_record@MsgFormat@Scaleform@f4m_1421b66c0@@U?$AllocatorGH_POD@Vfmt_record@MsgFormat@Scaleform@f4m_1421b66c0@@$01@34@UArrayDefaultPolicy@34@@Scaleform@f4m_1421b66c0@@QEAAXPEBX_K@Z"] = "?Reserve@?$ArrayDataBase@Vfmt_record@MsgFormat@Scaleform@f4m_1421ba120@@U?$AllocatorGH_POD@Vfmt_record@MsgFormat@Scaleform@f4m_1421ba120@@$01@34@UArrayDefaultPolicy@34@@Scaleform@f4m_1421ba120@@QEAAXPEBX_K@Z"
    overrides["?Reserve@?$ArrayDataBase@Vfmt_record@MsgFormat@Scaleform@f4m_1421b9580@@U?$AllocatorGH_POD@Vfmt_record@MsgFormat@Scaleform@f4m_1421b9580@@$01@34@UArrayDefaultPolicy@34@@Scaleform@f4m_1421b9580@@QEAAXPEBX_K@Z"] = "?Reserve@?$ArrayDataBase@Vfmt_record@MsgFormat@Scaleform@f4m_1421ba120@@U?$AllocatorGH_POD@Vfmt_record@MsgFormat@Scaleform@f4m_1421ba120@@$01@34@UArrayDefaultPolicy@34@@Scaleform@f4m_1421ba120@@QEAAXPEBX_K@Z"
    overrides["?Reserve@StringBuffer@Scaleform@f4m_1421b8990@@QEAAX_K@Z"] = "?FUN_1421256b0@f4m_1421256b0@@YAXPEAUStringBuffer@1@_K@Z"
    overrides["?ResizeNoConstruct@?$ArrayDataBase@VValue@AS3@GFx@Scaleform@f4m_142065830@@U?$AllocatorLH@VValue@AS3@GFx@Scaleform@f4m_142065830@@$0BEL@@45@UArrayDefaultPolicy@45@@Scaleform@f4m_142065830@@QEAAXPEBX_K@Z"] = "?ResizeNoConstruct@?$ArrayDataBase@VValue@AS3@GFx@Scaleform@f4m_1420cc130@@U?$AllocatorLH@VValue@AS3@GFx@Scaleform@f4m_1420cc130@@$0BEL@@45@UArrayDefaultPolicy@45@@Scaleform@f4m_1420cc130@@QEAAXPEBX_K@Z"
    overrides["?ResizeNoConstruct@?$ArrayDataBase@VValue@AS3@GFx@Scaleform@f4m_142098020@@U?$AllocatorDH@VValue@AS3@GFx@Scaleform@f4m_142098020@@$01@45@UArrayDefaultPolicy@45@@Scaleform@f4m_142098020@@QEAAXPEBX_K@Z"] = "?ResizeNoConstruct@?$ArrayDataBase@VValue@AS3@GFx@Scaleform@@U?$AllocatorDH@VValue@AS3@GFx@Scaleform@@$01@4@UArrayDefaultPolicy@4@@Scaleform@@QEAAXPEBX_K@Z"
    overrides["?Resolve2ClassTraits@VM@AS3@GFx@Scaleform@f4m_142098020@@QEAAPEBVTraits@ClassTraits@2345@AEAVVMFile@2345@AEBVMultiname@Abc@2345@@Z"] = "?Resolve2ClassTraits@VM@AS3@GFx@Scaleform@f4m_1420cc3a0@@QEAAPEBVTraits@ClassTraits@2345@AEAVVMFile@2345@AEBVMultiname@Abc@2345@@Z"
    overrides["?Resolve2ClassTraits@VM@AS3@GFx@Scaleform@f4m_1420cc3a0@@QEAAPEBVTraits@ClassTraits@2345@AEBVASString@345@AEBVNamespace@fl@Instances@2345@AEAVVMAppDomain@2345@@Z"] = "?FUN_1420cc770@f4m_1420cc770@@YA_J_J_K10@Z"
    overrides["?SetSlotValue@SlotInfo@AS3@GFx@Scaleform@f4m_1420e7b90@@QEBA?AVCheckResult@2345@AEAVVM@2345@AEBVValue@2345@QEAVObject@2345@@Z"] = "?SetSlotValue@SlotInfo@AS3@GFx@Scaleform@f4m_1420d2c70@@QEBA?AVCheckResult@2345@AEAVVM@2345@AEBVValue@2345@QEAVObject@2345@@Z"
    overrides["?SetSlotValue@SlotInfo@AS3@GFx@Scaleform@f4m_1420eca10@@QEBA?AVCheckResult@2345@AEAVVM@2345@AEBVValue@2345@QEAVObject@2345@@Z"] = "?SetSlotValue@SlotInfo@AS3@GFx@Scaleform@f4m_1420d2c70@@QEBA?AVCheckResult@2345@AEAVVM@2345@AEBVValue@2345@QEAVObject@2345@@Z"
    overrides["?SetSlotValue@SlotInfo@AS3@GFx@Scaleform@f4m_1420ecc10@@QEBA?AVCheckResult@2345@AEAVVM@2345@AEBVValue@2345@QEAVObject@2345@@Z"] = "?SetSlotValue@SlotInfo@AS3@GFx@Scaleform@f4m_1420d2c70@@QEBA?AVCheckResult@2345@AEAVVM@2345@AEBVValue@2345@QEAVObject@2345@@Z"
    overrides["?SetSlotValue@SlotInfo@AS3@GFx@Scaleform@f4m_1420ed3e0@@QEBA?AVCheckResult@2345@AEAVVM@2345@AEBVValue@2345@QEAVObject@2345@@Z"] = "?SetSlotValue@SlotInfo@AS3@GFx@Scaleform@f4m_1420d2c70@@QEBA?AVCheckResult@2345@AEAVVM@2345@AEBVValue@2345@QEAVObject@2345@@Z"
    overrides["?SetSlotValue@SlotInfo@AS3@GFx@Scaleform@f4m_1420ed560@@QEBA?AVCheckResult@2345@AEAVVM@2345@AEBVValue@2345@1PEBVVTable@2345@@Z"] = "?SetSlotValue@SlotInfo@AS3@GFx@Scaleform@f4m_1420d2630@@QEBA?AVCheckResult@2345@AEAVVM@2345@AEBVValue@2345@1PEBVVTable@2345@@Z"
    overrides["?SetTextures@BSDistantObjectInstanceRenderer@f4m_1407c2490@@QEAAXPEAVNiTexture@2@00@Z"] = "?SetTextures@BSDistantObjectInstanceRenderer@f4m_14282fc90@@QEAAXPEAVNiTexture@2@00@Z"
    overrides["?allocatePage@?$ArrayPagedBase@VCallFrame@AS3@GFx@Scaleform@@$05$0EA@U?$AllocatorPagedCC@VCallFrame@AS3@GFx@Scaleform@@$0BEJ@@4@@Scaleform@@AEAAX_K@Z"] = "?FUN_1420dc170@f4m_1420dc170@@YAPEAXPEAUPtrArray@1@_K@Z"
    overrides["?allocatePage@?$ArrayPagedBase@VCallFrame@AS3@GFx@Scaleform@f4m_142098020@@$05$0EA@U?$AllocatorPagedCC@VCallFrame@AS3@GFx@Scaleform@f4m_142098020@@$0BEJ@@45@@Scaleform@f4m_142098020@@AEAAX_K@Z"] = "?FUN_1420dc170@f4m_1420dc170@@YAPEAXPEAUPtrArray@1@_K@Z"
    overrides["?allocatePage@?$ArrayPagedBase@VCallFrame@AS3@GFx@Scaleform@f4m_1420995d0@@$05$0EA@U?$AllocatorPagedCC@VCallFrame@AS3@GFx@Scaleform@f4m_1420995d0@@$0BEJ@@45@@Scaleform@f4m_1420995d0@@AEAAX_K@Z"] = "?FUN_1420dc170@f4m_1420dc170@@YAPEAXPEAUPtrArray@1@_K@Z"
    overrides["FUN_1400ec2b0"] = "?FUN_1400ec2b0@f4m_1400ec2b0@@YAPEAUObject@1@PEAU21@H@Z"
    overrides["FUN_1400ec360"] = "?FUN_1400ec360@f4m_1400ec360@@YAPEAUObject@1@PEAU21@H@Z"
    overrides["FUN_140360f10"] = "?FUN_140360f10@f4m_140360f10@@YAXPEAUQueue_140360f10@1@PEAUTarget_140360f10@1@@Z"

    # p110: auto-resolved Scaleform/AS3 alias + shape matches
    overrides["??0LoadStates@GFx@Scaleform@f4m_14212bf90@@QEAA@PEAVLoaderImpl@123@PEAVStateBag@123@PEAVMovieDefBindStates@123@@Z"] = "??0LoadStates@GFx@Scaleform@f4m_142200570@@QEAA@PEAVLoaderImpl@123@PEAVStateBag@123@PEAVMovieDefBindStates@123@@Z"
    overrides["??0Vector_object@fl_vec@ClassTraits@AS3@GFx@Scaleform@@QEAA@AEAVVM@345@AEBVASString@45@AEBVTraits@2345@@Z"] = "??0Vector_object@fl_vec@ClassTraits@AS3@GFx@Scaleform@f4m_1422b9750@@QEAA@AEAVVM@3456@AEBVASString@456@AEBVTraits@23456@@Z"
    overrides["?CallStaticConstructor@UserDefined@Classes@AS3@GFx@Scaleform@@AEAAXXZ"] = "?CallStaticConstructor@UserDefined@Classes@AS3@GFx@Scaleform@f4m_142181890@@AEAAXXZ"
    overrides["?CreateFill@PrimitiveFillManager@Render@Scaleform@@QEAAPEAVPrimitiveFill@23@AEBUPrimitiveFillData@23@@Z"] = "?CreateFill@PrimitiveFillManager@Render@Scaleform@f4m_14232c440@@QEAAPEAVPrimitiveFill@234@AEBUPrimitiveFillData@234@@Z"
    overrides["?Destroy@GlyphCache@Render@Scaleform@@QEAAXXZ"] = "?Destroy@GlyphCache@Render@Scaleform@f4m_142434940@@QEAAXXZ"
    overrides["?FUN_1420795e0@AS3@GFx@Scaleform@@YAXPEAVTraits@123@AEBVValue@123@@Z"] = "?FUN_1420795e0@f4m_1420795e0@@YAXPEAX0@Z"
    overrides["?FUN_14207a0f0@f4m_1420cc770@@YAX_K_J00@Z"] = "?Add@?$MultinameHash@PEAVTraits@ClassTraits@AS3@GFx@Scaleform@f4m_14207a0f0@@$0BEJ@@AS3@GFx@Scaleform@f4m_14207a0f0@@QEAAXAEBVASString@345@AEBVNamespace@fl@Instances@2345@AEBQEAVTraits@ClassTraits@2345@@Z"
    overrides["?FUN_1420a68f0@f4m_142197360@@YAPEAXPEAX0HH@Z"] = "?GetFunctionInstanceTraits@VMAbcFile@AS3@GFx@Scaleform@f4m_1420a68f0@@QEAAAEAVFunction@InstanceTraits@2345@AEAVGlobalObjectScript@fl@Instances@2345@K@Z"
    overrides["?FUN_1421620f0@f4m_142192e50@@YA_J_J00@Z"] = "?FUN_1421620f0@f4m_1421620f0@@YA_KPEAUNamespaceSet@1@PEBUNamespaceKey@1@_K@Z"
    overrides["?FUN_142165130@f4m_142197f10@@YAPEAXPEAX000@Z"] = "??0Catch@fl@InstanceTraits@AS3@GFx@Scaleform@f4m_142165130@@QEAA@AEAVVMAbcFile@3456@AEAVVM@3456@AEBVExceptionInfo@MethodBodyInfo@Abc@3456@@Z"
    overrides["?GetDataType@SlotInfo@AS3@GFx@Scaleform@f4m_1420d2630@@QEBAPEBVTraits@ClassTraits@2345@AEAVVM@2345@@Z"] = "?GetDataType@SlotInfo@AS3@GFx@Scaleform@f4m_1420a3f20@@QEBAPEBVTraits@ClassTraits@2345@AEAVVM@2345@@Z"
    overrides["?GetDataType@SlotInfo@AS3@GFx@Scaleform@f4m_1420d2c70@@QEBAPEBVTraits@ClassTraits@2345@AEAVVM@2345@@Z"] = "?GetDataType@SlotInfo@AS3@GFx@Scaleform@f4m_1420a3f20@@QEBAPEBVTraits@ClassTraits@2345@AEAVVM@2345@@Z"
    overrides["?Init@GlyphQueue@Render@Scaleform@@QEAAXPEAVGlyphEvictNotifier@23@IIIII_N@Z"] = "?Init@GlyphQueue@Render@Scaleform@f4m_1424744b0@@QEAAXPEAVGlyphEvictNotifier@234@IIIII_N@Z"
    overrides["?RemoveEntriesFromList@EntryPage@ContextImpl@Render@Scaleform@f4m_14213f760@@QEAAXPEAV?$List2@VEntry@ContextImpl@Render@Scaleform@f4m_14213f760@@UEntryListAccessor@2345@@2345@@Z"] = "?RemoveEntriesFromList@EntryPage@ContextImpl@Render@Scaleform@f4m_142140ba0@@QEAAXPEAV?$List2@VEntry@ContextImpl@Render@Scaleform@f4m_142140ba0@@UEntryListAccessor@2345@@2345@@Z"
    overrides["?StoreScopeStack@Traits@AS3@GFx@Scaleform@@AEAAX_KAEBV?$ArrayDH@VValue@AS3@GFx@Scaleform@@$01UArrayDefaultPolicy@4@@4@@Z"] = "?StoreScopeStack@Traits@AS3@GFx@Scaleform@f4m_1420d61f0@@AEAAX_KAEBV?$ArrayDH@VValue@AS3@GFx@Scaleform@f4m_1420d61f0@@$01UArrayDefaultPolicy@45@@45@@Z"
    overrides["?setRawCapacity@?$HashSetBase@U?$HashNode@UDynAttrsKey@Object@AS3@GFx@Scaleform@f4m_1420e9c90@@VValue@3456@UHashFunctor@123456@@Scaleform@f4m_1420e9c90@@UNodeHashF@123@UNodeAltHashF@123@U?$AllocatorLH@UDynAttrsKey@Object@AS3@GFx@Scaleform@f4m_1420e9c90@@$01@23@V?$HashsetCachedNodeEntry@U?$HashNode@UDynAttrsKey@Object@AS3@GFx@Scaleform@f4m_1420e9c90@@VValue@3456@UHashFunctor@123456@@Scaleform@f4m_1420e9c90@@UNodeHashF@123@@23@@Scaleform@f4m_1420e9c90@@AEAAXPEAX_K@Z"] = "?setRawCapacity@?$HashSetBase@U?$HashNode@UDynAttrsKey@Object@AS3@GFx@Scaleform@f4m_1420eedd0@@VValue@3456@UHashFunctor@123456@@Scaleform@f4m_1420eedd0@@UNodeHashF@123@UNodeAltHashF@123@U?$AllocatorLH@UDynAttrsKey@Object@AS3@GFx@Scaleform@f4m_1420eedd0@@$01@23@V?$HashsetCachedNodeEntry@U?$HashNode@UDynAttrsKey@Object@AS3@GFx@Scaleform@f4m_1420eedd0@@VValue@3456@UHashFunctor@123456@@Scaleform@f4m_1420eedd0@@UNodeHashF@123@@23@@Scaleform@f4m_1420eedd0@@AEAAXPEAX_K@Z"
    overrides["FUN_14035c240"] = "?FUN_14035c240@RefPointerPair_14035c240@f4m_14035c240@@QEAAXXZ"
    overrides["FUN_14035c3f0"] = "?FUN_14035c3f0@f4m_14035c3f0@@YAX_K@Z"
    overrides["FUN_14035c450"] = "?FUN_14035c450@f4m_14035c450@@YA_NXZ"
    overrides["FUN_1414a60f0"] = "?Destroy@DBTraits@BShkbHkxDB@f4m_1414a60f0@@SAXAEAPEAVBSAnimationDBData@3@@Z"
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
        "/alternatename:?FUN_141b80270@@YAPEAXPEAX@Z=??0DevNull@fo4_anon_f4blk_141b80000_0_o2_1@BSResource@f4m_141b80270@@QEAA@XZ",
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
    # p108b/p109: compiled code accesses __declspec(thread) DAT_146a8cxxx placeholders as
    # TLS_block + <section offset of the placeholder in .data>. That offset shifts whenever
    # placeholders are added/reordered, so export it instead of hardcoding in main.c.
    tls_offsets: dict[str, int] = {}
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
                if sym.startswith("DAT_146a8c") and ":" in parts[0]:
                    sec_no, sec_off = parts[0].split(":", 1)
                    if sec_no == "0003":
                        try:
                            tls_offsets[sym] = int(sec_off, 16)
                        except ValueError:
                            pass
                if sym.startswith("__fo4_iat_fo4_"):
                    iat_rvas[sym[len("__fo4_iat_"):]] = rva
                elif dat_va_re.match(sym):
                    dat_rvas[sym] = rva
                elif sym in ("CoInitialize", "FindWindowA", "GetActiveWindow", "FUN_140d35930") or any(
                    sym.startswith(p) for p in (
                        "?FUN_140d35930@", "?FUN_141b41a60@", "?FUN_140d3ec60@", "?FUN_1401cea50@",
                        "?FUN_140d3ee20@", "?InitSDM@BSResource@", "?FUN_140d69990@",
                        "?KillArchive2ResourceManager@", "?FUN_141b82500@", "?FUN_141b880c0@",
                        "?FUN_1414813f0@", "?FUN_140d0cc00@", "?DrawTriShape@", "?Begin@Renderer@",
                        "?CreateSwapChain@Renderer@", "?FUN_141d0b670@",
                        "?ClearColor@Renderer@", "?ClearDepthStencil@Renderer@",
                    )
                ):
                    entry_rvas[sym] = rva

    import json as _json
    (WORK / "fo4_boot_iat.json").write_text(
        _json.dumps({"image_base": hdr["image_base"], "iat_count": len(iat_rvas), "entries": entry_rvas,
                     "tls_offsets": dict(sorted(tls_offsets.items())),
                     "iat_rvas": dict(sorted(iat_rvas.items()))}, indent=2),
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
