#!/usr/bin/env python3
"""verify_sweep_exe.py -- JzSweep exe の静的検証 (PE 項目 + 命令バイト走査)。

使い方: verify_sweep_exe.py <AppMain.exe>
"""
import struct
import sys

PATTERNS = [
    ("BXJ r12 (0xE12FFF2C)", bytes.fromhex("2c ff 2f e1")),
    ("JMCR write MCR p14,7,r0,c2 (0xEEE20E10)", bytes.fromhex("10 0e e2 ee")),
    ("JPR write MCR p14,7,r0,c3 (0xEEE30E10)", bytes.fromhex("10 0e e3 ee")),
    ("JIDR read MRC p14,7,r0,c0 (0xEEF00E10)", bytes.fromhex("10 0e f0 ee")),
    ("JMCR read MRC p14,7,..,c2 (0xEEF20E10)", bytes.fromhex("10 0e f2 ee")),
    ("JOSCR write MCR p14,7,r0,c1 (0xEEE10E10)", bytes.fromhex("10 0e e1 ee")),
    ("JOSCR read MRC p14,7,..,c1 (0xEEF10E10)", bytes.fromhex("10 0e f1 ee")),
    ("stub prologue stmfd sp!,{r0-r12,lr} (0xE92D5FFF)", bytes.fromhex("ff 5f 2d e9")),
]

def main(path):
    d = open(path, "rb").read()
    assert d[:2] == b"MZ"
    peoff = struct.unpack_from("<I", d, 0x3C)[0]
    assert d[peoff:peoff + 4] == b"PE\0\0"
    machine, nsec = struct.unpack_from("<HH", d, peoff + 4)
    optsz = struct.unpack_from("<H", d, peoff + 20)[0]
    opt = peoff + 24
    entry = struct.unpack_from("<I", d, opt + 16)[0]
    imagebase = struct.unpack_from("<I", d, opt + 28)[0]
    subsystem = struct.unpack_from("<H", d, opt + 68)[0]
    print(f"{path}: size={len(d)} Machine=0x{machine:04X} Subsystem={subsystem} "
          f"ImageBase=0x{imagebase:X} EntryRVA=0x{entry:X} Sections={nsec}")
    for name, pat in PATTERNS:
        cnt = 0
        i = d.find(pat)
        while i >= 0:
            cnt += 1
            i = d.find(pat, i + 1)
        print(f"  {name}: {cnt}")

if __name__ == "__main__":
    main(sys.argv[1])
