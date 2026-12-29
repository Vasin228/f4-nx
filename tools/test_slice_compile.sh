#!/usr/bin/env bash
set -u
F4=/mnt/d/Anti/fo4-nx/vendor/f4_decomp
COMPAT=/mnt/d/Anti/fo4-nx/platform/include
OUT=/tmp/fo4_nx_slice
mkdir -p "$OUT"

echo "=== TEST 1: f4blk_140000000_1_o2.cpp via devkitA64 g++ ==="
/opt/devkitpro/devkitA64/bin/aarch64-none-elf-g++ \
  -std=gnu++14 -O2 -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE \
  -fno-strict-aliasing -fno-exceptions -fno-rtti -w \
  -I"$F4/include" \
  -c "$F4/src/f4staging/f4blk_140000000_1_o2.cpp" -o "$OUT/t1_gcc.o" 2>&1 | head -n 35
echo "EXIT=${PIPESTATUS[0]}"
ls -la "$OUT/t1_gcc.o" 2>/dev/null || true

echo "=== TEST 2: f4blk_140000000_1_o2.cpp via clang++ aarch64-none-elf ==="
clang++ -target aarch64-none-elf -std=c++14 -O2 -mcpu=cortex-a57 \
  -fno-strict-aliasing -fno-exceptions -fno-rtti -w \
  -fms-extensions -fms-compatibility -fms-compatibility-version=17.0 \
  --sysroot=/opt/devkitpro/devkitA64/aarch64-none-elf \
  -isystem /opt/devkitpro/devkitA64/aarch64-none-elf/include \
  -I"$F4/include" \
  -c "$F4/src/f4staging/f4blk_140000000_1_o2.cpp" -o "$OUT/t1_clang.o" 2>&1 | head -n 35
echo "EXIT=${PIPESTATUS[0]}"
ls -la "$OUT/t1_clang.o" 2>/dev/null || true

echo "=== TEST 3: f4g_140002460.cpp via clang++ aarch64-none-elf ==="
clang++ -target aarch64-none-elf -std=c++14 -O2 -mcpu=cortex-a57 \
  -fno-strict-aliasing -fno-exceptions -fno-rtti -w \
  -fms-extensions -fms-compatibility -fms-compatibility-version=17.0 \
  --sysroot=/opt/devkitpro/devkitA64/aarch64-none-elf \
  -isystem /opt/devkitpro/devkitA64/aarch64-none-elf/include \
  -I"$F4/include" \
  -c "$F4/src/f4global/f4g_140002460.cpp" -o "$OUT/t2_clang.o" 2>&1 | head -n 35
echo "EXIT=${PIPESTATUS[0]}"
ls -la "$OUT/t2_clang.o" 2>/dev/null || true
