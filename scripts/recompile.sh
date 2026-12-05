#!/usr/bin/env bash
# Rekompilasi lokal: ./scripts/recompile.sh /path/ke/SLPM_658.69
# Hasilnya (work/output) adalah turunan kode game. Jangan diunggah.
set -euo pipefail
[ $# -eq 1 ] || { echo "pakai: $0 /path/SLPM_658.69" >&2; exit 1; }
elf=$(realpath "$1")
root=$(cd "$(dirname "$0")/.." && pwd)
work="$root/work"
rev=ccc1655f4fe015b1615eb1a5d63e15acf6d69561
mkdir -p "$work"
if [ ! -d "$work/PS2Recomp" ]; then
  git clone https://github.com/ran-j/PS2Recomp "$work/PS2Recomp"
  git -C "$work/PS2Recomp" checkout -q "$rev"
  git -C "$work/PS2Recomp" submodule update --init --recursive
fi
cmake -S "$work/PS2Recomp" -B "$work/build" -DCMAKE_BUILD_TYPE=Release \
  -DPS2X_BUILD_RUNTIME=OFF -DPS2X_BUILD_TEST=OFF -DPS2X_BUILD_STUDIO=OFF
cmake --build "$work/build" -j"$(nproc)"
cp "$elf" "$work/game.elf"
cd "$work"
./build/ps2xAnalyzer/ps2_analyzer game.elf config.toml > analyze.log
python3 -I "$root/scripts/make_map.py" game.elf config.toml functions.csv
./build/ps2xRecomp/ps2_recomp config.toml > recomp.log 2>&1
echo "Instruksi tak tertangani: $(grep -c '\[error\]' recomp.log || true)"
