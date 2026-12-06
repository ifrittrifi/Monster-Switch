# Monster-Switch

Eksperimen rekompilasi statis game PS2 (`SLPM_658.69`) menuju homebrew Nintendo Switch.

**Status: belum bisa dimainkan.** NRO dari workflow hanya probe yang memeriksa ELF.

## Aturan
`generated/` berisi C++ turunan kode game. **Repo ini harus tetap private**; jangan bagikan isinya
atau hasil build-nya. ELF dan aset game tidak disimpan di sini. Gunakan disc milik sendiri.

## Pakai
- Rekompilasi lokal: `./scripts/recompile.sh /path/SLPM_658.69` (butuh git, cmake, g++)
- NRO: tab Actions > Build NRO > artifact `monster-switch-probe`
- Probe membaca `sdmc:/switch/monster-switch/game/SLPM_658.69`

Alat: [PS2Recomp](https://github.com/ran-j/PS2Recomp) (GPL-3.0), diunduh oleh skrip.
Lihat `docs/PROGRESS.md`.
