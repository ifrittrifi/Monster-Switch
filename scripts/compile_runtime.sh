#!/usr/bin/env bash
# Uji compile ps2xRuntime + ps2xIOP dengan devkitA64. Mendata yang gagal, tidak me-link.
set -uo pipefail
rm -rf work && mkdir -p work/obj
git clone -q https://github.com/ran-j/PS2Recomp work/PS2Recomp || exit 1
git -C work/PS2Recomp checkout -q ccc1655f4fe015b1615eb1a5d63e15acf6d69561 || exit 1
git clone -q --depth 1 --branch v1.9.1 https://github.com/DLTcollab/sse2neon work/sse2neon || exit 1
git clone -q --depth 1 --branch 5.5 https://github.com/raysan5/raylib work/raylib || exit 1
tar -xJf generated/recompiled.tar.xz -C work/obj ./ps2_recompiled_functions.h ./ps2_recompiled_stubs.h
R=work/PS2Recomp/ps2xRuntime
I=work/PS2Recomp/ps2xIOP
FLAGS="-std=gnu++20 -D_GNU_SOURCE -O1 -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
 -D__SWITCH__ -DUSE_SSE2NEON -DPS2X_HAS_FFMPEG=0 -I$DEVKITPRO/libnx/include -Iwork/sse2neon -Iwork/raylib/src -Iwork/obj
 -I$R/include -I$R/include/runtime -I$R/src/lib -I$R/src/lib/Kernel -I$I/include -I$I/src"
ok=0; bad=0
while read -r f; do
  o=work/obj/$(echo "$f" | tr / _)
  if "$DEVKITPRO/devkitA64/bin/aarch64-none-elf-g++" $FLAGS -c "$f" -o "$o.o" 2>"$o.log"; then
    ok=$((ok+1))
  else
    bad=$((bad+1)); echo "GAGAL: $f"; grep -m3 -E 'error' "$o.log"
  fi
done < <(find $R/src/lib $I/src -name '*.cpp' ! -name '*android*' ! -name '*vita*' ! -name '*debug_panel*' | sort)
echo "Runtime: $ok berhasil, $bad gagal"
