# JzAll v1 ビルド報告 — 全項目を測り直す単一アプリ

作成: 2026-12-09（ビルドのみ。実機実行はしていない）

- パッケージ: `packages/jzall.zip`（sha256 `1e82e1aaa3f233afeb89d6089563a1e3ee57dba5501430abcf9e48d5069e1974`、展開形 `packages/JzAll/`、README-jzall.txt 付き）
- ソース: `src/jzall/`（probe_jzall.c、jz_all_cases.h、jz_sweep_cases.h、jz_all_asm.s、wincedef.h、生成スタブ、生成器、build_jzall.sh）
- ビルド出力: `build/jzall/AppMain.exe`（71,168 バイト、sha256 `e72e687eef91d124629e51c4b5fe62e924c1b0a487d154b095ef7be8f40657cf`）+ AppMain.blr（sha256 `6478c7a24a7a1465b316197ce178690ab405e80ed9998fa59f18fca066c64386`）

## 背景と目的

ユーザーの指示（2026-12-09）: 「一度全部図りなおすための1つのアプリを作成して。(brain-jazelleの資料がごちゃ混ぜすぎて情報がまとまり切っていない。)」

これまでの測定は JzSweep 系（全域分類）、JzExtra（未測定項目バッチ）、JzFF 系（0xFF 機序）と別アプリに分かれていた。JzAll はそれらを 1 つの実行ファイルに統合し、1 回の実機セッションで全項目を測り直す。再測定で得た結果が、今後の仕様情報の正本（repo/specs/latest/jazelle-scrapbox-fixed.txt）への反映の入力になる。

## 基盤と設計判断

基盤は確立済みハーネスの統合で、新規の進入方式は作っていない:

- 子プロセス分離（ケースごとに独立した子、進入は各 1 回）、固定名 4 ファイル（jzall_summary.txt / jzall_result.txt / jzall_detail.txt / jzall_hb.txt）。ケース別ファイルは作らない（JzSweep v1 の SD 破損の教訓）。
- 進入 asm・記録スタブ・スイープケース表は JzSweep v2.3 / JzExtra / JzFF v2 と同一部品（後述の同一性検証）。JzAll の追加は CP14 アクセサ 4 本（項目6 用）と、ケース表・親計画・0xFF モニター v3 のみ。
- 分類定義は JzSweep と同一（HANDLER / HW / SPECIAL / OTHER / NOHIT / FAULT / TIMEOUT / NORESULT）。CP14 読取り成功は RETURNED、0xFF 捕捉は CAPTURED / CAPTURE_FAIL を使う。
- 親タイムアウト: 通常ケース 20 秒、0xFF ケース 30 秒。タイムアウトした子は TerminateProcess 後に最大 5 秒だけ待って次へ進む（楔になった子がバッチ全体を止めない）。

### JzExtra / JzFF からの吸収と変更

1. **regdump の全ケース統合**: JzExtra では代表ケースのみだった進入時レジスタ記録を、全スイープケース（512 件）と regdump 指定の追加ケースで常時行う。子が結果行に続けて全ヒットの HIT ブロック（idx / java_pc / cpsr / r0–r12 / saved_lr / スタック相対ワード）を書き、親が summary へインデント付きで転記する。ファイル数は増やさない。親の結果読み取り上限は 32KB に拡大した。
2. **FP=1 は全域スイープ化**: JzExtra の FP=1 スポットチェック 8 件は、FP=1 での全 256 opcode スイープ（512 件計画の後半）に吸収した。結果行の jmcr= で FP=0 と区別し、親は jmcr= の照合まで行う（取り違え防止）。
3. **JzCvCheck の吸収**: 電源サイクル直後の +0x410 確認は、計画先頭の startup 2 件（新規子プロセスでの初回進入 x2、結果行に cv410= と jidr=）に吸収した。電源投入直後に JzAll を最初に起動した場合に限り電源サイクル跨ぎの判定になる旨を README に明記した（手順は任意）。
4. **0xFF モニター v3（無条件発動）**: JzFF v2 の判定で「復帰フラグが進入直後の最初のサンプルで既に 1 で、フラグ依存の発動条件は使えない」ことが確定したため、JzAll のモニターはワーカー側メモリ（stage / entered / returned 等のフラグ類）を一切持たず・読まない。判断材料は (a) ワーカー生成からの経過時間と (b) GetExitCodeThread による生存確認（カーネル側の状態）のみ。経過 4 秒時点でワーカーが生きていれば無条件に捕捉する（SuspendThread → GetThreadContext → ResumeThread を 400ms 間隔で 2 回）。ハートビートも alive=（GetExitCodeThread 由来）だけを記録する。モニター上限 25 秒、捕捉後も継続、子の終了は親に委ねる点は v2 と同じ。
5. **CP14 アクセスの新規追加**: 従来プローブは設計規則として JMCR/JPR/JOSCR の読取りと JOSCR 書込みを含めなかった。JzAll では項目6 として、隔離した子プロセスでのみ実行する専用ケースで測定する（命令走査の期待値が従来と変わる。後述）。
6. **ストア系の観測チャネル**: ストアケースでは実行後の配列バッファ先頭 16 ワードを ARRAY 行として結果に残し、書込み先レイアウトをメモリ像で判定できるようにした（従来は未測定）。

## ケース一覧（全 590 件）と項目対応

親の起動順（summary の SECTION 順）:

| SECTION | 件数 | 内容 |
|---|---|---|
| startup | 2 | 追加ケース 0–1: 初回進入 x2（+0x410 発火有無、JIDR 記録） |
| sweep_fp0 | 256 | 全 opcode、JMCR=0x20000001 |
| sweep_fp1 | 256 | 全 opcode、JMCR=0x60000001（FP=1） |
| extra | 66 | 追加ケース 2–67（下記） |
| cp14_access | 5 | 追加ケース 68–72 |
| write_order | 2 | 追加ケース 73–74 |
| ff_mechanism | 3 | 0xFE 制御 / 0xFF 単独 / HW 後の 0xFF（最後尾） |
| 合計 | 590 | |

### 項目 → ケース対応表

| 測定項目 | ケース |
|---|---|
| 1. 起動直後チェック（CV・JIDR） | startup_first_entry / startup_second_entry（全ケースの detail にも JIDR を記録） |
| 2. 全256 分類（FP=0）+ HANDLER 進入時レジスタ | sweep 0–255（全件 HIT ブロック付き） |
| 3. 全256 分類（FP=1） | sweep 256–511（結果行 jmcr=0x60000001） |
| 4a. ゼロ除算 | idiv_zero / irem_zero / ldiv_zero / lrem_zero（対照: *_norm 4 件） |
| 4b. 除算オーバーフロー（新規） | idiv_ovf / irem_ovf（INT_MIN÷−1 系）、ldiv_ovf / lrem_ovf（LONG_MIN÷−1 系）。被除数は iconst_m1 のシフトで構成 |
| 4c. arraylength の null | arraylength_null（local0=0、regdump） |
| 4d. iaload の null / 範囲外 | iaload_null / iaload_oob（長さ4に idx 9） |
| 4e. aastore の null / 範囲外 | aastore_null / aastore_oob（ハンドラ配送 opcode にハード側の事前検査があるか） |
| 4f. 各型ロードの null | baload_null / caload_null / saload_null / laload_null / faload_null / daload_null / aaload_null |
| 4g. 各型ロードの範囲外 | baload_oob / caload_oob / saload_oob / laload_oob / faload_oob / daload_oob / aaload_oob（長さ4に idx 9。検査を通過しても要素アドレスは 256 バイトバッファ内） |
| 5a. ロードの要素レイアウト | iaload_typed_0/1、baload_0/1/4、caload_0/1/3、saload_2/6、laload_0/1、faload_0/1、daload_0/1、aaload_0/1（型判定用配列） |
| 5b. caload の拡張方式（新規） | caload_5（半ワード 0x99AA）/ caload_7（0xDDEE）。0x8000 以上でゼロ拡張か符号拡張かを判別 |
| 5c. ストアの書込みレイアウト（新規） | iastore_idx1 / lastore_idx1 / bastore_idx4 / castore_idx1 / sastore_idx1 / fastore_idx1 / dastore_idx1（実行後 ARRAY 行で判定） |
| 5d. arraylength（正常 / 負 / 0） | arraylength_norm / neglen_arraylength / arraylength_zero |
| 5e. 負の長さの範囲検査 | neglen_iaload_0 / neglen_iaload_3 |
| 5f. 長さ 0 の範囲検査（新規） | iaload_zerolen |
| 5g. 負のインデックス（新規） | iaload_negidx / baload_negidx（bipush −1） |
| 6. CP14 ユーザーモードアクセス | cp14_read_jidr（対照）/ cp14_read_jmcr / cp14_read_jpr / cp14_read_joscr / cp14_write_joscr（書込み後、通常進入まで行う） |
| 7. 書込み順序 | order_std_jpr_jmcr / order_rev_jmcr_jpr |
| 8. 0xFF 機序 | ff 0: control_fe / ff 1: ff_only / ff 2: ff_after_hw（最後尾、無条件発動捕捉） |
| 9. 専用エントリ進入時の横断記録 | 項目4の全ケースに regdump を付け、+0x400/+0x404 進入時の r5 下位ビットを含む全レジスタを HIT ブロックで記録 |

### 除外した項目と理由

- **Jazelle 状態でのデータアボートを狙うケース（旧 E4b 領域）**: 入れていない。旧ライン観測でデバイス級ハングになった経緯があり、バッチ全体を失うため。未マップ領域へのアクセスを意図的に起こすケースは全ケース通じて無い（範囲外・負値ケースは全て自前バッファの内側に収まる設計）。
- **専用エントリ +0x408 / +0x40C / +0x414 / +0x418 / +0x41C の個別狙撃**: 安全に設計できる発火条件が知られていないため、専用ケースは作っていない。+0x408 の候補だったゼロ除算は項目4a で測定しており、いずれのケースでもし専用エントリ（256–263）へ配送されれば class=SPECIAL と entry= に番号が残るため、発火条件が今回のケース群の中にあれば拾える。+0x414（命令途中のプリフェッチアボート）はバイトコードページのアンマップを要し、E4b 領域に触れるため除外した。
- **JzExtra の FP=1 スポットチェック / regdump 代表ケース**: 項目3（FP=1 全域）と全ケース HIT ブロックに吸収したため、独立ケースとしては含めない（重複）。
- **JOSCR 書込みの値**: 0 のみ（CD=0 / CV=0 が最も無害な値のため）。CD=1 を書くケースは、以降の全ケースの前提（ユーザーモードからの設定書込み可否）を変えてしまうため入れていない。

## 安全設計

- バイトコードバッファの残りは全て ireturn（0xAC）で満たし、分岐・スイッチの飛び先は自前の着地点（位置 200）に閉じた。後方分岐は作らない。
- 配列参照は自前配列か null のみ。範囲外ケースのインデックス 9 は、範囲検査を通過しても要素アドレスが配列バッファ（256 バイト）の内側に収まる（最大でも daload_oob の +80 バイト付近）。
- JMCR 設定から BXJ までの区間にシステムコール・スリープ・ログ書き込みを挟まない（段階マーカーの書込みは設定書込みの前に済ませる。従来ハーネスは設定書込み後にマーカーを書いていたが、JzAll では順序を入れ替え、この区間を進入だけにした）。
- 例外の捕捉は子の終了コードで親が判定する（プロセス内 VEH なし）。BER 登録は任意（README 参照）。

## 検証結果（従来水準、全項目パス）

- **PE**: Machine 0x01C2 / Subsystem 9 / ImageBase 0x10000 / Entry RVA 0x11D0 / 5 セクション（確立済み値と一致）。サイズ 71,168 バイト。
- **輸入**: COREDLL.dll への序数輸入のみ 20 件、名前輸入なし。序数集合は JzFF v2 と完全一致（[6, 168, 170, 171, 173, 175, 493, 496, 497, 516, 517, 519, 524, 530, 535, 537, 544, 553, 1177, 1231]、exe の輸入表から機械確認）。スレッド系 API の序数輸入は無い（実行時解決のため）。
- **命令バイト走査**（verify_sweep_exe.py + JPR 読取りの追加走査）: BXJ 2 / JMCR 書 2 / JPR 書 2 / JIDR 読 1 / スタブプロローグ 264 は従来と同値。**JMCR 読 1 / JPR 読 1 / JOSCR 書 1 / JOSCR 読 1** は JzAll の項目6 用に追加したアクセサ分で、従来プローブの「0 件」から意図的に変わっている（これらを実行するのは cp14_access の隔離した子ケースのみ）。
- **部品の同一性**: jz_stubs_gen.s は JzExtra のものとバイト一致、jz_sweep_cases.h は JzFF v2 のものとバイト一致、jz_all_asm.s は jz_sweep_asm.s との diff が「ヘッダコメント」と「CP14 アクセサ 4 本の追加」のみで、進入部（exec_jazelle / jz_handler_act / jz_exit）は無変更であることを確認した。
- **blr verify**: True。
- **再ビルド同一ハッシュ**: exe / blr とも再ビルドでバイト一致（上記 sha256）。
- **パッケージ照合**: jzall.zip を展開し、収録 exe / blr がビルド出力と、収録ソースが src/jzall とバイト一致することを確認した。
- **コンパイル警告**: -Wall -Wextra で警告なし（.s 編纂時の未使用引数警告のみ、従来と同一）。
- 実機実行はしていない。所要時間の実測値も無いため、README に所要の目安は書いていない（件数 590 件のみ明記）。

## 実機実行手順（README-jzall.txt の要旨）

1. アプリフォルダ内の AppMain.exe を起動し、終わるまで待つ（画面が固まって見えるのは従来どおり異常ではない）。
2. 戻しファイルは 4 つ全て: jzall_summary.txt（本体）/ jzall_result.txt / jzall_detail.txt / jzall_hb.txt。
3. 電源サイクル跨ぎの CV を測りたい場合のみ任意手順: 電源を入れ直し、他の Jazelle 測定アプリを何も実行していない状態で JzAll を最初に起動する。
4. BER 登録は任意。登録する場合は再起動後に登録し直してから実行する。
5. 0xFF ケースは計画の最後尾に固定されている。最後のケースで子が停止したままになっても summary は逐次記録済みのため、本体をリセットしてからファイルを戻せばよい。

## v1 改訂（2026-12-11）: 完了表示の追加

実機実行前にユーザーが選択肢 (a)「先に完了表示を付けてから」を選んだため、親プロセスの終了時に画面へ完了ダイアログを 1 回だけ出す改訂を行った。版は v1 の改訂とし、測定内容・ケース数（590）・ケース構成・ログ形式は一切変えていない。

- **背景**: v1 は完了が summary 末尾の DONE 行でしか分からず、画面には何も出なかった。590 ケースで所要時間の実測も無く、実行中／正常終了／0xFF で停止を画面で区別できなかった（2026-12-05 の JzBoundary で「終わっていると分からず SD を抜いてログが切れた」件の再発防止）。
- **実装**: `launcher()` が全ケース終了後、`log_close()` の直後に `show_done_dialog()` を呼ぶ。表示文は題名「JzAll 完了」、本文「測定が完了しました。ログファイル (jzall_summary.txt 等 4 つ) を回収してください。」、MB_OK。0xFF ケースで子が止まったまま親がタイムアウトして終わる経路でも親は必ずここへ到達するので、完了表示は常に出る。
- **表示方法の判断**: MessageBoxW を序数輸入せず、スレッド系 API と同じ実行時解決（GetModuleHandleW / GetProcAddressW、どちらも実機検証済み序数 1177 / 530 で輸入済み）で引く。根拠は (1) coredll が MessageBoxW を名前で輸出していることが、実機で動作確認済みの BER インストーラ（MessageBoxW を名前輸入し完了ダイアログを表示する）で裏が取れていること、(2) 序数輸入の追加は、万一序数が違えば exe 自体が起動せず測定全体が失われるのに対し、実行時解決なら失敗しても測定とログは無事で表示だけが出ないこと。呼び出しは log_close() の後なので、表示側で何が起きても測定データには影響しない。なお pe-link47 のシード表には MessageBoxW=858 があるが、上記 (2) の理由で使っていない。
- **ソース差分**: probe_jzall.c への追加のみ（show_done_dialog 本体と呼び出し 1 行）。ケース定義・測定コードに差分なし（diff で機械確認）。
- **検証（全項目パス）**: 警告なしコンパイル（.s 編纂時の未使用引数警告のみ、v1 と同一）／PE（Machine 0x01C2、Subsystem 9、ImageBase 0x10000、Entry RVA 0x11D0、5 セクション、71,168 バイト）／輸入は COREDLL.dll への序数輸入のみ 20 件で序数集合が v1 と完全一致（[6, 168, 170, 171, 173, 175, 493, 496, 497, 516, 517, 519, 524, 530, 535, 537, 544, 553, 1177, 1231]、輸入表から機械確認）／命令バイト走査は v1 と同値（BXJ 2 / JMCR 書 2 / JPR 書 2 / JIDR 読 1 / JMCR 読 1 / JPR 読 1 / JOSCR 書 1 / JOSCR 読 1 / スタブプロローグ 264）／blr verify True／再ビルドで exe・blr ともバイト一致／逆アセンブルで解決・呼び出し列（GetModuleHandleW → 名前構築 → GetProcAddressW → NULL・本文・題名・MB_OK で間接呼び出し、解決失敗時はスキップ）を確認／パッケージ展開バイト一致。
- **新しい成果物**: AppMain.exe 71,168 バイト、sha256 `9646cb40fae931355f2a605edcafc3f252329e5e88dcabc457a25494ee02c834`。AppMain.blr sha256 `19695c44bf69dfe8205c3a29e1e580d11e600d1dea2d27b2b19a1ebaee4ecb53`。packages/jzall.zip sha256 `f3caca81c8c544187f6c6771d9e44f64cf259cef9a8b169e0a6c7efd3aa8bcef`。
- **README**: README-jzall.txt の実行方法と「実行中の画面について」に完了ダイアログの説明を反映した（所要時間の目安は実測が無いため書いていない）。
- 実機実行はまだしていない。
