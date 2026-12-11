# JzFF v2 ビルド報告 — バイトコード 0xFF（impdep2）の停止時 PC/PSR 捕捉の再挑戦

作成: 2026-12-09（ビルドのみ。実機実行はしていない）

- パッケージ: `packages/jzff-v2.zip`（sha256 `d2770b81…79a6d`、展開形 `packages/JzFFV2/`、README-jzff-v2.txt 付き）
- ソース: `src/jzff2/`（probe_jzff.c、wincedef.h、jz_sweep_asm.s、jz_sweep_cases.h、生成スタブ、生成器、build_jzff2.sh）
- ビルド出力: `build/jzff2/AppMain.exe`（49,152 バイト、sha256 `8454d3b1…5a224`）+ AppMain.blr（sha256 `63661fe2…0c3c`）

## 背景

JzFF v1 の実機結果の判定（[jzff-realdevice-results.md](jzff-realdevice-results.md)）で、捕捉が一度も発動しなかった理由が確定した。本プローブはその対策版であり、対象は v1 と同じく 0xFF の機序のみ（E4b への拡張はしない）。0xFF の停止自体は通算 4 回再現済みで、プロセス局所の停止であることも確定している（同報告 §7）。

## v1 からの変更点と、その根拠（v1 判定の引用）

| # | v1 の問題（判定で確定した事実） | v2 の対策 |
|---|---|---|
| 1 | 発動条件が stage 変数に依存し崩れた。同報告 §6: 「捕捉は『stage==1 が進入から 5,000 ms 以上継続』を要求する。しかし stage==1 は両 0xFF ケースとも一度もサンプルされず」「設計の前提『楔の間 stage は 1 に留まる』は 0xFF では崩れた」。§5: 「モニターが読んだ stage=2 は、ワーカーの正常復帰による書き込みではありえない」「stage の値は 0xFF 実行下では『復帰した』ことの証拠にならない」 | 多値の段階変数を廃止し、単調フラグ 2 本（`g_ff_entered`: 進入直前に 0→1、`g_ff_returned`: 復帰直後に 0→1）に置換。発動条件は「entered=1 かつ returned=0 のまま進入 tick から **3 秒**経過」のみとし、フラグと tick 以外の状態に依存しない無条件発動にした。ハートビートも stage= の代わりに entered=/returned= を記録する |
| 2 | モニターループが早期に終了した。同報告 §6: 「ループは beat 2–3（ワーカー生成から約 1.3–3.2 秒）で WAIT_OBJECT_0 により終了した。捕捉の遅延 5,000 ms に到達する前にモニター自体が存在しなくなっていた」。§5: 「モニターの WaitForSingleObject(worker) は WAIT_OBJECT_0（スレッド signaled）を返した」と確定できる一方、「終了していないスレッドへの wait がなぜ満たされたかは未確定」 | WAIT_OBJECT_0 を鵜呑みにせず GetExitCodeThread で裏を取り、STILL_ACTIVE なら「見かけの復帰（spurious）」として detail に記録してループを継続する。モニターには上限 25 秒（親タイムアウト 30 秒より短い）を設け、上限到達時も終了行（MONITOR cap reached、beats 総数、captured/worker_done/cap_reached/spurious_total）を残す。捕捉後もモニターはハートビートを続ける |
| 3 | 子の自力終了が API 解決失敗で不可能だった。同報告 §6: 「`ExitProcess` と `GetCurrentProcess` が 0x00000000（解決失敗）だった」「仮に捕捉が成功していても、子は終了コード 0xFF01 で自力終了できず」 | 子は自力終了を一切試みない設計に変更。ExitProcess / GetCurrentProcess は解決も使用もしない（detail に `not_resolved_by_design` と明記）。捕捉結果は結果ファイルへ先に書いて flush し、親が回収したうえで子の終了は親の TerminateProcess に委ねる。終了コード 0xFF01 の仕組み自体を廃止した |
| 4 | 捕捉機構そのものが未検証のままだった。同報告 §6: 「SuspendThread / GetThreadContext は呼ばれていない」「捕捉機構とその結果反映経路は…実機では今回も一度も実行されず未検証である」 | 捕捉を 2 回サンプリング化（下記）。SuspendThread / GetThreadContext / ResumeThread の成否・戻り値・GetLastError（SetLastError(0) で初期化してから読む）を全て記録し、機構のどこまでが動いたかを必ず切り分けられるようにした |

### 捕捉の 2 回サンプリング（新規）

1 サンプル = SuspendThread → GetThreadContext（CONTEXT_FULL=0x47 を第一に試し、失敗したら 0x3。BER と同一方式）→ PC/PSR（J ビット分離）/SP/LR/R0–R12 を detail に記録 → ResumeThread。400ms 空けて 2 回目を行い、2 回の PC/PSR の一致を detail と結果行（`s1_pc=` / `s2_pc=` / `pc_same=` / `psr_same=`）に記録する。suspend が失敗したサンプルでは resume は呼ばない（対の原則）。どちらか 1 サンプルでも GetThreadContext が成功すれば class=CAPTURED、両方失敗なら class=CAPTURE_FAIL（サンプルごとの suspend 成否と GLE を併記）。

### 名前解決

v1 と同じ方式（シード表で実機検証済みの GetModuleHandleW=1177 / GetProcAddressW=530 で実行時解決）。対象は 5 件: v1 で解決成功した CreateThread / SuspendThread / GetThreadContext / GetExitCodeThread に、2 回サンプリングに要る ResumeThread を追加。解決したアドレスは全て detail に記録される。GetExitCodeThread が欠けた場合は記録して継続し（wait の裏取りと終了状態の記録が無効化されるだけ）、捕捉必須の 4 件（CreateThread / SuspendThread / ResumeThread / GetThreadContext）が欠けた場合のみ v1 と同様にモニター無しの単一スレッド動作へフォールバックする。

### ケース・ファイル・親（v1 から不変）

- ケースは v1 と同じ 3 件（case 0: 0xFE 制御、case 1: 0xFF 単独、case 2: iconst_0..3 の後に 0xFF）。進入 asm・ケース表・生成スタブは v1 / JzSweep v2.3 とバイト同一（cmp で確認）。
- ファイルは固定名 4 件のみ（jzff_summary.txt / jzff_result.txt / jzff_detail.txt / jzff_hb.txt、v1 と同名）。
- 親のタイムアウトは 30 秒/件。変更はバナー（JzFF v2）とヘッダ行（capture_delay_ms=3000、capture_samples=2、sample_gap_ms=400、monitor_cap_ms=25000）のみで、結果の回収・記録方式は v1 と同一。

## 観測結果のパターン別解釈表

前提: 制御ケース（case 0）が HANDLER/254 で正常に終わることが、2 スレッド構成ハーネスの健全性の根拠になる。制御ケースが異常な場合、0xFF 側の結果はその留保付きで読む。

| 観測 | 意味 |
|---|---|
| 0xFF が HANDLER/255 で正常復帰 | v2.2/v2.3・v1 との条件差で配送が起きた。停止は進入条件に依存していた可能性 |
| class=CAPTURED かつハートビートが捕捉時点まで継続 | モニターは生きていた = スレッド局所の停止（v1 で確定した「プロセス局所」と整合） |
| CAPTURED かつ pc_same=1（2 回とも同じ PC） | 同じ場所で止まっている。PC の所属で読みが変わる: バイトコード領域内 = Jazelle 実行位置に滞留（0xFF の位置そのものか後続の 0xAC 埋め草かは detail の bytecode_addr と比較）、ハンドラスタブ領域内 = 配送は起きたがスタブ側で滞留、それ以外（カーネル等） = Jazelle 実行以外の場所で停止 |
| CAPTURED かつ pc_same=0 | 2 サンプルの間に PC が動いている = ループ実行中か、実行がゆっくり進んでいる。2 つの PC の所属（同上）で読みが変わる |
| CAPTURED かつ J ビット = 1 | 停止時点で Jazelle 状態に留まっている |
| CAPTURED かつ J ビット = 0 | ARM 状態に戻っているのに復帰しない（ハンドラ/asm 側の経路で止まっている） |
| class=CAPTURE_FAIL（両サンプルとも suspend 失敗） | カーネルが対象スレッドの suspend を受け付けない状態。GLE が detail に残る |
| class=CAPTURE_FAIL（suspend 成功・GTC 失敗） | スレッドは止められたが文脈取得ができない状態。試行したフラグ値（0x47 / 0x3）と GLE が detail に残る |
| CAPTURED の後に summary が TIMEOUT（note=killed_after_result） | 設計どおりの正常な流れ。捕捉結果は結果ファイルに先に書かれており、子の終了だけを親のタイムアウト回収に委ねた結果 |
| summary が TIMEOUT で、hb の entered=1 / returned=0 のまま beat が 25 秒分続いているのに捕捉記録が無い | モニターは動いていたが捕捉経路に問題がある疑い（detail の MONITOR 行で切り分け） |
| summary が TIMEOUT で、hb の最終 tick が進入直後から進んでいない | モニタースレッドすらスケジュールされなかった = システム全体の楔の疑い（従来の「固まる」の再現） |
| detail に「MONITOR wait=OBJECT_0 but worker STILL_ACTIVE」が記録される | v1 で観測された wait の異常復帰の再現。その回数（spurious_total）も記録される |
| case 2 のみ CAPTURED / 正常 のどちらか一方が case 1 と異なる | 停止が「列の先頭バイトコードであること」に依存するかどうかの切り分けになる（v1 では両ケース同一に停止した） |

## 検証結果（従来水準、全項目パス）

- **PE**: Machine 0x01C2 / Subsystem 9 / ImageBase 0x10000 / Entry RVA 0x11E0 / 5 セクション（v1・v2.3 と同値）。サイズ 49,152 バイト（v1 の 47,104 から増加分は v2 の追加コード）。
- **輸入**: COREDLL.dll への序数輸入のみ 20 件、全て名前輸入なし。**v1 との差分は +2 件のみ**: Sleep（496、サンプル間隔用）と SetLastError（517、GLE の確実な読み取り用）。どちらも pe-link47 シード表の実機検証済み序数であることを exe の輸入表から機械確認した。残り 18 件は v1 と同一の序数集合。スレッド系 API の序数輸入は無い（実行時解決のため）。
- **命令バイト走査**（verify_sweep_exe.py、v1 と全項目同値）: BXJ 2 / JMCR 書 2 / JPR 書 2 / JIDR 読 1 / JMCR 読 0 / JOSCR 書 0 / JOSCR 読 0 / スタブプロローグ 264。
- **blr verify**: True。
- **再ビルド同一ハッシュ**: exe / blr とも再ビルドでバイト一致（sha256 `8454d3b1…5a224` / `63661fe2…0c3c`）。
- **パッケージ照合**: jzff-v2.zip を展開し、収録 exe / blr がビルド出力と、収録ソースが src/jzff2 とバイト一致することを確認した。
- **進入部品の同一性**: jz_sweep_asm.s / jz_sweep_cases.h / jz_stubs_gen.s は v1 および v2.3 と cmp でバイト一致。
- **コンパイル警告**: -Wall -Wextra で警告なし。
- 実機実行はしていない。

## 実機実行時の注意（README にも明記）

- 実機が固まってリセットが必要になる可能性がある前提の実験。ファイルは逐次書き込まれるため、リセットしても残った記録（summary / result / detail / hb）が切り分けに使える。戻しファイルは 4 つ全て。
- 楔になった子プロセスは親の TerminateProcess でも終了しないことがある（v1 で実測）。その場合はリセットで解消される旨を README に明記した。
- BER 登録は任意（登録できれば、子の未処理例外時に BER ログが残る利点がある）。登録できない場合はリセット後に登録し直すと通ることがある。
