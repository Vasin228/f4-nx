#!/usr/bin/env bash
set -u
F4=/mnt/d/Anti/fo4-nx/vendor/f4_decomp
SSE2NEON=/mnt/d/Anti/fo4-nx/vendor/sse2neon
COMPAT=/mnt/d/Anti/fo4-nx/platform/include
OUT=/tmp/fo4_nx_slice
rm -rf "$OUT"
mkdir -p "$OUT"

CFLAGS=(
  -target aarch64-none-elf
  -std=gnu++17
  -O2
  -mcpu=cortex-a57
  -fno-strict-aliasing
  -fno-exceptions
  -fno-rtti
  -w
  -D__GCC_ATOMIC_TEST_AND_SET_TRUEVAL=1
  -fms-extensions
  -fms-compatibility
  -fms-compatibility-version=19.20
  --sysroot=/opt/devkitpro/devkitA64/aarch64-none-elf
  -isystem /opt/devkitpro/devkitA64/aarch64-none-elf/include/c++/15.2.0
  -isystem /opt/devkitpro/devkitA64/aarch64-none-elf/include/c++/15.2.0/aarch64-none-elf
  -isystem /opt/devkitpro/devkitA64/aarch64-none-elf/include
  -I"$COMPAT"
  -I"$SSE2NEON"
  -I"$F4/include"
  -include "$COMPAT/fo4_nx_compat.h"
)

echo "=== Sample compile (pass 3): 30 spread files across f4staging + f4global ==="
mapfile -t FILES < <(find "$F4/src/f4staging" "$F4/src/f4global" -name '*.cpp' | sort | awk 'NR % 850 == 1' | head -n 30)
ok=0
fail=0
for f in "${FILES[@]}"; do
  base="$(basename "$f")"
  obj="$OUT/${base}.o"
  if out="$(clang++ "${CFLAGS[@]}" -c "$f" -o "$obj" 2>&1)"; then
    ok=$((ok + 1))
  else
    fail=$((fail + 1))
    first_err="$(printf '%s\n' "$out" | grep -m1 'error:' || echo "$out" | head -n1)"
    echo "FAIL $base :: $first_err"
  fi
done
echo "=== SUMMARY: PASS=$ok FAIL=$fail TOTAL=$((ok + fail)) ==="
