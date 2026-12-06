# Perkembangan

## 2026-12-05
- ELF `SLPM_658.69`: MIPS, entry 0x100008, tanpa simbol, ada slot overlay.
- PS2Recomp `ccc1655`: analyzer dan recompiler berhasil di-build (Linux).
- Rekompilasi selesai: sekitar 4600 file di `output/` (140 MB), lokal saja.
- 22.292 baris error `unhandled-instruction`. Terbanyak di sub_002C4454, sub_0023A070,
  sub_0028269C. Dugaan: data terbaca sebagai kode; perlu peta fungsi Ghidra.
- Cek sintaks sampel 20 file hasil: lolos. Belum di-link, belum dijalankan.
- Workflow membuat NRO probe (bukan game).

- Dilaporkan pengguna: probe berjalan di Switch dan ELF terbaca.

- Tanpa PC/Ghidra: `scripts/make_map.py` membuat peta heuristik (5499 fungsi, kode
  sampai 0x23A208). Error `unhandled-instruction` turun dari 22.292 ke 0.
  Ketepatan batas fungsi belum teruji saat dijalankan.

- Atas izin pengguna (repo private), C++ hasil rekompilasi disimpan di `generated/`.
- Compile AArch64 (devkitA64) untuk sampel 55 file: lolos, 67 detik. Belum di-link.

- Compile penuh AArch64 (dijalankan pengguna): 5500 dari 5500 objek, 4068 detik.

- Compile runtime (ps2xRuntime + ps2xIOP) AArch64: 75 dari 75, FFmpeg dimatikan.
- Rencana tampilan: GS tetap CPU, hasil frame ditampilkan lewat ifrittrifi/MesaBO2-Switch
  (menggantikan raylib). Belum dikerjakan.

- `switch/raylib_switch.cpp`: backend MesaBO2 + libnx (suara belum ada).
- `build_nro.sh boot` berhasil di-link di CI: monster-switch-boot.nro. Diuji pengguna di konsol: layar magenta, 60 FPS.
- Mode `game` belum pernah dijalankan.

- NRO `game` (42 MB) ter-build dan boot di konsol: modul IOP termuat, berhenti di
  `thmsgbx:4`. Ditambah patch mailbox IOP (diuji terpisah di Linux, belum di konsol).
- Aset game dibaca dari `/switch/monster-switch/game/`.

- Uji konsol setelah patch mailbox: peringatan `thmsgbx` hilang, log berhenti setelah IRX id=12 tanpa error.
  Ditambah watchdog 5 detik + PS2X_PERF_LOG untuk membedakan macet dan belum menggambar.

- Uji konsol (build game): game berjalan 15+ detik, host 60 FPS, guest sekitar 38 vsync/detik, 0 frame hitam,
  tekstur diperbarui tiap frame. Thread watchdog sebelumnya memang penyebab terminate.

- Layar pink = belum ada frame. Sampel fungsi menunjukkan game berputar di `_lf_bind` (0x205278), menunggu
  server RPC 0x80000006 (LOADFILE BIOS) yang tidak ada di IOP. Patch `loadfile-service` menjawab sukses (sementara).

- Setelah LOADFILE: game memuat IRX 13-14, loop utama 60 vsync/detik, semua frame hitam, thread 1 selesai
  (ra=0 dari 0x14e94c, fungsi init GS 0x14e8a0). Fungsi berulang hanya handler vblank. Mengaktifkan
  PS2_RUNTIME_LOGS untuk melihat panggilan CD, file, TTY.

## Berikutnya
1. Cari dan rekompilasi overlay.
2. Link dengan ps2xRuntime dan boot di PC.
3. Port runtime ke libnx.

## 2026-12-06
- Setelah GsSetCrt + satu DMA GIF game idle. Ditambah: dump thread/semaphore/event flag di detak, dan layanan stub BIOS (fileio 0x80000001, iopheap 0x80000003, pad 0x80000100, cdvd 0x80000592-59C) yang menjawab sukses dan mencatat `[bios-stub]`.
- Log dengan dump thread: thread utama (entry 0x100008) keluar di 0x14E8A0 karena `ld $ra,0($sp)` membaca 0 (stack tertimpa atau sp salah). Thread 2 (entry 0x237fd0) menunggu semaphore 3, normal. Ditambah diagnosis sp/stack dan isi stack saat thread keluar (stack-diag.patch).
