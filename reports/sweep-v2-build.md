# JzSweep v2 パッケージ 設計・ビルド報告

作成: 2026-12-07
前提: v1 は実機で op 0x00–0x5A の 91 ケースまで完了したが、ケースごとのファイル作成（合計 500 超ファイル）により SD カード（exFAT）のアプリフォルダのディレクトリエントリに破損が発生して実行が止まった（`reports/sweep-v1-realdevice-results.md`）。カードはユーザーが chkdsk で修復済み（不良セクターなし）。v2 はその反省に基づく作り直しで、対象は未実行の 165 ケースのみ。

## 成果物

- パッケージ: `packages/jzsweep-v2.zip`（sha256 `227edca3…d836`、展開形 `packages/JzSweepV2/`、README-jzsweep-v2.txt + アプリ/JzSweepV2/{AppMain.exe, AppMain.blr, index.din} + src 一式）
- AppMain.exe: 35,840 bytes、sha256 `374d6ca3…e766`
- AppMain.blr: sha256 `4ee56581…f0`、blr_build の verify: True
- ソース: `src/sweep2/`（probe_sweep2.c、jz_sweep_asm.s、jz_table_gen.py、jz_sweep_gen.py、生成物 jz_sweep_cases.h / jz_stubs_gen.s、wincedef.h、build_sweep2.sh）。ビルド出力は `build/sweep2/`。

## v1 との差分

変更は「対象範囲」「ファイル I/O」「summary ヘッダの版表記」だけに限定した。進入ハーネス（jz_sweep_asm.s）、ケース生成器（jz_sweep_gen.py）と生成ケース表、ハンドラ表生成器、wincedef.h は v1 とバイト同一（diff で確認済み）。ケースの準備列・オペランド・安全設計（分岐/switch の着地点閉じ、ゼロ割り回避、配列参照の限定、ret の飛び先閉じ）も v1 から無変更。分類方法・分類カテゴリ（HANDLER / HW / SPECIAL / OTHER / NOHIT / FAULT / TIMEOUT / NORESULT）も同一。

1. **対象範囲**: ランチャのループ開始を op 0x5B に変更し、0x5B–0xFF の 165 ケースだけを実行する。0x00–0x5A は再実行しない。子の起動引数チェックも 0x5B–0xFF に制限した。
2. **ファイル I/O**: ケース別ファイルを全廃し、固定名 3 ファイル方式へ変更（下記）。
3. **summary ヘッダ**: 先頭行が `==== JzSweep v2 START ====`、2 行目が `cases=165 ops=0x5B-0xFF timeout_ms=20000`、終了行が `==== JzSweep v2 DONE ====` になる（v1 は v1 表記と `cases=256`）。ケース行と TALLY 行の形式は v1 と完全に同一（後述）。

## ファイル数を抑えた設計（具体的な仕組み）

実行全体を通して SD 上に新規作成されるファイルは次の **3 つだけ**である:

| ファイル | 書き手 | 使い方 |
|---|---|---|
| `jzsw_summary.txt` | 親 | 起動時に 1 回だけ作成。以後はケースごとに 1 行追記し逐次 flush（v1 と同じ。途中停止でも結果が残る） |
| `jzsw_result.txt` | 子（結果伝達） | 固定名を毎ケース CREATE_ALWAYS で上書き。ケース別ファイルは作らない |
| `jzsw_detail.txt` | 子（詳細ログ） | 固定名を毎ケース CREATE_ALWAYS で上書きするローテーション。最後に実行したケースの詳細だけが残る |

- ディレクトリエントリの増減は実行開始時の 3 件だけで、以後は既存ファイルへの上書き（内容とサイズの変更）のみが繰り返される。v1 のようにケース数に比例してエントリが増えることはない。
- 固定名の使い回しによる「前ケースの結果の誤読」を防ぐため、親は子を起動する前に `jzsw_result.txt` へセンチネル（`PENDING`）を書き込む。子終了後、親は読み取った行が `op=0xNN` 形式で対象ケースの op と一致し `class=` を含むことを検証してから summary に取り込む。センチネルのまま、空、op 不一致の場合は NORESULT として記録する（v1 で「結果ファイル無し」が NORESULT だったのと意味的に等価）。
- ソースレベルの確認: バイナリ内の CreateFileW 使用箇所は上記 3 ファイル名に対してのみ（summary の作成、result のセンチネル書き込み/読み取り/子の上書き、detail の子の上書き/追記再オープン）。ケース番号からファイル名を生成していた v1 の `make_num_name` は v2 では削除した。
- なお BER がフォルト時に書くログは BER フォルダ（`\Storage Card\BER\`）側の話で、本パッケージのアプリフォルダには影響しない。

## summary 行形式の互換性

- ケース行は v1 とバイト形式まで同一: `op=0xNN name=<name> class=<CLASS> entry=<dec|-> status=<dec> hits=<csv|-> exit=0xXXXXXXXX`（子の結果行を生成する `log_result_line` と親の集約処理は無変更）。TALLY 行も同一形式。
- 変わるのはヘッダ/フッタ行（版表記とケース数）だけであり、ケース行そのものに変換は不要。v1 の 91 行と v2 の 165 行を op 順に並べれば全域マップになる（TALLY は両者の合計を別途計算する）。

## ケース数 165 の内訳（op 0x5B–0xFF、生成ケース表から集計）

| 区分 | 範囲 | 件数 |
|---|---|---|
| スタック操作（dup_x2, dup2, dup2_x1, dup2_x2, swap） | 0x5B–0x5F | 5 |
| 算術・論理（iadd–lxor） | 0x60–0x83 | 36 |
| iinc | 0x84 | 1 |
| 型変換（i2l–i2s） | 0x85–0x93 | 15 |
| 比較（lcmp, fcmpl, fcmpg, dcmpl, dcmpg） | 0x94–0x98 | 5 |
| 条件分岐 int（ifeq–if_icmple） | 0x99–0xA4 | 12 |
| 条件分岐 ref（if_acmpeq, if_acmpne） | 0xA5–0xA6 | 2 |
| 制御（goto, jsr, ret, tableswitch, lookupswitch） | 0xA7–0xAB | 5 |
| リターン（ireturn–return） | 0xAC–0xB1 | 6 |
| フィールド・invoke（getstatic–invokedynamic） | 0xB2–0xBA | 9 |
| オブジェクト・配列・その他（new, newarray, anewarray, arraylength, athrow, checkcast, instanceof, monitorenter, monitorexit, wide, multianewarray, ifnull, ifnonnull, goto_w, jsr_w） | 0xBB–0xC9 | 15 |
| breakpoint | 0xCA | 1 |
| 未割当 res_XX | 0xCB–0xFD | 51 |
| impdep1, impdep2 | 0xFE–0xFF | 2 |
| **合計** | | **165** |

未割当域も v1 と同様に試行対象に含む（ハンドラ表は全 256 エントリを持つため、未割当域への配送有無自体が測定になる）。対象外にしたケースは無い。

## 検証（静的実測）

- ツールチェーン: clang-19 → ld.lld-19 -r → pe-link47 → blr_build（確立済みチェーン、v1 と同一手順）。
- PE: Machine 0x01C2 / Subsystem 9（CE GUI）/ ImageBase 0x10000 / Entry RVA 0x11E0 / 5 セクション（全て v1 と同値）。
- 輸入: COREDLL.dll のみ 16 件・全て序数輸入で、関数集合は v1 と完全一致（CreateFileW, WriteFile, ReadFile, FlushFileBuffers, CloseHandle, SetFilePointer, CreateProcessW, WaitForSingleObject, TerminateProcess, GetExitCodeProcess, GetLastError, GetTickCount, GetModuleFileNameW, GetCommandLineW, ExitThread, VirtualAlloc）。v2 で追加したセンチネル処理も既存の輸入だけで実装しており、新規輸入は無い。
- 命令バイト走査（exe 全体、v1 と同値）: BXJ r12 = 2 件、JMCR 書込み = 2 件、JPR 書込み = 2 件、JIDR 読み = 1 件、JMCR 読取り = 0 件、JOSCR 読み/書き = 0 件、スタブプロローグ = 264 件。
- AppMain.blr は verify: True。再ビルドで exe/blr とも同一ハッシュになることを確認。パッケージ収録の exe/blr/src はビルド出力・ソースとバイト一致（zip を展開しての照合も実施）。
- 生成物の同一性: jz_sweep_cases.h と jz_stubs_gen.s は v1 の生成物とバイト同一（同じ生成器を使っているため、165 ケースの準備列・オペランドは v1 が 0x5B 以降に使うはずだったものと完全一致する）。

## 残っている問題

- 実機実行は未実施。所要時間はケースごとの子プロセス起動に支配されるため机上では確定できない（README には目安として数分程度と記載。165 ケース × 20 秒タイムアウトが理論上の上限だが、通常ケースは v1 実績から短時間で終わる想定）。
- 詳細ログは固定名ローテーションのため、残るのは最後のケース分だけである。ケース行と hits/status は summary に全件残るので分類の精査は summary で可能だが、特定ケースのレジスタダンプが要る場合は、その op だけを対象にした再測定が別途必要になる（設計上の意図的なトレードオフ）。
- v2 の最初のケース（0x5B）では、実機の電源投入後初めての進入になる場合は +0x410（idx 260）を 1 回踏む可能性がある。asm 側の自動再試行で吸収され、分類には入れない（v1 の op 0x00 と同じ扱い）。
- FAULT が出たケースの内訳（例外コード・PC・PSR の J ビット）は BER ログ側の回収が必要（README に併記済み）。
