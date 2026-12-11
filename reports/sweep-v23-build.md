# JzSweep v2.3 ビルド報告

v2.2 の実機実行（`results/jzsweep-v22-realdevice-2026-12-08/`）で
op 0x00–0xFE が確定し、最後の 0xFF（impdep2）だけが未測定として
残った（統合判定: [reports/sweep-full-map.md](sweep-full-map.md)）。
本版は 0xFF 専用のミニパッケージとして、その1件だけを再測定する。
実機実行はしていない。

## 成果物

- パッケージ: `packages/jzsweep-v23.zip`
  （sha256 `0903e659…d841b8c`、45,729 B、展開形 `packages/JzSweepV23/` =
  README-jzsweep-v23.txt + アプリ/JzSweepV23/{AppMain.exe, AppMain.blr,
  index.din} + src 一式）
- ソース: `src/sweep23/`、ビルド出力: `build/sweep23/`
  （AppMain.exe 37,888 B、sha256 `a769ec3f…fe73cda`、
  AppMain.blr sha256 `f182d0c5…24f5a`）

## v2.2 からの変更点

1. **対象範囲**: op 0xFF の1ケースのみ（`SW_FIRST_OP 0xFF`、
   `SW_NUM_CASES 1`）。ウォームアップ（op=0x00）と合わせて
   全2ケースで、所要時間は数十秒の想定（0xFF の子が制限時間
   20 秒いっぱいまで終わらない場合でも、親が TIMEOUT として
   記録して全体が終了する）。
2. **版表記**: summary ヘッダ/フッタとケース行の版表記を v2.3 に
   更新（`cases=1 ops=0xFF warmup=op0x00`）。TALLY は
   ウォームアップを含む2件分になる。
3. **prep・ケース表・進入 asm の変更は無し**。コード差分は
   上記の範囲定義・版表記とコメントのみで、diff で全量確認した。
   子の引数チェック（`ci == 0 || ci >= SW_FIRST_OP`）も範囲定義の
   変更だけで op 0 と op 0xFF のみを受け付ける形になる。
4. **README**: 「ケースは2件のみ・短時間で終わる」ことと、
   「実行中は画面が固まって見えるが正常である」旨を明記した
   （v2.2 実行時にユーザーが画面フリーズを理由に手動終了した
   経緯への対応）。

ケース表（jz_sweep_cases.h）・生成スタブ（jz_stubs_gen.s）・
進入 asm（jz_sweep_asm.s）・生成器・wincedef.h は v2.2 と
バイト同一（生成器を再実行した生成物同士を cmp で確認）。
ウォームアップ（op=0x00 先頭）、CASE 進捗行、STAGE マーカー、
固定名3ファイル方式、分類方法、ケース行形式は v2.2 踏襲。

## v2.2 実行で 0xFF について残った記録（事実）

- summary の最終行は `CASE op=0xFF name=impdep2 launching` で、
  0xFF の結果行は無い（TALLY も無い）。
- 子の detail は「STEP: config written, before BXJ」まで、
  result は「STAGE op=0xFF config_written」まで記録された。
- ユーザーは画面が固まったため途中で実行を終了した（証言）。
- 以上から言えるのは「子は BXJ 進入直前まで到達し、その後は
  結果を残さなかった」までで、0xFF の class / entry は未測定。
  本報告でも推測で埋めない（sweep-full-map.md と同じ扱い）。

## 検証結果（従来水準、全項目パス）

- PE: Machine 0x01C2 / Subsystem 9 / ImageBase 0x10000 /
  Entry RVA 0x11E0 / 5 セクション / サイズ 37,888 B
  （v2.2 と全て同値）。
- 輸入: COREDLL.dll のみ16件・全て序数輸入、関数集合は v2.2 と
  完全一致（新規輸入なし。IAT アドレスは文字列長の変化に伴い
  一律 0x24 ずれている）。
- 命令バイト走査（`hidden_files/verify_sweep_exe.py`、v2.2 の
  exe でも同値を実測）: BXJ r12 = 2、JMCR 書込み = 2、
  JPR 書込み = 2、JIDR 読取り = 1、JMCR 読取り = 0、
  JOSCR 読み/書き = 0、スタブプロローグ = 264。
- blr verify: True（生成時および単体再導出の両方で確認し、
  再導出した blr がビルド出力とバイト一致）。
- 再ビルドで exe/blr とも同一ハッシュになることを確認
  （2回ビルドして sha256 一致）。
- パッケージ収録物はビルド出力・ソースとバイト一致
  （zip を展開して全ファイル照合済み）。index.din は従来
  パッケージ収録分と同一（空ファイル）。

## 残っている問題

- 実機実行は未実施。v2.2 で 0xFF の子が BXJ 進入後に結果を
  残さなかった直接原因は特定できていないため、本版でも同じ
  停止が再現する可能性は残る。再現した場合は、CASE 進捗行・
  STAGE マーカー・raw= の組み合わせで停止段階を切り分けられる
  設計は維持している。本版は2ケースのみのため、再現しても
  ユーザーの手間は最小で済む。
