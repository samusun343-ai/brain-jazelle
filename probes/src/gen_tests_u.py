#!/usr/bin/env python3
"""gen_tests_u.py - generate tests_u1.h for probe U1 (campaign J-U).

U1 is the LOW-RISK battery for the Jazelle unknowns left open in
reports/jazelle-spec.md section 8.  All tests use the direct-image
method of probes C/D/E: the driver copies raw opcode bytes into a
committed code buffer and BXJs into it, so NO class file is
involved.  That is exactly why impdep1/impdep2 - unreachable
through any loadable class file - ARE reachable here: the byte
placed at the Java PC is whatever this table says.

Groups:
A impdep1 (0xFE) / impdep2 (0xFF): empty-stack, operand-stack and
  full-sequence variants.  Expected: own handler (path 3), like
  the undefined range CB-FD in D2a.  Any other path (1 = hardware
  ran through to ireturn, 6-11 = a dedicated entry) is a finding.
B undefined-opcode re-verification: representatives CB / D5 / E7 /
  FD plus breakpoint CA, each in three shapes (empty stack,
  two operands, full sequence with trailing nops).  D2a measured
  all of CB-FD as path 3 with ONE shape; this checks the
  classification does not depend on stack shape or on the bytes
  that follow, and that breakpoint gets no special treatment.
C dedicated-entry trigger candidates not yet tried, all with
  committed-memory or null operands only (same risk class as
  E1/D2b, which ran clean):
  - null family completion for +0x400: every array load/store
    flavour not yet measured with a null reference (laload,
    faload, daload, aaload, caload, saload, lastore, fastore,
    dastore, bastore, castore, sastore).
  - athrow#null: does the hardware pre-check null before
    delegating athrow (a handler bytecode) to +0x400?
  - negative index: iaload/iastore with index 0xFFFFFFFF
    (unsigned bounds semantics -> +0x404 expected).
  - stack underflow: iadd / pop / iaload with too few operands.
    The register-stack bookkeeping says the stack is empty; any
    memory read stays inside the committed handler-table buffer.
D r8 extension: a long hardware sequence and an iaload with r8
  pointing at a DIFFERENT committed array than the operand array.
  If the hardware read r8 as any kind of base, results would
  change versus the r8=0 / sentinel runs of probe E.

Every dedicated entry (+0x400..+0x41C) carries a recording stub
in jz_sweep_e.s (paths 5-11), so any firing is recorded with the
entry-time registers, exactly as in probe E.
"""
import os

HERE = os.path.dirname(os.path.abspath(__file__))

IA = "(unsigned int)fake_iarray"

LOC_I = ["0x11111111", "0x22222222", "0x33333333", "0x44444444"]
FULLSEQ = 1
R8CP = 2
R8SENT = 4
JE0 = 8
R8ARR = 16

tests = []


def T(op, name, code, stk=(), loc=LOC_I, flags=0, chk="0"):
    tests.append(dict(op=op, name=name, code=list(code), stk=list(stk),
                      loc=list(loc), flags=flags, chk=chk))


# --- control (also consumes the first-entry config-invalid) ---
T(0x00, "nop#ctl", [0x00], stk=["0x0000002A"])

# ================= group B: undefined re-verification ==========
# (placed before impdep: the known-safe family first)
for op, nm in [(0xCB, "undef_cb"), (0xD5, "undef_d5"),
               (0xE7, "undef_e7"), (0xFD, "undef_fd"),
               (0xCA, "breakpoint")]:
    T(op, nm + "#empty", [op])
    T(op, nm + "#stk2", [op], stk=["0x11111111", "0x22222222"])
    T(op, nm + "#seq", [op, 0x00, 0x00, 0xAC], flags=FULLSEQ)


# ============ group B2: arrival-context variants ===============
# Same opcodes, different arrival contexts (campaign J-U addendum):
# #mid    - reached mid-sequence, after hardware-executed bytecodes
#           (register stack holds 2 words at that point)
# #branch - reached as the target of a hardware goto
# #multi  - followed by 0xFF operand-looking bytes: if the hardware
#           consumed following bytes as operands and ran on, the
#           sequence reaches ireturn (path 1); a handler dispatch
#           still reports path 3 at the opcode itself.
for op, nm in [(0xCB, "undef_cb"), (0xD5, "undef_d5"),
               (0xFD, "undef_fd"), (0xCA, "breakpoint")]:
    T(op, nm + "#mid", [0x05, 0x06, op, 0xAC], flags=FULLSEQ)
    T(op, nm + "#branch", [0xA7, 0x00, 0x04, 0x03, op, 0xAC],
      flags=FULLSEQ)
    T(op, nm + "#multi", [op, 0xFF, 0xFF, 0xFF, 0xAC], flags=FULLSEQ)

# ================= group C: dedicated-entry candidates =========
# null load family (iaload/baload/arraylength null already -> +0x400)
for op, nm in [(0x2F, "laload"), (0x30, "faload"), (0x31, "daload"),
               (0x32, "aaload"), (0x34, "caload"), (0x35, "saload")]:
    T(op, nm + "#null", [op], stk=["0", "0"])
# null store family (iastore null already -> +0x400)
for op, nm in [(0x50, "lastore"), (0x51, "fastore"), (0x52, "dastore"),
               (0x54, "bastore"), (0x55, "castore"), (0x56, "sastore")]:
    T(op, nm + "#null", [op], stk=["0", "0", "0x1234"])
# athrow with null operand (handler bytecode; +0x400 pre-check?)
T(0xBF, "athrow#null", [0xBF], stk=["0"])
# negative index (unsigned bounds -> +0x404 expected)
T(0x2E, "iaload#negidx", [0x2E], stk=[IA, "0xFFFFFFFF"])
T(0x4F, "iastore#negidx", [0x4F], stk=[IA, "0xFFFFFFFF", "0x1234"])
# stack underflow (register-stack bookkeeping says empty)
T(0x60, "iadd#underflow", [0x60])
T(0x57, "pop#underflow", [0x57])
T(0x2E, "iaload#underflow", [0x2E], stk=[IA])

# ================= group D: r8 extension =======================
HWSEQ = [0x05, 0x06, 0x60, 0x3B, 0x1A, 0x04, 0x60, 0xAC]
T(0x05, "hwseq#r8cp", HWSEQ, flags=FULLSEQ | R8CP, chk="&fake_cp[0]")
T(0x2E, "iaload#r8arr", [0x2E], stk=[IA, "1"], flags=R8ARR)

# ================= group A: impdep (headline, placed last) ====
# If either byte misbehaves, every earlier result is already
# flushed to the result file and the ">>" marker names the test
# (same discipline as athrow-last in E1).
T(0xFE, "impdep1#empty", [0xFE])
T(0xFE, "impdep1#stk2", [0xFE], stk=["0x11111111", "0x22222222"])
T(0xFE, "impdep1#seq", [0xFE, 0x00, 0x00, 0xAC], flags=FULLSEQ)
T(0xFE, "impdep1#mid", [0x05, 0x06, 0xFE, 0xAC], flags=FULLSEQ)
T(0xFE, "impdep1#branch", [0xA7, 0x00, 0x04, 0x03, 0xFE, 0xAC],
  flags=FULLSEQ)
T(0xFF, "impdep2#empty", [0xFF])
T(0xFF, "impdep2#stk2", [0xFF], stk=["0x11111111", "0x22222222"])
T(0xFF, "impdep2#mid", [0x05, 0x06, 0xFF, 0xAC], flags=FULLSEQ)
T(0xFF, "impdep2#branch", [0xA7, 0x00, 0x04, 0x03, 0xFF, 0xAC],
  flags=FULLSEQ)
T(0xFF, "impdep2#seq", [0xFF, 0x00, 0x00, 0xAC], flags=FULLSEQ)


def emit(tests, path):
    def arr(vals):
        return "{" + ", ".join(str(v) for v in vals) + "}"
    out = []
    out.append("/* GENERATED by gen_tests_u.py - do not edit by hand. */")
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
    out.append("#define D_R8ARR 16")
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
    print(f"U1: {len(tests)} tests -> {path}")


emit(tests, os.path.join(HERE, "tests_u1.h"))
print("U1 order:", [t["name"] for t in tests])
