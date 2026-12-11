# JzSweep v2.1 実機結果の判定

2026-12-07、ユーザーが PW-AJ2 実機で JzSweep v2.1 を実行し、戻された
3ファイルに基づく判定。v1 の91件と合わせた現時点の全域マップを含む。
0x97 で停止した件の分析（確定と推測を分離）と、全256ケースの
スタック準備監査の結果も本報告に含む。

## 入力

保存先: `results/jzsweep-v21-realdevice-2026-12-07/`
（アップロード原本と sha256 一致を確認してコピー）

| ファイル | sha256 | 内容 |
|---|---|---|
| jzsw_summary.txt | `b1c6946c…4e85e` | 結果行61件＋進捗行、最終行は 0x97 の launching 行 |
| jzsw_result.txt | `3e7077fd…605c7` | 9バイト、全て 0x00 |
| jzsw_detail.txt | `cf7a6578…51f6` | 0x96 fcmpg の詳細（CHILD END まで完結） |

## v2.1 実行の判定（確定）

- 結果行は **61件**: ウォームアップ op=0x00 ＋ 対象範囲 **0x5B–0x96 の
  60件**。全件 exit=0、FAULT / TIMEOUT / NORESULT / SPECIAL / OTHER /
  NOHIT は 0件。
- 分類（0x5B–0x96 の60件）: **HW 30 / HANDLER 30**。
- ウォームアップ 0x00 は hits=172,260 で HW 判定。+0x410（idx 260）は
  設計通りウォームアップで吸収され、対象60件では再発しなかった。
- **op=0x5B dup_x2 は HW 判定で正常完了した**。v2 で停止したケースが、
  prep 修正（2→3スロット）後に実機で通った。
- 0x96 fcmpg の detail は完結している（seq bytes=04 05 96、idx 150 へ
  配送、r6=0x001A0008＝jstack 基底+8、status=1、CHILD END あり）。
  固定名ローテーションと STAGE 機構を含む v2.1 ハーネス自体は
  0x96 まで正常に機能していた。

## 現時点の全域マップ（v1＋v2.1 結合）

確定範囲: **op 0x00–0x96 の151件**（v1: 0x00–0x5A の91件、
v2.1: 0x5B–0x96 の60件）。未確定: **op 0x97–0xFF の105件**。

| 範囲 | 件数 | HW | HANDLER | その他 |
|---|---|---|---|---|
| 0x00–0x5A（v1） | 91 | 86 | 5 | 0 |
| 0x5B–0x96（v2.1） | 60 | 30 | 30 | 0 |
| **0x00–0x96 合計** | **151** | **116** | **35** | **0** |

HANDLER だったケース全35件（いずれも自前のエントリ idx=opcode へ配送）:

- v1 範囲: 0x0F dconst_1、0x12 ldc、0x13 ldc_w、0x14 ldc2_w、
  0x53 aastore
- v2.1 範囲: 0x62 fadd、0x63 dadd、0x66 fsub、0x67 dsub、0x6A fmul、
  0x6B dmul、0x6C idiv、0x6D ldiv、0x6E fdiv、0x6F ddiv、0x70 irem、
  0x71 lrem、0x72 frem、0x73 drem、0x77 dneg、0x79 lshl、0x7B lshr、
  0x7D lushr、0x86 i2f、0x87 i2d、0x89 l2f、0x8A l2d、0x8B f2i、
  0x8C f2l、0x8D f2d、0x8E d2i、0x8F d2l、0x90 d2f、0x95 fcmpl、
  0x96 fcmpg

観測事実（0x5B–0x96 の範囲）:

- 浮動小数点の算術（fadd/dadd/fsub/dsub/fmul/dmul）と除算・剰余
  （idiv/ldiv/fdiv/ddiv/irem/lrem/frem/drem）は全て HANDLER。
- 浮動小数点が絡む型変換（i2f/i2d/l2f/l2d/f2i/f2l/f2d/d2i/d2l/d2f）と
  浮動小数点比較（fcmpl/fcmpg）、dneg、long シフト
  （lshl/lshr/lushr）も HANDLER。
- 一方、int/long の加減乗（iadd/ladd/isub/lsub/imul/lmul）、
  ineg/lneg/fneg、int シフト（ishl/ishr/iushr）、
  iand/land/ior/lor/ixor/lxor、i2l/l2i、i2b/i2c/i2s、lcmp、
  dup 系と swap、iinc は HW。

（解釈はここでは行わない。上記は配送の実測事実の集計である。）

## スタック準備の全件監査（机上、全256ケース）

方法: 生成ケース表（`src/sweep21/jz_sweep_cases.h`。`src/sweep2/` 版と
の差分は 0x5B の1件のみであることを diff で確認済み）について、各
バイトコードが JVM 仕様上オペランドスタックから読み取る最小スロット数
（long/double は2スロット）と、prep が積むスロット数を機械照合した
（スクリプト: `hidden_files/audit_stack_prep.py`）。

- 監査の妥当性確認: 同じ監査を v2 の表にかけると、実機で停止が実証
  された **0x5B dup_x2 の不足（必要3 / prep 2）を正しく検出**した。
- 現行（v2.1）の表: 照合可能な202件について **不足ケースはゼロ**。
  残り54件（0xCA breakpoint、0xCB–0xFD 未割当、0xFE/0xFF impdep）は
  仕様上のオペランド要求が定義されないため照合対象外。
- **0x97 dcmpl: 必要4スロット（double×2）/ prep 4スロット（W4）で
  充足している**。v2 の 0x5B で起きた「prep 不足 → jstack 基底の下への
  アクセス」という機序は 0x97 には当てはまらない。
- 注記: putstatic（0xB3）/ putfield（0xB5）/ invoke 系は値や引数の
  スロット数が型・記述子依存であり、本ケース表では定数プール index 0
  （未解決）のため一意に定まらない。これらは仕様上の最小値
  （putstatic 1、putfield 2、invokevirtual 等 1）で照合し充足している。
  最悪値での照合は型が定まらない以上できない、というのが監査の限界
  である。

## 0x97 で止まった件（確定と推測）

### 確定した点

- summary の最終行は `CASE op=0x97 name=dcmpl launching` で、0x97 の
  結果行も TALLY も無い。
- detail に 0x97 の子の痕跡は一切無い（0x96 の完結したログのまま）。
  子は detail を CREATE_ALWAYS で開き書込みごとに flush する設計
  のため、0x97 の子が最初の1行でも書いていれば detail は書き換わって
  いたはずだが、書き換わっていない。
- result は 9バイト全て 0x00。親が書くセンチネル `PENDING\r\n` も
  9バイトだが、その文字列としては読み取れず、子の STAGE マーカーも
  読み取れない。到達段階は result から判別できない。
- ユーザーの証言（2026-12-07）: 「0x97 のところでは固まったように
  見えたが、右のバーは生きていた。途中でユーザーが自分で止めた」。
- 監査の通り、0x97 の prep 不足は無い（上記）。

### 推測・切り分け（断定しない）

- **親プロセス全体のハードハングという線は弱い**。UI（右のバー）が
  応答していたという証言と、ユーザー自身が途中で止めたという証言に
  より、結果行が無いことは「親が20秒のタイムアウトを迎える前に
  ユーザーが終了した」ことでも説明がつく。ユーザーがどれだけ待った
  かは証拠からは分からない。
- 子が BXJ の中で戻らなかった可能性（例: Jazelle 状態のデータ
  アボートが WinCE 例外として表面化せず止まる、という v2 失敗分析で
  挙げた未測定領域）は残るが、今回の3ファイルにその積極的な証拠は
  無い。むしろ detail に CHILD START すら残っていない点は、BXJ 以前
  （子の起動〜初期化の段階）で進まなかった可能性や、停止操作時に
  書き込みが失われた可能性も示唆し、証拠では絞れない。
- dcmpl は double 比較の最初のケースである。同セッションで float
  比較（fcmpl/fcmpg）は正常に HANDLER 配送された。dcmpl の配送が
  異なるかどうかは未測定であり、v2.2 が 0x97 を最初の対象ケースと
  して再試行することで、その点自体が再測定される。

結論: 0x97 停止の直接原因は特定できない。prep 不足の機序は監査により
否定でき、親のハードハング線はユーザー証言により弱まった、という
範囲が到達点である。

## 次のステップ

未確定の 0x97–0xFF（105件）専用の v2.2 を用意した
（[reports/sweep-v22-build.md](sweep-v22-build.md)）。監査で不足が
無かったため prep の変更は無く、変更点は対象範囲と版表記のみ。
