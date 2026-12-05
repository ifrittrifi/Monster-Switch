#!/usr/bin/env bash
# Uji compile ps2xRuntime + ps2xIOP dengan devkitA64. Hanya mendata kegagalan.
# raylib.h dipakai untuk deklarasi saja; raylib tidak di-build.
set -euo pipefail
rm -rf work && mkdir -p work/obj
git clone -q https://github.com/ran-j/PS2Recomp work/PS2Recomp
git -C work/PS2Recomp checkout -q ccc1655f4fe015b1615eb1a5d63e15acf6d69561
git clone -q --depth 1 --branch v1.9.1 https://github.com/DLTcollab/sse2neon work/sse2neon
git clone -q --depth 1 --branch 5.5 https://github.com/raysan5/raylib work/raylib
P=work/PS2Recomp
R=$P/ps2xRuntime
export FLAGS="-std=gnu++20 -D_GNU_SOURCE -O1 -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE \
 -D__SWITCH__ -DUSE_SSE2NEON -I$DEVKITPRO/libnx/include -Iwork/sse2neon -Iwork/raylib/src \
 -I$R/include -I$R/include/runtime -I$R/src/lib -I$R/src/lib/Kernel -I$P/ps2xIOP/include -I$P/ps2xIOP/src"
find $R/src/lib $P/ps2xIOP/src -name '*.cpp' \
  ! -name '*android*' ! -name '*vita*' ! -name '*debug_panel*' | sort > work/files.txt
echo "File runtime: $(wc -l < work/files.txt)"
xargs -P "$(nproc)" -I{} sh -c \
  'o=work/obj/$(echo "$1" | tr / _); $DEVKITPRO/devkitA64/bin/aarch64-none-elf-g++ $FLAGS -c "$1" -o "$o.o" 2>"$o.log" || echo "$1" >> work/failed.txt' _ {} < work/files.txt
echo "Berhasil: $(find work/obj -name '*.o' | wc -l)"
touch work/failed.txt
echo "Gagal: $(wc -l < work/failed.txt)"
while read -r f; do
  echo "== $f"
  grep -E 'error' "work/obj/$(echo "$f" | tr / _).log" | head -4
done < work/failed.txt
