#!/usr/bin/env python3
"""gen_table15.py - build reports/jazelle-bytecode-table.md: the
integrated per-opcode verdict table (0x00-0xFF) for this unit
(ED-AJ2 ARM926EJ-S, JIDR=0x64100004) from the three real-device
result files (probe D 68 tests, D2a 172, D2b 24), plus the D2a/D2b
per-test tables produced by analyze_d2.py.

Verdicts follow the classification rules of report section 13.2.
"""
import contextlib
import importlib.util
import io
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SANDBOX = os.path.abspath(os.path.join(HERE, "..", ".."))
RES_DIR = os.path.join(SANDBOX, "work-jazelle", "realdevice-2026-11-30")
OUT = os.path.join(SANDBOX, "reports", "jazelle-bytecode-table.md")

spec = importlib.util.spec_from_file_location(
    "gen_tests_d2", os.path.join(HERE, "gen_tests_d2.py"))
gt2 = importlib.util.module_from_spec(spec)
with contextlib.redirect_stdout(io.StringIO()):
    spec.loader.exec_module(gt2)
ALL_TESTS = gt2.tests
assert len(ALL_TESTS) == 264

line_re = re.compile(r"^T idx=(\d+) op=0x([0-9a-f]+) (\S+) path=(\d+) ")

def parse_paths(path):
    rows = {}
    with open(path, "rb") as f:
        text = f.read().decode("ascii", "replace")
    for ln in text.splitlines():
        m = line_re.match(ln.strip())
        if m:
            rows[int(m.group(1))] = (int(m.group(2), 16), m.group(3),
                                     int(m.group(4)))
    return rows

d_rows = parse_paths(os.path.join(RES_DIR, "jzprobe_d.txt"))
a_rows = parse_paths(os.path.join(RES_DIR, "jzprobe_d2a.txt"))
b_rows = parse_paths(os.path.join(RES_DIR, "jzprobe_d2b.txt"))
assert len(d_rows) == 68 and len(a_rows) == 172 and len(b_rows) == 24

# evidence per opcode: list of (source-tag, test-name, path)
ev = {}
for i, t in enumerate(ALL_TESTS[:68]):
    op, name, path = d_rows[i]
    assert name == t["name"] and op == t["op"]
    ev.setdefault(op, []).append(("D", name, path))
for rows, tests, tag in ((a_rows, gt2.d2a, "D2a"), (b_rows, gt2.d2b, "D2b")):
    for i, t in enumerate(tests):
        op, name, path = rows[i]
        assert name == t["name"] and op == t["op"]
        ev.setdefault(op, []).append((tag, name, path))

SEGMENTS = [
    (0x00, "nop aconst_null iconst_m1 iconst_0 iconst_1 iconst_2 "
           "iconst_3 iconst_4 iconst_5 lconst_0 lconst_1 fconst_0 "
           "fconst_1 fconst_2 dconst_0 dconst_1 bipush sipush ldc "
           "ldc_w ldc2_w iload lload fload dload aload"),
    (0x1A, "iload_0 iload_1 iload_2 iload_3 lload_0 lload_1 lload_2 "
           "lload_3 fload_0 fload_1 fload_2 fload_3 dload_0 dload_1 "
           "dload_2 dload_3 aload_0 aload_1 aload_2 aload_3"),
    (0x2E, "iaload laload faload daload aaload baload caload saload"),
    (0x36, "istore lstore fstore dstore astore"),
    (0x3B, "istore_0 istore_1 istore_2 istore_3 lstore_0 lstore_1 "
           "lstore_2 lstore_3 fstore_0 fstore_1 fstore_2 fstore_3 "
           "dstore_0 dstore_1 dstore_2 dstore_3 astore_0 astore_1 "
           "astore_2 astore_3"),
    (0x4F, "iastore lastore fastore dastore aastore bastore castore "
           "sastore"),
    (0x57, "pop pop2 dup dup_x1 dup_x2 dup2 dup2_x1 dup2_x2 swap"),
    (0x60, "iadd ladd fadd dadd isub lsub fsub dsub imul lmul fmul "
           "dmul idiv ldiv fdiv ddiv irem lrem frem drem ineg lneg "
           "fneg dneg"),
    (0x78, "ishl lshl ishr lshr iushr lushr iand land ior lor ixor "
           "lxor iinc"),
    (0x85, "i2l i2f i2d l2i l2f l2d f2i f2l f2d d2i d2l d2f i2b "
           "i2c i2s"),
    (0x94, "lcmp fcmpl fcmpg dcmpl dcmpg"),
    (0x99, "ifeq ifne iflt ifge ifgt ifle if_icmpeq if_icmpne "
           "if_icmplt if_icmpge if_icmpgt if_icmple if_acmpeq "
           "if_acmpne goto jsr ret tableswitch lookupswitch"),
    (0xAC, "ireturn lreturn freturn dreturn areturn return"),
    (0xB2, "getstatic putstatic getfield putfield invokevirtual "
           "invokespecial invokestatic invokeinterface "
           "invokedynamic new newarray anewarray arraylength "
           "athrow checkcast instanceof monitorenter monitorexit "
           "wide multianewarray ifnull ifnonnull goto_w jsr_w "
           "breakpoint"),
]
NAMES = [None] * 256
for base, seg in SEGMENTS:
    for i, nm in enumerate(seg.split()):
        assert NAMES[base + i] is None, (base + i, nm)
        NAMES[base + i] = nm
for op in range(0xCB, 0xFE):
    NAMES[op] = "(未定義)"
NAMES[0xFE] = "impdep1"
NAMES[0xFF] = "impdep2"
assert all(n is not None for n in NAMES)
for op, nm in ((0x00, "nop"), (0x2E, "iaload"), (0x53, "aastore"),
               (0xAC, "ireturn"), (0xBE, "arraylength"),
               (0xC4, "wide"), (0xCA, "breakpoint")):
    assert NAMES[op] == nm, (op, NAMES[op])

UNMEASURED = {
    0x14: "定数プール前提のため除外 (ldc/ldc_w は探索テストのみ測定)",
    0xB2: "解決済み定数プール/クラス機構が前提のため除外",
    0xB3: "解決済み定数プール/クラス機構が前提のため除外",
    0xB4: "解決済み定数プール/クラス機構が前提のため除外",
    0xB5: "解決済み定数プール/クラス機構が前提のため除外",
    0xB6: "invoke 系は除外 (クラス機構前提)",
    0xB7: "invoke 系は除外 (クラス機構前提)",
    0xB8: "invoke 系は除外 (クラス機構前提)",
    0xB9: "invoke 系は除外 (クラス機構前提)",
    0xBA: "invoke 系は除外 (クラス機構前提)",
    0xBB: "割当て系は除外 (newarray のみ探索テストで測定)",
    0xBD: "割当て系は除外 (newarray のみ探索テストで測定)",
    0xBF: "例外機構前提のため除外",
    0xC0: "クラス機構前提のため除外",
    0xC1: "クラス機構前提のため除外",
    0xC2: "モニタ機構は危険かつ無情報のため除外",
    0xC3: "モニタ機構は危険かつ無情報のため除外",
    0xC5: "割当て系は除外 (クラス機構前提)",
    0xFE: "実装定義トラップ領域のため除外",
    0xFF: "実装定義トラップ領域のため除外",
}

DEDICATED = {  # op -> note about dedicated entries under exceptions
    0x2E: "null 時 +0x400、範囲外時 +0x404 へ入ることを実測",
    0x33: "null 時 +0x400 へ入ることを実測",
    0x4F: "範囲外時 +0x404 へ入ることを実測",
    0xBE: "null 時 +0x400 へ入ることを実測",
}

def verdict(op):
    if op in UNMEASURED:
        return "未測定", UNMEASURED[op]
    if op == 0xAC:
        return ("ハンドラ (自身のエントリ)",
                "単独実行で ireturn 自身のエントリが path=1 で捕捉 (lroff=0)")
    if op == 0xA9:
        return ("ハード実行",
                "jsr+ret ペアが path=1 で完走し戻りアドレス/値が正しいため、"
                "ペア内でハード実行されたと判定")
    es = ev[op]
    paths = [p for _, _, p in es]
    srcs = ", ".join(f"{s}:{n}=path{p}" for s, n, p in es)
    if 1 in paths:
        v = "ハード実行"
        if op in DEDICATED:
            v += " (例外条件で専用エントリ)"
            srcs += "; " + DEDICATED[op]
        return v, srcs
    return "ハンドラ", srcs

rows_out = []
n_hw = n_handler = n_unmeas = 0
for op in range(256):
    v, note = verdict(op)
    if v.startswith("ハード実行"):
        n_hw += 1
    elif v.startswith("ハンドラ"):
        n_handler += 1
    else:
        n_unmeas += 1
    rows_out.append(f"| 0x{op:02X} | {NAMES[op]} | {v} | {note} |")

# per-test tables from analyze_d2.py (single source of truth)
an = subprocess.run([sys.executable, os.path.join(HERE, "analyze_d2.py")],
                    capture_output=True, text=True, cwd=HERE)
assert an.returncode == 0, an.stderr
txt = an.stdout
tab_a = txt[txt.index("### D2a"):txt.index("### D2b")].strip()
tab_b = txt[txt.index("### D2b"):txt.index("D2a counts=")].strip()

doc = f"""# Jazelle 全バイトコード実測対応表 — ED-AJ2 (ARM926EJ-S、JIDR=0x64100004)

本個体での実測による、バイトコード 0x00〜0xFF 全256件の判定表。
DDI 0225 (非公開・入手不能) にしか存在しない被覆表の一次データによる置き換え。
親報告書: `jvm-jazelle.md` §13 (設計)、§14 (プローブD 部分結果)、§15 (統合解析)。

## 測定条件

- 実機: SHARP Brain ED-AJ2、ARM926EJ-S、JIDR=0x64100004 (Jazelle V1、non-trivial)
- 設定 (全スイープ共通): JPR=0x1200、JMCR=0x20000001 (JE=1、AP=1、FP ビット=0)。
  ただしプローブD の68件のみ JMCR=1 (AP=0) で測定した (非配列テストは参照を
  参照外ししないため AP の影響を受けない。§14.4 参照)
- 判定規則 (§13.2): path=1 (終端 ireturn 到達) → ハード実行、path=3 → ハンドラ、
  path=6/7 → 専用エントリ +0x400/+0x404。ハード実行の全件で結果値を JVM 意味論と照合済み
- 結果ファイル: `work-jazelle/realdevice-2026-11-30/jzprobe_d{{,_d2a,_d2b}}.txt`
  (D: 68件、D2a: 172件、D2b: 24件、計264テスト・236オプコードを測定)

## 集計

- **ハード実行: {n_hw} 件** (ARM 公称値 138、§9.7。差異については親報告書 §15)
- ハンドラ: {n_handler} 件 (ireturn の「自身のエントリ」を含む)
- 未測定: {n_unmeas} 件 (理由は表中に明記)
- 専用エントリ: +0x400 (null) と +0x404 (範囲外) の発火を実測。
  +0x408 は全264テストで一度も発火しなかった

## 統合対応表 (全256バイトコード)

| op | 名称 | 判定 | 根拠 (テスト別 path) |
|---|---|---|---|
""" + "\n".join(rows_out) + f"""

## 付録A: プローブD2a テスト別結果 (172件)

{tab_a}

## 付録B: プローブD2b テスト別結果 (24件)

{tab_b}

(プローブD の68件のテスト別結果は親報告書 §14.2 の表を参照。)
"""
with open(OUT, "w") as f:
    f.write(doc)
print(f"wrote {OUT} ({len(doc)} chars)")
print(f"hardware={n_hw} handler={n_handler} unmeasured={n_unmeas} "
      f"total={n_hw + n_handler + n_unmeas}")
