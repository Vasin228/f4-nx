#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="$ROOT/build/switch_app"
mkdir -p "$OUT"

export DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}"
CC="$DEVKITPRO/devkitA64/bin/aarch64-none-elf-gcc"
NACPTOOL="$DEVKITPRO/tools/bin/nacptool"
ELF2NRO="$DEVKITPRO/tools/bin/elf2nro"
SPECS="$DEVKITPRO/libnx/switch.specs"

CFLAGS=(
  -std=gnu11
  -O2
  -Wall -Wextra -Werror
  -march=armv8-a+crc+crypto
  -mtune=cortex-a57
  -mtp=soft
  -fPIE
  -D__SWITCH__
  -I"$DEVKITPRO/libnx/include"
  -I"$ROOT/platform"
  -I"$ROOT/platform/pe_loader"
)

SRCS=(
  "$ROOT/platform/switch_app/main.c"
  "$ROOT/platform/pe_loader/fo4_pe_loader.c"
  "$ROOT/build/generated/fo4_dat_bridge.c"
  "$ROOT/platform/win32_compat/fo4_win32_core.c"
  "$ROOT/platform/win32_compat/fo4_win32_io.c"
  "$ROOT/platform/win32_compat/fo4_input_time.c"
  "$ROOT/platform/crt_compat/fo4_crt_bridge.c"
  "$ROOT/platform/rhi_deko3d/fo4_rhi.c"
)

OBJS=()
for s in "${SRCS[@]}"; do
  base="$(basename "$s" .c)"
  obj="$OUT/${base}.o"
  "$CC" "${CFLAGS[@]}" -c "$s" -o "$obj"
  OBJS+=("$obj")
done

"$CC" -specs="$SPECS" -g -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE \
  "${OBJS[@]}" \
  -L"$DEVKITPRO/libnx/lib" -ldeko3d -lnx -lm \
  -o "$OUT/fo4_nx_bringup.elf"

"$NACPTOOL" --create "fo4-nx bringup" "fo4-nx" "0.2.1" "$OUT/fo4_nx_bringup.nacp"
"$ELF2NRO" "$OUT/fo4_nx_bringup.elf" "$OUT/fo4_nx_bringup.nro" --nacp="$OUT/fo4_nx_bringup.nacp"

ls -la "$OUT/fo4_nx_bringup.elf" "$OUT/fo4_nx_bringup.nro"
sha256sum "$OUT/fo4_nx_bringup.nro"
