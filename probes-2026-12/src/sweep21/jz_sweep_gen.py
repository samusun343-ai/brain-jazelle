#!/usr/bin/env python3
"""jz_sweep_gen.py -- バイトコード全域スイープのケース表 (256 件) を生成する。

使い方: python3 jz_sweep_gen.py > jz_sweep_cases.h

ケース定義の意味:
  op    : 対象バイトコード (0x00-0xFF 全域)
  name  : JVM ニーモニック (未割当 0xCB-0xFD は res_XX)
  prep  : 対象バイトコードの前に置く最小のスタック準備バイト列
          (全て単独で安全な基本バイトコードのみで構成する)
  okind : オペランドの付け方
          0 = なし
          1 = lit のバイト列をそのまま付ける (ビッグエンディアン)
          2 = 2 バイト分岐オフセット (着地点 PAD_OFF への相対, BE)
          3 = 4 バイト分岐オフセット (同上, BE)
          4 = tableswitch を構築 (整列パディング + default/low/high/各ケース
              オフセット全て着地点向き, BE)
          5 = lookupswitch を構築 (整列パディング + default, npairs=1,
              match=0, オフセットは着地点向き, BE)
  lit   : okind=1 のときのオペランドバイト列
  flags : bit0 = ローカル変数1 に着地点アドレス (bytecode+PAD_OFF) を置く
          (ret 用。これで ret の飛び先も自前の着地点に閉じる)

安全設計:
  - バイトコードバッファ全体を ireturn (0xAC) で満たし、列は先頭に書く。
    分岐が着地点に届いても、届かずに滑っても、必ず自前の ireturn に落ちる。
  - 分岐オフセットは全て着地点 (PAD_OFF) を指す。後方分岐は作らない
    (ループにならない)。
  - 配列参照は自前の配列 (v3 レイアウト) か null のみ。範囲外アクセスは
    起こさない (E4a で確定した専用エントリ配送の測定は E4a 側の担当)。
  - 除算の割る数は 0 にならない列にする。
"""
import sys

# prep 列 (名前は生成コードのコメント用)
NONE = []
I1   = [0x04]                    # iconst_1
I2   = [0x04, 0x05]              # iconst_1, iconst_2
I3   = [0x04, 0x04, 0x04]        # 3 ワード
W4   = [0x04, 0x04, 0x04, 0x04]  # 4 ワード (long 2 つ分)
LDIV = [0x04, 0x04, 0x03, 0x05]  # ldiv/lrem 用: 割る側 long が 0 にならない
REF  = [0x2A]                    # aload_0 (自前の配列)
NULL = [0x01]                    # aconst_null
REFI = [0x2A, 0x03]              # aload_0, iconst_0 (配列 + index 0)
REFREF  = [0x2A, 0x2A]           # aload_0, aload_0
REFII   = [0x2A, 0x03, 0x04]     # 配列, index 0, 値 1
REFLONG = [0x2A, 0x03, 0x04, 0x04]  # 配列, index 0, long 値 (2 ワード)
REFREFV = [0x2A, 0x03, 0x2A]     # 配列, index 0, 参照値
REFVAL  = [0x2A, 0x04]           # 参照, 値 1 (putfield 用)

OK_NONE, OK_LIT, OK_BR2, OK_BR4, OK_TS, OK_LS = 0, 1, 2, 3, 4, 5
F_LOCAL1PAD = 1

# (op, name, prep, okind, lit, flags)
C = []
def add(op, name, prep=NONE, okind=OK_NONE, lit=(), flags=0):
    C.append((op, name, prep, okind, list(lit), flags))

add(0x00, "nop")
add(0x01, "aconst_null")
for i, n in enumerate(["iconst_m1","iconst_0","iconst_1","iconst_2","iconst_3","iconst_4","iconst_5"]):
    add(0x02 + i, n)
add(0x09, "lconst_0"); add(0x0A, "lconst_1")
add(0x0B, "fconst_0"); add(0x0C, "fconst_1"); add(0x0D, "fconst_2")
add(0x0E, "dconst_0"); add(0x0F, "dconst_1")
add(0x10, "bipush", NONE, OK_LIT, [0x2A])
add(0x11, "sipush", NONE, OK_LIT, [0x00, 0x2A])
add(0x12, "ldc", NONE, OK_LIT, [0x00])
add(0x13, "ldc_w", NONE, OK_LIT, [0x00, 0x00])
add(0x14, "ldc2_w", NONE, OK_LIT, [0x00, 0x00])
for i, n in enumerate(["iload","lload","fload","dload","aload"]):
    add(0x15 + i, n, NONE, OK_LIT, [0x00])
for i in range(4): add(0x1A + i, "iload_%d" % i)
for i in range(4): add(0x1E + i, "lload_%d" % i)
for i in range(4): add(0x22 + i, "fload_%d" % i)
for i in range(4): add(0x26 + i, "dload_%d" % i)
for i in range(4): add(0x2A + i, "aload_%d" % i)
for i, n in enumerate(["iaload","laload","faload","daload","aaload","baload","caload","saload"]):
    add(0x2E + i, n, REFI)
add(0x36, "istore", I1, OK_LIT, [0x00])
add(0x37, "lstore", I2, OK_LIT, [0x00])
add(0x38, "fstore", I1, OK_LIT, [0x00])
add(0x39, "dstore", I2, OK_LIT, [0x00])
add(0x3A, "astore", REF, OK_LIT, [0x01])
for i in range(4): add(0x3B + i, "istore_%d" % i, I1)
for i in range(4): add(0x3F + i, "lstore_%d" % i, I2)
for i in range(4): add(0x43 + i, "fstore_%d" % i, I1)
for i in range(4): add(0x47 + i, "dstore_%d" % i, I2)
for i in range(4): add(0x4B + i, "astore_%d" % i, REF)
add(0x4F, "iastore", REFII)
add(0x50, "lastore", REFLONG)
add(0x51, "fastore", REFII)
add(0x52, "dastore", REFLONG)
add(0x53, "aastore", REFREFV)
add(0x54, "bastore", REFII)
add(0x55, "castore", REFII)
add(0x56, "sastore", REFII)
add(0x57, "pop", I1)
add(0x58, "pop2", I2)
add(0x59, "dup", I1)
add(0x5A, "dup_x1", I2)
add(0x5B, "dup_x2", I3)   # v2.1 修正: dup_x2 は最低3スロット必要 (v2 では I2 で不足していた)
add(0x5C, "dup2", I2)
add(0x5D, "dup2_x1", I3)
add(0x5E, "dup2_x2", W4)
add(0x5F, "swap", I2)
add(0x60, "iadd", I2);  add(0x61, "ladd", W4)
add(0x62, "fadd", I2);  add(0x63, "dadd", W4)
add(0x64, "isub", I2);  add(0x65, "lsub", W4)
add(0x66, "fsub", I2);  add(0x67, "dsub", W4)
add(0x68, "imul", I2);  add(0x69, "lmul", W4)
add(0x6A, "fmul", I2);  add(0x6B, "dmul", W4)
add(0x6C, "idiv", I2);  add(0x6D, "ldiv", LDIV)
add(0x6E, "fdiv", I2);  add(0x6F, "ddiv", W4)
add(0x70, "irem", I2);  add(0x71, "lrem", LDIV)
add(0x72, "frem", I2);  add(0x73, "drem", W4)
add(0x74, "ineg", I1);  add(0x75, "lneg", I2)
add(0x76, "fneg", I1);  add(0x77, "dneg", I2)
add(0x78, "ishl", I2);  add(0x79, "lshl", I3)
add(0x7A, "ishr", I2);  add(0x7B, "lshr", I3)
add(0x7C, "iushr", I2); add(0x7D, "lushr", I3)
add(0x7E, "iand", I2);  add(0x7F, "land", W4)
add(0x80, "ior", I2);   add(0x81, "lor", W4)
add(0x82, "ixor", I2);  add(0x83, "lxor", W4)
add(0x84, "iinc", NONE, OK_LIT, [0x00, 0x01])
add(0x85, "i2l", I1); add(0x86, "i2f", I1); add(0x87, "i2d", I1)
add(0x88, "l2i", I2); add(0x89, "l2f", I2); add(0x8A, "l2d", I2)
add(0x8B, "f2i", I1); add(0x8C, "f2l", I1); add(0x8D, "f2d", I1)
add(0x8E, "d2i", I2); add(0x8F, "d2l", I2); add(0x90, "d2f", I2)
add(0x91, "i2b", I1); add(0x92, "i2c", I1); add(0x93, "i2s", I1)
add(0x94, "lcmp", W4)
add(0x95, "fcmpl", I2); add(0x96, "fcmpg", I2)
add(0x97, "dcmpl", W4); add(0x98, "dcmpg", W4)
for i, n in enumerate(["ifeq","ifne","iflt","ifge","ifgt","ifle"]):
    add(0x99 + i, n, I1, OK_BR2)
for i, n in enumerate(["if_icmpeq","if_icmpne","if_icmplt","if_icmpge","if_icmpgt","if_icmple"]):
    add(0x9F + i, n, I2, OK_BR2)
add(0xA5, "if_acmpeq", REFREF, OK_BR2)
add(0xA6, "if_acmpne", REFREF, OK_BR2)
add(0xA7, "goto", NONE, OK_BR2)
add(0xA8, "jsr", NONE, OK_BR2)
add(0xA9, "ret", NONE, OK_LIT, [0x01], F_LOCAL1PAD)
add(0xAA, "tableswitch", I1, OK_TS)
add(0xAB, "lookupswitch", I1, OK_LS)
add(0xAC, "ireturn", I1)
add(0xAD, "lreturn", I2)
add(0xAE, "freturn", I1)
add(0xAF, "dreturn", I2)
add(0xB0, "areturn", REF)
add(0xB1, "return")
add(0xB2, "getstatic", NONE, OK_LIT, [0x00, 0x00])
add(0xB3, "putstatic", I1, OK_LIT, [0x00, 0x00])
add(0xB4, "getfield", REF, OK_LIT, [0x00, 0x00])
add(0xB5, "putfield", REFVAL, OK_LIT, [0x00, 0x00])
add(0xB6, "invokevirtual", REF, OK_LIT, [0x00, 0x00])
add(0xB7, "invokespecial", REF, OK_LIT, [0x00, 0x00])
add(0xB8, "invokestatic", NONE, OK_LIT, [0x00, 0x00])
add(0xB9, "invokeinterface", REF, OK_LIT, [0x00, 0x00, 0x01, 0x00])
add(0xBA, "invokedynamic", NONE, OK_LIT, [0x00, 0x00, 0x00, 0x00])
add(0xBB, "new", NONE, OK_LIT, [0x00, 0x00])
add(0xBC, "newarray", I1, OK_LIT, [0x0A])
add(0xBD, "anewarray", I1, OK_LIT, [0x00, 0x00])
add(0xBE, "arraylength", REF)
add(0xBF, "athrow", NULL)
add(0xC0, "checkcast", REF, OK_LIT, [0x00, 0x00])
add(0xC1, "instanceof", REF, OK_LIT, [0x00, 0x00])
add(0xC2, "monitorenter", NULL)
add(0xC3, "monitorexit", NULL)
add(0xC4, "wide", NONE, OK_LIT, [0x15, 0x00, 0x00])
add(0xC5, "multianewarray", I2, OK_LIT, [0x00, 0x00, 0x02])
add(0xC6, "ifnull", NULL, OK_BR2)
add(0xC7, "ifnonnull", NULL, OK_BR2)
add(0xC8, "goto_w", NONE, OK_BR4)
add(0xC9, "jsr_w", NONE, OK_BR4)
add(0xCA, "breakpoint")
for op in range(0xCB, 0xFE):
    add(op, "res_%02X" % op)
add(0xFE, "impdep1")
add(0xFF, "impdep2")

assert len(C) == 256, len(C)
assert [c[0] for c in C] == list(range(256))

def barr(bs):
    if not bs:
        return "{ 0 }"
    return "{" + ", ".join("0x%02X" % b for b in bs) + "}"

out = []
out.append("/* jz_sweep_cases.h -- generated by jz_sweep_gen.py (do not edit by hand) */")
out.append("typedef struct {")
out.append("    unsigned char op;")
out.append("    const char *name;")
out.append("    unsigned char prep[8]; unsigned char prep_len;")
out.append("    unsigned char okind;")
out.append("    unsigned char lit[4]; unsigned char lit_len;")
out.append("    unsigned char flags;")
out.append("} SweepCase;")
out.append("static const SweepCase g_sweep_cases[256] = {")
for op, name, prep, okind, lit, flags in C:
    out.append('    { 0x%02X, "%s", %s, %d, %d, %s, %d, %d },' % (
        op, name, barr(prep), len(prep), okind, barr(lit), len(lit), flags))
out.append("};")
sys.stdout.write("\n".join(out) + "\n")
