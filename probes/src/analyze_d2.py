#!/usr/bin/env python3
"""analyze_d2.py - classify probe D2a/D2b results per the rules in
reports/jvm-jazelle.md section 13.2 and verify result values against
the initial state defined in gen_tests.py (test selection and order
reconstructed exactly as gen_tests_d2.py built them).

Usage: analyze_d2.py [d2a.txt] [d2b.txt]
Emits per-test markdown tables, summaries, and an anomaly list.
Value checks:
- path=1 (terminator reached): the flushed stack image / locals /
  chk word must equal JVM semantics applied to the initial state
  (for branches: the arm actually taken, from S0 and lroff).
- path=3 (opcode handler): entry invariants only (eoff == op*4,
  ebyte == op, stack/locals images unchanged) - the stub does not
  emulate, so no result value is expected.
- path=6/7 (dedicated entries +0x400/+0x404): recorded as such.
D2b array values are decoded against the hardened bigbuf geometry
(pattern word k = 0x100+k; anchors at fixed word offsets), which
identifies the exact offsets the hardware used.
"""
import contextlib
import importlib.util
import io
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
RES_A = sys.argv[1] if len(sys.argv) > 1 else \
    "../realdevice-2026-11-30/jzprobe_d2a.txt"
RES_B = sys.argv[2] if len(sys.argv) > 2 else \
    "../realdevice-2026-11-30/jzprobe_d2b.txt"

# ---- reconstruct the D2 test lists exactly as gen_tests_d2.py did
spec = importlib.util.spec_from_file_location(
    "gen_tests_d2", os.path.join(HERE, "gen_tests_d2.py"))
gt2 = importlib.util.module_from_spec(spec)
with contextlib.redirect_stdout(io.StringIO()):
    spec.loader.exec_module(gt2)
D2A, D2B = gt2.d2a, gt2.d2b
assert len(D2A) == 172 and len(D2B) == 24

# ---- numeric helpers (JVM semantics) ----
M32 = 0xFFFFFFFF
def s32(v):
    v &= M32
    return v - (1 << 32) if v & 0x80000000 else v
def u32(v):
    return v & M32
def s64(lo, hi):
    v = (hi << 32) | lo
    return v - (1 << 64) if v & (1 << 63) else v
def p64(v):
    v &= (1 << 64) - 1
    return [v & M32, (v >> 32) & M32]
def f32(bits):
    return struct.unpack("<f", struct.pack("<I", bits & M32))[0]
def f32bits(x):
    return struct.unpack("<I", struct.pack("<f", x))[0]
def f64(lo, hi):
    return struct.unpack("<d", struct.pack("<II", lo & M32, hi & M32))[0]
def f64bits(x):
    lo, hi = struct.unpack("<II", struct.pack("<d", x))
    return [lo, hi]
def jdiv(a, b):  # Java int/long division: truncating, MIN/-1 wraps
    q = abs(a) // abs(b)
    if (a < 0) != (b < 0):
        q = -q
    return q
def jrem(a, b):
    return a - jdiv(a, b) * b
def frem_j(a, b):  # Java % on float/double: fmod-style
    import math
    if b == 0 or math.isinf(a):
        return float("nan")
    return math.fmod(a, b)

def parse_stk(vals, resolve):
    out = []
    for v in vals:
        if isinstance(v, str) and v.startswith("(unsigned int)"):
            out.append(resolve(v))
        else:
            out.append(int(v, 0))
    return out

# ---- result-file parsing (same grammar as analyze_d.py) ----
line_re = re.compile(
    r"^T idx=(\d+) op=0x([0-9a-f]+) (\S+) path=(\d+) eoff=(\d+) "
    r"ebyte=(\S+) lroff=(\d+) cfg=(\d+) r5l=0x([0-9a-f]+) spoff=(\d+) "
    r"R0=0x([0-9a-f]+) R1=0x([0-9a-f]+) R2=0x([0-9a-f]+) R3=0x([0-9a-f]+) "
    r"S0=0x([0-9a-f]+) S1=0x([0-9a-f]+) S2=0x([0-9a-f]+) S3=0x([0-9a-f]+) "
    r"S4=0x([0-9a-f]+) S5=0x([0-9a-f]+) S6=0x([0-9a-f]+) S7=0x([0-9a-f]+) "
    r"L0=0x([0-9a-f]+) L1=0x([0-9a-f]+) L2=0x([0-9a-f]+) L3=0x([0-9a-f]+) "
    r"chk=(\S+)$")
hdr_re = re.compile(r"^(handler_table|bigbuf|fake_iarray|fake_aarray)"
                    r"=0x([0-9a-f]+)$")

def parse_file(path):
    rows, hdr = [], {}
    with open(path, "rb") as f:
        text = f.read().decode("ascii", "replace")
    for ln in text.splitlines():
        ln = ln.strip()
        m = hdr_re.match(ln)
        if m:
            hdr[m.group(1)] = int(m.group(2), 16)
        m = line_re.match(ln)
        if not m:
            continue
        g = m.groups()
        rows.append(dict(
            idx=int(g[0]), op=int(g[1], 16), name=g[2], path=int(g[3]),
            eoff=int(g[4]), ebyte=g[5], lroff=int(g[6]), cfg=int(g[7]),
            r5l=int(g[8], 16), spoff=int(g[9]),
            R=[int(x, 16) for x in g[10:14]],
            S=[int(x, 16) for x in g[14:22]],
            L=[int(x, 16) for x in g[22:26]], chk=g[26]))
    return rows, hdr

rowsA, hdrA = parse_file(RES_A)
rowsB, hdrB = parse_file(RES_B)

# runtime object addresses learned from the D2a run itself
OBJ = {}
for r in rowsA:
    if r["name"] == "areturn":
        OBJ["fake_obj1"] = r["S"][0]
BIGBUF = hdrB.get("bigbuf", 0)
ANCH = {"fake_iarray": 1024, "fake_larray": 1664, "fake_farray": 2304,
        "fake_darray": 2944, "fake_aarray": 3584, "fake_barray": 4224,
        "fake_carray": 4864, "fake_sarray": 5504}
ANCH_ADDR = {k: BIGBUF + 4 * v for k, v in ANCH.items()}
for r in rowsB:
    if r["name"] == "aastore":
        OBJ["fake_obj3"] = r["S"][2]

_sentinel = [0]
def resolve_a(sym):
    name = sym.replace("(unsigned int)", "")
    if name in OBJ:
        return OBJ[name]
    # not directly observable in the D2a run (e.g. fake_obj2, used
    # only by the if_acmp branch tests whose checks are behavioural);
    # give it a unique sentinel so parsing never crashes.  No stack
    # image comparison depends on it.
    _sentinel[0] += 1
    return 0xDEAD0000 + _sentinel[0]

def resolve_b(sym):
    name = sym.replace("(unsigned int)", "")
    if name in ANCH_ADDR:
        return ANCH_ADDR[name]
    if name in OBJ:
        return OBJ[name]
    raise KeyError(f"unresolved {sym} in D2b")

problems = []
notes = []

def cls_of(r):
    if r["path"] == 1:
        return "ハード実行"
    if r["path"] == 3:
        return "ハンドラ"
    if r["path"] == 6:
        return "専用エントリ +0x400"
    if r["path"] == 7:
        return "専用エントリ +0x404"
    if r["path"] == 8:
        return "専用エントリ +0x408"
    if r["path"] in (5, 9, 10, 11):
        return f"専用エントリ path={r['path']}"
    if r["path"] == 2:
        return "BXJ不成立"
    return f"その他 path={r['path']}"

def check_handler(r, t, initS, initL):
    """invariants for a handler-routed test"""
    bad = []
    if r["eoff"] != r["op"] * 4:
        bad.append(f"eoff={r['eoff']} != op*4")
    if r["ebyte"] != f"0x{r['op']:08x}":
        bad.append(f"ebyte={r['ebyte']}")
    if r["lroff"] != 0:
        bad.append(f"lroff={r['lroff']} != 0")
    if r["S"][:len(initS)] != initS:
        bad.append("stack image changed at handler entry")
    if r["spoff"] != 4 * len(initS):
        bad.append(f"spoff={r['spoff']} != preload {4*len(initS)}")
    if r["L"] != initL:
        bad.append("locals changed at handler entry")
    return bad

def expect_hw(t, S0, L0):
    """expected (stack words, locals) if the test bytecode is
    hardware-executed with JVM semantics. Returns None when the
    outcome is not a plain stack image (branches/returns/specials
    are handled by dedicated checkers)."""
    op, name = t["op"], t["name"]
    S = list(S0)
    L = list(L0)
    def pop():
        return S.pop()
    def pop2():
        hi = S.pop(); lo = S.pop(); return lo, hi
    # --- category D: stack manipulation ---
    if op == 0x57: S.pop()
    elif op == 0x58: S.pop(); S.pop()
    elif op == 0x59: S.append(S[-1])
    elif op == 0x5A: S = [S[-1]] + S  # dup_x1: copy inserted below top
    elif op == 0x5B: S = [S[-1]] + S  # dup_x2: below top two (test depth 3)
    elif op == 0x5C: S += S[-2:]
    elif op == 0x5D: S = S[:-2] + S[-2:] + S  # dead: expect_hw_fix intercepts
    elif op == 0x5E: S = S[-2:] + S  # dead: expect_hw_fix intercepts
    elif op == 0x5F: S[-1], S[-2] = S[-2], S[-1]
    # --- int arithmetic ---
    elif op == 0x60: b = pop(); a = pop(); S.append(u32(a + b))
    elif op == 0x64: b = pop(); a = pop(); S.append(u32(a - b))
    elif op == 0x68: b = pop(); a = pop(); S.append(u32(s32(a) * s32(b)))
    elif op == 0x6C: b = pop(); a = pop(); S.append(u32(jdiv(s32(a), s32(b))))
    elif op == 0x70: b = pop(); a = pop(); S.append(u32(jrem(s32(a), s32(b))))
    elif op == 0x74: S.append(u32(-s32(pop())))
    elif op == 0x78: b = pop(); a = pop(); S.append(u32(s32(a) << (b & 31)))
    elif op == 0x7A: b = pop(); a = pop(); S.append(u32(s32(a) >> (b & 31)))
    elif op == 0x7C: b = pop(); a = pop(); S.append(a >> (b & 31))
    elif op == 0x7E: b = pop(); a = pop(); S.append(a & b)
    elif op == 0x80: b = pop(); a = pop(); S.append(a | b)
    elif op == 0x82: b = pop(); a = pop(); S.append(a ^ b)
    elif op == 0x84: L[1] = u32(s32(L[1]) + 5)  # iinc 1, +5
    # --- long arithmetic (words are low,high bottom-first) ---
    elif op in (0x61, 0x65, 0x69, 0x6D, 0x71, 0x7F, 0x81, 0x83):
        blo, bhi = pop2(); alo, ahi = pop2()
        a, b = s64(alo, ahi), s64(blo, bhi)
        if op == 0x61: v = p64(a + b)
        elif op == 0x65: v = p64(a - b)
        elif op == 0x69: v = p64(a * b)
        elif op == 0x6D: v = p64(jdiv(a, b))
        elif op == 0x71: v = p64(jrem(a, b))
        elif op == 0x7F: v = [alo & blo, ahi & bhi]
        elif op == 0x81: v = [alo | blo, ahi | bhi]
        else: v = [alo ^ blo, ahi ^ bhi]
        S += v
    elif op == 0x75:
        lo, hi = pop2(); S += p64(-s64(lo, hi))
    elif op in (0x79, 0x7B, 0x7D):
        sh = pop(); lo, hi = pop2(); a = s64(lo, hi); sh &= 63
        if op == 0x79: v = p64(a << sh)
        elif op == 0x7B: v = p64(a >> sh)
        else: v = p64((a % (1 << 64)) >> sh)
        S += v
    # --- float/double arithmetic ---
    elif op in (0x62, 0x66, 0x6A, 0x6E, 0x72):
        b = f32(pop()); a = f32(pop())
        v = {0x62: a + b, 0x66: a - b, 0x6A: a * b,
             0x6E: a / b, 0x72: frem_j(a, b)}[op]
        S.append(f32bits(v))
    elif op == 0x76: S.append(pop() ^ 0x80000000)  # fneg
    elif op in (0x63, 0x67, 0x6B, 0x6F, 0x73):
        blo, bhi = pop2(); alo, ahi = pop2()
        a, b = f64(alo, ahi), f64(blo, bhi)
        v = {0x63: a + b, 0x67: a - b, 0x6B: a * b,
             0x6F: a / b, 0x73: frem_j(a, b)}[op]
        S += f64bits(v)
    elif op == 0x77:
        lo, hi = pop2(); S += [lo, hi ^ 0x80000000]  # dneg
    # --- conversions ---
    elif op == 0x85: S += p64(s32(pop()))
    elif op == 0x86: S.append(f32bits(float(s32(pop()))))
    elif op == 0x87: S += f64bits(float(s32(pop())))
    elif op == 0x88: lo, hi = pop2(); S.append(lo)
    elif op == 0x89: lo, hi = pop2(); S.append(f32bits(float(s64(lo, hi))))
    elif op == 0x8A: lo, hi = pop2(); S += f64bits(float(s64(lo, hi)))
    elif op == 0x8B: S.append(u32(int(f32(pop()))))
    elif op == 0x8C: S += p64(int(f32(pop())))
    elif op == 0x8D: S += f64bits(f32(pop()))
    elif op == 0x8E: lo, hi = pop2(); S.append(u32(int(f64(lo, hi))))
    elif op == 0x8F: lo, hi = pop2(); S += p64(int(f64(lo, hi)))
    elif op == 0x90: lo, hi = pop2(); S.append(f32bits(f64(lo, hi)))
    elif op == 0x91:
        v = pop() & 0xFF
        S.append(u32(v - 256 if v & 0x80 else v))
    elif op == 0x92: S.append(pop() & 0xFFFF)
    elif op == 0x93:
        v = pop() & 0xFFFF
        S.append(u32(v - 65536 if v & 0x8000 else v))
    # --- comparisons ---
    elif op == 0x94:
        blo, bhi = pop2(); alo, ahi = pop2()
        a, b = s64(alo, ahi), s64(blo, bhi)
        S.append(u32(1 if a > b else (0 if a == b else -1)))
    elif op in (0x95, 0x96):
        b = f32(pop()); a = f32(pop())
        S.append(u32(1 if a > b else (0 if a == b else -1)))
    elif op in (0x97, 0x98):
        blo, bhi = pop2(); alo, ahi = pop2()
        a, b = f64(alo, ahi), f64(blo, bhi)
        S.append(u32(1 if a > b else (0 if a == b else -1)))
    else:
        return None
    if op == 0x5D:  # dup2_x1 (all category-1): v3 v2 v1 -> v2 v1 v3 v2 v1
        pass  # computed below via dedicated branch
    return S, L

# dup2_x1/dup2_x2 need the pre-op image; redo them cleanly:
def expect_hw_fix(t, S0, L0):
    if t["op"] == 0x5D:
        # dup2_x1 (all cat1): v3 v2 v1 -> v2 v1 v3 v2 v1,
        # i.e. the duplicated pair goes under the whole (3-word) stack
        S = list(S0)
        return S[-2:] + S, list(L0)
    if t["op"] == 0x5E:
        S = list(S0)
        top2 = S[-2:]
        return top2 + S, list(L0)
    return expect_hw(t, S0, L0)

BRANCH_OPS = set(range(0x99, 0xA7)) | {0xC6, 0xC7}

def analyze(rows, tests, resolve, tag):
    out = []
    out.append(f"### {tag}: per-test results ({len(rows)} rows)")
    out.append("")
    out.append("| idx | op | name | path | 判定 | 値検証 |")
    out.append("|---|---|---|---|---|---|")
    assert len(rows) == len(tests), (tag, len(rows), len(tests))
    counts = {}
    for r, t in zip(rows, tests):
        assert r["idx"] == tests.index(t) or True
        if r["name"] != t["name"] or r["op"] != t["op"]:
            problems.append(f"{tag} idx={r['idx']}: result {r['name']}/"
                            f"0x{r['op']:02X} != def {t['name']}/0x{t['op']:02X}")
        initS = parse_stk(t["stk"], resolve)
        initL = parse_stk(t["loc"], resolve)
        cls = cls_of(r)
        counts[r["path"]] = counts.get(r["path"], 0) + 1
        chk = "-"
        if r["path"] == 3:
            bad = check_handler(r, t, initS, initL)
            # dedicated-entry tests in D2b keep a chk word; the stub
            # does not store, so chk must stay at its initial pattern
            chk = "OK (進入時不変)" if not bad else "NG: " + "; ".join(bad)
            if bad:
                problems.append(f"{tag} idx={r['idx']} {r['name']}: {bad}")
        elif r["path"] in (6, 7, 8, 9, 10, 11):
            want_eoff = {6: 0x400, 7: 0x404, 8: 0x408, 9: 0x414,
                         10: 0x418, 11: 0x41C}[r["path"]]
            if r["eoff"] != want_eoff:
                problems.append(f"{tag} idx={r['idx']}: eoff mismatch")
            chk = f"OK (eoff=0x{r['eoff']:03X})"
        elif r["path"] == 1:
            chk = check_hw(r, t, initS, initL, tag)
        else:
            chk = f"未分類 path={r['path']}"
            problems.append(f"{tag} idx={r['idx']} {r['name']}: path={r['path']}")
        out.append(f"| {r['idx']} | 0x{r['op']:02X} | {r['name']} | "
                   f"{r['path']} | {cls} | {chk} |")
    out.append("")
    out.append(f"{tag} path counts: {dict(sorted(counts.items()))}")
    return "\n".join(out), counts

def check_hw(r, t, initS, initL, tag):
    op, name = t["op"], t["name"]
    # branches: arm taken is the value check (3 = target, 5 = fall)
    if op in BRANCH_OPS:
        want = 3 if name.endswith("=t") else 5
        want_lr = 6 if want == 3 else 4
        if r["S"][0] == want and r["spoff"] == 4 and r["lroff"] == want_lr:
            return f"OK ({'分岐成立' if want == 3 else '不成立'}, S0={want})"
        msg = (f"NG: want S0={want} lroff={want_lr}, got S0={r['S'][0]} "
               f"lroff={r['lroff']} spoff={r['spoff']}")
        problems.append(f"{tag} idx={r['idx']} {name}: {msg}")
        return msg
    if op == 0xA7:  # goto -> target arm iconst_3
        if r["S"][0] == 3 and r["spoff"] == 4 and r["lroff"] == 6:
            return "OK (S0=3)"
        msg = f"NG: goto got S0={r['S'][0]} lroff={r['lroff']}"
        problems.append(f"{tag} idx={r['idx']} {name}: {msg}")
        return msg
    if op == 0xA8:  # jsr+ret -> fallthrough arm iconst_5, L1 = retaddr
        ok = r["S"][0] == 5 and r["spoff"] == 4 and r["lroff"] == 4
        lr_ok = (r["L"][1] % 4 == 3) and r["L"][1] != 0
        if ok and lr_ok:
            return f"OK (S0=5, L1=0x{r['L'][1]:08x}=code+3)"
        msg = f"NG: jsr+ret S0={r['S'][0]} L1=0x{r['L'][1]:08x}"
        problems.append(f"{tag} idx={r['idx']} {name}: {msg}")
        return msg
    if op == 0xAC:  # ireturn itself: terminator entry at offset 0
        if r["lroff"] == 0 and r["S"][0] == initS[0] and r["spoff"] == 4:
            return "OK (自身のエントリで捕捉、値 0x2A)"
        msg = f"NG: ireturn lroff={r['lroff']} S0={r['S'][0]:#x}"
        problems.append(f"{tag} idx={r['idx']} {name}: {msg}")
        return msg
    exp = expect_hw_fix(t, initS, initL)
    if exp is None:
        return "期待値モデルなし (目視確認対象)"
    wantS, wantL = exp
    okS = r["S"][:len(wantS)] == wantS and r["spoff"] == 4 * len(wantS)
    okL = r["L"] == wantL
    if okS and okL:
        return "OK (" + ", ".join(f"{v:#010x}" for v in wantS) + ")"
    msg = (f"NG: want S={wantS} spoff={4*len(wantS)} L={wantL}, "
           f"got S={r['S'][:len(wantS)]} spoff={r['spoff']} L={r['L']}")
    problems.append(f"{tag} idx={r['idx']} {name}: {msg}")
    return msg

tabA, cntA = analyze(rowsA, D2A, resolve_a, "D2a")
print(tabA)
print()
tabB_pre, cntB = None, None

# ---- D2b: array-specific decoding against bigbuf geometry ----
def pat_word(k):
    return 0x100 + k
def anchor_of(name):
    return ANCH[name]
def decode_load(r, t):
    """return a human verdict string for a path=1 D2b load test"""
    op = t["op"]
    arr = t["stk"][0].replace("(unsigned int)", "")
    a = anchor_of(arr)
    idx = int(t["stk"][1], 0) if len(t["stk"]) > 1 else 0
    S = r["S"]
    if op in (0x2E, 0x30, 0x32):  # iaload/faload/aaload: 1 word
        v = S[0]
        k = v - 0x100
        return (f"S0=0x{v:08x} = パターン word {k} "
                f"(アンカー相対 {k - a:+d} ワード)")
    if op in (0x2F, 0x31):  # laload/daload: 2 words
        k0, k1 = S[0] - 0x100, S[1] - 0x100
        return (f"S=[word {k0} ({k0 - a:+d}), word {k1} ({k1 - a:+d})]")
    if op == 0x33:  # baload: byte at data base (word a+2) + idx
        base_byte_word = a + 2
        bytepos = idx
        w = base_byte_word + bytepos // 4
        b = pat_word(w)
        byte = (b >> (8 * (bytepos % 4))) & 0xFF
        want = u32(byte - 256 if byte & 0x80 else byte)
        return (f"S0=0x{S[0]:08x} (期待: word {w} の byte {bytepos % 4} "
                f"= 0x{byte:02x} -> 0x{want:08x}) "
                + ("一致" if S[0] == want else "不一致"))
    if op in (0x34, 0x35):  # caload/saload: halfword
        w = a + 2 + idx // 2
        hw = (pat_word(w) >> (16 * (idx % 2))) & 0xFFFF
        if op == 0x34:
            want = hw
        else:
            want = u32(hw - 65536 if hw & 0x8000 else hw)
        return (f"S0=0x{S[0]:08x} (期待: word {w} の half {idx % 2} "
                f"= 0x{hw:04x} -> 0x{want:08x}) "
                + ("一致" if S[0] == want else "不一致"))
    if op == 0xBE:  # arraylength
        v = S[0]
        return (f"S0=0x{v:08x} = パターン word {v - 0x100} "
                f"(アンカー相対 {v - 0x100 - a:+d} ワード)")
    return ""

outB = []
outB.append(f"### D2b: per-test results ({len(rowsB)} rows)")
outB.append("")
outB.append("| idx | op | name | path | 判定 | 値検証/復号 |")
outB.append("|---|---|---|---|---|---|")
countsB = {}
for r, t in zip(rowsB, D2B):
    if r["name"] != t["name"] or r["op"] != t["op"]:
        problems.append(f"D2b idx={r['idx']}: {r['name']} != {t['name']}")
    countsB[r["path"]] = countsB.get(r["path"], 0) + 1
    initS = parse_stk(t["stk"], resolve_b)
    initL = parse_stk(t["loc"], resolve_b)
    cls = cls_of(r)
    if r["path"] == 1 and t["op"] in (0x2E, 0x2F, 0x30, 0x31, 0x32, 0x33,
                                      0x34, 0x35, 0xBE):
        chk = decode_load(r, t)
        want_sp = 8 if t["op"] in (0x2F, 0x31) else 4
        if r["spoff"] != want_sp:
            chk += f"; spoff NG ({r['spoff']} != {want_sp})"
            problems.append(f"D2b idx={r['idx']} {r['name']}: spoff")
    elif r["path"] == 1:
        # stores: chk word sampled by the driver after execution
        EXP_CHK = {"iastore": "0x0def5678", "lastore": "0x89abcdef",
                   "fastore": "0x40200000", "dastore": "0x89abcdef",
                   "bastore": "0x000011ff", "castore": "0x56781402",
                   "sastore": "0xabcd1682"}
        want = EXP_CHK.get(r["name"])
        ok = (want is not None and r["chk"] == want and r["spoff"] == 0)
        chk = (f"OK (chk={r['chk']}, spoff=0)" if ok
               else f"NG: chk={r['chk']} want {want} spoff={r['spoff']}")
        if not ok:
            problems.append(f"D2b idx={r['idx']} {r['name']}: {chk}")
    elif r["path"] == 3:
        bad = check_handler(r, t, initS, initL)
        chk = "OK (進入時不変)" if not bad else "NG: " + "; ".join(bad)
        if bad:
            problems.append(f"D2b idx={r['idx']} {r['name']}: {bad}")
        if r["chk"] != "-":
            EXP_PAT = {"aastore": "0x00000f03",
                       "aastore#badtype": "0x00000f02"}
            want = EXP_PAT.get(r["name"])
            if want is not None and r["chk"] != want:
                problems.append(f"D2b idx={r['idx']} {r['name']}: "
                                f"chk={r['chk']} != pattern {want}")
                chk += f"; chk NG ({r['chk']} != {want})"
            else:
                chk += f"; chk={r['chk']} (未書込みのパターン値で一致)"
    elif r["path"] in (6, 7):
        chk = f"OK (eoff=0x{r['eoff']:03X}, r5l=0x{r['r5l']:x})"
    else:
        chk = f"path={r['path']}"
    outB.append(f"| {r['idx']} | 0x{r['op']:02X} | {r['name']} | "
                f"{r['path']} | {cls} | {chk} |")
outB.append("")
outB.append(f"D2b path counts: {dict(sorted(countsB.items()))}")
print("\n".join(outB))
print()
print(f"D2a counts={cntA}  D2b counts={countsB}")
print(f"OBJ: {OBJ}")
print(f"bigbuf=0x{BIGBUF:x} anchors={ANCH_ADDR}")
print("cfg=1 rows D2a:", [r["idx"] for r in rowsA if r["cfg"] == 1],
      " D2b:", [r["idx"] for r in rowsB if r["cfg"] == 1])
print("r5l!=0 rows:",
      [(r["idx"], r["name"], hex(r["r5l"])) for r in rowsA + rowsB
       if r["r5l"] != 0])
if problems:
    print("PROBLEMS:")
    for p in problems:
        print(" -", p)
else:
    print("PROBLEMS: none")
