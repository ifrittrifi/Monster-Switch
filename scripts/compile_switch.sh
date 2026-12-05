#!/usr/bin/env bash
# Compile C++ hasil rekompilasi ke objek AArch64 (devkitA64). Belum di-link.
# Pakai: compile_switch.sh [LANGKAH]  (1 = semua file, 100 = tiap file ke-100)
set -euo pipefail
step=${1:-100}
rm -rf work && mkdir -p work/gen work/obj
tar -C work/gen -xJf generated/recompiled.tar.xz
git clone -q https://github.com/ran-j/PS2Recomp work/PS2Recomp
git -C work/PS2Recomp checkout -q ccc1655f4fe015b1615eb1a5d63e15acf6d69561
git clone -q --depth 1 --branch v1.9.1 https://github.com/DLTcollab/sse2neon work/sse2neon
R=work/PS2Recomp/ps2xRuntime
export FLAGS="-std=gnu++20 -D_GNU_SOURCE -O1 -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE \
 -D__SWITCH__ -DUSE_SSE2NEON -I$DEVKITPRO/libnx/include -Iwork/sse2neon -Iwork/gen \
 -I$R/include -I$R/include/runtime -I$R/src/lib/Kernel -Iwork/PS2Recomp/ps2xIOP/include"
find work/gen -name '*.cpp' | sort | awk -v s="$step" '(NR-1)%s==0' > work/files.txt
echo "File yang di-compile: $(wc -l < work/files.txt)"
start=$(date +%s)
status=0
xargs -P "$(nproc)" -I{} sh -c \
  '$DEVKITPRO/devkitA64/bin/aarch64-none-elf-g++ $FLAGS -c "$1" -o "work/obj/$(basename "$1" .cpp).o" 2>"work/obj/$(basename "$1" .cpp).log" || { head -5 "work/obj/$(basename "$1" .cpp).log"; exit 1; }' _ {} \
  < work/files.txt || status=1
echo "Objek berhasil: $(find work/obj -name '*.o' | wc -l) dalam $(( $(date +%s) - start )) detik"
exit $status
