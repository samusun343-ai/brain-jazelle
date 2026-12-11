# JzFF ビルド報告 — バイトコード 0xFF（impdep2）の停止機序切り分けプローブ

作成: 2026-12-08（ビルドのみ。実機実行はしていない）

- パッケージ: `packages/jzff.zip`（sha256 `47034ecc…f21e0`、展開形 `packages/JzFF/`、README-jzff.txt 付き）
- ソース: `src/jzff/`（probe_jzff.c、wincedef.h、jz_sweep_asm.s、jz_sweep_cases.h、生成スタブ、生成器、build_jzff.sh）
- ビルド出力: `build/jzff/AppMain.exe`（47,104 バイト、sha256 `537ef134…61978`）+ AppMain.blr

## 背景と目的

JzSweep v2.2 / v2.3 の 2 回とも、0xFF の子は config 書込み完了 → BXJ 進入後、ハンドラ配送（entry 255）も復帰もなく停止し、実機が固まった。対照の 0xFE（impdep1）は HANDLER/254 で正常配送（[sweep-full-map.md](sweep-full-map.md)）。本プローブは 0xFF の停止機序の切り分けのみを対象とし、E4b（Jazelle 状態データアボート一般）への拡張はしない。

## 設計

### ケース（子プロセス単位で分離、親が順に起動、全 3 件）

| case | 内容 | 目的 |
|---|---|---|
| 0 | 0xFE 単独 | 制御ケース。HANDLER/254 で戻るはずの再確認。2 スレッド構成のハーネス自体の健全性確認と +0x410 吸収を兼ねる |
| 1 | 0xFF 単独 | 本命。v2.2/v2.3 と同一条件 |
| 2 | iconst_0..3（0x03..0x06、全て HW 確定）の後に 0xFF | 「最初のバイトコードとしての 0xFF」固有かどうかを切り分ける変形 |

ケース表・進入 asm・生成スタブ・生成器は JzSweep v2.3 とバイト同一（cmp で確認）。case 2 の列はケース表の 0xFF エントリの prep を iconst_0..3 に差し替えて構築する（build_sequence は従来通り）。

### 子の 2 スレッド構成

- **ワーカースレッド**（CreateThread で生成）: 従来の進入手順（JPR/JMCR 書込み → BXJ）を実行する。config 書込み直後に結果ファイルへ STAGE マーカーを書き（v2.1 以降と同方式）、BXJ 進入直前に共有変数 `g_ff_stage=1` と進入 tick を立て、復帰したら `g_ff_stage=2` にする。stage 更新はメモリ書き込みのみで、config 書込みから BXJ の区間に新たなシステムコールは挟まない。正常復帰時は従来通り分類して結果行を書く。
- **モニタースレッド**（子のメインスレッド）: 250ms ごとにハートビート（tick と stage）を固定名ファイル `jzff_hb.txt` へ追記し続ける（毎回 FlushFileBuffers）。ワーカーが stage=1 のまま **5 秒**を超えたら停止とみなし、1 回だけ捕捉を行う:
  1. `SuspendThread(ワーカー)` — 戻り値（前回 suspend count）と失敗時 GLE を detail に記録。
  2. `GetThreadContext` — CONTEXT は本機で動作確認済みの BER（CeGCC ビルド）が使う ARM CONTEXT と同一レイアウト（ContextFlags, R0..R12, Sp, Lr, Pc, Psr, …、全長 244 バイト）。フラグは BER と同じ `CONTEXT_FULL = 0x47` を第一に試し、失敗したら `0x3` でも試行し、どちらで成功したかを記録する。
  3. PC / PSR（J ビット = bit24 を分離）/ SP / LR / R0..R12 を detail に記録し、結果ファイルへ `class=CAPTURED` 行（pc= / psr= / jbit= / sp= / lr= / suspend_prev= / gtc_flags= 併記）を書く。SuspendThread か GetThreadContext が失敗した場合は `class=CAPTURE_FAIL` 行（戻り値・GLE 併記）を書く。
  4. 子プロセスを終了コード **0xFF01** で終了する（ExitProcess を実行時解決して使用。解決できない場合は TerminateProcess(自プロセス) にフォールバックし、それも無ければ親のタイムアウト回収に委ねる旨を detail に残す）。
- setup 時に detail へ、停止時 PC の所属判定に必要な範囲を記録する: バイトコード領域 `[bytecode_addr, +256)`、ハンドラスタブの先頭/255 番/末尾アドレス、exec_jazelle のアドレス、表・Java スタック・ローカル領域のアドレス。
- API 解決に失敗した場合のフォールバック: モニター無しの単一スレッド動作（v2.3 相当）でケースを実行し、その旨を detail に記録する（親のタイムアウトが回収する）。

### 親

- ケースあたりタイムアウト **30 秒**。起動前に summary へ CASE 進捗行を書く（従来方式）。
- 子終了後（タイムアウトで打ち切った場合も含む）は結果ファイルを先に確認し、検証できる結果行（CAPTURED 含む）があればそれを記録する（タイムアウト時は `note=killed_after_result` を付す）。結果行が無ければ TIMEOUT / FAULT / NORESULT を raw= 付きで記録する。

### ファイル（実行全体で新規作成は 4 つだけ）

`jzff_summary.txt`（親・逐次追記）、`jzff_result.txt`（子・固定名上書き）、`jzff_detail.txt`（子・固定名上書き）、`jzff_hb.txt`（モニター・固定名追記、全ケース分が残る）。

## スレッド系 API の序数について（調査結果と採った方式）

pe-link47 のシード表（実機検証済み）に CreateThread / SuspendThread / GetThreadContext 等は無いため、次の 2 経路を机上検証した。

1. **CeGCC の libcoredll6.a の hint 値**: 同梱 import ライブラリの `.idata$6` hint を、シード表の実機序数 16 件と突き合わせたところ **16 件全件で不一致**（例: CreateFileW 実測 168 に対し hint 176、Sleep 496 に対し 1062、ExitThread 6 に対し 309）。本機 coredll とは別ビルドの coredll 向けであり、**本機では使えない**と判定した。なおこのライブラリでの CreateThread の hint は 195 だったが、上記の通り本機の序数とは無関係である。
2. **NK イメージからの輸出表抽出**: サンドボックス内 eMMC コピー（パーティション 3）から coredll の輸出名文字列群と AddressOfNames 配列は同定できた（モジュールの格納イメージ先頭 = ファイルオフセット 0x53000、名前配列 = 0xBC5D8、名前付き輸出 1353 件。CreateThread / SuspendThread / GetThreadContext が名前付き輸出として存在することは確認）。しかし輸出ディレクトリ本体と AddressOfNameOrdinals 配列は、シード序数 18 件を手がかりにした走査では同定できず、**序数を確定できなかった**。

よって本プローブは、スレッド系 API を**序数輸入せず**、シード表で実機検証済みの `GetModuleHandleW`（序数 1177）と `GetProcAddressW`（序数 530）で**実行時解決**する。解決したアドレスは子の detail に全て記録されるため、解決の成否は実機ログで事後検証できる。実行時解決する API: CreateThread / SuspendThread / GetThreadContext / GetExitCodeThread / ExitProcess / GetCurrentProcess。

## 切り分けロジック（観測パターン → 意味）

前提: 制御ケース（case 0）が HANDLER/254 で正常に終わることが、2 スレッド構成ハーネスの健全性の根拠になる。制御ケースが異常な場合、0xFF 側の結果はその留保付きで読む。

| 観測 | 意味 |
|---|---|
| 0xFF が HANDLER/255 で正常復帰 | v2.2/v2.3 との条件差（ワーカーが専用スレッドであること等）で配送が起きた。停止は「最初のバイトコードとしての進入条件」に依存していた可能性 |
| class=CAPTURED かつハートビートが捕捉時点まで継続 | モニターは生きていた = スレッド局所の停止（システム全体の楔ではない） |
| CAPTURED かつ PC がバイトコード領域内 | Jazelle 実行位置に留まり続けている。PC が 0xFF の位置そのものか後続（0xAC 埋め草）かで読みが変わる（detail の bytecode_addr と比較） |
| CAPTURED かつ PC がハンドラスタブ領域内 | 配送は起きたがスタブ側で回り続けている |
| CAPTURED かつ PC が上記以外（カーネル等） | Jazelle 実行以外の場所で停止している |
| CAPTURED かつ PSR の J ビット = 1 | 停止時点で Jazelle 状態に留まっている |
| CAPTURED かつ J ビット = 0 | ARM 状態に戻っているのに復帰しない（ハンドラ/asm 側の経路で止まっている） |
| class=CAPTURE_FAIL（suspend 失敗） | カーネルが対象スレッドの suspend を受け付けない状態 |
| class=CAPTURE_FAIL（gtc 失敗、suspend は成功） | スレッドは止められたが文脈取得ができない状態。試行したフラグ値と GLE が detail に残る |
| summary が TIMEOUT で、jzff_hb.txt の最終 tick が進入直後から進んでいない | モニタースレッドすらスケジュールされなかった = システム全体の楔の疑い（従来の「固まる」の再現） |
| summary が TIMEOUT で、ハートビートは 30 秒分続いているのに捕捉記録が無い | モニターは動いていたが捕捉経路（stage 判定等）に問題がある疑い |
| case 2 のみ CAPTURED / 正常 のどちらか一方が case 1 と異なる | 停止が「列の先頭バイトコードであること」に依存するかどうかの切り分けになる |

## 検証結果（従来水準、全項目パス）

- **PE**: Machine 0x01C2 / Subsystem 9 / ImageBase 0x10000 / Entry RVA 0x11E0 / 5 セクション（v2.3 と同値）。サイズ 47,104 バイト。
- **輸入**: COREDLL.dll への序数輸入のみ 18 件。全件が pe-link47 シード表の実機検証済み序数と一致することを exe の輸入表から機械確認した。内訳は JzSweep の 16 件 + GetModuleHandleW（1177）+ GetProcAddressW（530）。**スレッド系 API の序数輸入は無い**（実行時解決のため）。
- **命令バイト走査**（verify_sweep_exe.py、v2.3 と全項目同値）: BXJ 2 / JMCR 書 2 / JPR 書 2 / JIDR 読 1 / JMCR 読 0 / JOSCR 書 0 / JOSCR 読 0 / スタブプロローグ 264。
- **blr verify**: True。
- **再ビルド同一ハッシュ**: exe / blr とも再ビルドでバイト一致（sha256 `537ef134…61978` / `3b995382…be12`）。
- **パッケージ照合**: jzff.zip を展開し、収録 exe / blr がビルド出力と、収録ソースが src/jzff とバイト一致することを確認した。
- **進入部品の同一性**: jz_sweep_asm.s / jz_sweep_cases.h / 生成スタブ（jz_stubs_gen.s）は v2.3 と cmp でバイト一致。
- 実機実行はしていない。

## 実機実行時の注意（README にも明記）

- 実機が固まってリセットが必要になる可能性がある前提の実験。ファイルは逐次書き込まれるため、リセットしても残った記録（summary / result / detail / hb）が切り分けに使える。戻しファイルは 4 つ全て。
- BER 登録は任意（登録できれば、子の未処理例外時に BER ログが残る利点がある）。登録できない場合はリセット後に登録し直すと通ることがある。
