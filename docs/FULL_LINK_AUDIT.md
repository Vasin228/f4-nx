# Full-Game AArch64 COFF Link Dry-Run Audit (p042, /demangle:no)

- Objects linked: **25,130** (25,011 cached game .obj + 4 COFF shims: Win32, disabled middleware, MSVC CRT ABI, D3D11/DXGI entry)
- Alias file: build/link/aliases_all.rsp (385,018) + 889 RHS overrides + 1 new overrides (atexit) + 185,385 canonical data aliases + 6 builtin aliases
- lld-link-18 /machine:arm64 /demangle:no time: **9.7 s** (exit 1)
- Unique undefined symbols: **253,712**
- Unique duplicate symbols (/force:multiple): **165**

> **Audit correction (p030)**: lld-link-18 demangles decorated symbols by default. The old
> regex captured only the first demangled word (bool, void, class, ...), collapsing 252,174
> distinct mangled C++ symbols into 19 tokens and falsely reporting cpp_mangled = 0.
> This audit runs with /demangle:no and stores the complete symbol name.
>
> **p031 update**: the 4th COFF shim (fo4_dx11_shim.c) satisfies D3D11CreateDeviceAndSwapChain and
> CreateDXGIFactory, so rhi_dx11_pending is 0; its fo4_rhi_* refs are counted under fo4_runtime_refs.

## Undefined Symbols by Category

| Bucket | Unique Count | Meaning |
|---|---:|---|
| `pe_data_DAT` | **9,763** | PE data symbols bound by fo4_dat_bridge.c (9,701/9,711 live on Switch HW) |
| `f4_code_FUN` | **1,278** | game functions in the 2,034 units not yet compiled |
| `mangled_cpp` | **241,699** | MSVC-mangled C++ symbols (templates, inline members, data) - the real full-link gap |
| `dllimport_imp` | **646** | __imp_* IAT-style imports (561 of them mangled __imp_?) |
| `crt_newlib` | **105** | standard C/POSIX/libm provided by newlib + libm at the real Switch ELF link |
| `third_party_static` | **42** | zlib/libpng/PCRE/Rijndael symbols in not-yet-compiled units |
| `game_or_optional_mw` | **11** | Havok/game helpers + NVTX (disabled middleware) |
| `rhi_dx11_pending` | **0** | D3D11CreateDeviceAndSwapChain / CreateDXGIFactory still undefined (0 once fo4_dx11_shim.c is linked) |
| `msvc_crt_remaining` | **11** | MSVC CRT/EH/RTTI symbols not yet implemented |
| `win32_runtime_remaining` | **3** | remaining plain Win32 APIs |
| `fo4_runtime_refs` | **154** | refs from the COFF shims to fo4_* runtime (linked in the Switch ELF) |

**Plain actionable remaining (Win32 + MSVC CRT + RHI) = 14**

## Remaining Plain Symbols

### `win32_runtime_remaining` (3)
- `flexSnapshot`, `flexStartRecord`, `flexStopRecord`

### `msvc_crt_remaining` (11)
- `__C_specific_handler`, `__CxxFrameHandler3`, `__RTDynamicCast`, `__WSAFDIsSet`, `__chkstk`, `__clean_type_info_names_internal`, `__dllonexit`, `__rdtsc`, `__set_app_type`, `__setusermatherr`, `__std_terminate`

### `game_or_optional_mw` (11)
- `Actor_EquipAmmo_FUN_140dfdf90`, `Actor_GetBodyPartData_FUN_140d6fdc0`, `PTR_142c17650`, `TESObjectREFR_GetWorldspace_FUN_14040f290`, `boxShapeTypeID_DAT_145a5cfcc`, `g_1465a34b8`, `g_146a8c830`, `g_146a8c8f0`, `g_146a8c9c0`, `g_146a8cb20`, `pPlayerRefr_DAT_1459d6fd0`

### `third_party_static` (42)
- `_pcre_OP_lengths`, `_pcre_utf8_table4`, `auto_callout`, `check_auto_possessive`, `check_escape`, `check_posix_name`, `complete_callout`, `crc32`, `deflate`, `deflateEnd`, `deflateReset`, `doContent`, `expand_workspace`, `getAttributeId`, `inflate`, `inflateEnd`, `inflateInit_`, `inflateReset`, `is_counted_repeat`, `pcre_free`, `pcre_malloc`, `png_chunk_warning`, `png_create_struct`, `png_error`, `png_flush`, `png_get_rowbytes`, `png_get_valid`, `png_handle_pHYs`, `png_handle_sBIT`, `png_handle_tIME`, `png_set_error_fn`, `png_set_iCCP`, `png_set_longjmp_fn`, `png_set_read_fn`, `png_set_scale_16`, `png_set_strip_16`, `png_set_strip_alpha`, `png_set_write_fn`, `png_warning`, `png_write_IEND`, `poolCopyString`, `rijndael_ecb_decrypt`

## Mangled C++ Samples (first 25 of 241,699)
- `??$?0VArray@fl@Instances@AS3@GFx@Scaleform@f4m_1420995d0@@@Value@AS3@GFx@Scaleform@f4m_1420995d0@@QEAA@V?$Pickable@VArray@fl@Instances@AS3@GFx@Scaleform@f4m_1420995d0@@@34@@Z`
- `??$?0VValue@AS3@GFx@Scaleform@@UHashFunctor@0123@@Value@AS3@GFx@Scaleform@@QEAA@AEBU?$HashNode@VValue@AS3@GFx@Scaleform@@V1234@UHashFunctor@1234@@3@@Z`
- `??$?RW4Status@EntitlementsType@bnet@f4m_1426cb910@@@ConvertEnumT@ConversionUtil@bnet@f4m_1426cb910@@QEBA_NPEBDP6A?AV?$Optional@W4Status@EntitlementsType@bnet@f4m_1426cb910@@$00@23@0@ZAEAW4Status@EntitlementsType@23@_N@Z`
- `??$Abs@M@Alg@Scaleform@f4m_1420f4eb0@@YA?BMM@Z`
- `??$Acquire@V<lambda_1>@?0??Request@BSMaterialDB@@YA?AW4ErrorCode@BSResource@@PEBDAEAV?$RHandleType@V?$Entry@PEAVBSShaderData@@UCArgs@?$EntryDBTraits@UDBTraits@BSMaterialDB@@V?$EntryDB@UDBTraits@BSMaterialDB@@@BSResource@@@BSResource@@@BSResource@@V?$EntryDB@UDBTraits@BSMaterialDB@@@2@@5@_NI@Z@@?$REntryCache@U?$EntryCacheTraits@PEAVBSShaderData@@UCArgs@?$EntryDBTraits@UDBTraits@BSMaterialDB@@V?$EntryDB@UDBTraits@BSMaterialDB@@@BSResource@@@BSResource@@UDAP@4@$0EA@@BSResource@@@BSResource@@QEAAPEAV?$Entry@PEAVBSShaderData@@UCArgs@?$EntryDBTraits@UDBTraits@BSMaterialDB@@V?$EntryDB@UDBTraits@BSMaterialDB@@@BSResource@@@BSResource@@@1@AEBUID@1@AEBV<lambda_1>@?0??Request@BSMaterialDB@@YA?AW4ErrorCode@1@PEBDAEAV?$RHandleType@V?$Entry@PEAVBSShaderData@@UCArgs@?$EntryDBTraits@UDBTraits@BSMaterialDB@@V?$EntryDB@UDBTraits@BSMaterialDB@@@BSResource@@@BSResource@@@BSResource@@V?$EntryDB@UDBTraits@BSMaterialDB@@@2@@1@_NI@Z@@Z`
- `??$Add@AEBVBSFixedString@f4m_1416ef000@@M@?$BSTObjectArena@UAnimationStateAdjustment@AnimationSpeedInformationTypes@f4m_1416ef000@@UBSTObjectArenaScrapAlloc@3@$0BA@@f4m_1416ef000@@QEAAIAEBVBSFixedString@1@M@Z`
- `??$Add@GGW4COVER_TYPE@f4m_14100f050@@EE@?$BSTArray@VCoverSegment@?A0x5FEA3551@f4m_14100f050@@V?$BSTSmallArrayHeapAllocator@$0BIA@@2@@f4m_14100f050@@QEAAIGGW4COVER_TYPE@1@EE@Z`
- `??$Add@I@?$HashSet@IV?$FixedSizeHash@I@Scaleform@@V12@U?$AllocatorLH@I$01@2@V?$HashsetCachedEntry@IV?$FixedSizeHash@I@Scaleform@@@2@@Scaleform@@QEAAXAEBI@Z`
- `??$Add@MM_N@?$BSTArray@UVelocitySample@?A0x758904A0@f4m_14253c3a0@@V?$BSTSmallArrayHeapAllocator@$0HI@@2@@f4m_14253c3a0@@QEAAIMM_N@Z`
- `??$Add@PEAVBSMultiBoundAABB@f4m_1407d1710@@@?$BSTArray@V?$NiPointer@VBSMultiBoundAABB@f4m_1407d1710@@@f4m_1407d1710@@VBSTArrayHeapAllocator@@@f4m_1407d1710@@QEAAIPEAVBSMultiBoundAABB@1@@Z`
- `??$Add@PEAVBSPathingRequest@f4m_140f41740@@V?$BSTSmartPointer@VBSPathingRequest@f4m_140f41740@@UBSTSmartPointerIntrusiveRefCount@2@@2@@?$BSTArray@U?$BSTTuple@PEAVBSPathingRequest@f4m_140f41740@@V?$BSTSmartPointer@VBSPathingRequest@f4m_140f41740@@UBSTSmartPointerIntrusiveRefCount@2@@2@@f4m_140f41740@@VBSScrapArrayAllocator@@@f4m_140f41740@@QEAAIPEAVBSPathingRequest@1@V?$BSTSmartPointer@VBSPathingRequest@f4m_140f41740@@UBSTSmartPointerIntrusiveRefCount@2@@1@@Z`
- `??$Add@PEAVIMovementPlayIdleResult@f4m_140f41a10@@V?$BSTSmartPointer@VIMovementPlayIdleResult@f4m_140f41a10@@UBSTSmartPointerIntrusiveRefCount@2@@2@@?$BSTArray@U?$BSTTuple@PEAVIMovementPlayIdleResult@f4m_140f41a10@@V?$BSTSmartPointer@VIMovementPlayIdleResult@f4m_140f41a10@@UBSTSmartPointerIntrusiveRefCount@2@@2@@f4m_140f41a10@@VBSScrapArrayAllocator@@@f4m_140f41a10@@QEAAIPEAVIMovementPlayIdleResult@1@V?$BSTSmartPointer@VIMovementPlayIdleResult@f4m_140f41a10@@UBSTSmartPointerIntrusiveRefCount@2@@1@@Z`
- `??$Add@PEAVNiAVObject@f4m_141cbca40@@@?$BSTArray@V?$NiPointer@VNiAVObject@f4m_141cbca40@@@f4m_141cbca40@@VBSTArrayHeapAllocator@@@f4m_141cbca40@@QEAAIPEAVNiAVObject@1@@Z`
- `??$Add@PEAVNiExtraData@@@?$BSTArray@V?$NiPointer@VNiExtraData@@@@VBSTArrayHeapAllocator@@@f4m_1402fe090@@QEAAIPEAVNiExtraData@@@Z`
- `??$Add@PEAVhkbBehaviorGraph@f4m_14170a090@@@?$BSTArray@V?$hkRefPtr@VhkbBehaviorGraph@f4m_14170a090@@@@VBSScrapArrayAllocator@@@f4m_14170a090@@QEAAIPEAVhkbBehaviorGraph@1@@Z`
- `??$Add@V?$NiPointer@VTESObjectREFR@f4m_1403baab0@@@f4m_1403baab0@@@?$BSTObjectArena@PEAVTESObjectREFR@f4m_1403baab0@@UBSTObjectArenaScrapAlloc@2@$0CA@@f4m_1403baab0@@QEAAIV?$NiPointer@VTESObjectREFR@f4m_1403baab0@@@1@@Z`
- `??$Add@V?$NiPointer@VTESObjectREFR@f4m_141405770@@@f4m_141405770@@@?$BSTArray@PEAVTESObjectREFR@f4m_141405770@@VBSScrapArrayAllocator@@@f4m_141405770@@QEAAIV?$NiPointer@VTESObjectREFR@f4m_141405770@@@1@@Z`
- `??$Add@V?$NiPointer@VTESObjectREFR@f4m_141405b00@@@f4m_141405b00@@@?$BSTArray@PEAVTESObjectREFR@f4m_141405b00@@VBSScrapArrayAllocator@@@f4m_141405b00@@QEAAIV?$NiPointer@VTESObjectREFR@f4m_141405b00@@@1@@Z`
- `??$Add@VCombatNavmeshSearchNode@@UBSFastNavmeshEdgeHandle@@@?$BSTArray@U?$BSTTuple@VCombatNavmeshSearchNode@@UBSFastNavmeshEdgeHandle@@@@VBSScrapArrayAllocator@@@@QEAAIVCombatNavmeshSearchNode@@UBSFastNavmeshEdgeHandle@@@Z`
- `??$Add@VCombatNavmeshSearchNode@f4m_140874260@@UBSFastNavmeshEdgeHandle@2@@?$BSTArray@U?$BSTTuple@VCombatNavmeshSearchNode@f4m_140874260@@UBSFastNavmeshEdgeHandle@2@@f4m_140874260@@VBSScrapArrayAllocator@@@f4m_140874260@@QEAAIVCombatNavmeshSearchNode@1@UBSFastNavmeshEdgeHandle@1@@Z`
- `??$Add@VCombatNavmeshSearchNode@f4m_140874740@@UBSFastNavmeshEdgeHandle@2@@?$BSTArray@U?$BSTTuple@VCombatNavmeshSearchNode@f4m_140874740@@UBSFastNavmeshEdgeHandle@2@@f4m_140874740@@VBSScrapArrayAllocator@@@f4m_140874740@@QEAAIVCombatNavmeshSearchNode@1@UBSFastNavmeshEdgeHandle@1@@Z`
- `??$Add@VCone@CombatMathUtilities@@@?$BSTArray@VGenericShape@CombatMathUtilities@@V?$BSTSmallArrayHeapAllocator@$0BEA@@@@@QEAAIVCone@CombatMathUtilities@@@Z`
- `??$Add@VSphere@CombatMathUtilities@@@?$BSTArray@VGenericShape@CombatMathUtilities@@V?$BSTSmallArrayHeapAllocator@$0BEA@@@@@QEAAIVSphere@CombatMathUtilities@@@Z`
- `??$AddFunction@VButtonHintDataWithClone@f4m_140b05270@@@UsesBSGFXFunctionHandler@f4m_140b05270@@QEAAXAEAVButtonHintDataWithClone@1@P821@EAAXAEBUParams@FunctionHandler@GFx@Scaleform@1@@ZAEBVBSFixedStringCS@1@@Z`
- `??$AddFunction@VButtonHintDataWithClone@f4m_140b05270@@@UsesBSGFXFunctionHandler@f4m_140b05270@@QEAAXAEAVButtonHintDataWithClone@1@P821@EAAXAEBUParams@FunctionHandler@GFx@Scaleform@1@@ZAEBVBSFixedStringCS@1@AEBVValue@561@@Z`

## DLL Import Samples (first 25 of 646)
- `__imp_??0?$basic_ios@DU?$char_traits@D@std@f4m_140260a70@@@std@f4m_140260a70@@IEAA@XZ`
- `__imp_??0?$basic_ios@DU?$char_traits@D@std@f4m_140549340@@@std@f4m_140549340@@IEAA@XZ`
- `__imp_??0?$basic_iostream@DU?$char_traits@D@std@f4m_140549340@@@std@f4m_140549340@@QEAA@PEAUstreambuf@FUN_142c17750@12@@Z`
- `__imp_??0?$basic_iostream@DU?$char_traits@D@std@f4m_140551ab8@@@std@f4m_140551ab8@@QEAA@PEAUstreambuf@FUN_142c17750@12@@Z`
- `__imp_??0?$basic_ostream@DU?$char_traits@D@std@f4m_140260a70@@@std@f4m_140260a70@@QEAA@PEAV?$basic_streambuf@DU?$char_traits@D@std@f4m_140260a70@@@12@_N@Z`
- `__imp_??0?$basic_streambuf@DU?$char_traits@D@std@f4m_140260a70@@@std@f4m_140260a70@@IEAA@XZ`
- `__imp_??0?$streambuf_base@D@FUN_142c175e0@std@f4m_140549340@@QEAA@XZ`
- `__imp_??0id@locale@std@f4m_142a9de70@@QEAA@_K@Z`
- `__imp_??0id@locale@std@f4m_142adf490@@QEAA@_K@Z`
- `__imp_??0id@locale@std@f4m_142aece60@@QEAA@_K@Z`
- `__imp_??0id@locale@std@f4m_142aece70@@QEAA@_K@Z`
- `__imp_??0id@locale@std@f4m_142aede50@@QEAA@_K@Z`
- `__imp_??0id@locale@std@f4m_142aede60@@QEAA@_K@Z`
- `__imp_??0id@locale@std@f4m_142aee3b0@@QEAA@_K@Z`
- `__imp_??0id@locale@std@f4m_142aee3c0@@QEAA@_K@Z`
- `__imp_??0id@locale@std@f4m_142aef720@@QEAA@_K@Z`
- `__imp_??0id@locale@std@f4m_142aef730@@QEAA@_K@Z`
- `__imp_??0id@locale@std@f4m_142af0490@@QEAA@_K@Z`
- `__imp_??0id@locale@std@f4m_142af04a0@@QEAA@_K@Z`
- `__imp_??0id@locale@std@f4m_142af0d60@@QEAA@_K@Z`
- `__imp_??0id@locale@std@f4m_142af0d70@@QEAA@_K@Z`
- `__imp_??0id@locale@std@f4m_142af28a0@@QEAA@_K@Z`
- `__imp_??0id@locale@std@f4m_142af28b0@@QEAA@_K@Z`
- `__imp_??0id@locale@std@f4m_142af5580@@QEAA@_K@Z`
- `__imp_??0id@locale@std@f4m_142af5590@@QEAA@_K@Z`
