#!/usr/bin/env bash
# Build NRO. Pakai: build_nro.sh boot|game
#  boot: runtime tanpa kode game (uji link + tampilan)
#  game: runtime + 5500 file hasil rekompilasi (objek di-cache di gameobj/)
set -euo pipefail
mode=${1:-boot}
rm -rf work out && mkdir -p work/obj work/gen out gameobj
tar -C work/gen -xJf generated/recompiled.tar.xz
fetch() { git clone -q "$1" "$2" && git -C "$2" checkout -q "$3"; }
fetch https://github.com/ran-j/PS2Recomp work/PS2Recomp ccc1655f4fe015b1615eb1a5d63e15acf6d69561
fetch https://github.com/ifrittrifi/MesaBO2-Switch work/mesabo2 ec3db00
git clone -q --depth 1 --branch v1.9.1 https://github.com/DLTcollab/sse2neon work/sse2neon
git clone -q --depth 1 --branch 5.5 https://github.com/raysan5/raylib work/raylib
MESA_SDK=$(sh work/mesabo2/tools/fetch-sdk.sh "$PWD/work/sdk" | tail -n1 | cut -d= -f2-)

for p in switch/patches/*.patch; do git -C work/PS2Recomp apply "$PWD/$p"; done
R=work/PS2Recomp/ps2xRuntime
I=work/PS2Recomp/ps2xIOP
export CXX=$DEVKITPRO/devkitA64/bin/aarch64-none-elf-g++
CC=$DEVKITPRO/devkitA64/bin/aarch64-none-elf-gcc
ARCH="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
export FLAGS="-std=gnu++20 -D_GNU_SOURCE -O1 $ARCH -D__SWITCH__ -DUSE_SSE2NEON -DPS2X_HAS_FFMPEG=0 -DPS2_RUNTIME_LOGS=1
 -I$DEVKITPRO/libnx/include -Iwork/sse2neon -Iwork/raylib/src -Iwork/gen
 -I$R/include -I$R/include/runtime -I$R/src/lib -I$R/src/lib/Kernel -I$I/include -I$I/src"
VKFLAGS="-I$MESA_SDK/include -Iwork/mesabo2/include -DVK_NO_PROTOTYPES -DVK_USE_PLATFORM_VI_NN"
compile() { # sumber objek
  "$CXX" $FLAGS -c "$1" -o "$2"
}
export -f compile

echo "== runtime"
find $R/src/lib $I/src -name '*.cpp' ! -name '*android*' ! -name '*vita*' ! -name '*debug_panel*' |
  xargs -P "$(nproc)" -I{} bash -c 'compile "$1" "work/obj/$(echo "$1" | tr / _).o"' _ {}
$CXX $FLAGS -DPS2X_DEFAULT_BOOT_ELF='"/switch/monster-switch/game/SLPM_658.69"' -c $R/src/main.cpp -o work/obj/main.o
$CXX $FLAGS $VKFLAGS -c switch/raylib_switch.cpp -o work/obj/raylib_switch.o
$CXX $FLAGS $VKFLAGS -c work/mesabo2/src/mesabo2.cpp -o work/obj/mesabo2.o
$CXX $FLAGS $VKFLAGS -c work/mesabo2/src/guard.cpp -o work/obj/guard.o
$CC $ARCH -O2 -D__SWITCH__ -I$DEVKITPRO/libnx/include $VKFLAGS -c work/mesabo2/src/elf_stubs.c -o work/obj/elf_stubs.o

if [ "$mode" = game ]; then
  echo "== kode game"
  find work/gen -name '*.cpp' | sort |
    xargs -P "$(nproc)" -I{} bash -c 'o="gameobj/$(basename "$1" .cpp).o"; [ -s "$o" ] || { compile "$1" "$o.tmp" && mv "$o.tmp" "$o"; }' _ {}
  rm -f work/libgame.a
  find gameobj -name '*.o' | sort > work/gameobj.txt
  $DEVKITPRO/devkitA64/bin/aarch64-none-elf-gcc-ar rcs work/libgame.a @work/gameobj.txt
  GAME="-Wl,--whole-archive work/libgame.a -Wl,--no-whole-archive"
  name=monster-switch
else
  $CXX $FLAGS -c $R/src/runner/register_functions.cpp -o work/obj/register_functions.o
  GAME=""
  name=monster-switch-boot
fi

echo "== link"
CHAIN="$MESA_SDK/lib/libvulkan.a $DEVKITPRO/portlibs/switch/lib/libexpat.a $MESA_SDK/lib/libzstd.a
 $DEVKITPRO/portlibs/switch/lib/libz.a $DEVKITPRO/libnx/lib/libnx.a"
$CXX -specs=$DEVKITPRO/libnx/switch.specs $ARCH -Wl,-z,notext -Wl,-u,vkGetInstanceProcAddr \
  work/obj/*.o $GAME $CHAIN $CHAIN -lstdc++ -lm -pthread -o out/$name.elf
$DEVKITPRO/tools/bin/nacptool --create "$name" ifrittrifi 0.1.0 out/$name.nacp
$DEVKITPRO/tools/bin/elf2nro out/$name.elf out/$name.nro --nacp=out/$name.nacp
ls -l out/$name.nro
