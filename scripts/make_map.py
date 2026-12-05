#!/usr/bin/env python3
"""Peta fungsi heuristik untuk ELF tanpa simbol (pengganti ekspor Ghidra).

Pakai: make_map.py game.elf config.toml functions.csv
Khusus SLPM_658.69: rentang kode ditentukan dari sebaran `jr $ra`.
Mengisi ghidra_output di config.toml.
"""
import re
import struct
import sys

BASE, OFFSET, FILESZ = 0x100000, 0x200, 0x1EF200
CODE_END = 0x23A208  # setelah `jr $ra` terakhir di blok kode utama
JR_RA = 0x03E00008


def branch_target(addr, word):
    op, rs, rt = word >> 26, (word >> 21) & 31, (word >> 16) & 31
    is_branch = (op in (4, 5, 6, 7, 20, 21, 22, 23)
                 or (op == 1 and rt in (0, 1, 2, 3, 16, 17, 18, 19))
                 or (op in (16, 17, 18) and rs == 8))
    if not is_branch:
        return None
    imm = word & 0xFFFF
    return addr + 4 + ((imm - 0x10000 if imm & 0x8000 else imm) << 2)


def main(elf_path, config_path, csv_path):
    with open(elf_path, "rb") as f:
        data = f.read()[OFFSET:OFFSET + FILESZ]
    words = struct.unpack("<%dI" % (len(data) // 4), data)
    n = (CODE_END - BASE) // 4
    code = words[:n]

    def inside(a):
        return BASE <= a < CODE_END and a % 4 == 0

    def after_return(a):
        i = (a - BASE) // 4 - 1
        while i > 1 and code[i] == 0:
            i -= 1
        return code[i - 1] == JR_RA or code[i] == JR_RA

    with open(config_path) as f:
        config = f.read()
    names = {int(a, 16): s for s, a in
             re.findall(r'"([^"@\n]+)@(0x[0-9A-Fa-f]+)"', config)}

    strong = {0x100008} | {a for a in names if inside(a)}
    strong |= {t for t in ((w & 0x3FFFFFF) << 2 for w in code if w >> 26 == 3) if inside(t)}

    # Penunjuk fungsi di data dan pasangan lui/addiu
    pointers = {w for w in words[n:] if inside(w)}
    high = {}
    for w in code:
        op, rs, rt, imm = w >> 26, (w >> 21) & 31, (w >> 16) & 31, w & 0xFFFF
        if op == 15:
            high[rt] = imm << 16
        elif op == 9 and rs in high:
            a = (high[rs] + (imm - 0x10000 if imm & 0x8000 else imm)) & 0xFFFFFFFF
            if inside(a):
                pointers.add(a)
    strong |= {a for a in pointers if a > BASE + 8 and after_return(a)}

    # Prolog stack tepat setelah return: batas lemah
    weak = {BASE + i * 4 for i, w in enumerate(code)
            if w >> 16 == 0x27BD and w & 0x8000 and i > 2 and after_return(BASE + i * 4)}
    weak -= strong

    # Buang batas lemah yang dilintasi cabang
    starts = sorted(strong | weak)
    import bisect
    crossed = set()
    for i, w in enumerate(code):
        a = BASE + i * 4
        t = branch_target(a, w)
        if t is None or not inside(t):
            continue
        lo, hi = sorted((a, t))
        for s in starts[bisect.bisect_right(starts, lo):bisect.bisect_right(starts, hi)]:
            if s in weak:
                crossed.add(s)
    starts = [s for s in starts if s not in crossed]

    with open(csv_path, "w") as f:
        f.write("Name,Start,End,Size\n")
        for s, e in zip(starts, starts[1:] + [CODE_END]):
            f.write(f"{names.get(s, 'sub_%08X' % s)},0x{s:08X},0x{e:08X},{e - s}\n")

    config = re.sub(r'ghidra_output = ".*"', lambda _: f'ghidra_output = "{csv_path}"', config)
    with open(config_path, "w") as f:
        f.write(config)
    print(f"{len(starts)} fungsi")


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(*sys.argv[1:])
