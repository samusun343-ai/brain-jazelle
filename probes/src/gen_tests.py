#!/usr/bin/env python3
"""gen_tests.py - generate tests_d.h (probe D sweep test table).

Design (see reports/jvm-jazelle.md, probe D section):
- Each test runs ONE bytecode (plus, for branches/switches/jsr, a
  small self-contained sequence) via BXJ, with a category-appropriate
  initial state: operand stack words preloaded in the memory stack
  area, locals preloaded, r4 = local0, r8 = 0 (except the ldc
  exploration tests).
- Unless FULLSEQ, the harness appends an ireturn (0xAC) terminator.
  Outcomes (recorded raw by the probe, classified offline):
    path=1 (ireturn entry) at the terminator -> test bytecode was
      hardware-executed (or at least did not need its handler);
      the flushed stack shows the result.
    path=3 (opcode handler) with the byte at lr == test opcode ->
      handler-routed.
    path=6/7/8/9/10/11 -> a special table entry fired.
- Excluded from execution (documented in the report): ldc family
  except two closing exploration tests, getstatic/putstatic/
  getfield/putfield, invoke*, new/anewarray/multianewarray,
  checkcast/instanceof (all need a resolved constant pool / class
  machinery a bare probe cannot honestly provide), athrow and
  monitorenter/monitorexit (exception/monitor machinery on fake
  objects is unsafe and uninformative), ret standalone (only
  reachable via jsr; covered by the jsr+ret pair tests),
  impdep1/impdep2 0xFE/0xFF (jzvm notes 0xFF may SIGTRAP;
  implementation-defined traps are out of scope).
Fake-object layout follows JPR=0x1200 (ARO=2: elements at word 2;
sADO=+1: length word at word 1), the Avian array layout.
"""
import sys

IA = "(unsigned int)fake_iarray"
LA = "(unsigned int)fake_larray"
FA = "(unsigned int)fake_farray"
DA = "(unsigned int)fake_darray"
AA = "(unsigned int)fake_aarray"
BA = "(unsigned int)fake_barray"
CA = "(unsigned int)fake_carray"
SA = "(unsigned int)fake_sarray"
O1 = "(unsigned int)fake_obj1"
O2 = "(unsigned int)fake_obj2"
O3 = "(unsigned int)fake_obj3"

LOC_I = ["0x11111111", "0x22222222", "0x33333333", "0x44444444"]
FULLSEQ = 1
R8CP = 2

tests = []  # dicts: op, name, code[list], stk[list], loc[list], flags, chk

def T(op, name, code, stk=(), loc=LOC_I, flags=0, chk="0"):
    tests.append(dict(op=op, name=name, code=list(code), stk=list(stk),
                      loc=list(loc), flags=flags, chk=chk))

# ---------- A: constants ----------
T(0x00, "nop", [0x00], stk=["0x0000002A"])
T(0x01, "aconst_null", [0x01])
T(0x02, "iconst_m1", [0x02])
T(0x03, "iconst_0", [0x03])
T(0x04, "iconst_1", [0x04])
T(0x05, "iconst_2", [0x05])
T(0x06, "iconst_3", [0x06])
T(0x07, "iconst_4", [0x07])
T(0x08, "iconst_5", [0x08])
T(0x09, "lconst_0", [0x09])
T(0x0A, "lconst_1", [0x0A])
T(0x0B, "fconst_0", [0x0B])
T(0x0C, "fconst_1", [0x0C])
T(0x0D, "fconst_2", [0x0D])
T(0x0E, "dconst_0", [0x0E])
T(0x0F, "dconst_1", [0x0F])
T(0x10, "bipush", [0x10, 0xF9])
T(0x11, "sipush", [0x11, 0x12, 0x34])

# ---------- B: loads ----------
PAIR = ["0x89ABCDEF", "0x01234567"]
def loc_with(idx, val, base=LOC_I):
    l = list(base); l[idx] = val; return l
def loc_pair(idx, base=LOC_I):
    l = list(base); l[idx] = PAIR[0]
    if idx + 1 < 4: l[idx + 1] = PAIR[1]
    return l

T(0x15, "iload", [0x15, 0x01])
T(0x16, "lload", [0x16, 0x01], loc=loc_pair(1))
T(0x17, "fload", [0x17, 0x01], loc=loc_with(1, "0x3F800000"))
T(0x18, "dload", [0x18, 0x01], loc=loc_pair(1))
T(0x19, "aload", [0x19, 0x02], loc=loc_with(2, O1))
for i in range(4):
    T(0x1A + i, f"iload_{i}", [0x1A + i])
    T(0x1E + i, f"lload_{i}", [0x1E + i], loc=loc_pair(i))
    T(0x22 + i, f"fload_{i}", [0x22 + i], loc=loc_with(i, "0x3F800000"))
    T(0x26 + i, f"dload_{i}", [0x26 + i], loc=loc_pair(i))
    T(0x2A + i, f"aload_{i}", [0x2A + i], loc=loc_with(i, O1))

# ---------- B: stores ----------
V = "0x0ABC1234"
T(0x36, "istore", [0x36, 0x02], stk=[V])
T(0x37, "lstore", [0x37, 0x01], stk=PAIR)
T(0x38, "fstore", [0x38, 0x02], stk=["0x3F800000"])
T(0x39, "dstore", [0x39, 0x01], stk=PAIR)
T(0x3A, "astore", [0x3A, 0x02], stk=[O2])
for i in range(4):
    T(0x3B + i, f"istore_{i}", [0x3B + i], stk=[V])
    T(0x3F + i, f"lstore_{i}", [0x3F + i], stk=PAIR)
    T(0x43 + i, f"fstore_{i}", [0x43 + i], stk=["0x3F800000"])
    T(0x47 + i, f"dstore_{i}", [0x47 + i], stk=PAIR)
    T(0x4B + i, f"astore_{i}", [0x4B + i], stk=[O1])

# ---------- C: array loads ----------
T(0x2E, "iaload", [0x2E], stk=[IA, "1"])
T(0x2F, "laload", [0x2F], stk=[LA, "1"])
T(0x30, "faload", [0x30], stk=[FA, "0"])
T(0x31, "daload", [0x31], stk=[DA, "0"])
T(0x32, "aaload", [0x32], stk=[AA, "1"])
T(0x33, "baload", [0x33], stk=[BA, "1"])
T(0x33, "baload#sx", [0x33], stk=[BA, "7"])
T(0x34, "caload", [0x34], stk=[CA, "1"])
T(0x35, "saload", [0x35], stk=[SA, "0"])

# ---------- C: array stores ----------
T(0x4F, "iastore", [0x4F], stk=[IA, "2", "0x0DEF5678"], chk="&fake_iarray[4]")
T(0x50, "lastore", [0x50], stk=[LA, "0"] + PAIR, chk="&fake_larray[2]")
T(0x51, "fastore", [0x51], stk=[FA, "1", "0x40200000"], chk="&fake_farray[3]")
T(0x52, "dastore", [0x52], stk=[DA, "0"] + PAIR, chk="&fake_darray[2]")
T(0x53, "aastore", [0x53], stk=[AA, "1", O3], chk="&fake_aarray[3]")
T(0x54, "bastore", [0x54], stk=[BA, "0", "0x000001FF"], chk="&fake_barray[2]")
T(0x55, "castore", [0x55], stk=[CA, "1", "0x12345678"], chk="&fake_carray[2]")
T(0x56, "sastore", [0x56], stk=[SA, "1", "0x1234ABCD"], chk="&fake_sarray[2]")
T(0xBE, "arraylength", [0xBE], stk=[IA])

# ---------- D: stack manipulation ----------
A1, A2, A3, A4 = "0xA0000001", "0xB0000002", "0xC0000003", "0xD0000004"
T(0x57, "pop", [0x57], stk=[A1, A2])
T(0x58, "pop2", [0x58], stk=[A1, A2])
T(0x59, "dup", [0x59], stk=[A1, A2])
T(0x5A, "dup_x1", [0x5A], stk=[A1, A2])
T(0x5B, "dup_x2", [0x5B], stk=[A1, A2, A3])
T(0x5C, "dup2", [0x5C], stk=[A1, A2])
T(0x5D, "dup2_x1", [0x5D], stk=[A1, A2, A3])
T(0x5E, "dup2_x2", [0x5E], stk=[A1, A2, A3, A4])
T(0x5F, "swap", [0x5F], stk=[A1, A2])

# ---------- E: int arithmetic ----------
T(0x60, "iadd", [0x60], stk=["0x11111111", "0x22222222"])
T(0x64, "isub", [0x64], stk=["0x22222222", "0x11111111"])
T(0x68, "imul", [0x68], stk=["0x00010000", "0x00000010"])
T(0x6C, "idiv", [0x6C], stk=["7", "2"])
T(0x70, "irem", [0x70], stk=["7", "2"])
T(0x74, "ineg", [0x74], stk=["5"])
T(0x78, "ishl", [0x78], stk=["1", "3"])
T(0x7A, "ishr", [0x7A], stk=["0xFFFFFFF8", "1"])
T(0x7C, "iushr", [0x7C], stk=["0xFFFFFFF8", "1"])
T(0x7E, "iand", [0x7E], stk=["0xFF00FF00", "0x0FF00FF0"])
T(0x80, "ior", [0x80], stk=["0xFF00FF00", "0x0FF00FF0"])
T(0x82, "ixor", [0x82], stk=["0xFF00FF00", "0x0FF00FF0"])
T(0x84, "iinc", [0x84, 0x01, 0x05], loc=loc_with(1, "10"))

# ---------- F: long arithmetic ----------
LA_, LB = ["0x00000000", "0x00000002"], ["0x00000001", "0x00000000"]
T(0x61, "ladd", [0x61], stk=LA_ + LB)
T(0x65, "lsub", [0x65], stk=LA_ + LB)
T(0x69, "lmul", [0x69], stk=["3", "0", "4", "0"])
T(0x6D, "ldiv", [0x6D], stk=["7", "0", "2", "0"])
T(0x71, "lrem", [0x71], stk=["7", "0", "2", "0"])
T(0x75, "lneg", [0x75], stk=["1", "0"])
T(0x79, "lshl", [0x79], stk=["1", "0", "3"])
T(0x7B, "lshr", [0x7B], stk=["0", "0x80000000", "1"])
T(0x7D, "lushr", [0x7D], stk=["0", "0x80000000", "1"])
T(0x7F, "land", [0x7F], stk=["0xFF00FF00", "0x0FF00FF0", "0x0FF00FF0", "0xFF00FF00"])
T(0x81, "lor", [0x81], stk=["0xFF00FF00", "0x0FF00FF0", "0x0FF00FF0", "0xFF00FF00"])
T(0x83, "lxor", [0x83], stk=["0xFF00FF00", "0x0FF00FF0", "0x0FF00FF0", "0xFF00FF00"])

# ---------- G: float/double arithmetic (JMCR FP=0: handler expected) ----------
F1, F2 = "0x3F800000", "0x40000000"
D1 = ["0x00000000", "0x3FF00000"]; D2 = ["0x00000000", "0x40000000"]
T(0x62, "fadd", [0x62], stk=[F1, F2])
T(0x66, "fsub", [0x66], stk=[F1, F2])
T(0x6A, "fmul", [0x6A], stk=[F1, F2])
T(0x6E, "fdiv", [0x6E], stk=[F1, F2])
T(0x72, "frem", [0x72], stk=[F1, F2])
T(0x76, "fneg", [0x76], stk=[F1])
T(0x63, "dadd", [0x63], stk=D1 + D2)
T(0x67, "dsub", [0x67], stk=D1 + D2)
T(0x6B, "dmul", [0x6B], stk=D1 + D2)
T(0x6F, "ddiv", [0x6F], stk=D1 + D2)
T(0x73, "drem", [0x73], stk=D1 + D2)
T(0x77, "dneg", [0x77], stk=D1)

# ---------- H: conversions ----------
T(0x85, "i2l", [0x85], stk=["0xFFFFFFFF"])
T(0x86, "i2f", [0x86], stk=["42"])
T(0x87, "i2d", [0x87], stk=["42"])
T(0x88, "l2i", [0x88], stk=PAIR)
T(0x89, "l2f", [0x89], stk=PAIR)
T(0x8A, "l2d", [0x8A], stk=PAIR)
T(0x8B, "f2i", [0x8B], stk=["0x40200000"])
T(0x8C, "f2l", [0x8C], stk=["0x40200000"])
T(0x8D, "f2d", [0x8D], stk=["0x40200000"])
T(0x8E, "d2i", [0x8E], stk=["0x00000000", "0x40040000"])
T(0x8F, "d2l", [0x8F], stk=["0x00000000", "0x40040000"])
T(0x90, "d2f", [0x90], stk=["0x00000000", "0x40040000"])
T(0x91, "i2b", [0x91], stk=["0x000001FF"])
T(0x92, "i2c", [0x92], stk=["0x0001FFFF"])
T(0x93, "i2s", [0x93], stk=["0x00018000"])

# ---------- I: comparisons ----------
T(0x94, "lcmp", [0x94], stk=["5", "0", "3", "0"])
T(0x95, "fcmpl", [0x95], stk=[F1, F2])
T(0x96, "fcmpg", [0x96], stk=[F1, F2])
T(0x97, "dcmpl", [0x97], stk=D1 + D2)
T(0x98, "dcmpg", [0x98], stk=D1 + D2)

# ---------- J: branches (FULLSEQ; arms: fallthrough=5, target=3) ----------
def BR(op, name, stk, operand=()):
    code = [op] + list(operand) + [0x00, 0x05, 0x08, 0xAC, 0x06, 0xAC]
    # operand forms are 2-byte offset for if*/goto: layout op,hi,lo,...
    if len(operand) == 0:
        code = [op, 0x00, 0x05, 0x08, 0xAC, 0x06, 0xAC]
    T(op, name, code, stk=stk, flags=FULLSEQ)

BR(0x99, "ifeq=t", ["0"]); BR(0x99, "ifeq=n", ["1"])
BR(0x9A, "ifne=t", ["1"]); BR(0x9A, "ifne=n", ["0"])
BR(0x9B, "iflt=t", ["0xFFFFFFFF"]); BR(0x9B, "iflt=n", ["1"])
BR(0x9C, "ifge=t", ["0"]); BR(0x9C, "ifge=n", ["0xFFFFFFFF"])
BR(0x9D, "ifgt=t", ["1"]); BR(0x9D, "ifgt=n", ["0"])
BR(0x9E, "ifle=t", ["0"]); BR(0x9E, "ifle=n", ["1"])
BR(0x9F, "if_icmpeq=t", ["7", "7"]); BR(0x9F, "if_icmpeq=n", ["7", "8"])
BR(0xA0, "if_icmpne=t", ["7", "8"]); BR(0xA0, "if_icmpne=n", ["7", "7"])
BR(0xA1, "if_icmplt=t", ["3", "4"]); BR(0xA1, "if_icmplt=n", ["4", "3"])
BR(0xA2, "if_icmpge=t", ["4", "3"]); BR(0xA2, "if_icmpge=n", ["3", "4"])
BR(0xA3, "if_icmpgt=t", ["4", "3"]); BR(0xA3, "if_icmpgt=n", ["3", "4"])
BR(0xA4, "if_icmple=t", ["3", "4"]); BR(0xA4, "if_icmple=n", ["4", "3"])
BR(0xA5, "if_acmpeq=t", [O1, O1]); BR(0xA5, "if_acmpeq=n", [O1, O2])
BR(0xA6, "if_acmpne=t", [O1, O2]); BR(0xA6, "if_acmpne=n", [O1, O1])
BR(0xC6, "ifnull=t", ["0"]); BR(0xC6, "ifnull=n", [O1])
BR(0xC7, "ifnonnull=t", [O1]); BR(0xC7, "ifnonnull=n", ["0"])
T(0xA7, "goto", [0xA7, 0x00, 0x05, 0x08, 0xAC, 0x06, 0xAC], flags=FULLSEQ)
T(0xC8, "goto_w", [0xC8, 0, 0, 0, 7, 0x08, 0xAC, 0x06, 0xAC], flags=FULLSEQ)
T(0xA8, "jsr+ret", [0xA8, 0x00, 0x08, 0x08, 0xAC, 0, 0, 0, 0x4C, 0xA9, 0x01], flags=FULLSEQ)
T(0xC9, "jsr_w+ret", [0xC9, 0, 0, 0, 12, 0x08, 0xAC, 0, 0, 0, 0, 0, 0x4C, 0xA9, 0x01], flags=FULLSEQ)
TSW = [0xAA, 0, 0, 0, 0, 0, 0, 24, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 24, 0, 0, 0, 26, 0x08, 0xAC, 0x06, 0xAC]
T(0xAA, "tableswitch=hit", TSW, stk=["1"], flags=FULLSEQ)
T(0xAA, "tableswitch=default", TSW, stk=["5"], flags=FULLSEQ)
LSW = [0xAB, 0, 0, 0, 0, 0, 0, 20, 0, 0, 0, 1, 0, 0, 0, 7, 0, 0, 0, 22, 0x08, 0xAC, 0x06, 0xAC]
T(0xAB, "lookupswitch=hit", LSW, stk=["7"], flags=FULLSEQ)
T(0xAB, "lookupswitch=default", LSW, stk=["9"], flags=FULLSEQ)

# ---------- K: returns (FULLSEQ, single opcode) ----------
T(0xAC, "ireturn", [0xAC], stk=["0x0000002A"], flags=FULLSEQ)
T(0xAD, "lreturn", [0xAD], stk=PAIR, flags=FULLSEQ)
T(0xAE, "freturn", [0xAE], stk=[F1], flags=FULLSEQ)
T(0xAF, "dreturn", [0xAF], stk=D1, flags=FULLSEQ)
T(0xB0, "areturn", [0xB0], stk=[O1], flags=FULLSEQ)
T(0xB1, "return", [0xB1], flags=FULLSEQ)

# ---------- wide ----------
T(0xC4, "wide_iload", [0xC4, 0x15, 0x00, 0x01])
T(0xC4, "wide_iinc", [0xC4, 0x84, 0x00, 0x01, 0x00, 0x05], loc=loc_with(1, "10"))

# ---------- M: breakpoint + undefined opcodes ----------
T(0xCA, "breakpoint", [0xCA], stk=["0x5EED0001"])
for op in range(0xCB, 0xFE):
    T(op, f"undef_{op:02x}", [op], stk=["0x5EED0001"])

# ---------- S: special-entry probes ----------
T(0x6C, "idiv#zero", [0x6C], stk=["1", "0"])
T(0x70, "irem#zero", [0x70], stk=["1", "0"])
T(0x6D, "ldiv#zero", [0x6D], stk=["1", "0", "0", "0"])
T(0x2E, "iaload#null", [0x2E], stk=["0", "0"])
T(0x2E, "iaload#oob", [0x2E], stk=[IA, "99"])
T(0x4F, "iastore#oob", [0x4F], stk=[IA, "99", "0x1234"])
T(0xBE, "arraylength#null", [0xBE], stk=["0"])
T(0x33, "baload#null", [0x33], stk=["0", "0"])
T(0x53, "aastore#badtype", [0x53], stk=[AA, "0", IA], chk="&fake_aarray[2]")

# ---------- X: exploration (r8 / allocation), last ----------
T(0x12, "ldc#x", [0x12, 0x01], flags=R8CP)
T(0x13, "ldc_w#x", [0x13, 0x00, 0x01], flags=R8CP)
T(0xBC, "newarray#x", [0xBC, 0x0A], stk=["3"])

# ---------- emit ----------
def arr(vals, caster=""):
    return "{" + ", ".join(str(v) for v in vals) + "}"

out = []
out.append("/* GENERATED by gen_tests.py - do not edit by hand. */")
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
sys.stdout.write("\n".join(out) + "\n")
print(f"/* tests: {len(tests)} */", file=sys.stderr)
