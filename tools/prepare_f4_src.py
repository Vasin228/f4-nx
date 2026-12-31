#!/usr/bin/env python3
"""
Non-destructive source normalizer for vendor/f4_decomp -> build/src_nx/.

Never modifies vendor/f4_decomp. Transformations are generic and lexer-safe
(strings, char literals, line comments, and block comments are preserved intact):
  1. LLP64 `long` normalization on aarch64-none-elf (LP64):
     - `unsigned long` / `long unsigned` -> `uint32_t`
     - `signed long` / `long signed`     -> `int32_t`
     - bare `long` (not `long long` / `long double`) -> `int32_t`
  2. `operator new` / `operator new[]` / `operator delete` first/sized param:
     - `unsigned __int64` / `uint64_t` / `unsigned long long` / `hk_size_t` -> `size_t`
  3. Staging `extern "C"` declarations of `FUN_*`/`DAT_*`:
     - Strips `extern "C"` wrapper and attaches `__asm__("SYM")` so separate
       `f4m_<addr>` namespaces can declare different local C++ stand-in types
       without colliding while still linking to the exact same ELF symbol.
"""

from __future__ import annotations

import argparse
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
F4_DIR = ROOT / "vendor" / "f4_decomp"
OUT_DIR = ROOT / "build" / "src_nx"

# Single-pass C++ tokenizer preserving comments and literals verbatim.
TOK_RE = re.compile(
    r"(?P<comment>//[^\n]*|/\*[\s\S]*?\*/)"
    r"|(?P<str>\"(?:\\.|[^\"\\])*\"|'(?:\\.|[^'\\])*')"
    r"|(?P<word>[A-Za-z_][A-Za-z0-9_]*)"
    r"|(?P<ws>\s+)"
    r"|(?P<punct>.)",
)

OP_NEW_RE = re.compile(
    r"\b(operator\s+new(?:\s*\[\s*\])?\s*\(\s*)"
    r"(?:unsigned\s+__int64|unsigned\s+long\s+long|uint64_t|hk_size_t)"
    r"(?=\s*[,)A-Za-z_])"
)
OP_DEL_RE = re.compile(
    r"\b(operator\s+delete(?:\s*\[\s*\])?\s*\(\s*void\s*\*\s*(?:[A-Za-z_][A-Za-z0-9_]*)?\s*,\s*)"
    r"(?:unsigned\s+__int64|unsigned\s+long\s+long|uint64_t|hk_size_t)"
    r"(?=\s*[,)A-Za-z_])"
)

# `extern "C" <ret/type> FUN_14xxxxxxx(...);` or `extern "C" <type> DAT_14xxxxxxx[...];` or scalar `DAT_14xxxxxxx;`
EXTERN_C_DECL_RE = re.compile(
    r'^([ \t]*)extern\s+"C"\s+([^;{}]+?\b((?:FUN|DAT)_[0-9A-Fa-f]{7,})\b)(\s*(?:\[[^\]]*\]|\([^;{}]*\))?\s*)(;)',
    re.MULTILINE,
)

# `extern "C" __declspec(dllimport) <ret> [__cdecl|__stdcall] <sym>(...);` inside staging namespaces
EXTERN_C_IMP_RE = re.compile(
    r'^([ \t]*)extern\s+"C"\s+__declspec\s*\(\s*dllimport\s*\)\s+([^;{}]+?\b([A-Za-z_][A-Za-z0-9_]*)\b)(\s*\([^;{}]*\)\s*)(;)',
    re.MULTILINE,
)

M128_FIELD_TYPES = {
    "m128_f32": "float",
    "m128_i8": "int8_t",
    "m128_i16": "int16_t",
    "m128_i32": "int32_t",
    "m128_i64": "int64_t",
    "m128_u8": "uint8_t",
    "m128_u16": "uint16_t",
    "m128_u32": "uint32_t",
    "m128_u64": "uint64_t",
    "m128d_f64": "double",
    "m128i_i8": "int8_t",
    "m128i_i16": "int16_t",
    "m128i_i32": "int32_t",
    "m128i_i64": "int64_t",
    "m128i_u8": "uint8_t",
    "m128i_u16": "uint16_t",
    "m128i_u32": "uint32_t",
    "m128i_u64": "uint64_t",
}
M128_FIELD_RE = re.compile(
    r"((?:this\s*->\s*|[A-Za-z_][A-Za-z0-9_]*(?:\s*\[[^\[\]\n]+\])?\s*(?:->|\.)\s*)*[A-Za-z_][A-Za-z0-9_]*(?:\s*\[[^\[\]\n]+\])?)\s*\.\s*(m128(?:d|i)?_[fiu](?:8|16|32|64))\b"
)


# Match simple chains as well as call-chains like `r.getColumn<0>().m_quad.m128_f32`
M128_CALL_RE = re.compile(
    r"((?:[A-Za-z_][A-Za-z0-9_]*\s*(?:->|\.)\s*)*[A-Za-z_][A-Za-z0-9_]*\s*(?:<[^;()\n]+>)?\s*\([^()\n]*\)\s*(?:->|\.)\s*[A-Za-z_][A-Za-z0-9_]*)\s*\.\s*(m128(?:d|i)?_[fiu](?:8|16|32|64))\b"
)


M128_SIMPLE_CALL_RE = re.compile(
    r"((?:[A-Za-z_][A-Za-z0-9_]*::)*[A-Za-z_][A-Za-z0-9_]*\s*(?:<[^;()\n]+>)?\s*\([^()\n]*\))\s*\.\s*(m128(?:d|i)?_[fiu](?:8|16|32|64))\b"
)


def rewrite_m128_fields(text: str) -> str:
    if ".m128" not in text:
        return text
    text = M128_CALL_RE.sub(
        lambda m: f"fo4_m128_ptr<{M128_FIELD_TYPES[m.group(2)]}>({m.group(1)})",
        text,
    )
    text = M128_SIMPLE_CALL_RE.sub(
        lambda m: f"fo4_m128_ptr<{M128_FIELD_TYPES[m.group(2)]}>({m.group(1)})",
        text,
    )
    def _repl(m: re.Match[str]) -> str:
        start = m.start()
        before = text[max(0, start - 2):start]
        if before.endswith(".") or before.endswith("->"):
            return m.group(0)
        return f"fo4_m128_ptr<{M128_FIELD_TYPES[m.group(2)]}>({m.group(1)})"
    return M128_FIELD_RE.sub(_repl, text)

# `extern "C" { ... }` single-block lines inside namespaces
EXTERN_C_BLOCK_LINE_RE = re.compile(
    r'^([ \t]*(?:extern\s+)?[^;{}]+?\b((?:FUN|DAT)_[0-9A-Fa-f]{7,})\b)(\s*(?:\[[^\]]*\]|\([^;{}]*\))?\s*)(;)',
)

# Note: also handle `unsigned long` inside `std`? No, Windows `DWORD` = `unsigned long` = 32-bit!
def normalize_long_and_ops(text: str) -> str:
    tokens = [(m.lastgroup, m.group(0)) for m in TOK_RE.finditer(text)]
    n = len(tokens)
    out: list[str] = []

    def next_sig(idx: int) -> int:
        j = idx + 1
        while j < n and tokens[j][0] in ("ws", "comment"):
            j += 1
        return j

    def prev_sig(idx: int) -> int:
        j = idx - 1
        while j >= 0 and tokens[j][0] in ("ws", "comment"):
            j -= 1
        return j

    i = 0
    while i < n:
        kind, val = tokens[i]
        if kind != "word":
            out.append(val)
            i += 1
            continue

        # Handle `unsigned long` / `signed long` (not followed by `long` or `int` -> wait, `unsigned long int` is 32-bit too!)
        if val in ("unsigned", "signed"):
            j = next_sig(i)
            if j < n and tokens[j][0] == "word" and tokens[j][1] == "long":
                k = next_sig(j)
                if k < n and tokens[k][0] == "word" and tokens[k][1] == "long":
                    # `unsigned long long` / `signed long long` -> keep untouched!
                    out.append(val)
                    i += 1
                    continue
                end_idx = k if (k < n and tokens[k][0] == "word" and tokens[k][1] == "int") else j
                out.append("uint32_t" if val == "unsigned" else "int32_t")
                i = end_idx + 1
                continue

        if val == "long":
            # Skip `long long` and `long double`
            j = next_sig(i)
            if j < n and tokens[j][0] == "word" and tokens[j][1] in ("long", "double"):
                # Copy through the second keyword so next iteration doesn't rewrite it
                while i <= j:
                    out.append(tokens[i][1])
                    i += 1
                continue
            # Also skip if previous sig word is `long` (defensive)
            p = prev_sig(i)
            if p >= 0 and tokens[p][0] == "word" and tokens[p][1] == "long":
                out.append(val)
                i += 1
                continue
            # `long unsigned [int]` / `long signed [int]`
            if j < n and tokens[j][0] == "word" and tokens[j][1] in ("unsigned", "signed"):
                k = next_sig(j)
                end_idx = k if (k < n and tokens[k][0] == "word" and tokens[k][1] == "int") else j
                out.append("uint32_t" if tokens[j][1] == "unsigned" else "int32_t")
                i = end_idx + 1
                continue
            # `long int` -> `int32_t`
            if j < n and tokens[j][0] == "word" and tokens[j][1] == "int":
                out.append("int32_t")
                i = j + 1
                continue
            # Bare `long` -> `int32_t` (avoid `int long` leaving `int int32_t`)
            if p >= 0 and tokens[p][0] == "word" and tokens[p][1] == "int":
                out.append("")
                i += 1
                continue
            out.append("int32_t")
            i += 1
            continue

        out.append(val)
        i += 1

    res = "".join(out)
    res = OP_NEW_RE.sub(r"\1size_t", res)
    res = OP_DEL_RE.sub(r"\1size_t", res)
    return res


def rewrite_extern_c_f4_syms(text: str) -> str:
    # Single-line `extern "C" <type> FUN_xxx(...);` / `DAT_xxx[...];`
    # Keep top-level `extern "C"` intact before the first `namespace f4m_*` so
    # Clang never rejects `__asm__("DAT_*")` after header use (42x staging fails).
    first_f4m_m = re.search(r"^[ \t]*namespace\s+f4m_[0-9A-Fa-f]+\s*\{", text, re.MULTILINE)
    first_f4m_pos = first_f4m_m.start() if first_f4m_m else -1

    def repl_one(m: re.Match[str]) -> str:
        if first_f4m_pos < 0 or m.start() < first_f4m_pos:
            return m.group(0)
        indent, decl_head, sym, tail, semi = m.groups()
        # Only add `extern` if not already present (for data decls without parens)
        is_func = tail.lstrip().startswith("(")
        prefix = "" if (is_func or re.search(r"\bextern\b", decl_head)) else "extern "
        return f'{indent}{prefix}{decl_head}{tail} __asm__("{sym}"){semi}'

    text = EXTERN_C_DECL_RE.sub(repl_one, text)
    text = EXTERN_C_IMP_RE.sub(
        lambda m: f'{m.group(1)}{m.group(2)}{m.group(4)} __asm__("{m.group(3)}"){m.group(5)}',
        text,
    )

    # Also handle `extern "C" { ... }` blocks inside staging files that only wrap declarations.
    ext_c_defs = set(
        re.findall(
            r'extern\s+"C"\s+[^;{}\n]*?\b((?:FUN|DAT)_[0-9A-Fa-f]{7,})\b[^;{}]*\{',
            text,
        )
    )
    lines = text.splitlines(keepends=True)
    out: list[str] = []
    in_ext_c = False
    ext_c_depth = 0
    paren_depth = 0
    pending_first: str | None = None
    for li, line in enumerate(lines):
        if not in_ext_c and re.match(r'^\s*extern\s+"C"\s*\{\s*$', line):
            # Look ahead: blocks that define types/variables only (no `(`) are valid as-is.
            d = 0
            block_has_paren = False
            for lj in range(li, len(lines)):
                s2 = re.sub(r"//.*", "", lines[lj])
                d += s2.count("{") - s2.count("}")
                if "(" in s2:
                    block_has_paren = True
                if lj > li and d <= 0:
                    break
            if not block_has_paren:
                out.append(line)
                continue
            # Replace opening line with empty comment so line numbers stay aligned
            out.append("/* extern-c-isolated */\n")
            in_ext_c = True
            ext_c_depth = 1
            paren_depth = 0
            continue
        if in_ext_c:
            # Track braces/parens naively (ignoring line comments for simple decl blocks)
            stripped = re.sub(r"//.*", "", line)
            depth_before = ext_c_depth
            ext_c_depth += stripped.count("{") - stripped.count("}")
            if ext_c_depth <= 0:
                out.append("/* end-extern-c-isolated */\n")
                in_ext_c = False
                ext_c_depth = 0
                paren_depth = 0
                continue
            # Only lines directly inside the extern "C" block are top-level declarations;
            # nested struct/class/function bodies must pass through untouched.
            was_top = paren_depth == 0 and depth_before == 1 and ext_c_depth == 1
            paren_depth = max(0, paren_depth + stripped.count("(") - stripped.count(")"))
            if not was_top:
                out.append(line)
                continue
            if pending_first is not None:
                if ";" in stripped and "{" not in stripped and "}" not in stripped:
                    out.append(f"{pending_first.rstrip()} {line.lstrip()}")
                    pending_first = None
                    continue
                out.append(pending_first)
                pending_first = None
            if (
                was_top
                and line.strip()
                and ";" not in stripped
                and "{" not in stripped
                and "}" not in stripped
                and not re.match(r"^\s*(?://|/\*|\*|#)", line)
            ):
                if line.lstrip().startswith('extern "C"'):
                    pending_first = line
                else:
                    pending_first = f'extern "C" {line}'
                continue
            m = EXTERN_C_BLOCK_LINE_RE.match(line.rstrip("\r\n"))
            if m and "__asm__" not in line and "{" not in line:
                head, sym, tail, semi = m.groups()
                is_func = tail.lstrip().startswith("(")
                prefix = "" if (is_func or re.search(r"\bextern\b", head)) else "extern "
                if sym in ext_c_defs and not re.search(r'\bextern\s+"C"', head):
                    prefix = 'extern "C" '
                eol = "\r\n" if line.endswith("\r\n") else ("\n" if line.endswith("\n") else "")
                out.append(f'{prefix}{head}{tail} __asm__("{sym}"){semi}{eol}')
                continue
            # Preserve C linkage on non-FUN_/DAT_ top-level declarations (e.g., Win32/CRT imports)
            # Never prepend extern "C" to struct/class member fields!
            if (
                ";" in line
                and "{" not in line
                and "}" not in line
                and not re.match(r"^\s*(?://|/\*|#|typedef|using|struct|class|enum)", line)
                and not re.match(r"^\s*(?:void\*|uint64_t\s*\(\*|int\s*\(\*|unsigned)", line)
                and not line.lstrip().startswith('extern "C"')
            ):
                stripped_l = line.lstrip()
                indent = line[: len(line) - len(stripped_l)]
                out.append(f'{indent}extern "C" {stripped_l}')
                continue
        out.append(line)
    result = "".join(out)
    # Drop `extern "C"` from FUN_/DAT_ definitions so they match the asm-label
    # declarations emitted above (same C++ language linkage, symbol pinned by asm).
    result = re.sub(
        r'(?m)^([ \t]*)extern\s+"C"\s+([^\n{};]*?\b(?:FUN|DAT)_[0-9A-Fa-f]{7,}\b[^\n{};]*?)(?=\s*\{)',
        lambda m: m.group(1) + m.group(2),
        result,
    )
    return result


def normalize_win_includes(text: str) -> str:
    return re.sub(
        r'^(\s*#\s*include\s*[<"])(Windows|WinBase|WinNT|WinUser|D3D11|D3D11_1|DXGI|XAudio2|X3DAudio|XInput|DirectXMath|DirectXPackedVector)(\.h[>"])',
        lambda m: f"{m.group(1)}{m.group(2).lower()}{m.group(3)}",
        text,
        flags=re.MULTILINE,
    )


def rewrite_interlocked_decls(text: str) -> str:
    """Fix staging `extern "C" long _Interlocked*(long*)` conflicting with Clang MS builtins."""
    if "_Interlocked" not in text:
        return text
    return re.sub(
        r'^([ \t]*)extern\s+"C"\s+long\s+(_Interlocked(?:Increment|Decrement|Exchange|ExchangeAdd|CompareExchange|Or|And|Xor))\s*\([^;\n]*\)\s*;',
        r'\1/* fo4-nx: use Clang MS builtin \2 */',
        text,
        flags=re.MULTILINE,
    )


def _rename_placement_operator_calls(text: str) -> str:
    """Rewrite explicit `operator new(a, b)` / `operator delete(a, b)` calls."""
    toks = [(m.lastgroup, m.group(0), m.start(), m.end()) for m in TOK_RE.finditer(text)]
    repls: list[tuple[int, int, str]] = []
    i = 0
    n = len(toks)
    while i + 2 < n:
        k, v, s, e = toks[i]
        if k == "word" and v == "operator":
            j = i + 1
            while j < n and toks[j][0] == "ws":
                j += 1
            if j < n and toks[j][0] == "word" and toks[j][1] in ("new", "delete"):
                kind = toks[j][1]
                k2 = j + 1
                while k2 < n and toks[k2][0] == "ws":
                    k2 += 1
                if k2 < n and toks[k2][0] == "punct" and toks[k2][1] == "(":
                    depth = 0
                    commas = 0
                    m = k2
                    while m < n:
                        kk, vv = toks[m][0], toks[m][1]
                        if kk == "punct" and vv == "(":
                            depth += 1
                        elif kk == "punct" and vv == ")":
                            depth -= 1
                            if depth == 0:
                                break
                        elif kk == "punct" and vv == "," and depth == 1:
                            commas += 1
                        m += 1
                    if commas >= 1:
                        name = "fo4_placement_new" if kind == "new" else "fo4_placement_delete"
                        repls.append((s, toks[j][3], name))
                        i = m + 1
                        continue
        i += 1
    for s, e, name in reversed(repls):
        text = text[:s] + name + text[e:]
    return text


def rewrite_namespace_placement_new(text: str) -> str:
    """Fix illegal operator new/delete declarations/definitions inside f4m_* namespaces.

    Single-parameter declarations are decompiler artifacts and get commented out.
    Placement overloads (2+ params, e.g. `operator new(size_t, MemoryManager&)`) are
    renamed to `fo4_placement_new`/`fo4_placement_delete` together with their explicit
    call sites, keeping allocation semantics while compiling under clang.
    """
    if "operator new" not in text and "operator delete" not in text:
        return text
    lines = text.splitlines(keepends=True)
    out: list[str] = []
    ns_depth = 0
    brace = 0
    cls_stack: list[int] = []  # brace depth inside enclosing class/struct bodies
    pending_class = False
    cls_head_re = re.compile(r"^\s*(?:template\s*<[^>]*>\s*)?(?:class|struct)\s+[A-Za-z_]\w*\b")
    skip_depth = 0
    in_skip = False
    renamed = False
    for line in lines:
        stripped = re.sub(r"//.*", "", line)
        if in_skip:
            skip_depth += stripped.count("{") - stripped.count("}")
            out.append("// fo4-nx-op: " + line)
            if skip_depth <= 0:
                in_skip = False
                skip_depth = 0
            continue
        m_op = re.match(
            r"^([ \t]*)(?:inline\s+)?void\s*\*?\s*operator\s+(new|delete)\s*(?:\[\s*\])?\s*\(([^)]*)\)",
            line,
        )
        in_class = bool(cls_stack) and brace >= cls_stack[-1]
        if m_op and not in_class and (ns_depth > 0 or "," in m_op.group(3)):
            if "," in m_op.group(3):
                name = "fo4_placement_new" if m_op.group(2) == "new" else "fo4_placement_delete"
                line = line.replace(f"operator {m_op.group(2)}", name, 1)
                renamed = True
                stripped = re.sub(r"//.*", "", line)
            else:
                if ";" in stripped and "{" not in stripped:
                    out.append("// fo4-nx-op: " + line)
                    continue
                d = stripped.count("{") - stripped.count("}")
                out.append("// fo4-nx-op: " + line)
                if d > 0:
                    in_skip = True
                    skip_depth = d
                elif "{" not in stripped:
                    # Opening brace on next line
                    in_skip = True
                    skip_depth = 0
                continue
        is_ns_open = bool(re.match(r"^[ \t]*namespace\s+f4m_[0-9A-Fa-f]+\s*\{", stripped))
        if is_ns_open:
            ns_depth += 1
        # class-body tracking (class-scope placement new/delete is legal C++)
        open_b = stripped.count("{")
        close_b = stripped.count("}")
        if cls_head_re.match(stripped):
            if open_b > 0:
                if open_b > close_b:
                    cls_stack.append(brace + 1)
            elif ";" not in stripped:
                pending_class = True
        elif pending_class and open_b > 0:
            cls_stack.append(brace + 1)
            pending_class = False
        brace += open_b - close_b
        while cls_stack and brace < cls_stack[-1]:
            cls_stack.pop()
        if not is_ns_open and ns_depth > 0:
            ns_depth = max(0, ns_depth + open_b - close_b)
        out.append(line)
    result = "".join(out)
    if renamed:
        result = _rename_placement_operator_calls(result)
    return result


def rewrite_scaleform_fwd_decls(text: str) -> str:
    """Add missing forward declarations before Scaleform HashSetBase default template args.

    Staging units repeat `namespace Scaleform { ... }` blocks inside different `f4m_<va>`
    namespaces; the helpers (FixedSizeHash / AllocatorGH / HashsetCachedEntry) are only
    declared in the namespace block that first defined them, so check per enclosing block.
    """
    marker = "template<class C, class HashF = FixedSizeHash<C>"
    parts: list[str] = []
    added: dict[int, set[str]] = {}
    pos = 0
    while True:
        idx = text.find(marker, pos)
        if idx < 0:
            parts.append(text[pos:])
            break
        ns_idx = text.rfind("namespace f4m_", 0, idx)
        block_prefix = text[ns_idx:idx] if ns_idx >= 0 else text[:idx]
        already = added.setdefault(ns_idx, set())
        decls = []
        for kind, pat, decl in (
            ("FixedSizeHash", r"\b(?:class|struct)\s+FixedSizeHash\b", "template<class T> class FixedSizeHash;"),
            ("AllocatorGH", r"\b(?:class|struct)\s+AllocatorGH\b", "template<class T, int SID = 0> class AllocatorGH;"),
            ("HashsetCachedEntry", r"\b(?:class|struct)\s+HashsetCachedEntry\b", "template<class T, class HashF> class HashsetCachedEntry;"),
            ("HashsetCachedNodeEntry", r"\b(?:class|struct)\s+HashsetCachedNodeEntry\b", "template<class T, class HashF> class HashsetCachedNodeEntry;"),
        ):
            if kind in already or re.search(pat, block_prefix):
                continue
            decls.append(decl)
            already.add(kind)
        parts.append(text[pos:idx])
        if decls:
            parts.append(" ".join(decls) + "\n")
        parts.append(marker)
        pos = idx + len(marker)
    result = "".join(parts)
    # `class HashNode = Scaleform::HashNode<C,U,HashF>` default argument needs the
    # primary template declared earlier in the same namespace block.
    marker2 = "class HashNode = Scaleform::HashNode<C,U,HashF>"
    if marker2 in result:
        parts = []
        pos = 0
        added2: set[int] = set()
        while True:
            idx = result.find(marker2, pos)
            if idx < 0:
                parts.append(result[pos:])
                break
            tstart = result.rfind("template<", pos, idx)
            if tstart < 0:
                tstart = idx
            ns_idx = result.rfind("namespace f4m_", 0, tstart)
            if ns_idx not in added2:
                added2.add(ns_idx)
                parts.append(result[pos:tstart])
                parts.append("template<class C, class U, class HashF> struct HashNode;\n")
                pos = tstart
                continue
            parts.append(result[pos:idx + len(marker2)])
            pos = idx + len(marker2)
        result = "".join(parts)
    return result


MISSING_TMPL_SPEC_RE = re.compile(
    r"^([ \t]*)(?!(?:template|return|typedef|using|friend|class|struct|enum)\b)"
    r"(?:([A-Za-z_][A-Za-z0-9_:*& \t]*?[*& \t]+))?"
    r"((?:[A-Za-z_][A-Za-z0-9_]*::)*[A-Za-z_][A-Za-z0-9_]*)\s*(<[^;\n]+>\s*::\s*[A-Za-z_~][A-Za-z0-9_]*\s*\([^\n;]*)$"
)


def rewrite_missing_template_spec(text: str) -> str:
    """Prepend `template<> ` to explicit out-of-line member specializations missing it."""
    if "<" not in text or "::" not in text:
        return text
    explicit_classes = set(
        re.findall(r"template\s*<\s*>\s*(?:class|struct)\s+([A-Za-z_][A-Za-z0-9_]*)\s*<", text)
    )
    # Also collect typedef aliases of template specializations:
    # `typedef Foo<Bar<...>, Baz> Alias;` (1-3 lines)
    typedef_aliases = set(
        re.findall(
            r"\btypedef\s+(?:typename\s+)?(?:[A-Za-z_][A-Za-z0-9_]*::)*[A-Za-z_][A-Za-z0-9_]*\s*<[^;]{1,300}>\s*([A-Za-z_][A-Za-z0-9_]*)\s*;",
            text,
        )
    )
    alias_def_re = (
        re.compile(
            r"^(?!(?:template|return|typedef|using|friend|class|struct|enum)\b)"
            r"(?:[A-Za-z_][A-Za-z0-9_:*& \t]*?[ \t]+)"
            r"((?:[A-Za-z_][A-Za-z0-9_]*::)*(" + "|".join(re.escape(a) for a in sorted(typedef_aliases)) + r"))\s*::\s*[A-Za-z_~][A-Za-z0-9_]*\s*\([^\n;]*$"
        )
        if typedef_aliases
        else None
    )
    lines = text.splitlines(keepends=True)
    out: list[str] = []
    for i, line in enumerate(lines):
        raw = line.rstrip("\r\n")
        m = MISSING_TMPL_SPEC_RE.match(raw)
        if m and "==" not in raw and "->" not in raw:
            lead, ret_part, cls_qual, rest = m.group(1), m.group(2), m.group(3), m.group(4)
            cls_name = cls_qual.rsplit("::", 1)[-1]
            # Members of an explicitly specialized class MUST NOT carry `template<>`
            if cls_name in explicit_classes:
                out.append(line)
                continue
            # Check if the previous non-empty line is a split return type ending in `*` or `&`
            prev_idx = -1
            prev_sig = ""
            j = i - 1
            while j >= 0 and j >= i - 6:
                s = lines[j].strip()
                if not s or s.startswith("//") or s in ("inline", "__forceinline"):
                    j -= 1
                    continue
                prev_idx = j
                prev_sig = s
                break
            is_split_ret = (
                ret_part is None
                and prev_idx >= 0
                and (prev_sig.endswith("*") or prev_sig.endswith("&") or prev_sig.endswith(">"))
                and not prev_sig.endswith(";")
                and not prev_sig.endswith("{")
                and not prev_sig.endswith("}")
                and not prev_sig.startswith("template")
            )
            if is_split_ret:
                if not out[prev_idx].lstrip().startswith("template"):
                    out[prev_idx] = "template<> " + out[prev_idx]
                out.append(line)
                continue
            # For constructors/destructors (no return type), require `cls_name` in rest after `::`
            if ret_part is None and not re.search(rf"::\s*~?{re.escape(cls_name)}\s*\(", rest):
                out.append(line)
                continue
            if not prev_sig.startswith("template") and not prev_sig.endswith(","):
                window = "".join(lines[i : min(len(lines), i + 4)])
                if "{" in window and (";" not in window or window.find("{") < window.find(";")):
                    out.append(f"{lead}template<> " + line.lstrip(" \t"))
                    continue
        if alias_def_re is not None and "==" not in raw and "->" not in raw:
            am = alias_def_re.match(raw)
            if am:
                prev_sig = ""
                for j in range(i - 1, max(-1, i - 4), -1):
                    s = lines[j].strip()
                    if s and not s.startswith("//"):
                        prev_sig = s
                        break
                if not prev_sig.startswith("template"):
                    window = "".join(lines[i : min(len(lines), i + 4)])
                    if "{" in window and (";" not in window or window.find("{") < window.find(";")):
                        out.append("template<> " + line)
                        continue
        out.append(line)
    return "".join(out)


EXPLICIT_MEMBER_SPEC_RE = re.compile(
    r"template\s*<\s*>\s*(?:inline\s+)?([A-Za-z_][A-Za-z0-9_]*)\s*<([^>\n]+)>\s*::\s*~?[A-Za-z_][A-Za-z0-9_]*\s*\([^;{}]*\)[^{;]*\{"
)


def rewrite_explicit_spec_before_use(text: str) -> str:
    """Declare explicit member specializations before their first implicit use.

    MSVC accepts an out-of-line `template <> Cls<T>::Cls() { ... }` even when a
    derived class already instantiated the primary template. Clang rejects it
    with "explicit specialization after instantiation", so emit a matching
    specialization declaration right after the in-file primary template body.
    """
    if "template" not in text or "template <>" not in text.replace("template<>", "template <>"):
        return text
    insert_at: dict[int, list[str]] = {}
    for m in EXPLICIT_MEMBER_SPEC_RE.finditer(text):
        cls, arg = m.group(1), m.group(2).strip()
        pm = re.search(
            r"template\s*<[^>]*>\s*(?:class|struct)\s+" + re.escape(cls) + r"\b[^;{]*\{",
            text,
        )
        if not pm:
            continue
        i = pm.end() - 1
        depth = 0
        while i < len(text):
            if text[i] == "{":
                depth += 1
            elif text[i] == "}":
                depth -= 1
                if depth == 0:
                    i += 1
                    break
            i += 1
        while i < len(text) and text[i] in " \t\r\n":
            i += 1
        if i < len(text) and text[i] == ";":
            i += 1
        if m.start() <= i:
            continue
        use = cls + "<" + arg
        use_idx = text.find(use, i, m.start())
        if use_idx < 0:
            continue
        sig = re.sub(r"^\s*template\s*<\s*>\s*", "", m.group(0)[:-1]).strip()
        # Drop constructor member-initializer lists (`: name(name)`) when
        # turning the specialization header into a forward declaration.
        sig = re.sub(r"\)\s*:(?!:).*$", ")", sig, count=1)
        insert_at.setdefault(i, []).append(f"template <> {sig};")
    for pos in sorted(insert_at, reverse=True):
        text = text[:pos] + "\n" + "\n".join(insert_at[pos]) + "\n" + text[pos:]
    return text


def rewrite_staging_win32_types(text: str) -> str:
    """Align staging dllimport Win32 parameter spellings with LLP64 windows.h."""
    if "TlsGetValue(" in text:
        text = re.sub(r"\bTlsGetValue\s*\(\s*uint32_t\b", "TlsGetValue(unsigned long", text)
    return text


def rewrite_const_fn_cast(text: str) -> str:
    """Allow MSVC-style reinterpret_cast from const void* vtable slot to function pointer."""
    if "reinterpret_cast<GetBaseMethod>(methods[7])" in text:
        text = text.replace(
            "reinterpret_cast<GetBaseMethod>(methods[7])",
            "reinterpret_cast<GetBaseMethod>(const_cast<void*>(methods[7]))",
        )
    if "DAT_145c07ec8 = static_cast<typename Traits::Singleton*>(this);" in text:
        text = text.replace(
            "DAT_145c07ec8 = static_cast<typename Traits::Singleton*>(this);",
            "DAT_145c07ec8 = reinterpret_cast<decltype(DAT_145c07ec8)>(this);",
        )
    return text


def rewrite_anon_namespaces(text: str, stem: str) -> str:
    """Give anonymous namespaces unique `inline namespace fo4_anon_<stem>_N` names.

    Matches MSVC's linkage behavior for `extern` declarations referencing types
    declared inside `namespace { ... }` (145x Clang errors across f4_decomp)
    while keeping names visible in the enclosing scope and collision-free across TUs.
    """
    if "namespace" not in text:
        return text
    # Collapse Allman-style `namespace [Name]\n{` braces so the line scanner sees them.
    text = re.sub(r"(?m)^([ \t]*)namespace([ \t]*)\r?\n[ \t]*\{", r"\1namespace {", text)
    text = re.sub(r"(?m)^([ \t]*)namespace[ \t]+([A-Za-z_][A-Za-z0-9_:]*)[ \t]*\r?\n[ \t]*\{", r"\1namespace \2 {", text)
    safe = re.sub(r"[^A-Za-z0-9_]", "_", stem)
    idx = 0
    # C++ merges all anonymous namespaces opened in the same enclosing scope;
    # map each enclosing-scope path to one inline namespace name.
    scope_to_name: dict[tuple[str, ...], str] = {}
    ns_re = re.compile(r"^[ \t]*namespace\s+([A-Za-z_][A-Za-z0-9_:]*)\s*\{")
    anon_re = re.compile(r"^([ \t]*)namespace\s*(\{\s*(?://.*)?)$")
    out_lines: list[str] = []
    ns_stack: list[tuple[int, str]] = []  # (brace depth inside ns, name)
    path: list[str] = []
    depth = 0

    for line in text.splitlines(keepends=True):
        m_anon = anon_re.match(line.rstrip("\r\n"))
        m_ns = ns_re.match(line)
        if m_anon:
            key = tuple(path)
            name = scope_to_name.get(key)
            if name is None:
                name = f"fo4_anon_{safe}_{idx}"
                idx += 1
                scope_to_name[key] = name
            eol = line[len(line.rstrip("\r\n")):]
            line = f"{m_anon.group(1)}inline namespace {name}{m_anon.group(2)}{eol}"
        depth += line.count("{") - line.count("}")
        if m_anon:
            ns_stack.append((depth, None))  # inline namespace is transparent for scope path
        elif m_ns:
            ns_stack.append((depth, m_ns.group(1)))
            path.append(m_ns.group(1))
        while ns_stack and depth < ns_stack[-1][0]:
            _, nm = ns_stack.pop()
            if nm is not None:
                path.pop()
        out_lines.append(line)
    return _strip_shadowing_fwd_decls("".join(out_lines))


def rewrite_bstarray_const_alloc(text: str) -> str:
    """Fix BSTArrayBase::AddUninitialized non-const IAllocatorFunctor& to match game's const spelling."""
    old = "    uint32_t AddUninitialized(IAllocatorFunctor& allocator, uint32_t capacity, uint32_t itemSize);"
    if old not in text:
        return text
    new = (
        "#if !defined(BSTARRAY_SPECIAL_MEMBERS)\n"
        "    uint32_t AddUninitialized(const IAllocatorFunctor& allocator, uint32_t capacity, uint32_t itemSize);\n"
        "#endif"
    )
    return text.replace(old, new, 1)


def rewrite_const_reinterpret_casts(text: str) -> str:
    """Route simple-type reinterpret_cast<T>(...) through fo4_reinterpret_cast<T>()
    so casts that drop const from const void* members compile under clang."""
    if "reinterpret_cast<" not in text:
        return text
    return re.sub(
        r"reinterpret_cast<([A-Za-z_][A-Za-z0-9_: ]*)>",
        r"fo4_reinterpret_cast<\1>",
        text,
    )


def _strip_shadowing_fwd_decls(text: str) -> str:
    """Drop forward declarations of types that are defined inside inline anon
    namespaces (otherwise `::Type` becomes ambiguous after the rename)."""
    if "inline namespace fo4_anon_" not in text:
        return text
    lines = text.splitlines(keepends=True)
    n = len(lines)
    depths: list[int] = []
    _d = 0
    for ln in lines:
        depths.append(_d)
        _d += ln.count("{") - ln.count("}")
    # Top-level named namespace blocks (start, end) for enclosing-scope checks.
    ns_blocks: list[tuple[int, int]] = []
    k = 0
    while k < n:
        if depths[k] == 0 and re.match(r"^[ \t]*namespace\s+[A-Za-z_][A-Za-z0-9_:]*\s*\{", lines[k]):
            d = 0
            q = k
            while q < n:
                d += lines[q].count("{") - lines[q].count("}")
                if d <= 0 and q > k:
                    break
                if d <= 0 and q == k:
                    break
                q += 1
            ns_blocks.append((k, q))
            k = q + 1
        else:
            k += 1

    def in_top_ns(idx: int) -> bool:
        return any(a <= idx <= b for a, b in ns_blocks)

    drop: set[int] = set()
    i = 0
    while i < n:
        m = re.match(r"^[ \t]*inline namespace (fo4_anon_[A-Za-z0-9_]+)\s*\{", lines[i])
        if not m:
            i += 1
            continue
        start = i
        D = depths[start]
        depth = 0
        defined: set[str] = set()
        j = i
        while j < n:
            depth += lines[j].count("{") - lines[j].count("}")
            ln = lines[j].rstrip("\r\n")
            dm = re.match(r"^[ \t]*(?:struct|class|enum(?:\s+class)?)\s+([A-Za-z_][A-Za-z0-9_]*)\b(.*)$", ln)
            if dm:
                name, rest = dm.group(1), dm.group(2).strip()
                nxt = lines[j + 1].lstrip() if j + 1 < n else ""
                if (
                    "{" in rest
                    or rest.startswith(":")
                    or (rest == "" and nxt.startswith("{"))
                ):
                    defined.add(name)
            if depth <= 0 and j > start:
                break
            j += 1
        if defined:
            if D == 0:
                cand = [q for q in range(0, start) if depths[q] == 0 and not in_top_ns(q)]
            else:
                encl = None
                for a, b in ns_blocks:
                    if a < start <= b:
                        encl = (a, b)
                        break
                cand = list(range(encl[0], start)) if encl else []
            for q in cand:
                if depths[q] != D:
                    continue
                fm = re.match(
                    r"^[ \t]*(?:struct|class|enum(?:\s+class)?)\s+([A-Za-z_][A-Za-z0-9_]*)\s*;\s*(?://.*)?\r?\n$",
                    lines[q],
                )
                if fm and fm.group(1) in defined:
                    drop.add(q)
        i = j + 1
    if not drop:
        return text
    return "".join("" if k in drop else ln for k, ln in enumerate(lines))


def rewrite_scaleform_new_override_delete(text: str) -> str:
    """Clang deletes a virtual destructor when the class declares only a placement
    operator delete (Scaleform NewOverrideBase); add the ordinary form."""
    m = re.search(r"class NewOverrideBase\s*\{(?:(?!\n\};).)*\n\};", text, re.S)
    if not m:
        return text
    blk = m.group(0)
    if re.search(r"operator\s+delete\s*\(\s*void\s*\*\s*\)", blk):
        return text
    new_blk = re.sub(
        r"(void\s+operator\s+delete\s*\([^)]*\)\s*;)",
        r"\1\n     void operator delete(void *p);",
        blk,
        count=1,
    )
    return text[: m.start()] + new_blk + text[m.end() :]


def hoist_class_template_specializations(text: str) -> str:
    """Move class template specializations out of the unit's namespace to
    global scope (MSVC accepts them nested, Clang requires the primary
    template's namespace). Reopens the namespace right after the block and
    adds a `using namespace` line so namespace-local types stay visible."""
    if "template <>" not in text.replace("template<>", "template <>"):
        return text
    lines = text.splitlines(keepends=True)
    n = len(lines)
    ns_re = re.compile(r"^\s*(?:inline\s+)?namespace\s+([A-Za-z_][A-Za-z0-9_]*)\s*\{")
    spec_re = re.compile(r"^\s*template\s*<\s*>\s*(.*)$")
    i = 0
    depth = 0
    ns_stack: list[tuple[str, int]] = []  # (name, brace depth inside)
    out: list[str] = []
    while i < n:
        line = lines[i]
        stripped = re.sub(r"//.*", "", line)
        before = depth
        # Specialization directly inside a top-level namespace block?
        m_spec = spec_re.match(line.rstrip("\r\n"))
        if (
            m_spec
            and len(ns_stack) == 1
            and before == ns_stack[0][1] + 1
            and ";" not in line
        ):
            rest = m_spec.group(1).strip()
            is_class = bool(re.match(r"^(?:class|struct)\b", rest))
            if not rest:
                j = i + 1
                while j < n and not lines[j].strip():
                    j += 1
                if j < n and re.match(r"^\s*(?:class|struct)\b", lines[j]):
                    is_class = True
            if is_class:
                # find the specialization definition's closing brace
                j = i
                d = 0
                opened = False
                end = None
                while j < n:
                    s = re.sub(r"//.*", "", lines[j])
                    d += s.count("{") - s.count("}")
                    if "{" in s:
                        opened = True
                    if opened and d <= 0:
                        end = j
                        break
                    j += 1
                if end is not None:
                    ns_name = ns_stack[0][0]
                    # The primary template may live in this same f4m_* namespace (declared
                    # earlier in this file); clang accepts the specialization in place, and
                    # hoisting would pull in `using namespace f4m_*` and make lookups in the
                    # specialization ambiguous across sibling f4m_* namespaces.
                    spec_name = None
                    m_name = re.match(r"^(?:class|struct)\s+([A-Za-z_]\w*)", rest)
                    if m_name:
                        spec_name = m_name.group(1)
                    elif i + 1 < n:
                        m_name = re.match(r"^\s*(?:class|struct)\s+([A-Za-z_]\w*)", lines[i + 1])
                        if m_name:
                            spec_name = m_name.group(1)
                    local_primary = False
                    if spec_name:
                        block_start = ns_stack[0][2]
                        block_txt = "".join(lines[block_start:i])
                        if re.search(
                            r"template\s*<[^;{}]{0,240}?(?:class|struct)\s+" + re.escape(spec_name) + r"\b",
                            block_txt,
                        ):
                            local_primary = True
                    if not local_primary:
                        out.append(f"}}  // fo4-hoist: close {ns_name}\n")
                        out.append(f"using namespace {ns_name};\n")
                        out.extend(lines[i : end + 1])
                        out.append(f"namespace {ns_name} {{\n")
                        depth = ns_stack[0][1] + 1
                        i = end + 1
                        continue
        # Normal line: update depth / namespace stack
        depth += stripped.count("{") - stripped.count("}")
        mn = ns_re.match(stripped)
        # detect namespace open at top level
        if mn:
            if not ns_stack and before == 0:
                ns_stack.append((mn.group(1), 0, i))
            elif ns_stack and before == ns_stack[-1][1] + 1:
                ns_stack.append((mn.group(1), before, i))
        while ns_stack and depth <= ns_stack[-1][1]:
            ns_stack.pop()
        out.append(line)
        i += 1
    return "".join(out)


def rewrite_duplicate_ns_types(text: str) -> str:
    """Rename a type when two+ f4m_* top-level namespaces in the same TU define
    it with the same name AND a class template specialization references that
    name (avoids ambiguity once the specialization is hoisted to global scope)."""
    if "template <>" not in text.replace("template<>", "template <>") or "namespace f4m_" not in text:
        return text
    lines = text.splitlines(keepends=True)
    n = len(lines)
    blocks: list[tuple[str, int, int]] = []
    i = 0
    while i < n:
        s = re.sub(r"//.*", "", lines[i])
        m = re.match(r"^\s*namespace\s+(f4m_[0-9A-Fa-f]+)\s*\{", s)
        if m:
            d = s.count("{") - s.count("}")
            j = i + 1
            while j < n and d > 0:
                d += re.sub(r"//.*", "", lines[j]).count("{") - re.sub(r"//.*", "", lines[j]).count("}")
                j += 1
            blocks.append((m.group(1), i, j - 1))
            i = j
        else:
            i += 1
    if len(blocks) < 2:
        return text
    defs: dict[str, list[tuple[str, int, int]]] = {}
    for ns, a, b in blocks:
        d = 0
        for k in range(a, b + 1):
            s = re.sub(r"//.*", "", lines[k])
            if k > a and d == 1:
                dm = re.match(r"^\s*(?:class|struct|enum(?:\s+class)?)\s+([A-Za-z_][A-Za-z0-9_]*)\b(.*)$", s)
                if dm:
                    name, rest = dm.group(1), dm.group(2).strip()
                    nxt = ""
                    for q in range(k + 1, b + 1):
                        if lines[q].strip():
                            nxt = lines[q].lstrip()
                            break
                    if "{" in rest or rest.startswith(":") or (rest == "" and (nxt.startswith("{") or nxt.startswith(":"))):
                        defs.setdefault(name, []).append((ns, k, k))
            if k > a:
                d += s.count("{") - s.count("}")
            else:
                d = s.count("{") - s.count("}")
    spec_text = "\n".join(l for l in lines if re.match(r"^\s*template\s*<\s*>", l))
    dup = [nm for nm, occ in defs.items() if len({o[0] for o in occ}) >= 2 and re.search(r"\b" + re.escape(nm) + r"\b", spec_text)]
    if not dup:
        return text
    out = list(lines)
    first_seen: dict[str, str] = {}
    for ns, a, b in blocks:
        for nm in dup:
            occ_ns = {o[0] for o in defs[nm]}
            if ns not in occ_ns:
                continue
            if nm not in first_seen:
                first_seen[nm] = ns
                continue
            new = f"{nm}_{ns}"
            pat = re.compile(r"(?<!:)\b" + re.escape(nm) + r"\b")
            for k in range(a, b + 1):
                out[k] = pat.sub(new, out[k])
    return "".join(out)


def rewrite_member_template_stubs(text: str) -> str:
    """Give a body to `template <class F> void ForEach_FUN_xxx(const F&, bool)`
    member templates that are declared in a struct and used with a lambda but
    never defined in the TU (Clang rejects the call)."""
    if "ForEach_FUN_" not in text:
        return text
    return re.sub(
        r"template\s*<\s*class\s+F\s*>\s*void\s+((?:ForEach_FUN_)\w+)\s*\(\s*const\s+F\s*&\s*(\w+)\s*,\s*bool\s+(\w+)\s*\)\s*;",
        lambda m: (
            f"template <class F> void {m.group(1)}(const F& {m.group(2)}, bool {m.group(3)}) "
            f"{{ (void){m.group(2)}; (void){m.group(3)}; }}"
        ),
        text,
    )


def rewrite_hashnode_multiline_spec(text: str) -> str:
    """Insert `template<>` before out-of-class specializations of HashNode<Concrete...>
    whose header spans lines. Template-parameterized definitions (HashNode<Key, Value, Hash>)
    are left alone."""
    if "<" not in text:
        return text
    pat = re.compile(
        r"(?m)^(?!template\s*<>)([ \t]*)((?:unsigned\s+__int64|unsigned\s+long\s+long|uint64_t|int64_t|int|bool|void)\s+(?:Scaleform::)?[A-Za-z_]\w*\s*<)"
    )
    edits: list[tuple[int, int]] = []
    for m in pat.finditer(text):
        i = m.end()
        depth = 1
        while i < len(text) and depth > 0 and i < m.end() + 600:
            if text[i] == "<":
                depth += 1
            elif text[i] == ">":
                depth -= 1
            i += 1
        args = text[m.end() : i - 1]
        rest = text[i : i + 80].lstrip()
        prev_line = text[: m.start()].rstrip().rsplit("\n", 1)[-1].strip()
        if "::" in args and rest.startswith("::") and not re.match(r"template\s*<>\s*$", prev_line):
            edits.append((m.start(), m.start() + len(m.group(1))))
    for s, e in reversed(edits):
        text = text[:s] + text[s:e] + "template<> " + text[e:]
    return text


def rewrite_misc_msvc_quirks(text: str) -> str:
    """Fix small MSVC-accepted C++ idioms rejected by Clang (-fms-compatibility)."""
    if "Sleep(" in text:
        text = re.sub(r"\bSleep\s*\(\s*u?int32_t\b", "Sleep(unsigned long", text)
    if (
        "operator delete(void*, void*)" in text
        and "operator delete(void*)" not in text
        and "operator delete(void*, size_t)" not in text
    ):
        text = re.sub(
            r"(static\s+void\s+operator\s+delete\s*\(\s*void\s*\*\s*,\s*void\s*\*\s*\)\s*\{[^{}]*\})",
            r"\1\n    static void operator delete(void*, size_t) {}",
            text,
        )
    if "throw()" in text and "typedef" in text:
        text = re.sub(
            r"(typedef\s+[^;\n]*\([^;\n]*\)\s*)throw\s*\(\s*\)\s*;",
            r"\1;",
            text,
        )
    if "enum SeekMode" in text and "SEEK_END" in text:
        text = text.replace("enum SeekMode", "#undef SEEK_END\nenum SeekMode", 1)
    if "CompareExchange(const volatile unsigned int&" in text:
        text = text.replace(
            "CompareExchange(const volatile unsigned int& aExpected, const volatile unsigned int& aNew)",
            "CompareExchange(unsigned int aExpected, unsigned int aNew)",
        )
    # MSVC accepts multi-word functional casts like `unsigned __int64(1)`; rewrite to C-style cast.
    text = re.sub(
        r"\b((?:unsigned|signed)\s+(?:__int(?:8|16|32|64)|int|long(?:\s+long)?|short|char))\s*\(",
        r"(\1)(",
        text,
    )
    # Decompiled prototype says void*, but call sites pass string literals.
    text = text.replace(
        "void* FUN_142124140(void*, void*, __int64);",
        "void* FUN_142124140(void*, const void*, __int64);",
    )
    # Decompiler prints compiler-generated StringLH_HashNode ctors as bodyless
    # `template <> ... : First(...), Second(...);` stanzas; the implicit copy ctor
    # already does the same, so drop them.
    text = re.sub(
        r"template\s*<>\s+StringLH_HashNode<[^;{}]*?;\n",
        "/* fo4-nx: drop StringLH_HashNode ctor pseudo-specialization */\n",
        text,
    )
    text = re.sub(
        r"template\s*<>\s+HashsetCachedNodeEntry<[^;{}]*?;\n",
        "/* fo4-nx: drop HashsetCachedNodeEntry ctor pseudo-specialization */\n",
        text,
    )
    # Explicit specialization defined outside namespace Scaleform needs `template<>`.
    text = text.replace(
        "Scaleform::StringLH_HashNode<Scaleform::GFx::FontMap::MapEntry, Scaleform::String::NoCaseHashFunctor>&\n"
        "Scaleform::StringLH_HashNode<Scaleform::GFx::FontMap::MapEntry, Scaleform::String::NoCaseHashFunctor>::operator=(",
        "template<> Scaleform::StringLH_HashNode<Scaleform::GFx::FontMap::MapEntry, Scaleform::String::NoCaseHashFunctor>&\n"
        "Scaleform::StringLH_HashNode<Scaleform::GFx::FontMap::MapEntry, Scaleform::String::NoCaseHashFunctor>::operator=(",
    )
    # Clang rejects bodyless out-of-line member template declarations (`... const;`).
    text = re.sub(
        r"template\s*<[^<>]*>\s*template\s*<[^<>]*>\s*int64_t\s+HashSetBase<[^;{}]*?;\n",
        "/* fo4-nx: drop bodyless out-of-line HashSetBase::findIndexCore declaration */\n",
        text,
    )
    # Stub `struct Iterator : public ConstIterator` lacks the base declaration.
    if "struct Iterator : public ConstIterator" in text and "struct ConstIterator" not in text:
        text = re.sub(
            r"(?m)^([ \t]*)struct Iterator : public ConstIterator",
            r"\1struct ConstIterator {};\n\1struct Iterator : public ConstIterator",
            text,
        )
    # Decompiler writes IAT function pointers as `extern (RET)(__stdcall* NAME)(ARGS);`.
    text = re.sub(
        r"(?m)^([ \t]*)extern\s*\(([^()\n]+)\)\s*\(\s*(__stdcall\s*\*\s*[A-Za-z_]\w*)\s*\)\s*\(([^)\n]*)\)\s*;",
        r"\1extern \2 (\3)(\4);",
        text,
    )
    # Units redeclare Win32 sync primitives with their own local CRITICAL_SECTION
    # layout; drop the local struct and conflicting dllimport declarations so the
    # windows.h prototypes/types are used.
    if "struct CRITICAL_SECTION" in text:
        text = re.sub(
            r"(?ms)^[ \t]*struct CRITICAL_SECTION\s*\{.*?\n\s*\};\s*\n",
            "/* fo4-nx: use windows.h CRITICAL_SECTION */\n",
            text,
        )
        text = re.sub(
            r"(?m)^[ \t]*__declspec\(dllimport\)\s+(?:void|int|BOOL)\s+(?:EnterCriticalSection|LeaveCriticalSection|SetEvent|ResetEvent|TryEnterCriticalSection)\s*\([^;\n]*\)\s*;\s*$",
            "/* fo4-nx: sync primitive declared in windows.h */",
            text,
        )
    # MSVC allows taking the address of a temporary functor (`&Less()`,
    # `&TREE::Force::get()`); route the former through a static instance and drop
    # the `&` on getter-returning-function-pointer calls.
    text = re.sub(
        r"([,(=]\s*)&\s*([A-Z][A-Za-z0-9_]*)\s*\(\s*\)(\s*[),;])",
        r"\1fo4_perm_temp<\2>()\3",
        text,
    )
    text = re.sub(
        r"([,(=]\s*)&\s*([A-Za-z_][A-Za-z0-9_]*(?:::[A-Za-z_][A-Za-z0-9_]*)*::get)\s*\(\s*\)",
        r"\1\2()",
        text,
    )
    # Units re-declare/define the global placement new/delete that <new> already provides.
    text = re.sub(
        r"(?m)^(?:inline\s+)?void\s*\*?\s*operator\s+(?:new|delete)\s*\([^()\n]*,[^()\n]*\)[^;{}\n]*\{[^{}\n]*\}[ \t]*$",
        "/* fo4-nx: placement new/delete provided by <new> */",
        text,
    )
    text = re.sub(
        r"(?m)^(?:inline\s+)?void\s*\*?\s*operator\s+(?:new|delete)\s*\([^()\n]*,[^()\n]*\)[^;{}\n]*;[ \t]*$",
        "/* fo4-nx: placement new/delete provided by <new> */",
        text,
    )
    # Decompiled structs type pointer fields as void*; clang rejects `ptr > 0`.
    text = re.sub(
        r"\bthis->([A-Za-z_]\w*)\s*>\s*0\b",
        r"((uintptr_t)(this->\1) > 0)",
        text,
    )
    # `lambda_xxx* p = &lambda_xxx(args);` — bind the temporary to a named local.
    text = re.sub(
        r"(?m)^([ \t]*)([A-Za-z_]\w*)\s*\*\s*([A-Za-z_]\w*)\s*=\s*&\s*(lambda_[A-Za-z0-9_]*\s*\([^\n;]*\))\s*;",
        r"\1\2 fo4_tmp_\3(\4); \2* \3 = &fo4_tmp_\3;",
        text,
    )
    text = text.replace(
        "BSExtraData* FUN_1400436a0(class ExtraDataList* apList, uint8_t aeType);",
        "BSExtraData* FUN_1400436a0(void* apList, uint8_t aeType);",
    )
    # Multi-line explicit specializations of HashNode<...>::GetHash() missing `template<>`.
    text = rewrite_hashnode_multiline_spec(text)
    # `__forceinline` left in front of a temporary-functor call statement.
    text = re.sub(
        r"(?m)^([ \t]*)__forceinline\s+(?=[A-Za-z_]\w*\s*\([^\n;{}]*\)\s*\([^\n]*\);)",
        r"\1",
        text,
    )
    # Default template argument `= Array<T>` without the Scaleform Array declaration.
    if "= Array<T>" in text and not re.search(r"\b(?:class|struct)\s+Array\s*[:<{;]", text):
        m_arr = re.search(r"(?m)^([ \t]*)template\s*<[^\n]*= Array<T>", text)
        if m_arr:
            text = (
                text[: m_arr.start()]
                + m_arr.group(1)
                + "template<class T, int SID = 0, class SizePolicy = void> class Array;\n"
                + text[m_arr.start() :]
            )
    # Scaleform stat-id enum member used as a template default without its enum.
    if "Stat_Default_Mem" in text and not re.search(r"Stat_Default_Mem\s*=", text):
        idx = text.find("Stat_Default_Mem")
        ns_idx = text.rfind("namespace Scaleform", 0, idx)
        brace = text.find("{", ns_idx) if ns_idx >= 0 else -1
        if brace >= 0:
            text = text[: brace + 1] + "\nenum { Stat_Default_Mem = 0 };" + text[brace + 1 :]
    return text


def rewrite_missing_unary_delete(text: str) -> str:
    """Clang deletes the implicit virtual destructor of a class that declares only
    a placement operator delete(...). Add an ordinary unary declaration so the
    destructor stays non-deleted (only a declaration is needed; delete is never called)."""
    if "operator delete" not in text:
        return text
    n = len(text)
    edits: list[tuple[int, str]] = []
    header_re = re.compile(
        r"(?:^|\n)[ \t]*(?:template\s*<[^>{};]*>\s*)?(?:class|struct)\s+(?:__declspec\([^)]*\)\s+)?[A-Za-z_]\w*[^;{}]*\{"
    )
    for m in header_re.finditer(text):
        ob = m.end() - 1
        depth = 0
        j = ob
        while j < n:
            c = text[j]
            if c == "{":
                depth += 1
            elif c == "}":
                depth -= 1
                if depth == 0:
                    break
            elif c == "/" and j + 1 < n and text[j + 1] == "/":
                k = text.find("\n", j)
                j = n if k < 0 else k
            elif c == "/" and j + 1 < n and text[j + 1] == "*":
                k = text.find("*/", j + 2)
                j = n if k < 0 else k + 1
            elif c in "\"'":
                q = c
                j += 1
                while j < n and text[j] != q:
                    if text[j] == "\\":
                        j += 1
                    j += 1
            j += 1
        if j >= n:
            continue
        body = text[ob:j]
        if re.search(r"operator\s+delete\s*\(\s*void\s*\*?\s*(?:\w+)?\s*\)", body):
            continue
        if not (
            re.search(r"void\s+operator\s+delete\s*\([^)]*,[^)]*\)\s*(?:;|\{)", body)
            or re.search(r"fo4_placement_delete\s*\([^)]*,[^)]*\)\s*(?:;|\{)", body)
        ):
            continue
        edits.append((j, "\n    void operator delete(void* p);\n"))
    for pos, ins in reversed(edits):
        text = text[:pos] + ins + text[pos:]
    return text


def prepare_file(
    src: pathlib.Path,
    dst: pathlib.Path,
    is_staging: bool,
    msvc_abi: bool = False,
) -> None:
    text = src.read_text(encoding="utf-8", errors="replace")
    text = normalize_win_includes(text)
    if src.suffix.lower() in (".c", ".cc", ".cpp", ".cxx"):
        if not msvc_abi:
            text = normalize_long_and_ops(text)
        text = rewrite_anon_namespaces(text, src.stem)
        text = rewrite_duplicate_ns_types(text)
        text = hoist_class_template_specializations(text)
        text = rewrite_const_fn_cast(text)
        text = rewrite_m128_fields(text)
        text = rewrite_scaleform_fwd_decls(text)
        text = rewrite_scaleform_new_override_delete(text)
        text = rewrite_missing_template_spec(text)
        text = rewrite_explicit_spec_before_use(text)
        text = rewrite_misc_msvc_quirks(text)
        text = rewrite_member_template_stubs(text)
        text = rewrite_const_reinterpret_casts(text)
        if is_staging:
            text = rewrite_extern_c_f4_syms(text)
            text = rewrite_interlocked_decls(text)
            text = rewrite_namespace_placement_new(text)
            text = rewrite_staging_win32_types(text)
        text = rewrite_missing_unary_delete(text)
    else:
        if not msvc_abi:
            text = normalize_long_and_ops(text)
        text = rewrite_m128_fields(text)
        if src.name == "BSTArray.h":
            text = rewrite_bstarray_const_alloc(text)
    dst.parent.mkdir(parents=True, exist_ok=True)
    dst.write_text(text, encoding="utf-8")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--headers-only", action="store_true")
    ap.add_argument("--msvc-abi", action="store_true", help="Keep LLP64 long/operator new intact for aarch64-pc-windows-msvc")
    ap.add_argument("--files", nargs="*", help="Relative paths under vendor/f4_decomp to normalize")
    args = ap.parse_args()

    inc_src = F4_DIR / "include"
    nh = 0
    for hp in inc_src.rglob("*"):
        if hp.is_file():
            rel = hp.relative_to(F4_DIR)
            prepare_file(hp, OUT_DIR / rel, is_staging=False, msvc_abi=args.msvc_abi)
            nh += 1

    ns = 0
    if not args.headers_only:
        targets = args.files or []
        for rel_s in targets:
            sp = F4_DIR / rel_s
            if not sp.is_file():
                print(f"WARN: missing {sp}", file=sys.stderr)
                continue
            prepare_file(sp, OUT_DIR / rel_s, is_staging=("f4staging" in rel_s), msvc_abi=args.msvc_abi)
            ns += 1

    print(f"Prepared {nh} headers and {ns} sources into {OUT_DIR} (msvc_abi={args.msvc_abi})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
