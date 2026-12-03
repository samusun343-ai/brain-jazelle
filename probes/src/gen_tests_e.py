#!/usr/bin/env python3
"""gen_tests_e.py - generate tests_e1.h / tests_e2.h for probe E.

Probe E goes after the questions probe D/D2 left open (report
section 15):

E1 (low-risk battery, JMCR=0x20000001 like D2):
- lrem#zero: the one division-by-zero case D did not measure
  (idiv/irem/ldiv #zero all went to their own handlers, path=3).
- division overflow (Integer.MIN_VALUE / -1, long form too):
  Java wraps silently, division is handler-routed on this core,
  so path=3 is expected; included as a cheap trigger candidate
  for the unidentified dedicated entries.
- bxj#je0: BXJ executed with JE=0 for this single test (driver
  writes JMCR=0 around it).  Directly probes the +0x40C slot
  ("Jazelle disabled" in jzvm's table): path=5 would mean the
  hardware vectors there; path=2 (plain BX fallback) is the
  architecture-documented behaviour.
- r8 battery: sentinel (0xA5A5A5A5) and fake-constant-pool
  variants of hardware-executed (iconst/iadd/iaload), handler-
  routed (idiv/ldc) and dedicated-entry (iaload#null) bytecodes,
  plus a longer hardware sequence.  Probe E's engine records
  r8/r9/r11/r12 at handler entry, so "entry R8 == value loaded"
  shows whether the hardware wrote r8, and identical results
  across variants show execution does not depend on r8.  ldc
  stays handler-routed, so the constant-pool-base theory cannot
  be settled directly (documented limitation).
- dedicated-entry trigger candidates around arrays:
  iastore#null (null check for a hardware store), aastore#null
  (does the hardware pre-check null before delegating aastore?),
  aastore#nullval (storing null is always legal), aastore#intarr
  (reference store into an int-array anchor), iaload#nonarray
  (load through a plain-object layout), iaload#neglen and
  arraylength#neglen (length word 0xFFFFFFFF: signed vs unsigned
  bounds semantics).  All references point into the hardened
  bigbuf or at small committed fake objects; no wild pointers.
- athrow LAST: the only test with a plausible wild-dispatch
  risk if the hardware tried to interpret the fake exception
  object (a bigbuf anchor whose word0 is its own address).
  Everything before it is already flushed to the result file,
  so even a hang here loses nothing (same precedent as
  aastore#badtype last in D2b).

E2 (FP battery, JMCR=0x60000001: JE=1, AP=1, FP=1 - JMCR bit30,
report section 9.1): every FP operation that was handler-routed
at FP=0 in probe D (arithmetic, FP conversions, FP comparisons),
plus controls (nop, iadd, fneg which was hardware even at FP=0).
This core has no VFP, so FP=1 may change nothing, may enable
hardware execution, or may misbehave - which is why E2 is a
separate package run only after E1's results are collected.
"""
import os

HERE = os.path.dirname(os.path.abspath(__file__))

IA = "(unsigned int)fake_iarray"
AA = "(unsigned int)fake_aarray"
O1 = "(unsigned int)fake_obj1"
NEG = "(unsigned int)negarr"

LOC_I = ["0x11111111", "0x22222222", "0x33333333", "0x44444444"]
FULLSEQ = 1
R8CP = 2
R8SENT = 4
JE0 = 8


def make():
    return []


def T(tests, op, name, code, stk=(), loc=LOC_I, flags=0, chk="0"):
    tests.append(dict(op=op, name=name, code=list(code), stk=list(stk),
                      loc=list(loc), flags=flags, chk=chk))


# ================= E1 =================
e1 = make()

# --- division family completion + overflow battery ---
T(e1, 0x71, "lrem#zero", [0x71], stk=["1", "0", "0", "0"])
T(e1, 0x6C, "idiv#ovf", [0x6C], stk=["0x80000000", "0xFFFFFFFF"])
T(e1, 0x70, "irem#ovf", [0x70], stk=["0x80000000", "0xFFFFFFFF"])
T(e1, 0x6D, "ldiv#ovf", [0x6D],
  stk=["0", "0x80000000", "0xFFFFFFFF", "0xFFFFFFFF"])
T(e1, 0x71, "lrem#ovf", [0x71],
  stk=["0", "0x80000000", "0xFFFFFFFF", "0xFFFFFFFF"])

# --- +0x40C direct probe: BXJ with JE=0 (driver-managed) ---
T(e1, 0x00, "bxj#je0", [0x00], stk=["0x0000002A"], flags=JE0)

# --- r8 battery ---
T(e1, 0x05, "iconst_2#r8sent", [0x05], flags=R8SENT)
T(e1, 0x60, "iadd#r8sent", [0x60], stk=["0x11111111", "0x22222222"],
  flags=R8SENT)
T(e1, 0x60, "iadd#r8cp", [0x60], stk=["0x11111111", "0x22222222"],
  flags=R8CP, chk="&fake_cp[0]")
T(e1, 0x2E, "iaload#r8sent", [0x2E], stk=[IA, "1"], flags=R8SENT)
T(e1, 0x2E, "iaload#r8cp", [0x2E], stk=[IA, "1"], flags=R8CP)
T(e1, 0x6C, "idiv#r8sent", [0x6C], stk=["7", "2"], flags=R8SENT)
T(e1, 0x12, "ldc#r8sent", [0x12, 0x01], flags=R8SENT)
T(e1, 0x12, "ldc#r8cp2", [0x12, 0x01], flags=R8CP, chk="&fake_cp[1]")
HWSEQ = [0x05, 0x06, 0x60, 0x3B, 0x1A, 0x04, 0x60, 0xAC]
T(e1, 0x05, "hwseq#r8sent", HWSEQ, flags=FULLSEQ | R8SENT)
T(e1, 0x2E, "iaload#null#r8", [0x2E], stk=["0", "0"], flags=R8SENT)

# --- dedicated-entry trigger candidates (arrays) ---
T(e1, 0x4F, "iastore#null", [0x4F], stk=["0", "0", "0x1234"])
T(e1, 0x53, "aastore#null", [0x53], stk=["0", "0", O1])
T(e1, 0x53, "aastore#nullval", [0x53], stk=[AA, "0", "0"],
  chk="&fake_aarray[2]")
T(e1, 0x53, "aastore#intarr", [0x53], stk=[IA, "0", O1],
  chk="&fake_iarray[2]")
T(e1, 0x2E, "iaload#nonarray", [0x2E], stk=[O1, "1"])
T(e1, 0x2E, "iaload#neglen", [0x2E], stk=[NEG, "0"])
T(e1, 0xBE, "arraylength#neglen", [0xBE], stk=[NEG])

# --- athrow: LAST on purpose (see docstring) ---
T(e1, 0xBF, "athrow", [0xBF], stk=[AA])

# ================= E2 (FP=1) =================
e2 = make()
F1, F2 = "0x3F800000", "0x40000000"
D1 = ["0x00000000", "0x3FF00000"]
D2 = ["0x00000000", "0x40000000"]
PAIR = ["0x89ABCDEF", "0x01234567"]

# controls first: BXJ itself and the integer path under FP=1,
# then fneg (hardware even at FP=0), then everything that was
# handler-routed at FP=0.
T(e2, 0x00, "nop#fp1", [0x00], stk=["0x0000002A"])
T(e2, 0x60, "iadd#fp1", [0x60], stk=["0x11111111", "0x22222222"])
T(e2, 0x76, "fneg", [0x76], stk=[F1])
T(e2, 0x77, "dneg", [0x77], stk=D1)
T(e2, 0x62, "fadd", [0x62], stk=[F1, F2])
T(e2, 0x66, "fsub", [0x66], stk=[F1, F2])
T(e2, 0x6A, "fmul", [0x6A], stk=[F1, F2])
T(e2, 0x6E, "fdiv", [0x6E], stk=[F1, F2])
T(e2, 0x72, "frem", [0x72], stk=[F1, F2])
T(e2, 0x63, "dadd", [0x63], stk=D1 + D2)
T(e2, 0x67, "dsub", [0x67], stk=D1 + D2)
T(e2, 0x6B, "dmul", [0x6B], stk=D1 + D2)
T(e2, 0x6F, "ddiv", [0x6F], stk=D1 + D2)
T(e2, 0x73, "drem", [0x73], stk=D1 + D2)
T(e2, 0x86, "i2f", [0x86], stk=["42"])
T(e2, 0x87, "i2d", [0x87], stk=["42"])
T(e2, 0x89, "l2f", [0x89], stk=PAIR)
T(e2, 0x8A, "l2d", [0x8A], stk=PAIR)
T(e2, 0x8B, "f2i", [0x8B], stk=["0x40200000"])
T(e2, 0x8C, "f2l", [0x8C], stk=["0x40200000"])
T(e2, 0x8D, "f2d", [0x8D], stk=["0x40200000"])
T(e2, 0x8E, "d2i", [0x8E], stk=["0x00000000", "0x40040000"])
T(e2, 0x8F, "d2l", [0x8F], stk=["0x00000000", "0x40040000"])
T(e2, 0x90, "d2f", [0x90], stk=["0x00000000", "0x40040000"])
T(e2, 0x95, "fcmpl", [0x95], stk=[F1, F2])
T(e2, 0x96, "fcmpg", [0x96], stk=[F1, F2])
T(e2, 0x97, "dcmpl", [0x97], stk=D1 + D2)
T(e2, 0x98, "dcmpg", [0x98], stk=D1 + D2)


def emit(tests, path, tag):
    def arr(vals):
        return "{" + ", ".join(str(v) for v in vals) + "}"
    out = []
    out.append("/* GENERATED by gen_tests_e.py - do not edit by hand. */")
    out.append("typedef struct {")
    out.append("    unsigned char op; unsigned char flags;")
    out.append("    unsigned char clen; unsigned char nstk;")
    out.append("    unsigned char code[32];")
    out.append("    unsigned int stk[6];")
    out.append("    unsigned int loc[4];")
    out.append("    const char *name;")
    out.append("    const unsigned int *chk;")
    out.append("} dtest;")
    out.append("#define D_FULLSEQ 1")
    out.append("#define D_R8CP 2")
    out.append("#define D_R8SENT 4")
    out.append("#define D_JE0 8")
    out.append("static const dtest TESTS[] = {")
    for t in tests:
        code = t["code"] + [0] * (32 - len(t["code"]))
        stk = t["stk"] + ["0"] * (6 - len(t["stk"]))
        loc = t["loc"] + ["0"] * (4 - len(t["loc"]))
        chk = f"(const unsigned int *){t['chk']}" if t["chk"] != "0" else "0"
        out.append("    {0x%02X, %d, %d, %d, %s, %s, %s, \"%s\", %s}," % (
            t["op"], t["flags"], len(t["code"]), len(t["stk"]),
            arr(code), arr(stk), arr(loc), t["name"], chk))
    out.append("};")
    out.append("#define NUM_TESTS %d" % len(tests))
    with open(path, "w") as f:
        f.write("\n".join(out) + "\n")
    print(f"{tag}: {len(tests)} tests -> {path}")


emit(e1, os.path.join(HERE, "tests_e1.h"), "E1")
emit(e2, os.path.join(HERE, "tests_e2.h"), "E2")
print("E1 order:", [t["name"] for t in e1])
print("E2 order:", [t["name"] for t in e2])
