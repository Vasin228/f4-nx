#!/usr/bin/env bash
set -u
COMPAT=/mnt/d/Anti/fo4-nx/platform/include
SSE2NEON=/mnt/d/Anti/fo4-nx/vendor/sse2neon
F4INC=/mnt/d/Anti/fo4-nx/vendor/f4_decomp/include
F4SRC=/mnt/d/Anti/fo4-nx/build/src_nx/src/f4staging
SYSINC=/opt/devkitpro/devkitA64/aarch64-none-elf/include

echo "=== Test ReferenceEffect (f4blk_140c80000_1_f4.cpp) with aarch64-pc-windows-msvc ==="
clang++ -target aarch64-pc-windows-msvc -std=gnu++14 -O2 -mcpu=cortex-a57 \
  -fno-strict-aliasing -fno-exceptions -fno-rtti -w -fms-compatibility-version=19.20 \
  -isystem "$SYSINC" -I"$COMPAT" -I"$SSE2NEON" -I"$F4INC" \
  -include "$COMPAT/fo4_nx_compat.h" \
  -c "$F4SRC/f4blk_140c80000_1_f4.cpp" -o /tmp/re_msvc.o 2>&1 | head -n 25
echo "EXIT=${PIPESTATUS[0]}"

echo "=== Test NavMeshSearchClosePoint with aarch64-pc-windows-msvc ==="
clang++ -target aarch64-pc-windows-msvc -std=gnu++14 -O2 -mcpu=cortex-a57 \
  -fno-strict-aliasing -fno-exceptions -fno-rtti -w -fms-compatibility-version=19.20 \
  -isystem "$SYSINC" -I"$COMPAT" -I"$SSE2NEON" -I"$F4INC" \
  -include "$COMPAT/fo4_nx_compat.h" \
  -c "$F4SRC/f4blk_140780000_0_f5_mbsscraparray-bstarray-nipoint3copy-nipoint3math-nipoint3ops-nipoint3.cpp" -o /tmp/nm_msvc.o 2>&1 | head -n 25
echo "EXIT=${PIPESTATUS[0]}"

echo "=== Test __int64 + ABI + COFF flags ==="
clang++ -target aarch64-pc-windows-msvc --version | head -n 1
ls -la /tmp/re_msvc.o /tmp/nm_msvc.o 2>/dev/null || true
which lld-link llvm-objcopy llvm-nm objdump aarch64-none-elf-objdump 2>&1
