// Probe: BUKAN game. Memeriksa bahwa ELF milik pengguna terbaca di Switch.
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <switch.h>

#define ELF_PATH "sdmc:/switch/monster-switch/game/SLPM_658.69"

static void check(void) {
    uint8_t h[52];
    FILE *f = fopen(ELF_PATH, "rb");
    if (!f) { printf("Tidak ditemukan: %s\n", ELF_PATH); return; }
    size_t n = fread(h, 1, sizeof h, f);
    fclose(f);
    if (n != sizeof h || memcmp(h, "\x7f" "ELF", 4) != 0) { puts("Bukan file ELF."); return; }
    uint32_t entry;
    memcpy(&entry, h + 24, 4);
    unsigned machine = h[18] | (h[19] << 8);
    printf("ELF terbaca. machine=%u entry=0x%08x\n", machine, (unsigned)entry);
    puts(machine == 8 && entry == 0x100008 ? "Cocok dengan build yang dianalisis."
                                           : "Berbeda dari build yang dianalisis.");
}

int main(void) {
    consoleInit(NULL);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);
    puts("Monster-Switch probe (belum menjalankan game)\n");
    check();
    puts("\nTekan + untuk keluar.");
    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break;
        consoleUpdate(NULL);
    }
    consoleExit(NULL);
    return 0;
}
