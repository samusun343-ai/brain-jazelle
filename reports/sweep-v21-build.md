# JzSweep v2.1 ビルド報告

v2 の実機実行が最初のケース op=0x5B（dup_x2）で止まった件
（分析: [reports/sweep-v2-failure-analysis.md](sweep-v2-failure-analysis.md)）
への対処として、設計・実装側で確定した欠陥3点を修正した v2.1 を
ビルド・検証・パッケージ化した。実機実行はしていない。

## 成果物

- パッケージ: `packages/jzsweep-v21.zip`
  （sha256 `1e737673…62d`、展開形 `packages/JzSweepV21/` =
  README-jzsweep-v21.txt + アプリ/JzSweepV21/{AppMain.exe, AppMain.blr,
  index.din} + src 一式）
- ソース: `src/sweep21/`、ビルド出力: `build/sweep21/`
  （AppMain.exe 37,888 B、sha256 `057eb32d…a28c`）

## v2 からの変更点（4点、いずれも最小限）

1. **dup_x2 のスタック準備を修正**（jz_sweep_gen.py）:
   prep を I2（2スロット）から I3（3スロット）へ。dup_x2 は JVM 仕様上
   最低3スロットを読み取るため、v2 の準備では jstack 基底の下
   （確保領域の4バイト下）にアクセスが届きうる状態だった。生成
   ケース表の差分は op=0x5B の1行のみ（prep `{0x04,0x05},2` →
   `{0x04,0x04,0x04},3`）であることを diff で確認した。0x5B–0xFF の
   残り164件は机上照合で仕様上の必要スロット数を満たすことを
   確認済み（分析報告 §1.5）。
2. **ウォームアップ追加**: 親は対象範囲の前に op=0x00（nop、v1 で
   実証済み）を1ケース実行する。+0x410 の吸収とハーネス全体の
   健全性確認を兼ね、対象ケース固有の問題と切り分けられる。
   ウォームアップのケース行も summary に記録され、TALLY は
   ウォームアップを含む166件分になる（全域マップ結合時は op=0x00
   行を v1 の行で置き換える旨を README に明記）。
3. **親の進捗行**: 親は各ケースの子を起動する前に summary へ
   `CASE op=0xNN name=<name> launching tick=0x........` を書く
   （ログは書込みごとに flush）。親が待ちの途中で止まっても、
   実行中だったケースが summary に残る。
4. **子の段階マーカー**: 子は config 書込み直後と exec_jazelle
   復帰直後に、結果ファイル（固定名）へ `STAGE op=0xNN
   config_written / returned status=<dec>` を上書きする。親は
   NORESULT 記録時に結果ファイルの内容（最大48文字、非表示文字は
   `.` 化）を `raw=` として summary 行に併記する。これにより、
   子が戻れなくなった場合でも到達段階（PENDING のまま =
   config 書込み前／STAGE config_written = BXJ の中／STAGE
   returned = 復帰後）が summary から読み取れる。

進入 asm・スタブ生成物は v2 とバイト同一（cmp で確認）。ケース行と
TALLY 行の形式は v1/v2 と同一で、追加されるのは CASE 進捗行と
NORESULT 行の raw= だけ。実行中に新規作成されるファイルは v2 と
同じ3件のまま（ファイル数は増やしていない）。

## 検証結果（v2 と同水準）

- PE: Machine 0x01C2 / Subsystem 9 / ImageBase 0x10000 /
  Entry RVA 0x11E0 / 5 セクション（全て v2 と同値）。
- 輸入: COREDLL.dll のみ16件・全て序数輸入、関数名の集合は v2 と
  完全一致（追加した進捗行・マーカー処理も既存の輸入のみで実装、
  新規輸入なし）。
- 命令バイト走査（exe 全体、v2 と同値）: BXJ r12 = 2件、
  JMCR 書込み = 2件、JPR 書込み = 2件、JIDR 読み = 1件、
  JMCR 読取り = 0件、JOSCR 読み/書き = 0件、
  スタブプロローグ = 264件。
- blr verify: True。再ビルドで exe/blr とも同一ハッシュになることを
  確認（2回ビルドして sha256 一致）。
- 生成物の同一性: jz_stubs_gen.s と jz_sweep_asm.s は v2 とバイト
  同一。jz_sweep_cases.h の差分は op=0x5B の1行のみ。
- パッケージ収録物はビルド出力・ソースとバイト一致（zip を展開して
  照合済み）。index.din は v2 パッケージ収録分と同一（空ファイル）。

## 残っている問題

- 実機実行は未実施。v2 の停止の直接原因は特定できていない
  （分析報告 §3）ため、v2.1 で同じ箇所が再現しない保証はない。
  ただし再現した場合は、ウォームアップの成否・CASE 進捗行・
  STAGE マーカー・raw= の組み合わせで、停止箇所が v2 のときより
  細かく切り分けられる設計にしてある。
- README には、途中で止まった場合は summary に加えて result と
  detail も戻すよう明記した。
