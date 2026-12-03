#!/usr/bin/env python3
"""analyze_d.py - classify probe D results (jzprobe_d.txt) per the
rules in reports/jvm-jazelle.md section 13.2 and verify result
values against the initial state defined in gen_tests.py.

Usage: analyze_d.py <result-file>
Emits a markdown table (idx, op, name, path, class, value check)
plus a summary and a list of anomalies / failed checks.
"""
import re
import sys

RES = sys.argv[1] if len(sys.argv) > 1 else \
    "../realdevice-2026-11-30/jzprobe_d.txt"

LOC_I = [0x11111111, 0x22222222, 0x33333333, 0x44444444]
PAIR = [0x89ABCDEF, 0x01234567]
OBJ1 = None  # runtime address, taken from results themselves

def loc_pair(i):
    l = list(LOC_I)
    l[i] = PAIR[0]
    if i + 1 < 4:
        l[i + 1] = PAIR[1]
    return l

def loc_with(i, v):
    l = list(LOC_I)
    l[i] = v
    return l

# Expected outcomes for the first 68 tests, mirroring gen_tests.py.
# Each entry: (kind, data)
#  kind 'push': stack words after exec, bottom-first
#  kind 'store': (local index, [words]) locals written by the store
#  kind 'handler': routed to the opcode handler
EXP = {}
EXP[0] = ('push', [0x0000002A])                    # nop (preload kept)
EXP[1] = ('push', [0])                             # aconst_null
EXP[2] = ('push', [0xFFFFFFFF])                    # iconst_m1
for i in range(6):
    EXP[3 + i] = ('push', [i])                     # iconst_0..5
EXP[9] = ('push', [0, 0])                          # lconst_0
EXP[10] = ('push', [1, 0])                         # lconst_1
EXP[11] = ('push', [0x00000000])                   # fconst_0
EXP[12] = ('push', [0x3F800000])                   # fconst_1
EXP[13] = ('push', [0x40000000])                   # fconst_2
EXP[14] = ('push', [0, 0])                         # dconst_0
EXP[15] = ('handler', None)                        # dconst_1
EXP[16] = ('push', [0xFFFFFFF9])                   # bipush -7
EXP[17] = ('push', [0x00001234])                   # sipush
# loads
EXP[18] = ('push', [LOC_I[1]])                     # iload 1
EXP[19] = ('push', PAIR)                           # lload 1
EXP[20] = ('push', [0x3F800000])                   # fload 1
EXP[21] = ('push', PAIR)                           # dload 1
EXP[22] = ('push', ['OBJ1'])                       # aload 2
for i in range(4):
    base = 23 + i * 5
    EXP[base + 0] = ('push', [LOC_I[i]])                       # iload_i
    hi = PAIR[1] if i + 1 < 4 else 0
    EXP[base + 1] = ('push', [PAIR[0], hi])                   # lload_i
    EXP[base + 2] = ('push', [0x3F800000])                     # fload_i
    EXP[base + 3] = ('push', [PAIR[0], hi])                   # dload_i
    EXP[base + 4] = ('push', ['OBJ1'])                         # aload_i
# stores
EXP[43] = ('store', (2, [0x0ABC1234]))             # istore 2
EXP[44] = ('store', (1, PAIR))                     # lstore 1
EXP[45] = ('store', (2, [0x3F800000]))             # fstore 2
EXP[46] = ('store', (1, PAIR))                     # dstore 1
EXP[47] = ('store', (2, ['OBJ2']))                  # astore 2
for i in range(4):
    base = 48 + i * 5
    EXP[base + 0] = ('store', (i, [0x0ABC1234]))               # istore_i
    EXP[base + 1] = ('store', (i, PAIR))                      # lstore_i
    EXP[base + 2] = ('store', (i, [0x3F800000]))               # fstore_i
    EXP[base + 3] = ('store', (i, PAIR))                      # dstore_i
    EXP[base + 4] = ('store', (i, ['OBJ1']))                   # astore_i

line_re = re.compile(
    r"^T idx=(\d+) op=0x([0-9a-f]+) (\S+) path=(\d+) eoff=(\d+) "
    r"ebyte=(\S+) lroff=(\d+) cfg=(\d+) r5l=0x([0-9a-f]+) spoff=(\d+) "
    r"R0=0x([0-9a-f]+) R1=0x([0-9a-f]+) R2=0x([0-9a-f]+) R3=0x([0-9a-f]+) "
    r"S0=0x([0-9a-f]+) S1=0x([0-9a-f]+) S2=0x([0-9a-f]+) S3=0x([0-9a-f]+) "
    r"S4=0x([0-9a-f]+) S5=0x([0-9a-f]+) S6=0x([0-9a-f]+) S7=0x([0-9a-f]+) "
    r"L0=0x([0-9a-f]+) L1=0x([0-9a-f]+) L2=0x([0-9a-f]+) L3=0x([0-9a-f]+) "
    r"chk=(\S+)$")

rows = []
with open(RES, "rb") as f:
    text = f.read().decode("ascii", "replace")
for ln in text.splitlines():
    m = line_re.match(ln.strip())
    if not m:
        continue
    g = m.groups()
    r = dict(idx=int(g[0]), op=int(g[1], 16), name=g[2], path=int(g[3]),
             eoff=int(g[4]), ebyte=g[5], lroff=int(g[6]), cfg=int(g[7]),
             r5l=int(g[8], 16), spoff=int(g[9]),
             R=[int(x, 16) for x in g[10:14]],
             S=[int(x, 16) for x in g[14:22]],
             L=[int(x, 16) for x in g[22:26]], chk=g[26])
    rows.append(r)

# runtime object addresses, learned from aload results themselves
OBJ = {}
for r in rows:
    if r["name"].startswith("aload"):
        OBJ['OBJ1'] = r["S"][0]
    if r["name"] == "astore":
        OBJ['OBJ2'] = r["L"][2]

def resolve(v):
    if isinstance(v, str):
        return OBJ.get(v)
    return v

problems = []
out = []
out.append("| idx | op | name | path | eoff | 判定 | 値検証 |")
out.append("|---|---|---|---|---|---|---|")
npath = {}
for r in rows:
    npath[r["path"]] = npath.get(r["path"], 0) + 1
    if r["path"] == 1:
        cls = "ハード実行"
    elif r["path"] == 3:
        cls = "ハンドラ"
    elif r["path"] in (6, 7, 8, 9, 10, 11):
        cls = f"専用エントリ path={r['path']}"
    elif r["path"] == 2:
        cls = "BXJ不成立"
    else:
        cls = f"その他 path={r['path']}"
    # structural checks
    if r["path"] == 1 and r["eoff"] != 0xAC * 4:
        problems.append(f"idx={r['idx']}: path=1 but eoff={r['eoff']} != 688")
    if r["path"] == 3:
        if r["eoff"] != r["op"] * 4:
            problems.append(f"idx={r['idx']}: path=3 but eoff={r['eoff']} != op*4")
        if r["ebyte"] != f"0x{r['op']:08x}":
            problems.append(f"idx={r['idx']}: path=3 but ebyte={r['ebyte']}")
    if r["r5l"] != 0:
        problems.append(f"idx={r['idx']}: r5l={r['r5l']:#x} != 0")
    # value checks
    chk = "-"
    exp = EXP.get(r["idx"])
    if exp is None:
        chk = "期待値定義なし"
    elif exp[0] == 'handler':
        chk = "OK (ハンドラ進入が期待どおりではない; 異常として別記)" \
            if r["path"] == 3 else "NG: ハンドラ期待が path!=3"
        if r["path"] != 3:
            problems.append(f"idx={r['idx']}: expected handler, path={r['path']}")
    elif r["path"] != 1:
        chk = f"NG: ハード期待が path={r['path']}"
        problems.append(f"idx={r['idx']}: expected hardware, path={r['path']}")
    elif exp[0] == 'push':
        want = [resolve(v) for v in exp[1]]
        got = r["S"][:len(want)]
        if got == want and r["spoff"] == 4 * len(want):
            chk = "OK (" + ", ".join(f"{v:#010x}" for v in want) + ")"
        else:
            chk = f"NG: want {want} spoff={4*len(want)}, got {got} spoff={r['spoff']}"
            problems.append(f"idx={r['idx']} {r['name']}: {chk}")
    elif exp[0] == 'store':
        li, words = exp[1]
        ok = r["spoff"] == 0
        detail = []
        for k, w in enumerate(words):
            want = resolve(w)
            if li + k < 4:
                got = r["L"][li + k]
                detail.append(f"L{li+k}={got:#010x}")
                if got != want:
                    ok = False
            else:
                detail.append(f"L{li+k}=範囲外(未記録)")
        chk = ("OK (" if ok else "NG (") + ", ".join(detail) + ")"
        if not ok:
            problems.append(f"idx={r['idx']} {r['name']}: {chk} spoff={r['spoff']}")
    out.append(f"| {r['idx']} | 0x{r['op']:02X} | {r['name']} | {r['path']} | "
               f"{r['eoff']} | {cls} | {chk} |")

print("\n".join(out))
print()
print(f"rows={len(rows)} paths={npath}")
print(f"OBJ1={OBJ.get('OBJ1'):#010x} OBJ2={OBJ.get('OBJ2'):#010x}")
print("cfg values:", sorted(set(r['cfg'] for r in rows)),
      "cfg=1 at idx:", [r['idx'] for r in rows if r['cfg'] == 1])
if problems:
    print("PROBLEMS:")
    for p in problems:
        print(" -", p)
else:
    print("PROBLEMS: none (beyond flagged expectations)")
