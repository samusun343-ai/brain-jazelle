#!/usr/bin/env python3
"""audit_stack_prep.py -- JzSweep 生成ケース表のスタック準備 全件監査。

各バイトコードについて、JVM 仕様上そのバイトコードがオペランドスタック
から読み取る (pop する) 最小スロット数 (long/double は 2 スロット) と、
ケース表の prep が積むスロット数を照合する。

prep の各バイトは全て 1 スロット push する基本バイトコードのみ
(iconst 系 0x02-0x08 / aconst_null 0x01 / aload_0 0x2A) で構成される
ことを assert で確認し、prep スロット数 = prep_len とする。

型依存で最小値が一意に決まらないもの (putstatic / putfield / invoke 系:
定数プール index 0 で未解決のため記述子が定まらない) は「最小値」で
照合し、その旨を注記として出す。未割当 (0xCB-0xFD) と impdep /
breakpoint は仕様上のオペランド要求が定義されないため照合対象外とする。

使い方: audit_stack_prep.py <jz_sweep_cases.h> [<jz_sweep_cases.h> ...]
"""
import re
import sys

# JVM 仕様: バイトコードが pop する最小スロット数 (long/double = 2)
REQ = {}
def R(ops, n):
    for o in ops:
        REQ[o] = n

R(range(0x00, 0x15), 0)          # nop..ldc2_w: push のみ / ローカル参照
R(range(0x15, 0x2E), 0)          # xload / xload_n: ローカルを読む
R(range(0x2E, 0x36), 2)          # xaload: ref + index
R([0x36, 0x38, 0x3A], 1)         # istore / fstore / astore
R([0x37, 0x39], 2)               # lstore / dstore
R(range(0x3B, 0x3F), 1)          # istore_n
R(range(0x3F, 0x43), 2)          # lstore_n
R(range(0x43, 0x47), 1)          # fstore_n
R(range(0x47, 0x4B), 2)          # dstore_n
R(range(0x4B, 0x4F), 1)          # astore_n
R([0x4F, 0x51, 0x53, 0x54, 0x55, 0x56], 3)  # iastore/fastore/aastore/bastore/castore/sastore
R([0x50, 0x52], 4)               # lastore / dastore: ref + index + 値2
R([0x57], 1)                     # pop
R([0x58], 2)                     # pop2 (cat1x2 でも cat2x1 でも 2 スロット)
R([0x59], 1)                     # dup
R([0x5A], 2)                     # dup_x1
R([0x5B], 3)                     # dup_x2 (全形式で最低 3 スロットを読む)
R([0x5C], 2)                     # dup2
R([0x5D], 3)                     # dup2_x1
R([0x5E], 4)                     # dup2_x2 (全形式 4 スロット)
R([0x5F], 2)                     # swap
R([0x60, 0x62, 0x64, 0x66, 0x68, 0x6A, 0x6C, 0x6E, 0x70, 0x72], 2)  # int/float 算術
R([0x61, 0x63, 0x65, 0x67, 0x69, 0x6B, 0x6D, 0x6F, 0x71, 0x73], 4)  # long/double 算術
R([0x74, 0x76], 1)               # ineg / fneg
R([0x75, 0x77], 2)               # lneg / dneg
R([0x78, 0x7A, 0x7C], 2)         # int シフト: int + int
R([0x79, 0x7B, 0x7D], 3)         # long シフト: long(2) + int(1)
R([0x7E, 0x80, 0x82], 2)         # iand / ior / ixor
R([0x7F, 0x81, 0x83], 4)         # land / lor / lxor
R([0x84], 0)                     # iinc: ローカル変数
R([0x85, 0x86, 0x87], 1)         # i2l / i2f / i2d
R([0x88, 0x89, 0x8A], 2)         # l2i / l2f / l2d
R([0x8B, 0x8C, 0x8D], 1)         # f2i / f2l / f2d
R([0x8E, 0x8F, 0x90], 2)         # d2i / d2l / d2f
R([0x91, 0x92, 0x93], 1)         # i2b / i2c / i2s
R([0x94], 4)                     # lcmp: long + long
R([0x95, 0x96], 2)               # fcmpl / fcmpg: float + float
R([0x97, 0x98], 4)               # dcmpl / dcmpg: double(2) + double(2)
R(range(0x99, 0x9F), 1)          # if<cond>
R(range(0x9F, 0xA7), 2)          # if_icmp / if_acmp
R([0xA7, 0xA8, 0xA9], 0)         # goto / jsr / ret
R([0xAA, 0xAB], 1)               # tableswitch / lookupswitch
R([0xAC, 0xAE, 0xB0], 1)         # ireturn / freturn / areturn
R([0xAD, 0xAF], 2)               # lreturn / dreturn
R([0xB1], 0)                     # return
R([0xB2], 0)                     # getstatic
R([0xB3], 1)                     # putstatic: 最小 (値の型依存, 最大 2)
R([0xB4], 1)                     # getfield: ref
R([0xB5], 2)                     # putfield: 最小 = ref + 値1 (型依存, 最大 3)
R([0xB6, 0xB7, 0xB9], 1)         # invokevirtual/special/interface: 最小 = ref のみ (引数は記述子依存)
R([0xB8, 0xBA], 0)               # invokestatic / invokedynamic: 最小 = 引数なし
R([0xBB], 0)                     # new
R([0xBC, 0xBD, 0xBE, 0xBF, 0xC0, 0xC1, 0xC2, 0xC3], 1)  # newarray..monitorexit
R([0xC4], 0)                     # wide (構築列は wide iload = push 側)
R([0xC5], 2)                     # multianewarray: lit の dims=2 本
R([0xC6, 0xC7], 1)               # ifnull / ifnonnull
R([0xC8, 0xC9], 0)               # goto_w / jsr_w
# 0xCA breakpoint, 0xCB-0xFD 未割当, 0xFE/0xFF impdep: 仕様上の要求なし (照合対象外)

PUSH1 = {0x01, 0x2A} | set(range(0x02, 0x09))  # aconst_null, aload_0, iconst_m1..5

LINE = re.compile(
    r'\{\s*0x([0-9A-F]{2}),\s*"([^"]+)",\s*\{([^}]*)\},\s*(\d+),')

def parse(path):
    cases = {}
    for ln in open(path):
        m = LINE.search(ln)
        if not m:
            continue
        op = int(m.group(1), 16)
        name = m.group(2)
        prep_bytes = [int(x, 16) for x in m.group(3).split(',') if x.strip() and x.strip() != '0' or x.strip() == '0x00']
        # "{ 0 }" は空 prep の表現。それ以外は列挙されたバイト列。
        raw = [t.strip() for t in m.group(3).split(',') if t.strip()]
        prep = [] if raw == ['0'] else [int(t, 16) for t in raw]
        plen = int(m.group(4))
        assert len(prep) == plen, (path, name, prep, plen)
        for b in prep:
            assert b in PUSH1, (path, name, hex(b))
        cases[op] = (name, prep)
    return cases

def audit(path):
    cases = parse(path)
    assert len(cases) == 256, len(cases)
    short, notes, unchecked = [], [], []
    for op in range(256):
        name, prep = cases[op]
        have = len(prep)
        if op not in REQ:
            unchecked.append((op, name, have))
            continue
        need = REQ[op]
        if have < need:
            short.append((op, name, need, have))
    print(f"== {path}")
    print(f"照合対象 {len(REQ)} 件 / 対象外 {len(unchecked)} 件 "
          f"(breakpoint・未割当 res・impdep)")
    if short:
        print("不足ケース:")
        for op, name, need, have in short:
            print(f"  op=0x{op:02X} {name}: 必要 {need} スロット / prep {have} スロット")
    else:
        print("不足ケース: なし (照合対象の全件で prep >= 必要最小スロット数)")
    d = cases[0x97]
    print(f"参考: op=0x97 {d[0]}: 必要 {REQ[0x97]} スロット / prep {len(d[1])} スロット "
          f"(prep bytes: {' '.join('%02X' % b for b in d[1])})")
    b = cases[0x5B]
    print(f"参考: op=0x5B {b[0]}: 必要 {REQ[0x5B]} スロット / prep {len(b[1])} スロット")
    return short

if __name__ == '__main__':
    for p in sys.argv[1:]:
        audit(p)
