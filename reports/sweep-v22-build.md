# JzSweep v2.2 ビルド報告

v2.1 の実機実行が op=0x97（dcmpl）で止まった件（判定:
[reports/sweep-v21-realdevice-results.md](sweep-v21-realdevice-results.md)）
を受け、未確定の残範囲 op 0x97–0xFF（105ケース）専用の v2.2 を
ビルド・検証・パッケージ化した。実機実行はしていない。

## 成果物

- パッケージ: `packages/jzsweep-v22.zip`
  （sha256 `18d8fdab…a8f6ef`、41,066 B、展開形 `packages/JzSweepV22/` =
  README-jzsweep-v22.txt + アプリ/JzSweepV22/{AppMain.exe, AppMain.blr,
  index.din} + src 一式）
- ソース: `src/sweep22/`、ビルド出力: `build/sweep22/`
  （AppMain.exe 37,888 B、sha256 `1336e37c…43ba`、
  AppMain.blr sha256 `5af570fc…3da7`）

## v2.1 からの変更点

1. **対象範囲**: op 0x97–0xFF の105ケースのみ（`SW_FIRST_OP 0x97`、
   `SW_NUM_CASES 105`）。0x00–0x96 は v1（0x00–0x5A）と v2.1
   （0x5B–0x96）で確定済みのため再実行しない。0x97 は最初の対象
   ケースとして再試行される。
2. **版表記**: summary ヘッダ/フッタとケース行の版表記を v2.2 に
   更新（`cases=105 ops=0x97-0xFF warmup=op0x00`）。TALLY は
   ウォームアップを含む106件分になる。
3. **prep の変更は無し**。全256ケースのスタック準備監査
   （判定報告参照。スクリプト `hidden_files/audit_stack_prep.py`）で、
   照合可能な202件に不足ケースはゼロだった。特に 0x97 dcmpl は
   必要4スロット（double×2）に対し prep 4スロット（W4）で充足して
   おり、v2 の 0x5B で実証された prep 不足の機序は 0x97 に
   当てはまらない。監査は v2 の表に対しては既知の 0x5B 不足を
   正しく検出しており、監査方法自体の妥当性も確認済み。
   なお putstatic / putfield / invoke 系は型・記述子依存で最悪値が
   定まらない（定数プール index 0 で未解決）ため、仕様上の最小値で
   照合して充足している。これ以上の prep 変更は根拠が無いため
   行っていない。

ケース表・生成器・進入 asm・wincedef.h は v2.1 とバイト同一
（diff / cmp で確認）。probe のコード差分は上記の範囲定義・版表記と
コメントのみ。ウォームアップ（op=0x00 先頭）、CASE 進捗行、STAGE
マーカー、固定名3ファイル方式、分類方法、ケース行形式は v2.1 踏襲。

## ケース数 105 の内訳（op 0x97–0xFF）

| 区分 | 範囲 | 件数 |
|---|---|---|
| 比較の残り（dcmpl, dcmpg） | 0x97–0x98 | 2 |
| 条件分岐 int（ifeq–if_icmple） | 0x99–0xA4 | 12 |
| 条件分岐 ref（if_acmpeq, if_acmpne） | 0xA5–0xA6 | 2 |
| 制御（goto, jsr, ret, tableswitch, lookupswitch） | 0xA7–0xAB | 5 |
| リターン（ireturn–return） | 0xAC–0xB1 | 6 |
| フィールド・invoke（getstatic–invokedynamic） | 0xB2–0xBA | 9 |
| オブジェクト・配列・その他 | 0xBB–0xC9 | 15 |
| breakpoint | 0xCA | 1 |
| 未割当 res_XX | 0xCB–0xFD | 51 |
| impdep1, impdep2 | 0xFE–0xFF | 2 |
| **合計** | | **105** |

## 検証結果（v2.1 と全項目一致）

- PE: Machine 0x01C2 / Subsystem 9 / ImageBase 0x10000 /
  Entry RVA 0x11E0 / 5 セクション（v2.1 と同値）。
- 輸入: COREDLL.dll のみ16件・全て序数輸入、関数集合は v2.1 と
  完全一致（新規輸入なし）。
- 命令バイト走査（exe 全体、検証スクリプト
  `hidden_files/verify_sweep_exe.py`。v2.1 の exe でも同値を実測）:
  BXJ r12 = 2、JMCR 書込み = 2、JPR 書込み = 2、JIDR 読取り = 1、
  JMCR 読取り = 0、JOSCR 読み/書き = 0、スタブプロローグ = 264。
- blr verify: True。再ビルドで exe/blr とも同一ハッシュになることを
  確認（2回ビルドして sha256 一致）。
- 生成物: jz_sweep_cases.h と jz_stubs_gen.s は v2.1 の生成物と
  バイト同一（生成器が同一のため）。
- パッケージ収録物はビルド出力・ソースとバイト一致（zip を展開して
  照合済み）。index.din は従来パッケージ収録分と同一（空ファイル）。

## 残っている問題

- 実機実行は未実施。0x97 停止の直接原因は特定できていないため、
  v2.2 の最初の対象ケース（0x97）で同じ停止が再現する可能性は
  残る。再現した場合は、ウォームアップの成否・CASE 進捗行・
  STAGE マーカー・raw= の組み合わせで停止段階を切り分けられる
  設計は v2.1 から維持している。
- README には、止まって見える場合もケースごとの制限時間（20秒）
  経過で自動的に次へ進む設計である旨と、BER 登録が失敗する場合は
  リセット後に登録し直す手順を明記した（v2.1 実行時のユーザー
  証言・運用実感への対応）。
