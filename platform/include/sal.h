#pragma once
/*
 * Minimal MSVC SAL annotation no-op header for compiling DirectXMath / f4_decomp
 * with Clang targeting aarch64-pc-windows-msvc without Windows SDK headers.
 */
#ifndef FO4_NX_SAL_H
#define FO4_NX_SAL_H

#ifndef _In_
#define _In_
#define _In_opt_
#define _In_z_
#define _In_opt_z_
#define _In_reads_(s)
#define _In_reads_opt_(s)
#define _In_reads_bytes_(s)
#define _In_reads_bytes_opt_(s)
#define _In_reads_z_(s)
#define _In_reads_or_z_(s)
#define _In_range_(a, b)
#define _Out_
#define _Out_opt_
#define _Out_writes_(s)
#define _Out_writes_opt_(s)
#define _Out_writes_bytes_(s)
#define _Out_writes_bytes_opt_(s)
#define _Out_writes_all_(s)
#define _Out_writes_all_opt_(s)
#define _Out_writes_bytes_all_(s)
#define _Out_writes_to_(s, c)
#define _Out_writes_to_opt_(s, c)
#define _Out_writes_z_(s)
#define _Out_cap_(s)
#define _Out_cap_c_(s)
#define _Out_cap_post_count_(s, c)
#define _Outptr_
#define _Outptr_opt_
#define _Outptr_result_maybenull_
#define _Outptr_result_nullonfailure_
#define _Outptr_result_buffer_(s)
#define _Outptr_result_bytebuffer_(s)
#define _Inout_
#define _Inout_opt_
#define _Inout_updates_(s)
#define _Inout_updates_opt_(s)
#define _Inout_updates_bytes_(s)
#define _Inout_updates_all_(s)
#define _Inout_updates_z_(s)
#define _Inout_cap_(s)
#define _Ret_maybenull_
#define _Ret_notnull_
#define _Ret_z_
#define _Ret_opt_z_
#define _Ret_range_(a, b)
#define _Ret_writes_(s)
#define _Ret_writes_maybenull_(s)
#define _Check_return_
#define _Must_inspect_result_
#define _Success_(expr)
#define _Analysis_assume_(expr)
#define _Use_decl_annotations_
#define _Field_size_(s)
#define _Field_size_opt_(s)
#define _Field_size_bytes_(s)
#define _Field_z_
#define _Pre_valid_
#define _Post_valid_
#define _When_(cond, ann)
#define _Null_terminated_
#define _Notnull_
#define _Maybenull_
#define _Printf_format_string_
#define _COM_Outptr_
#define _COM_Outptr_opt_
#define _COM_Outptr_result_maybenull_
#define _In_count_(s)
#define _In_bytecount_(s)
#define _Out_bytecap_(s)
#define _Inout_opt_z_
#define _Deref_out_
#define _Deref_out_opt_
#define _Always_(ann)
#endif

#endif
