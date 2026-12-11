# JzFF 実機結果の保存と判定（0xFF 停止機序の切り分け）

実行: 2026-12-08（ユーザー、PW-AJ2 実機）。パッケージは `packages/jzff.zip`（ビルド報告 `reports/jzff-build.md`）。
本報告は、返却された4ファイルと `src/jzff/probe_jzff.c` の実装を突き合わせて判定したものである。
確定 / 推測 / 未確定 を分離して記す。

## 1. 保存

返却4ファイルを `results/jzff-realdevice-2026-12-09/` へコピーし、原本（`~/workspace/user/files/`）と sha256 一致を確認した（原本は変更・削除していない）。

| ファイル | sha256 |
|---|---|
| jzff_summary.txt | `6b077b6dca7c0cc0e709ef754dc872802ec97a09a30d6bca7c924f8ac5603f88` |
| jzff_result.txt | `ab6fa3a2ec094c82039233407bc7ad9709ac40e76a6ab730f2023865b1ac69cf` |
| jzff_hb.txt | `ca6bbb075911e1eb5ea9384b51f027bacdce0dc59e3265ef1ca861b1da04e440` |
| jzff_detail.txt | `8f895b4f779f996e466dc9291d63dc2acbb319e8450a5a818626f29ff46b44fe` |

注意（設計どおりの上書き）: result と detail は固定名でケースごとに上書きされるため、ディスクに残ったのは**最後のケース（case 2）の子の分だけ**である。case 0 / case 1 の detail は残っていない。hb は全ケース追記で全19行（HB START 3行 + beat 16行）が残った。summary は親が全ケース分を保持している。

## 2. 時系列の再構成（tick = GetTickCount、ミリ秒）

| tick (10進) | tick (16進) | 出来事 |
|---:|---:|---|
| 21,318 | 0x5346 | 親起動（LAUNCH） |
| 22,115 | 0x5663 | case 0（0xFE 制御）launching（親→case0 起動間隔 797 ms） |
| 24,121–26,953 | 0x5E39–0x6949 | case 0 hb 全11 beat、全て stage=2。間隔は概ね 316–322 ms、最終 beat のみ +9 ms（ワーカー終了に伴う即時復帰） |
| — | — | case 0 結果: HANDLER entry=254 status=1 hits=254,260 exit=0x00000000（正常完了） |
| 27,230 | 0x6A5E | case 1（0xFF 単独）launching（case0 起動から 5,115 ms） |
| 28,571 | 0x6F9B | case 1 hb beat 1: stage=2（起動から 1,341 ms） |
| 28,581 | 0x6FA5 | case 1 hb beat 2: stage=2（+10 ms）。**以降 case 1 の beat は無い** |
| — | — | case 1 結果: 親が 30 秒タイムアウト → class=TIMEOUT、raw=`STAGE op=0xFF config_written status=255`、exit=0x00000103 |
| 66,343 | 0x10327 | case 2（HW 前置 + 0xFF）launching（case1 起動から 39,113 ms = 親タイムアウト 30,000 + 終了待ち 5,000 + 処理 4,113） |
| 66,676 | 0x10474 | case 2 子の CHILD tick（起動から 333 ms） |
| 69,907 | 0x11113 | case 2 hb beat 1: **stage=0**（子開始から 3,231 ms） |
| 70,929 | 0x11511 | case 2 hb beat 2: **stage=2**（+1,022 ms） |
| 70,938 | 0x1151A | case 2 hb beat 3: stage=2（+9 ms）。**以降 beat は無い** |
| （tick 記録なし） | — | case 2 detail 末尾: `FF worker_exit=0x00000103`、`MONITOR hb_beats_total=3`、`CHILD END case=2` |
| — | — | case 2 結果: 親が 30 秒タイムアウト → class=TIMEOUT、raw は case 1 と同一、exit=0x00000103 |

集計: `TALLY HANDLER=1 HW=0 SPECIAL=0 OTHER=0 NOHIT=0 FAULT=0 TIMEOUT=2 NORESULT=0 CAPTURED=0 CAPTURE_FAIL=0`

読み取り上の注意: summary の raw にある `status=255` は結果ではなく、`child_write_stage` が固定引数 0xFF を10進で書いたもの（`probe_jzff.c` の `child_write_stage(ci, "config_written", 0xFF)`）である。実行ステータスではない。

## 3. 実装上の前提（判定の根拠）

`src/jzff/probe_jzff.c` から確認した事実:

- **stage 変数 `g_ff_stage` の定義**（共有状態コメントおよび worker_run）: 0=進入前、1=BXJ 進入中、2=exec_jazelle から復帰した。ワーカーは結果ファイルへ `config_written` マーカーを書いた**後**に `g_ff_enter_tick = GetTickCount(); g_ff_stage = 1;` とし、`exec_jazelle()` が戻ったら直ちに `g_ff_stage = 2;` とする。その直後の文から `STEP: returned from exec_jazelle` の detail 書込み、記録ダンプ、結果ファイルの2回の上書き（`returned` マーカー→結果行）が続く。
- **stage への書き込みはこの2箇所だけ**である（`=1` と `=2`、いずれも worker_run 内）。モニターは読むだけであり、アセンブリ側（`jz_sweep_asm.s` / `jz_stubs_gen.s`）からの書き込みはないことを grep で確認した。
- **モニターループの終了経路は2つだけ**: (a) `WaitForSingleObject(worker, 250ms)` が WAIT_OBJECT_0 を返す、(b) 捕捉条件（stage==1 が進入から 5,000 ms 以上継続）を満たして捕捉後に break する。捕捉しなかった場合のみ、ループ後に `FF worker_exit` / `MONITOR hb_beats_total` / `CHILD END` が detail に書かれる。
- **捕捉処理**（monitor_capture）は SuspendThread → GetThreadContext（0x47、失敗時 0x3）→ 結果ファイルへ CAPTURED / CAPTURE_FAIL 行 → ExitProcess(0xFF01) の順で、結果行の形式は親の検証（`result_line_valid`: op 一致 + ` class=` を含む）を通過する形に作られている。つまり捕捉が走って結果行を書けば、親がタイムアウトした場合でも CAPTURED として回収される設計だった。
- 子のメインスレッドは終了時に `ExitThread` を使う（ExitProcess ではない）。親はタイムアウト時に `TerminateProcess(子, 0xDEAD0001)` → 5 秒待ち → `GetExitCodeProcess` の順で処理する。
- 0x103 = 259 = STILL_ACTIVE（スレッド/プロセスがまだ活動中）。

## 4. ケース別判定

### case 0（0xFE 制御）— 正常（確定）

- 結果行 HANDLER/254、hits=254,260（260 は +0x410 の初回配送）、exit=0。2スレッド構成でもハーネスは従来どおり動作した。
- hb の stage は beat 1 の時点で既に 2 で、ワーカーは最初のサンプル（起動 +2,006 ms）までに進入・復帰を終えていた。その後も約 2.8 秒にわたり 316 ms 前後の cadence で beat が続き、最終 beat（+9 ms）でワーカー終了を検出してループを抜けている。これは復帰後の記録書込み（flush を伴う多数のファイル書込み）に時間を要したものと読める。モニターの通常経路（待機→終了検出）はこのケースで実働が確認できた。

### case 1（0xFF 単独）— TIMEOUT（確定）

- 結果ファイルは `config_written` マーカーのまま（結果行に進んでいない）。親は 30 秒タイムアウトし、TerminateProcess + 5 秒待ちの後でも子の終了コードは **0x103（STILL_ACTIVE）** だった。すなわち子プロセスは起動から約 35 秒時点でも終了しておらず、TerminateProcess でも（少なくとも 5 秒以内には）終了しなかった。
- hb は beat 2（起動 +1,351 ms）で途絶えた。stage は beat 1 の時点で既に 2 だった。
- case 1 の detail は case 2 に上書きされて残っていないため、モニターの後始末（worker_exit 行の有無など）は case 1 については直接確認できない。以下 case 2 で確定した構図と同一の署名（beat 数・最終間隔 +10 ms・stage=2・TIMEOUT・exit=0x103）を持つ。

### case 2（iconst_0..3 の後に 0xFF）— TIMEOUT（確定）

- detail に残った子の全記録: API 解決（後述の2件を除き成功）、`FF seq len=5 bytes=03 04 05 06 FF`（HW 前置列が実際に組まれていたことの確認）、JIDR=0x64100004、ワーカー生成、`STEP: write JPR=0x1200, JMCR=0x20000001`、`STEP: config written, before BXJ`。**復帰後の行（`STEP: returned from exec_jazelle`、記録ダンプ、`SWEEP_RESULT`、`STEP: restored JMCR=0 JPR=0`）は一切ない**。結果ファイルも `config_written` マーカーのまま。
- それにもかかわらず hb は stage の 0→2 遷移を記録し、モニターは `FF worker_exit=0x00000103`（= STILL_ACTIVE、ワーカーはまだ活動中）と記録して `CHILD END case=2` まで到達した。親からは case 1 と同様に TIMEOUT / exit=0x103。
- **前置した HW バイトコードは結果を変えなかった**（確定、本実行の範囲で）: 署名は case 1 と同一であり、停止は「0xFF が進入後最初のバイトコードである」ことに固有ではない。

## 5. stage=2 と TIMEOUT の矛盾の説明

表面的な矛盾（stage=2 は「復帰した」を意味するはずなのに、結果は TIMEOUT で復帰後の出力が皆無）は、実装とログの対応で次のように分解できる。

**確定（否定形の確定）**: case 2 のワーカーは、exec_jazelle から正常に復帰する経路を**実行していない**。根拠は3点の独立した観測である。

1. 復帰直後の文が書くはずの detail 行（`STEP: returned from exec_jazelle` 以降）が1行も存在しない。
2. 復帰後に2回上書きされるはずの結果ファイルが、進入前マーカー `config_written` のままである。
3. モニター自身が GetExitCodeThread で確認したワーカーの状態は STILL_ACTIVE（0x103）であり、worker_run を終えたスレッドなら終了コード 0 が返るはずである。

一方、プログラム内に `g_ff_stage` へ 2 を書く箇所は復帰直後の1箇所しかない。したがって、**モニターが読んだ stage=2 は、ワーカーの正常復帰による書き込みではありえない**（復帰したなら上記1–3の全てが同時に偽になる）。stage の値は 0xFF 実行下では「復帰した」ことの証拠にならない、というのが今回の確定事項である。

**未確定**: では誰が stage に 2 を書いたのかは、残された記録からは特定できない。

- 推測（候補の提示に留める）: Jazelle 状態の実行そのものによるメモリ書き込み。0xFF の実行はハーネスのレジスタ規約（R5=表基底、R6=Java SP、R7=ローカル、LR=バイトコードアドレス）の下で進み、意味づけによっては算出アドレス経由のストアが子プロセスのイメージ内（`g_ff_stage` の置かれたデータ領域を含む）へ届きうる。ただし書き込みアドレス・経路を示す記録はなく、検証はできていない。
- case 2 では beat 1（stage=0）と beat 2（stage=2）の間（1,022 ms のサンプル間隔内）に遷移が起きた。case 1 では最初のサンプル時点で既に 2 だった。モニターのサンプル間隔は hb 書込み（WriteFile + FlushFileBuffers）の遅延に支配され、case 0 で約 316 ms、case 2 では約 1 秒空いた区間がある。**stage==1 は両ケースとも一度もサンプルされなかった**（確定）。

**モニターループの早期終了について（確定 + 未確定の分離）**: case 2 の detail には捕捉経路の行（`MONITOR capture trigger` / `CAPTURE begin`）がなく、捕捉しなかった場合のみ書かれる後始末3行がある。実装上、この後始末に到達するループ終了経路は WAIT_OBJECT_0 のみである。よって**モニターの WaitForSingleObject(worker) は WAIT_OBJECT_0（スレッド signaled）を返した**と確定できる。しかし同時に GetExitCodeThread は STILL_ACTIVE を返し、ワーカーの振る舞い（出力皆無・プロセス存続）も活動中を示す。**「終了していないスレッドへの wait がなぜ満たされたのか」は未確定**である（候補としては、Jazelle 状態で楔になったスレッドに対するカーネル側のスレッドオブジェクト状態の不整合が考えられるが、検証手段がない）。

**プロセスが終了しなかった理由（確定）**: 子のメインスレッドは `CHILD END` を書いて `ExitThread(0)` で自スレッドを終えたが、子の終了経路は ExitThread であって ExitProcess ではない。ワーカースレッドが活動中のまま残る限りプロセスは存続し、親の TerminateProcess + 5 秒待ちでも終了コードは STILL_ACTIVE のままだった（case 1 / case 2 とも）。v2.2 / v2.3 で「親のタイムアウト行すら記録されなかった」件については、JzFF では親のタイムアウト処理（TIMEOUT 記録・次ケース起動）が正常に完走したことが対照として確定した。スイープ側で記録されなかった理由そのものは今回のログでは判定できない（未確定のまま）。

## 6. CAPTURED が summary に無い理由の切り分け

**結論: 捕捉処理そのものが一度も走らなかった。** 結果ファイルへの反映経路の問題ではない（その経路は今回も実行されず、成否は未検証のまま残る）。

捕捉が走らなかった理由は2つあり、どちらか一方でも十分である（いずれも確定）:

1. **前提条件が一度も成立しなかった**: 捕捉は「stage==1 が進入から 5,000 ms 以上継続」をモニターのサンプル時点で要求する。しかし stage==1 は両 0xFF ケースとも一度もサンプルされず（case 2: 0→2、case 1: 初回から 2）、stage が 2 と読まれた後は条件が永遠に成立しない。設計の前提「楔の間 stage は 1 に留まる」は 0xFF では崩れた（第5節）。
2. **モニターループが先に終わった**: ループは beat 2–3（ワーカー生成から約 1.3–3.2 秒）で WAIT_OBJECT_0 により終了した。捕捉の遅延 5,000 ms に到達する前にモニター自体が存在しなくなっていた。

したがって SuspendThread / GetThreadContext は**呼ばれていない**（detail に `CAPTURE begin` 等の痕跡なし、TALLY の CAPTURED=0 / CAPTURE_FAIL=0 と整合）。捕捉機構とその結果反映経路は、設計上は親の検証を通る形だったが、実機では今回も一度も実行されず**未検証**である。

**副次的なプローブ側の欠陥（確定）**: case 2 の detail で、実行時解決した6 API のうち `ExitProcess` と `GetCurrentProcess` が **0x00000000（解決失敗）** だった（CreateThread / SuspendThread / GetThreadContext / GetExitCodeThread は非ゼロに解決）。このため、仮に捕捉が成功していても、子は終了コード 0xFF01 で自力終了できず（`CAPTURE no exit API resolved; parent timeout will reap` の経路）、親の 30 秒タイムアウト回収に委ねられるはずだった。2件だけ解決に失敗した理由は記録がない（解決段階の GetLastError は記録されていない）ため**未確定**。

## 7. 0xFF の機序について

### 今回新たに確定したこと

1. **再現回数は計4回になった**: v2.2、v2.3（単一スレッドのスイープ子）、JzFF case 1、JzFF case 2（2スレッド構成の専用子）。ハーネス構成を変えても停止する。
2. **HW バイトコードを前に置いても停止する**（case 2、バイトコード列 `03 04 05 06 FF` で確認）。停止は「進入直後の最初のバイトコードとしての 0xFF」に固有ではない。
3. **復帰も、復帰に伴う一切の処理も起きていない**（第5節の3点の観測）。結果マーカー・detail・ワーカーの終了状態の全てが進入直前で止まっている。
4. **停止はスレッド/プロセス局所であり、システム全体の楔ではない（少なくとも今回）**: case 1 の子が楔のまま残る間も、親プロセスはタイムアウト処理を完走して case 2 の子を起動し、その子は API 解決・セットアップ・ファイル書込み（detail / hb）を含む全行程を実行した。他プロセスの実行と SD へのファイル I/O は継続していた。なお、今回の実行で画面（UI）が固まったかどうかは、返却ログには記録がない（未確認）。
5. **楔になった子プロセスは TerminateProcess でも（5 秒以内には）終了しなかった**（両ケースとも親の最終確認で STILL_ACTIVE）。
6. **PC / PSR（J ビット）は今回も取得できなかった**。捕捉が発動しなかったためであり（第6節）、取得手段の成否自体は未検証のままである。

### 依然として不明なこと（未確定）

- 停止の機序そのもの: BXJ の中で無限ループしているのか、CPU がストールしているのか、その他の状態なのかは依然として読み取れない。PC が取れていない以上、バイトコード領域 / ハンドラスタブ / その他のどこにいるかも不明。
- エントリ 255 への配送が起きたかどうか: 配送後に通常の退出経路が進んだ形跡はないが、ヒットカウンタのダンプは復帰後にしか行われないため、「スタブ 255 へ入った直後にその中で停止した」可能性は今回の記録では排除できない。
- +0x410（idx 260）のヒットが 0xFF ケースで起きたかどうか（同上、カウンタ未ダンプのため不明）。
- stage に 2 を書いた主体と経路（第5節）。
- 終了していないワーカーへの WaitForSingleObject が WAIT_OBJECT_0 を返した理由（第5節）。
- ExitProcess / GetCurrentProcess の名前解決が失敗した理由（第6節）。

### 推測（根拠の弱い候補として分離）

- stage=2 の書き込み主体として、Jazelle 状態の実行自体によるメモリ書き込みが候補になる（第5節）。検証には、stage 変数の配置を変える・番兵ワードを周囲に置く等の計測が要る。
- 次回の捕捉設計への含意: stage のポーリングに基づく発動条件は 0xFF では機能しないことが実証された。発動条件を「stage に依らず、ワーカー生成から一定時間後に無条件で SuspendThread する」形にするか、wait の異常復帰を前提にモニターを再設計する必要がある。これは設計提案であり、実測結果ではない。

## 8. 仕様書の 0xFF 記述に対する更新案（本タスクでは編集しない）

対象3点: `repo/specs/jazelle-spec.md`（内部版）、`repo/specs/share/jazelle-spec.md`（共有版）、`reports/jazelle-spec-scrapbox.txt`（Scrapbox 版）。いずれも現行記述は「BXJ 進入後に復帰もハンドラ配送もなく停止、2回再現、機序は未確定」が骨子で、今回の判定と矛盾はしない。更新すべき点は次のとおり。

1. **再現回数と構成の更新**（3点とも）: 「2回再現」を「4回再現（全域スイープ v2.2 / v2.3 の単一スレッド子2回 + JzFF の2スレッド専用子2回、2026-12-08）」に改める。内部版 §6.1 注記（L274）、§6.4 の 0xFF 行（L561）、§8 の機序行（L606）、付録集計（L634）／共有版 §6.1（L275）、§6.4（L561）、付録（L676）／Scrapbox 版 impdep2 節（L540–548）と未確認事項（L851–857）が該当箇所。
2. **「最初のバイトコード固有ではない」ことの追記**（3点とも）: HW バイトコード iconst_0..3 を前置した列でも同一に停止した（JzFF case 2）。
3. **「実機が固まった」の表現の切り分け**（共有版 L275・L592、内部版 L274、Scrapbox 版 L542）: v2.2 / v2.3 ではユーザーが画面の凍結を観測したが、JzFF 実行では楔は子プロセス局所に留まり、親プロセスと後続の子プロセスは動作とファイル I/O を継続した。「デバイス級ハング」と断定する表現は避け、「停止した子プロセスは TerminateProcess でも終了しなかった（STILL_ACTIVE のまま）」という実測形に寄せることを提案する。
4. **§8（未確定事項）の機序行への追記**（内部版 L606、共有版 L613、Scrapbox 版 L851–857）: 次の2点を「未確定の内訳」として追加する。(a) 専用プローブ（モニタースレッド付き）でも PC / PSR は取得できなかった。捕捉の発動条件（stage のポーリング）が 0xFF では成立せず、捕捉機構そのものは未検証のままである。(b) 進入中を示すはずの stage 変数が、正常復帰の経路を経ずに「復帰済み」の値へ遷移する現象が観測された（書き込み主体は未確定）。あわせて共有版 §8 に残る「親のタイムアウト行すら記録されなかった理由も含めて未確定」については、JzFF で親のタイムアウト処理が正常に完走した対照を注記できる。
5. **BER / 例外捕捉との関係は変更なし**: 0xFF の停止が例外として BER に届いた形跡は今回もなく、既存の「特定バイトコードの挙動でありフォルト一般の話ではない」とする記述（内部版 L586、共有版 L592、Scrapbox 版 L801）は維持でよい。

## 9. 保存先一覧

- 実機ログ: `results/jzff-realdevice-2026-12-09/`（summary / result / hb / detail の4点、sha256 は第1節）
- 本報告: `reports/jzff-realdevice-results.md`
- 参照した実装: `src/jzff/probe_jzff.c`、ビルド報告 `reports/jzff-build.md`
