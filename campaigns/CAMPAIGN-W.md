# キャンペーン W: 自前 Avian の AOT/JIT ウェッジ原因同定 (段階5残件)

> **位置づけ注記 (2026-12-08)**: 本書は旧ラインの作業記録であり、本文は当時の記録のまま残してある。仕様レベルの結論については、2026-12-05〜12-08 に PW-AJ2 実機で取り直した再測定が優先する。現行の確定事項は 正本 `specs/latest/jazelle-scrapbox-fixed.txt` と `specs/share/jazelle-spec.md` による。再測定で置き換わった主な点: (1) 全バイトコード集計は ハード実行 136 / ハンドラ 119 / 停止 1 (impdep2)。impdep1 は HANDLER/254、impdep2 は BXJ 進入後に復帰・配送なく停止 (機序は未確定)。(2) バイトコードアドレスは BXJ のオペランドではなく lr に置く。(3) ハンドラ表のエントリはハンドラのアドレスを格納する (分岐命令ではない)。(4) 「JMCR 読取りで再起動」は再測定では未確認 (再測定のプローブは読取り自体を行っていない)。未処理例外の捕捉は BER (JIT デバッガ経路) で実測確認した。(5) Jazelle 状態データアボートの扱いは再測定では未測定 (旧ラインのハング記録は未確認として扱う)。(6) ハンドラ系バイトコードの null 条件、負の長さの配列、FP=1 での分類は再測定では未測定。


開始: 2026-11-30。ユーザ決定: Jazelle 統合ラインと本ウェッジ調査を並行で進める。
本ラインの作業領域: work-jvmown/ と dynamic-jvm/ のみ。work-avian/ は読み取りのみ。
進捗の正本は本ファイル + reports/jvm-ownbuild.md の新節 (注: ウェッジの経緯自体は
reports/jvm-avian.md §13.2/§13.3/§7 に記録されている。本キャンペーンの報告節は
指示により jvm-ownbuild.md 側へ書く)。

## 前提事実 (報告書からの実読、検証済みとして扱う根拠つき)

- 事象: AWT デモ (tests/awtdemo/AwtDemo.java) が AOT/JIT (コンパイル済みコード)
  でのみ、ボタン 3 回目の press 配送後にプロセス全体のファイル書込みが停止する。
  プロセスは生存 (プローブの WaitForSingleObject はタイムアウトまで返らない)。
  解釈版は段階4・段階5 Run E とも Count 3 完走 (Run E は 389.5 秒)。
- 純粋なウェッジと確定できるのは段階5 Run G のみ (AOT、プローブタイムアウトを
  1,500,000ms に延長後)。Run C/D は 420 秒タイムアウトによる終了と重なっており
  混同あり。停止箇所は C/D/G とも「3 回目の press、心拍 15〜18 (= デモ時間
  300〜360 秒付近)」。
- デモの診断設計 (AwtDemo.java 実読): 全ての診断書込みは単一の
  `static synchronized writeResult` (AwtDemo.class モニタ) を通る。心拍スレッドは
  20 秒毎に "heartbeat N" を書き、EventQueue.invokeLater で "edt alive N" を
  投稿する。ボタン処理は EDT 上で mousePressed/mouseReleased/mouseClicked
  (各 writeResult) → ActionListener (count++ → label.setText → writeResult
  "count N") の順。
- 段階5時点の候補 (未検証): writeResult の synchronized を保持したまま
  ネイティブ側で止まったスレッド、ピアのイベント経路のコンパイル済みコード
  固有のデッドロック。
- 関連する既知事項: CE では未処理ネイティブ例外が起きるとプロセスがカーネルの
  例外保持状態に残りセッションが固着する (段階1 §8.5-5)。ただし Run G の事象は
  「プロセス生存・全書込み停止」と記録されており、例外固着と同一かは未確認。
- CE プラットフォーム層の制約: attach スレッドの visit() は実ハンドルが無く
  失敗を返す (段階1 §8.3)。visit の使用は compile.cpp (JIT) のみで、解釈版 GC は
  Thread 構造体内のスタック配列を直接走査する (段階2 §9 の実読)。

## 作業計画

1. W1: 既存バイナリ (段階5系 AOT) + 既存デモで再現を確立する。駆動は高速化し、
   ウェッジ検出 (結果ファイルが 90 秒不変かつ count 3 未達) で打ち切る。
   採取: awt-result.txt の最終行 (どの書込みで止まったか)、心拍番号、
   プローブログ (プロセス生存の別証拠)、シリアルログ、スクリーンショット。
2. W2: 切り分け計装 (自ラインのビルドで実施):
   - Java 側: 心拍を writeResult モニタ外の独立書込みに分離した診断デモ
     (モニタ保持デッドロックか、プロセス全体の停滞かの二分)。
   - ネイティブ側: watchdog スレッドによる VM 状態の定期採取 (要否は W1 結果で判断)。
3. W3: 原因同定 → 最小修正案と検証方法。修正が work-avian-jazelle/ に触れる場合は
   実装せず提案に留める。同定できない場合は証拠・棄却候補・残候補・次の採取手段を
   到達限界として明記する。

## 環境 (本ライン用に再構成)

- QEMU: ~/workspace/sandboxes/qemu/qemu/build-gtk/qemu-system-arm (11.1.3、-M pw-aj2)。
  qemu-img は無いため eMMC は -drive snapshot=on で使う (自サンドボックスの
  emmc.img を backing として読み取り専用で使用、原本には触れない)。
- プローブ: 既存の SH_DIC_UPDATE_V370_AJ2_S5_50.SDU (avian_probe5-50.exe 内蔵、
  セット50 = AwtDemo 起動、タイムアウト 1,500,000ms) を BTUPD 名で流用。
- SD ベース: work-avian/ce/sd/sd-base.img のコピーに avian.exe (AOT) と
  awtdemo.jar を追加する。
- ホスト toolchain: clang-19 / ld.lld-19 が /usr/bin にあり。pelink は
  work-jazelle/tools/pe-link47.py を必要時にコピーして使う。

## 実施記録

- W1 (TAG=w1、旧ドライバ): 駆動側の不備で再現に至らず中止。原因は2点:
  (1) SD スナップショット (1GB) を監視ファイル4件ごとにコピーしていたため
  ポーリング間隔が数分に伸び、その間にゲストがアイドルサスペンドを繰り返した
  (シリアルに PowerDown 24件)。(2) wake は QMP の system_wakeup のみで間隔が
  空きすぎた。→ ドライバを修正 (スナップショットは反復あたり1回、HMP ソケット
  経由の system_wakeup を15秒間隔の別スレッドで投入)。
- W1b (TAG=w1b、修正版ドライバ): ポーリングは正常化したが、シェルの
  初期化ウィザード上で素の SDU (SH_DIC_UPDATE_V370_AJ2.SDU) のエラーダイアログ
  「データが破損しています」がモーダルに残り、BTUPD の処理とプローブ起動が
  進まなかった。私のドライバは解除タップ (N (505,293) / OK (375,308) の交互) を
  "main start" 出現後に限定していたのが誤り (先行ラインの drive_awt6.py も同じ
  条件だが、そちらはプローブが先に起動する順序で回っていた)。→ 条件を
  "shown" 未出現中は無条件に変更し W1c で再実行。
- W1c (TAG=w1c): 土台 SD の選択ミスで再現に至らず。work-avian/ce/sd/sd-base.img は
  feasibility ラインの使用済み SD で、素の SH_DIC_UPDATE_V370_AJ2.SDU (Mysaifu
  起動用) が有効なまま残っており、ゲストでは Mysaifu JVM ランチャが前面に出て
  BTUPD 側のプローブが進まなかった (途中で「データが破損」ダイアログも出たが
  最終的に Mysaifu が起動した)。Avian ラインの土台 (sd-avian1.img、現存しない) には
  素の SDU は無かったと判断する。→ W2 では素の SDU を削除した SD を使用。
  教訓: 土台 SD は中身 (特に *.SDU) を全件確認してから使うこと。
- **W2 (TAG=w2、AOT、既存デモ): ウェッジ再現成功。** ドライバ時刻 260.6s で
  タップ開始、count 1 (269.9s) → count 2 → 279.1s に tap 3 配送。その後
  awt-result.txt は 90 秒間不変となり WEDGE 判定 (381.3s)。再現条件の数値:
  AOT ビルド (work-avian/ce/out/avian-aot.exe、4,118,016B、sha256 149c039d…) +
  セット50 + タップ3回。タップ間隔は約9秒と Run G (低速タップ) より遥かに
  短くても再現した → 経過時間 (300〜360秒) ではなく **press 回数/配送そのもの
  に紐づく事象**であることが強まった (心拍は 11 までで停止)。
- **停止点の特定 (W2 の awt-result.txt 全123行、logs/w2-awt-result.txt)**:
  タップ1・2 は同一の完全シーケンス (501 → "mouse pressed" → "button paint
  begin/end" → 502 → "mouse released" → 500 → "mouse clicked" → "count N" →
  "button paint begin/end")。タップ3 は `awt event 501` → `mouse pressed
  button 253,9 btn 1` でファイルが終わる。すなわち **MOUSE_PRESSED のリスナ
  書込みが完了した直後、次の "button paint begin" に到達する前に全てが止まった**。
  プローブは生存し awtdemo を待ち続けていた (logs/w2-probe.txt: run 開始と
  mem-before のみ)。heartbeat (20秒周期) も edt alive も停止しているため、
  単一スレッド (EDT 等) の停止ではなく、writeResult のクラスモニタを握った
  ままネイティブ側で止まったスレッドがいるか、VM 全体の排他停止かの二択に
  絞られた (W3 の診断デモで二分する)。
- W3 (TAG=w3、診断デモ): 事前タップサイクルに決定 (826,350) を混ぜたため
  初期化ページで滞留し中止 (決定が初期化確認で悪さをする疑い)。サイクルを
  W2 と同じ N/OK のみに戻した。
- W3b/W3c/W3d (診断デモ、失敗・原因確定): プローブも avian.exe も起動するが
  awt-result.txt が作られず、シリアルに同一署名の Data Abort 3連鎖
  (kernel → nextFrame+0x64 で BVA=0 → SignalRegistrar::registerHandler
  +0x2fc で BVA=0x2500094) が決定的に再現した。当初は SDHC DMA time-out や
  jar の zip 構造を疑ったが、いずれも外れ。**真因は私の診断デモのバグ**:
  Avian のクラスパスでは main スレッドの Thread.getName() が null を返し、
  trace() 内の threadTag() が NPE を投げた (ホスト版 Avian で再現・特定)。
  ゲストではその NPE のスタックトレース印刷中に nextFrame が NULL 参照で
  落ち、VEH ハンドラ内でも落ちてプロセスが例外保持状態に残ったとみられる
  (証拠の範囲では「みられる」に留める)。副次的な実測事実: (1) Avian では
  main スレッド名が null。(2) 例外トレース印刷経路 (printTrace/nextFrame) は
  CE/AOT では壊れ得る。診断デモは null 安全化 + trace 全体を Throwable で
  保護して修正し、ホストで "main start" 到達を確認済み (W3e で使用)。
  なお Data Abort ダンプの存在自体はプロセス死を意味しない (W2 のシリアル
  にも crash()←vm::makeSystem の1件がある) ことにも留意する。
- 採取設計の材料 (Avian ソース実読): Machine は rootThread のスレッド木、
  exclusive (排他状態の保持スレッド)、stateLock/heapLock/classLock/
  referenceLock/shutdownLock、collecting フラグを持つ。Thread は state
  (Active/Idle/Zombie/Exclusive 等)、flags (Waiting 等)、criticalLevel
  (JNI critical 区間)、waitNext、lock を持つ。ピア (ce-awt.cpp) は単一の
  ネイティブイベントスレッド (Java スレッドが CENative.pump を回す) に
  WndProc/リング消費が集約され、WndProc はリングへの push のみで Java へは
  戻らない。blit のコメントに過去の類似事象の記録あり: GetPrimitiveArrayCritical
  版では「2 回目の blit で呼出スレッドが VM の critical-section 帳簿の中で
  ウェッジし EDT が凍った」ため GetShortArrayRegion へ変更済み。

### W3e (診断デモ、2026-11-30): ウェッジ再現 + 切り分け成功

- 診断デモで再現 (タップ3配送 292.6s → 382.7s に WEDGE 判定)。
  証拠一式は `campaign-w/logs/w3e-evidence/`。
- **VM 全体は生きている**: モニタなし freehb は hb 51 まで継続し、ファイル
  書き込みも正常。→ GC の stop-the-world 固着、VM 全体の exclusive 固着、
  ネイティブファイル I/O の固着は**棄却**。
- **AwtDemo.class モニタは空いている**: monprobe は mon free 51 まで継続。
  → writeResult モニタの保持者固着は**棄却** (W2 時点の候補 (1) は否定)。
- **止まっているのは AWT イベント経路だけ**: EDT のトレースは "count 2" の
  writeResult 完了 (ゲスト時刻 1033410237000、exit まで記録) が最後で、
  setText 由来の paint もタップ3のイベントも処理されていない。タップ3の
  "awt event 501" も出ていないので、ネイティブポンプ側の配送も止まっている。
- 副次物: fault-trace.txt / abort-trace.txt は起動時の物 (pc=crash()+0xC、
  lr=vm::makeSystem+0x1d0。W2 のシリアルの単発例外と同一署名) で、
  ウェッジとは無関係の自己テスト的フォールトと判断する。
- 残った候補: (a) EDT が AWT 内部ロック/キューでブロック、(b) ネイティブ
  ポンプスレッドがネイティブ呼び出し内でブロックし EDT がそれ待ち、
  (c) EDT 自体が死亡 (paint 経路の例外等)。次の計装: watchdog スレッドが
  EDT へ invokeLater ping を打ち、応答が途絶えたら全スレッドの
  スタックトレースを採取する。

### W4 (watchdog 付き診断デモ、2026-11-30): 解釈の訂正とプロセス全体凍結の確定

- W4 でも再現 (タップ3 278.6s → 370.7s WEDGE)。証拠は
  `campaign-w/logs/w4-evidence/`。
- **W3e の解釈を訂正する**: W3e で「freehb/mon が継続」と読んだのは誤り。
  ゲスト時刻で精査すると W3e/W4 とも全診断スレッド (freehb・monprobe・
  watchdog・EDT・heartbeat) が同一ゲスト時刻付近 (W4 では 1033410213000)
  で一斉に停止している。freehb は "hb done 47" を最後に Thread.sleep から
  目覚めず、watchdog は awt-stacks.txt を開いただけで中身を書けなかった
  (0 バイト)。awt-result の停止も同時。
- ゲスト自体のサスペンドではない: シリアル末尾に suspend は無く、ドライバの
  スクリーンショットは最後まで変化していた。プローブは終了時も待機中
  (プロセスは「生きている」が全スレッド凍結)。
- 棄却: AWT イベント経路だけのデッドロック、クラスモニタ保持、ファイル
  I/O 単独の固着。残る大分類: (i) VM の safepoint/GC/exclusive 待ちで
  全 Java スレッドが park (ネイティブ内にいるスレッドがチェックイン
  しない等)、(ii) 1スレッドの未処理ネイティブ例外による CE のプロセス
  例外保持 (段階5 §8.5-5 と同型)。Java レベルの計装では両者の判別は
  不可。→ VM 内ネイティブ watchdog (純 Win32 スレッドが Machine の
  スレッドツリー・exclusive 保持者・collecting を定期ダンプ) を
  work-jvmown 側ビルドに組む。(ii) なら watchdog 自身も凍ること自体が
  証拠になる。
- ビルド方針: 既存 obj4/*.o と bootimage オブジェクトは読み取りで再利用し、
  glue のコピー (work-jvmown/build-w/) に watchdog を足して再コンパイル・
  再リンクするだけに留める。def は work-avian-jazelle/ce-jb/def/ から
  読み取りコピー、コンパイラはホスト clang-19。

### W5 (ネイティブ watchdog v1、2026-11-30): 凍結の正体は GC/exclusive park

- watchdog 入り AOT (build-w/out/avian-aot-w.exe、obj4 再利用 + glue 差替)
  で再現。watchdog は凍結後もダンプを継続した → **CE カーネルの例外保持
  (候補 (ii)) は棄却**。純 Win32 スレッドは生きている。
- tick 23→24 で exclusive が 0x025A4804 に取得され、**collecting=1 のまま
  90 秒以上全フィールド完全凍結** (tick 24〜33 で同一)。全スレッドの状態:
  保持者 = ExclusiveState、他は全て Idle (1つ Zombie)。チェックインしない
  スレッドは存在しない。保持者自身が doCollect 開始後に進んでいない。
- 証拠: `campaign-w/logs/w5-avian-watchdog.txt`。
- 次 (W6): watchdog v2 で保持者の GetThreadTimes (スピン/ブロック判別) と
  GetThreadCallStack (ネイティブスタック→map 解決)、Machine の
  activeCount 等を採取する。

### W7 (watchdog v3、失敗): 定期 SuspendThread は系を乱す

- v3 (全スレッドを10秒毎に Suspend+GetThreadContext) では ctx が全く
  取れなかった (Suspend か GetThreadContext が失敗。戻り値を出して
  いなかったため切り分け未了) 上、プロセスが別の劣化状態になった
  (main が "shown" に到達せず、depth2 の Zombie が量産され threadCount
  19)。定期的 suspend が Avian のスレッド状態機械を乱した可能性が高く、
  この方式は破棄する。
- v4 方針: 凍結検出 (exclusive 保持 + collecting=1 + 保持者の CPU 時間が
  2 tick 連続で不変) のときだけ、保持者を1回だけ suspend して context
  (PC/LR/SP + スタック走査) を取り、以後は一切 suspend しない。
  GetLastError と複数 flags 変種の結果も記録する。

### W6/W8 (watchdog v2/v4): 保持者はカーネル待ちでブロック、容疑は Zombie の join

- W6: 保持者 0x025A4804 の user CPU 時間は tick 25〜33 で 66,300,000
  (100ns 単位) に完全凍結 → スピンではなくブロック。activeCount=1 で
  チェックイン待ちではない。
- W8 (v4、凍結検出時のみ深掘り): SuspendThread 成功、GetThreadContext は
  flags=0x3 (ポートの CONTEXT_FULL) でのみ成功。保持者の **PC=0x80236A7C
  (カーネル空間)、LR=同値、SP=カーネルスタック** → カーネルオブジェクト
  待ちでブロックしている。
- コード読解: doCollect の待ち候補は killZombies → join(t, o) →
  o->systemThread->join() = WaitForSingleObject(handle, INFINITE)
  (wince.cpp)。対象 Zombie (02927204、flags=a8 で JoinFlag 有り、
  heapIdx=8704) は tick 4 から一度も回収されていない (起動直後の
  Zombie 群は tick 3 までに正常に回収された)。
- 作業仮説: この Zombie の OS スレッドが終了しておらず、Major 収集時の
  killZombies の join でコレクタが無限待ちする。次 (W9): watchdog v5 で
  全スレッドの Java 名 (ThreadName offset 44 経由) を採取し Zombie を
  同定する。

### W9/W10 (watchdog v5): スレッド同定完了

凍結時の対応 (アドレス→Java 名): 保持者 0x025A4804 =
**AWT-EventDispatchThread**、0x025A3924 = AWT-NativeEventThread、
root = main、他は heartbeat (AwtDemo$2) / freehb / monprobe / watchdog /
AWT-Shutdown。**永続 Zombie = Thread[AwtDemo$8@...] = 幾何計測 (geom)
スレッド** (daemon、開始6秒で終了する一回きりのスレッド)。

### W11 (A/B: geom を終了させず park): geom-join 仮説は棄却

- geom を park させ Zombie を無くしても、タップ3後に同じ凍結
  (exclusive=EDT、collecting=1、保持者 PC=0x80236A7C で同一)。
  → killZombies の join は主因ではない。doCollect 内の別のカーネル待ち。
- 次: machine.cpp / heap.cpp のコピーにステージ・マーカー
  (gWStage) を埋めて差し替え、停止行を特定する。

## W12: ステージ・マーカーで停止域を heap->collect 内 (collect2 到達前) に特定 (2026-11-30)

- machine.cpp / heap.cpp のコピーを `build-w/src/machine-w.cpp`, `heap-w.cpp`
  として作成し、差し替えビルド (pelink の入力から obj4 の machine.o / heap.o
  を外し、自前オブジェクトをリンク)。`extern "C" volatile unsigned gWStage`
  (+ gWStagePtr) を ce-watchdog.cpp で定義し、全ダンプのヘッダに表示。
- ステージ割当: 1=collect() 入口、2=doCollect 入口、3=heap->collect 直前、
  4=heap->collect 復帰後、5=postCollect 後、6=killZombies 後、
  7=finalize ループ直前、60=ゾンビ join 直前 (ptr=当該スレッド)、61=join 後、
  20=collect2 入口、21=visitRoots 直前、22=visitRoots 後。
- 結果: 健全時は wstage=7 (collect が完走する)。凍結時は **wstage=3** で固定。
  collect2 の 20 は書かれていない。→ 保持者 (EDT) は `m->heap->collect(...)`
  の内部、`local::collect` の collect2 到達前でブロックしている。
  その領域はモード判定 (純計算) と initNextGen1 / (Major なら) initNextGen2
  のみ。実質 Segment / Segment::Map 構築 = `local::allocate` 経由の
  システム割当 (ACQUIRE(c->lock) → System::tryAllocate = coredll の malloc)。
- W12 実測: tap2 275.7s、count 2、tap3 284.9s、tick 32 で
  exclusive=025A4804 (EDT)、collecting=1、wstage=3。
  証拠: logs/w12-drive.log。

## W13: allocate 内マーカー (単一グローバルでは分離不能と判明)

- heap-w.cpp に追加: 30=initNextGen1 直前、31=initNextGen2 直前、
  32=collect2 直前、40=allocate の ACQUIRE 直前、41=ACQUIRE 後、
  42=tryAllocate 復帰後。凍結時の最終値は 42。
- ただし 42 は全スレッドの allocate 完了でも書かれるため、保持者自身の
  書込みとは断定できない (単一グローバルの限界)。collect 経路と allocate
  経路のマーカー分離が必要と判断。

## W14: wince 計装の初回実行 — 交絡のため証拠不採用

- wince.cpp のコピー `build-w/src/wince-w.cpp` を作成し、Mutex::acquire と
  Monitor::wait (イベント待ち直前) に (対象オブジェクト, 戻りアドレス,
  待ちスレッド) を gWWaitObj/gWWaitRA/gWWaitCtx へ記録する計装を追加。
  watchdog ヘッダに waitobj/waitra/waitctx/heap を追加。obj4 の sys-wince.o
  を自前オブジェクトへ差し替えてリンク。
- 実行結果: 健全時は記録が機能 (waitra=000E0348 等が遷移)。しかし本 run は
  tap2 (count 2) 後に watchdog 自身も停止 (最終 tick 8 は健全状態)、
  tap3 はゲストに届かず、awt-result も停止。シリアルの Data Abort は
  起動時自己テスト (crash ← vm::makeSystem+0x1d0、W2 と同一の無害なもの)。
  EnterSuspendThread 行は起動時のスレッド生成表示で全 run 共通。
- 判定: ホスト競合 (並行ラインの AppImage 展開で /tmp が 99% 杯) と
  初回 sys 層差し替えが重なり、FS 層まで止まる別様相。**証拠として不採用**。
  同一バイナリで再走 (W15) し、W5〜W13 型の凍結 (watchdog 生存) が再現
  するかで自前 sys 層の健全性を切り分ける。
- なお Monitor::wait の実装を精読した結果、先に疑った
  「ReleaseMutex と ResetEvent の間の lost-wakeup」は、notifier 側が
  t->mutex を取るため成立しない (通知は (B) 解放後にのみ入り、
  SetEvent は待ち側の WaitForSingleObject に届く)。この候補は棄却。

## W15: malloc 入口/出口カウンタ追加 (実行中)

- wince-w.cpp の MySystem::tryAllocate / free に
  gWMallocEnter/gWMallocExit/gWMallocKind (1=alloc, 2=free) を追加。
  凍結時に Enter≠Exit なら、あるスレッドが coredll の malloc/free の
  内部に滞留していることが確定する。watchdog ヘッダに mallocIn/
  mallocOut/mkind を追加。

## W15 結果: Mutex / Monitor / malloc の全てが棄却された (2026-11-30)

- W14 と同一の wince-w バイナリ系統 (+ malloc カウンタ) で再走。
  tap2 278.8s、count 2、tap3 288.7s、その後凍結 (tick 29〜32 がバイト同一)。
  watchdog は生存し続けた → W14 の watchdog 停止はホスト競合側の
  交絡と判断 (W15 では再現せず)。自前 sys 層ビルドは健全。
- 凍結時の計装値 (tick 30〜32 で不変):
  - exclusive=025A4804 (EDT)、collecting=1、activeCount=1
  - **waitobj=00000000 / waitctx=00000000**: どのスレッドも
    Mutex::acquire 内にも Monitor::wait 内にもいない
    (記録は待ち開始でセット、獲得でクリアされるため、ブロック中なら残る)。
  - **mallocIn=19508 == mallocOut=19508**: どのスレッドも
    tryAllocate/free (coredll malloc/free) の内部にいない。
  - 保持者の heapIdx=16340 (局所ヒープほぼ満杯)、heapOff=1035496。
- Segment::Map::init は memset のみ、Map コンストラクタは trivial、
  initNextGen1/2 内の処理は「純計算 + local::allocate (Mutex+malloc) +
  memset」のみ。→ W12 の「stage 3 で停止」と W15 の棄却結果は表面上矛盾。
  原因は W13 以降 allocate マーカー (40〜42) が gWStage を共有し、
  collect 経路の最終段を上書きし得ること。W16 で gWAllocStage に分離し、
  collect 経路の最終段を単独で確定する。

## W16 結果: collect 経路の最終段 = 30 (initNextGen1 内) で確定 (2026-11-30)

- allocate マーカーを gWAllocStage に分離して再走。tap2 270.8s、count 2、
  tap3 280.1s、その後凍結。
- 凍結時の全計装値 (tick 29〜32 で不変):
  - exclusive=025A4804 (EDT)、collecting=1、activeCount=1
  - **wstage=30** (collect 経路): local::collect が initNextGen1 に入って
    戻っていない。31/32 は書かれていない。
  - astage=42: 最後の local::allocate は tryAllocate から復帰済み。
  - waitobj=0 / waitctx=0: Mutex::acquire にも Monitor::wait にもいない。
  - mallocIn=19496 == mallocOut: malloc/free 内にいない。
  - 保持者のユーザ CPU 時間は 70,020,000 (100ns) で凍結 = カーネル内
    ブロック (スピンでも memset でもない)。
  - deep capture (tick 27 末): suspend prev=0、ctx flags=0x3 で
    PC=0x80236A7C / LR=0x80236A7C / SP=0xD649F838 (カーネルスタック)。
    W8 と同一。
  - fault-trace.txt は起動時自己テストのもの (pc=crash, makeSystem 経由)
    で、凍結時の新規例外ではない。
- initNextGen1 の内訳は「Map ctor (trivial) + 容量計算 (純算術) +
  Segment ctor (allocate ループ + Map::init の memset)」のみで、
  計装済みの待ちは全て棄却された。残る候補を Segment ctor 内の
  小マーカー (33〜38) で二分する (W17)。

## W17 結果: Segment ctor の allocate ループ内 (stage 36) で確定 (2026-11-30)

- 小マーカー追加 (33=nextAgeMap ctor 後、34=Segment ctor 直前、
  35=initNextGen1 復帰、36=Segment ctor の allocate ループ直前、
  37=ループ後 (ptr=data)、38=map->init 後) で再走。
  tap2 278.4s、count 2、tap3 287.7s、その後凍結。
- 凍結時: **wstage=36**、astage=42、waitobj=0、mallocIn==mallocOut、
  保持者 CPU 67,710,000 で凍結、deep capture は PC=0x80236A7C /
  SP=0xD642F838 (従来と同一)。abort-trace / fault-trace は共に
  起動時自己テストのもの (フレームを現行 map で解決し
  makeHeap→collect→allocate3→makeIntArray→makeProcessor の
  起動チェーンであることを確認)。凍結時の新規 abort/exception の
  痕跡なし。
- 全スレッド: 保持者 (EDT, Exclusive) 以外は全員 Idle、crit=0。
  ゾンビ (geom) 1つ、他は健全時の顔ぶれと同一。

## 新仮説 (W18 で検証): expect 失敗 → ポートの abort() がスレッドを無言で殺す

- glue (ce-glue.c) の abort() は `ExitThread(3); for(;;){}` — トレースを
  一切書かず、呼んだスレッドだけが消える。
- heap の expect 変種 allocate: Segment ctor の shrink ループで
  capacity_ == minimum かつ malloc が 0 を返すと expect(c->system, p) が
  失敗 → abort(t) → System の abort → ::abort() → **ExitThread(3)**。
- この場合、vm::Thread オブジェクトは exclusive/collecting のまま残り、
  他の全 VM スレッドは safepoint で永遠に待ち、プロセスは生存し続け、
  プローブは待ち続ける — 観測事実の全てと整合する。
  deep capture の「カーネル PC」は終了済みスレッドの残留コンテキスト
  である可能性が残る (SuspendThread prev=0 の解釈は CE では未確定)。
- 引き金: -Xmx24m を 32MB の CE プロセススロットに載せる構成で、
  タップ3回目の割当バースト時に gen1 セグメント用 malloc が失敗する
  というメモリ圧迫説。解釈ビルドで完走する (段階5記録) こととも
  圧力差として整合し得る。
- 検証: watchdog のスレッドダンプに GetExitCodeThread を追加 (W18)。
  凍結時に保持者の exit code が STILL_ACTIVE (259) でなく 3 なら確定。

## W18 結果: ExitThread/abort 仮説は棄却、保持者は生存してカーネル待ち (2026-11-30)

- watchdog に GetExitCodeThread を追加して再走。tap2 271.7s、count 2、
  tap3 280.9s、その後凍結 (wstage=36 で従来と同一、tick 24 時点で凍結済)。
- 凍結時の保持者 (EDT): **exitcode ok=1 code=259 (STILL_ACTIVE)**
  → OS スレッドは生存。expect→abort→ExitThread 説は棄却。
  (ゾンビ geom の OS スレッドは code=0 で正常終了 — 対照として整合。)
- よって保持者は「生存したままカーネル内オブジェクト待ち」で、
  VM の Mutex/Monitor・malloc/free のいずれでもないことが確定済み。
  Segment ctor の allocate ループ内に残る呼び出しは local::allocate と
  footprint 計算のみであり、未解明の待ちはその内部のカーネル層にある。
- 試行して失敗した採取: QEMU HMP の `x` (仮想) ではカーネルスタック
  VA 0xD649F838 に到達できず (Cannot access memory)、
  dump-guest-memory は 0 バイト。カーネルスタックの解読は未達。
- W19: ループ自体の状態 (反復回数 gWLoopIter、要求サイズ gWLoopSize、
  戻り値 gWLoopData、サブステージ gWLoopStage 46/47/48/49) を記録して
  再走中。

## W19 結果: 引き金は「最小容量でのセグメント malloc 失敗」で確定 (2026-11-30)

- ループ状態の記録を追加して再走。tap2 277.1s、count 2、tap3 286.3s、
  その後凍結 (従来と同一条件)。
- 凍結時の決定的な値:
  - wstage=36 (Segment ctor の allocate ループ内)
  - **loopN=2** (ループ2回目)
  - **loopSize=7,467,584 バイト** (今回の要求サイズ)
  - **loopData=00000000** (直近の allocate は NULL を返した = malloc 失敗)
  - **loopStage=48** (capacity_ == minimum のため shrink 不能となり、
    expect 変種 allocate の呼び出し内側にいる)
  - astage=42 (内側 allocate の tryAllocate は復帰済み)、
    mallocIn == mallocOut、waitobj=0。
  - 参考: 健全時のセグメント割当は loopN=1、loopSize=4,650,992 バイトで
    一発成功していた。
- abort-trace / fault-trace は W19 でも起動時自己テストのまま
  (フレームを W19 の map で解決し makeHeap / makeSystem の起動
  チェーンであることを確認)。凍結時に MySystem::abort() の
  トレース書込みも crash() の fault 書込みも発生していない。
- 解釈: EDT の collect が約 7.47MB の次世代セグメントを要求し、
  32MB の CE プロセススロット (ヒープ上限 24MB) では大きな連続
  ブロックが取れず malloc が NULL を返す。gen1 は desired==minimum の
  ため shrink の余地がなく、expect 変種 allocate へ進み、そこも失敗。
  その先の致命的 abort 経路 (expect → MySystem::abort → crash) は
  完走せず、収集スレッドは経路の入口付近でカーネル内に留まり続ける
  (トレース未書込み・スレッド生存・CPU 凍結)。結果として
  exclusive/collecting が解除されず全 VM スレッドが止まる。
- W20: expect 変種 allocate の失敗時に abort へ行かずマーカー 50 で
  スピンする診断変種で、「abort 経路の内側で止まる」のか
  「経路への到達自体 (コールドコードのページイン等) で止まる」のかを
  切り分ける。

## W20 結果: 失敗分岐への到達と実行を証明 — 停滞は expect→abort の内側 (2026-11-30)

- 診断変種: expect 変種 allocate の失敗時に expect() を呼ばず
  gWLoopStage=50 を書き続けるスピンに置換 (heap-w.cpp、
  W19 のファイルは heap-w.cpp.w19bak に保存)。
- 結果: tap2 274.6s、count 2、tap3 283.9s、その後凍結様停止。
  凍結時 loopN=2、loopSize=7,457,440、loopData=0、**loopStage=50**。
  保持者のユーザ CPU は tick 29→31 で 75.9s→85.9s→96.0s と
  10 秒/10 秒で増加 = スピンに到達して実行し続けている。
- 証明されたこと: 収集スレッドは (1) セグメント malloc の失敗、
  (2) expect 変種 allocate への入場と復帰 (NULL)、(3) 失敗分岐の
  コード実行、まで到達できる。本番ビルドでこの直後にあるのは
  expect() → abort(t) → MySystem::abort() のみ。よってウェッジは
  この致命的 abort 経路の内側で発生する。
  「コールドコードのページインで到達自体ができない」説は棄却。
- W21: MySystem::abort 内にマーカー (51=入口、52=CreateFileW 後、
  53=CloseHandle 後・crash 直前) を入れ、停滞点を
  abort 入口前 / CreateFileW / トレース書込み / crash の例外保持
  のどれかへ確定する。

## W21 結果: 原因の完全確定 — abort() 完走後 crash() の例外保持でウェッジ (2026-11-30)

- MySystem::abort 内マーカー (51=入口、52=CreateFileW 復帰後、
  53=CloseHandle 後・crash() 直前) で再走。tap2 269.0s、count 2、
  tap3 278.8s、その後凍結。
- 凍結時: loopN=2、loopSize=7,443,048、loopData=0、**loopStage=53**。
  → 収集スレッドは expect → MySystem::abort() を完走し、
  avian::system::crash() の内側にいる。
- abort-trace.txt は起動時のチェーンのまま (W21 の map で解決して
  makeHeap→collect→allocate3→makeIntArray→makeProcessor の起動
  チェーンと確認)。stage 52/53 の進行と合わせると、凍結時の
  abort では CreateFileW が失敗 (INVALID_HANDLE_VALUE で書込み
  ブロックをスキップ) したと解釈できる — 同じメモリ枯渇の傍証。
- crash() は故意のアクセス違反 (c0000005)。この WinCE カーネルでは
  未処理のネイティブ例外はプロセスを終了させず、例外を起こした
  スレッドをカーネルの例外保持状態に留める (ポートの既知の
  プラットフォーム制約)。fault-trace が書かれていないことは、
  起動時自己テスト時以外は VEH ハンドラが効いていないことと整合。

## 原因 (確定): 段階5 AOT/JIT ウェッジの全経路

1. タップ3回目の処理に伴う割当で EDT の局所ヒープが満杯になり
   GC collect が走る (保持者 heapIdx=16340/16384)。
2. collect は次世代セグメントに約 7.44MB (実測 7,443,048〜
   7,467,584 バイト、フットプリント込み) を要求する。これは
   gen1 の高水位 (position) から算出される過大な見積り。
3. coredll の malloc が NULL を返す。32MB の CE プロセススロットに
   ヒープ上限 24MB を載せる構成で、約 4.65MB のセグメント割当は
   成功していたが、約 7.4MB の連続ブロックは確保できない。
4. gen1 は desired == minimum で Segment ctor に渡されるため
   shrink の余地がなく、expect 変種 allocate へ進み、そこでも
   malloc が失敗する。
5. expect が MySystem::abort() を呼ぶ。トレース用の CreateFileW も
   失敗し、最後に avian::system::crash() が故意に例外を起こす。
6. カーネルが例外スレッド (GC の exclusive を保持した EDT) を
   例外保持状態に留め続けるため、exclusive/collecting が永遠に
   解除されず、全 VM スレッドが safepoint で止まり続ける。
   プロセス自体は生存 (watchdog・プローブは動作) — これがウェッジ。
- 棄却済み候補の総覧: GC のチェックイン待ち (activeCount=1)、
  クラスモニタ保持、ファイル I/O ハング、ゲストサスペンド、
  カーネル例外保持そのものは「結果」であって引き金ではない、
  killZombies の join (W11 の A/B で棄却)、VM の Mutex/Monitor
  待ち (waitobj=0)、malloc 内部滞留 (カウンタ均衡)、
  abort=ExitThread によるスレッド消失 (STILL_ACTIVE で棄却)、
  Monitor::wait の lost-wakeup (実装精読で棄却)、診断 jar 起因
  (W2 の原物再現で棄却)。
- 解釈ビルドで完走する理由 (段階5記録との整合): AOT の割当
  パターン/レイアウトでは gen1 の高水位が致命的なセグメント
  サイズに達するが、解釈実行では達しない、という推定
  (サイズ実測は AOT 側のみで確定、解釈側は未実測の推定と明記)。

## W22: 修正の検証 (実行中)

- 修正 (work-jvmown/build-w の heap-w.cpp のみ):
  initNextGen1 / initNextGen2 で Segment ctor へ渡す下限を
  見積りの 1/4 (最低 16384 ワード) に下げ、大きな malloc が
  失敗した場合は ctor の shrink ループが小さいセグメントで
  継続できるようにする。真のライブ集合は高水位見積りより
  桁違いに小さいため、小さいセグメントでも collect は完走する
  はずである、という検証可能な仮説に基づく。
- 期待結果: count 3 到達 + ハートビート継続 (ドライバ SUCCESS)。

## W22 結果: 下限引き下げだけでは不十分 — 約1.86MB でも malloc 失敗 (2026-11-30)

- 修正第1段 (ctor の下限を見積りの 1/4 へ) で再走。tap2 279.9s、
  count 2、tap3 289.0s、その後も凍結 (loopStage=53 で abort→crash)。
- ただし様相は変化: **loopN=23** (shrink ループが回るようになった)、
  **loopSize=1,863,984 バイト**まで縮小しても malloc は NULL を返し
  続けた。健全時に約 4.65MB が成功していた同一 run 内での失敗であり、
  タップ3時点ではプロセスのアドレス空間が断片化/枯渇し、
  約 1.9MB の連続ブロックすら取れない状態にある。
- 構造的読み: コピー式 GC は collect の間、旧世代と新世代を同時に
  保持する。32MB スロットに exe 約 4.1MB + 世代セグメント
  (旧 gen1 約 7.4MB + gen2 等) + スタック/その他が重なり、
  ピーク時に空き VA が連続ブロックとして不足する。
- W23: 世代セグメントの desired 自体を 4MB (1,048,576 ワード) に
  キャップし、下限引き下げと併用して検証する。真のライブ集合は
  小さいため、キャップしたセグメントでも collect は完走するはず、
  という仮説の検証。

## W23: ゲスト/SD 層の停滞で検証不成立 (交絡)

- 4MB キャップ + 下限引き下げのビルドで実行したが、"shown" 後
  ハートビート 5 で全てが停止し、watchdog も tick 10 (健全状態) で
  止まった。タップは行われていない。シリアル末尾は SD バス照会の
  繰り返し。VM のウェッジではなくゲスト層の停滞 (W14 と同型の
  交絡) と判定し、証拠として不採用。同一バイナリで W24 として再走。

## W24 結果: セグメントキャップは修正として不成立 (2026-11-30)

- W23 と同一バイナリ (4MB キャップ + 下限引き下げ) の再走は
  ゲスト停滞なく進行。tap2 282.7s、count 2、tap3 291.9s、その後凍結。
- ただし停止点が移動: **wstage=20** (collect2 に到達)、
  loopN=7、loopSize=1,218,560、loopData は有効値 (セグメント割当は
  成功)、それでも **loopStage=53** (abort→crash)。
  → キャップした小さいセグメントでは collect2 のコピーが収まらず、
  別の expect が発火したと解釈できる。世代はこのワークロードで
  本当に複数 MB を必要とし、キャップは正しい修正ではない。
- 構造的結論: 問題は「単一セグメントの大きさ」ではなく、
  ヒープ総量 (上限 24MB) が 32MB スロットに対して大きすぎ、
  collect ピーク (旧+新世代の同時保持) でアドレス空間が
  枯渇すること。製品レベルの修正は起動時 -Xmx の引き下げ。
- W25: heap-w.cpp を W19 状態 (計装のみ) に戻し、jnienv-w.cpp で
  heapLimit を 12MB にクランプ (-Xmx24m 指定でも実効 12MB) して
  「上限引き下げで完走するか」を検証する。

## W25 結果: -Xmx クランプはセグメントサイズを変えない (2026-11-30)

- heap-w.cpp を W19 状態に戻し、jnienv-w.cpp で heapLimit を
  12MB にクランプして再走。tap2 280.9s、count 2、tap3 290.1s、
  その後も従来通り凍結 (loopN=2、loopSize=7,456,156、loopData=0、
  loopStage=53)。
- → 世代セグメントのサイズはヒープ上限ではなく割当の高水位
  (position) で決まる。「-Xmx を下げれば直る」は棄却。
  12MB クランプは W26 以降のビルドから外した (obj4 の jnienv.o に復帰)。
- W26: gen1 のみ 4MB キャップ + 下限引き下げ (gen2 は無変更) と、
  copyTo の冒頭 assert (remaining < size) の直前にマーカー 54
  (ptr=対象セグメント、loopSize=コピーサイズ) を追加して再走。
  W24 の collect2 abort が「次世代セグメントへのコピー溢れ」かを
  直接判定する。

## W26 結果: gen1 のみキャップでも collect2 で abort — コピー溢れの示唆 (2026-11-30)

- gen1 のみ 4MB キャップ + 下限引き下げ、copyTo マーカー追加で再走。
  tap2 284.0s、count 2、tap3 293.2s、その後凍結 (wstage=20 =
  collect2 到達、loopStage=53)。
- 凍結時の wptr=004207E8 (ヒープ Context 内の Segment を指す値)、
  loopSize=16 (ワード単位のコピーサイズと解釈できる小さな値)。
  copyTo のマーカー 54 自体は abort の 51〜53 に上書きされるが、
  wptr/loopSize の残存値から、致命的 assert は copyTo の
  「対象セグメントの残量不足」であったことが強く示唆される。
  (断定ではなく示唆として記録する。)
- つまり世代の実効必要量はキャップ以下には収まらず、サイズ側の
  小手先の調整では修正にならない。残る構造的な修正候補は
  ポート割当層で大きなブロックの VA を保証すること。
- W27: wince-w.cpp の MySystem::tryAllocate に起動時確保プール
  (16MB、フォールバック 12MB、256KB 以上の要求を first-fit の
  フリーリストで供給、free はプール内ポインタを回収) を実装。
  heap は W19 状態 (計装のみ) に戻して検証する。

## W27 結果: プール初版は起動時に停止 — 並行初期化の競合が濃厚 (2026-11-30)

- プール (16MB 確保成功、poolUsed=1,262,672) は初期化されたが、
  VM は起動途中で停止 (tick 8〜20 が同一: スレッド 6 本、exclusive
  保持者が進まず、mallocIn=3888 で固定、collect 未発生)。
  デモ開始に至らなかった。
- 原因の最有力候補: poolInit / poolAllocate / poolFree に排他がなく、
  起動時の複数スレッドからの大きな割当が競合してフリーリストを
  破壊したこと。
- W28: プール操作全体をスピンロック (PoolGuard) で保護して再走。

## W28 結果: PoolGuard で起動停滞は解消、ただし run が外部から中断され未判定 (2026-11-30、後任が logs/w28-drive.log から復元記録)

- PoolGuard 実装済みの wince-w.cpp でビルド (build-w/out/avian-aot-w.exe、
  06:47) し再走した。プールは初期化され (poolUsed=1,262,672 /
  poolSize=16,777,216)、W27 の起動停滞 (スレッド6本・mallocIn=3888 で
  固定) は再現せず、tick 1 でスレッド8本まで進行し、デモは
  "main start" に到達した (39.4s 時点の awt-result.txt)。
- しかし run はドライバ時刻 176.0s で QEMU ごと終了させられた
  (qemu.out: hatch-execd からの signal 15 = 前任ライン停止時の巻き添え)。
  "shown" 到達前であり、タップも未実施。ウェッジ判定としては不成立。
- 判定: プール競合仮説 (W27 の起動停滞の原因) は PoolGuard で解消した
  ことが示された。プール方式そのものの可否 (タップ3で完走するか) は
  W29 で同一バイナリを最後まで走らせて判定する。

## W29: W28 と同一バイナリ (PoolGuard プール版) を完走させる (後任ライン)

- バイナリは build-w/out/avian-aot-w.exe (W28 と同一、無改造)。
  SD は sd-base.img から再構築 (素の SDU を削除、S5_50 を BTUPD 名で、
  avian.exe=同バイナリ、awtdemo.jar=awtdemo-w6.jar)。
- 判定基準は従来どおり: count 3 + ハートビート 60 秒継続 = SUCCESS、
  awt-result 90 秒不変 = WEDGE。

## W29 結果: プール版は起動時ストールが決定論的に再現 — W28 の「解消」解釈を訂正 (2026-12-01、後任ライン)

- 結果は TIMEOUT (1200 秒)。デモは "main start" までで、"shown" に
  到達せず、タップ未実施。watchdog は tick 117 まで生存し続けた。
- 凍結の配置は tick 1 の時点で既に完成し、以後 117 tick 完全不変:
  exclusive=0042AA04 (保持者の user 時間 340,000 で凍結、exitcode
  259 = 生存)、collecting=0、wstage=7、mallocIn==mallocOut=3906、
  waitobj=00422C40 / waitra=000E0844 / waitctx=0042A320
  (waitctx は AWT-NativeEventThread の sys と一致 = 同スレッドが
  Mutex::acquire で待ち)。保持者は Mutex::acquire にも Monitor::wait
  にも malloc/free 内にもいない (計装の単一グローバル制約はあるが、
  少なくとも最後の待ちは NativeEventThread 側)。
- **W28 の解釈を訂正する**: W28 の tick 14 も exclusive 保持 +
  waitobj=00422C40 + waitra=000E0844 で W29 と同一アドレス・同一
  配置であり、W28 も同じストールに入っていたと判断する (当時の
  「PoolGuard で起動停滞は解消」は tick 1 のスレッド数だけを見た
  誤読)。プール版は W27/W28/W29 の 3 run 全てが起動時ストール。
  対照として非プール版 (W19/W22/W24/W25/W26) は 5 run 全てが
  タップ段階まで進行した。→ プール方式は現実装では不成立。
- waitra 000E0844 の解決 (W29 バイナリの map、RVA 0xD0844):
  vm::makeSingleton +0x58 (近傍シンボル基準のため参考値)。
  waitobj 00422C40 は Machine (00422524) 近傍の Mutex オブジェクト。
- W30: watchdog の凍結検出条件から collecting=1 の要求を外し
  (build-w/glue/ce-watchdog.cpp、後任が変更)、保持者の deep capture
  (PC/LR/SP + スタック走査) をこのストールでも発動させて、
  保持者のブロック先を特定する。

## W30 結果: 保持者はカーネル待ち (PC=0x80236A7C) で確定、ただし待ちの種類は未判別 (2026-12-01)

- deep capture は tick 3 で発動した。保持者 (この run では 03464804):
  SuspendThread prev=0、GetThreadContext は flags=0x3 でのみ成功し
  **PC=0x80236A7C / LR=0x80236A7C / SP=0xD642FBF4** — ウェッジ時の
  コレクタ (W8/W16) と同一のカーネルアドレスでブロックしている。
  SP がカーネルスタックのためユーザスタック走査は不発 (W8 と同じ)。
- コード実読で判明した構造: machine.cpp の enter(ExclusiveState) は
  exclusive=t を設定した後、activeCount が 1 まで下がるのを
  stateLock の Monitor::wait で待つ。ストール時の activeCount=2 で、
  もう 1 つの Active は root (main) のまま全 tick 不変。すなわち
  保持者は「作業中のブロック」ではなく「main のチェックイン待ち」
  である可能性が濃い。main は JNI 内にいる間 Active のままで、
  そのネイティブ呼出しが戻らなければチェックインしない。
  main の OS ハンドルは attach スレッドのため watchdog から
  取得できず、main 側の状態は未採取。
- 計装値の制約: mallocIn==mallocOut のため、どのスレッドも
  tryAllocate/free の内側にはいない (プール内部で回っている説は
  この時点では支持されない)。PoolGuard のスピンで燃えている
  スレッドも、ハンドルのある範囲では存在しない (全員 user 時間凍結)。
- W31 (二分実験): PoolMinRequest を 64MB に上げ、プール割当を
  実質無効化したビルドで起動を試す。起動が通ればプール割当/解放の
  ロジック側、通らなければプールの存在 (16MB 予約 / 全 free への
  PoolGuard 介在) 側に原因があると切り分ける。

## W31 結果: 二分成功 — 起動ストールの原因はプール割当経路そのもの (2026-12-01)

- プール無効化ビルド (閾値 64MB、poolInit 未実行、poolUsed=0 のまま)
  は正常に起動し、tap1 270.6s (count 1) → tap2 280.0s (count 2) →
  tap3 289.4s → 382.1s に WEDGE 判定。凍結配置は従来型そのもの
  (exclusive=025A4804 (EDT)、collecting=1、wstage=36、loopN=2、
  loopSize=7,472,732、loopData=0、loopStage=53、activeCount=1、
  deep capture PC=0x80236A7C)。
- 切り分け結論: 起動ストールの原因はプール割当経路 (poolInit の
  16MB 予約 + poolAllocate/poolFree のフリーリスト処理) の内側。
  PoolGuard の全 free への介在自体は無実 (W31 でも毎回取得・解放
  されて正常動作した)。プール内部のどの操作が main のチェックイン
  を止めるのかの特定は、プール方式自体を破棄するため追わない。
- W32 (修正第2案): カスタムフリーリストを廃し、大口割当
  (>= 256KB) を VirtualAlloc/VirtualFree の直接割当に置換する。
  割当表 (最大128件) は静的配列 + PoolGuard で管理し、フォール
  バックは従来どおり CRT malloc。VA は OS が管理するため、
  CRT ヒープの断片化を回避するというプールの狙いは維持される。

## W32 結果: 起動は通ったが tap3 collect は VA でも 7.45MB を確保できず (2026-12-01)

- 起動ストールは解消 (プール v1 のフリーリストが原因だったことの
  裏付け)。tap1 257.4s (count 1) → tap2 266.6s (count 2) →
  tap3 276.0s の後、従来型の凍結に入った (run は 364s 時点で
  外部 SIGTERM により終了したが、凍結配置は tick 29〜30 で確定)。
- 凍結時: collecting=1、wstage=36、loopN=2、**loopSize=7,452,388、
  loopData=0**、loopStage=53、activeCount=1、mallocIn==mallocOut。
  **poolUsed=7,471,104 (予約5件)** = 既存世代セグメント等が VA
  予約として約 7.47MB を占有した状態で、新セグメント 7.45MB の
  VirtualAlloc が失敗した。CRT ヒープの断片化ではなく、collect
  ピーク (旧世代 + 新世代の同時保持) における 32MB スロットの
  VA 総量/連続性の不足が失敗の実体であることが VA 経路でも再確認
  された。
- コード実読で追加判明: minimumNextGen1Capacity は
  gen1.position() - tenureFootprint + incomingFootprint + padding
  で、「下限」は実質ライブ集合の見積りそのもの。gen1 は
  desired==minimum で ctor に渡るため、見積り全額が取れなければ
  shrink の余地なく expect 経路へ進む。
- W33 (修正第3案 = W22 + W32 の併用): heap-w.cpp で ctor へ渡す
  下限だけを見積りの 1/4 (最低 16384 ワード) に下げ、ctor の
  shrink ループが VA 経路で小さいセグメントを掴めるようにする。
  W22 単独では 1.86MB の CRT malloc が断片化で失敗したが、
  VA 経路なら同サイズは確保できる見込み。collect2 が縮小した
  セグメントで完走するかが判定点。

## W33 結果: shrink は回ったが 1.87MB の VA すら確保できず (2026-12-01)

- tap1 266.6s → tap2 275.9s → tap3 285.4s → 376.7s WEDGE。
  凍結配置: collecting=1、wstage=36、**loopN=23、loopSize=1,868,492、
  loopData=0**、loopStage=53、poolUsed=7,471,104 (5件)、
  deep capture PC=0x80236A7C。shrink ループは下限 (見積り/4)
  まで 23 回回ったが、全ての要求が失敗した。collect ピーク時の
  スロット VA は、1.87MB の連続空きすら存在しない状態である
  ことが VA 経路で確定した。
- 残る曖昧さ: W24 (4MB cap) は collect2 入口までは進んだが、
  abort の正体は未採取 (W26 の copyTo assert は示唆止まり)。
  「見積り未満のセグメントでは collect2 が完走できない」は
  未証明のままである。
- W34 (最終判定実験): ctor 下限を見積りの 1/16 まで下げる。
  約 465KB の VA が取れればセグメントは確保され、collect2 が
  完走するか (成功) / collect2 内で abort するか (見積り未満
  セグメント不可が確定) が決着する。465KB すら取れなければ
  ピーク時の VA 枯渇が最終結論になる。いずれの結果でも本実験を
  もってサイズ側・割当側の修正空間は打ち止めとし、キャンペーン
  を締める。

## W34 結果: セグメントは確保できたが collect2 が abort — 判定確定 (2026-12-01)

- tap1 265.5s → tap2 275.0s → tap3 284.4s → 384.1s WEDGE。
  凍結配置は全 run で初めて変化した: **wstage=20 (collect2 到達)、
  loopN=7、loopSize=686,548、loopData=03631004 (確保成功)、
  poolUsed=8,192,000 (6件)**、loopStage=53。shrink ループは
  約 687KB のセグメントを VA で確保し collect は collect2 へ
  進んだが、collect2 の内側で expect → abort → crash に入り
  従来どおりの例外ホールドで凍結した。
- これにより最後の曖昧さが解消した: **見積り (約7.45MB) を
  大きく下回るセグメントではコピー式 collect は完走できない**
  (W24 の 4MB cap での collect2 abort とも整合。具体的にどの
  expect かは未採取のまま — W26 の copyTo assert は示唆止まり)。

## キャンペーン W 締め (2026-12-01、後任ライン)

### 完了条件への判定

1. **再現と数値条件: 達成。** AOT バイナリ + AwtDemo、タップ3回
   (約9秒間隔) で再現。凍結は tap3 の MOUSE_PRESSED リスナ書込み
   直後、EDT の collect 内で発生する (W2 で確立、W31〜W34 で再確認)。
2. **ウェッジ状態の採取: 達成。** ネイティブ watchdog が凍結後も
   dump を継続し、保持者 (EDT)、カーネル待ち PC=0x80236A7C、
   collecting/exclusive の凍結、collect 段マーカー、割当ループ
   状態 (loopN/loopSize/loopData)、malloc カウンタ均衡、VA 予約
   状態まで採取済み (W5〜W34)。
3. **原因同定: 達成 (W21 で確定)。** 連鎖は次のとおり:
   tap3 の割当バースト → EDT ローカルヒープ満杯 → collect が
   gen1 高水位由来の約7.44MB セグメントを要求 → 32MB スロット
   では確保不能 → desired==minimum で shrink 不可 → expect →
   MySystem::abort → crash() の故意フォルト → この WinCE では
   未処理ネイティブ例外がプロセスを殺さずスレッドを例外
   ホールドに残す → exclusive/collecting が永久に解放されず
   全 VM スレッドがセーフポイントで停泊 = ウェッジ。
4. **修正: 未達 (到達限界として記録)。** サイズ側・割当側の
   最小修正は全て実測で棄却された (下表)。残る方向は GC の
   構造変更を要し「最小修正」の範囲を超えるため、提案に留める。

### 修正試行の全数 (実測)

| 試行 | 内容 | 結果 |
|---|---|---|
| W22 | ctor 下限を見積り/4 (CRT malloc) | shrink 23回、1.86MB でも malloc NULL |
| W24 | desired 4MB cap + 下限引下げ | セグメント確保、collect2 で abort |
| W25 | -Xmx 12MB clamp | セグメント要求不変 (7.46MB) — 要求は上限でなく高水位駆動 |
| W26 | gen1 のみ 4MB cap | W24 と同型 |
| W27〜W30 | 起動時予約プール (フリーリスト) | 起動時に決定論的ストール (main がチェックインせず) |
| W31 | プール無効化 (二分) | 正常起動 + 従来型ウェッジ = ストール原因はプール割当経路と特定 |
| W32 | 大口割当を VirtualAlloc 直接化 | 起動正常。7.45MB の VA 確保失敗 (予約5件 7.47MB 占有下) |
| W33 | W32 + 下限/4 | shrink 23回、1.87MB の VA も失敗 |
| W34 | W32 + 下限/16 | 687KB 確保成功 → collect2 で abort |

読み: ピーク時のスロット VA には 1.87MB の連続空きがなく、
687KB〜4MB のセグメントではコピー式 collect が完走しない。
旧世代 (約7.47MB の VA 予約ほか) と見積り全額の新セグメントの
同時保持が 32MB スロットの上限を超える、という構造が実測の
全数と整合する。

### 残る修正方向 (提案のみ、未実施)

- 次世代セグメントの VA を前回 collect の完了時 (VA に余裕が
  ある時点) に先行予約し使い回す — heap のライフサイクル変更。
- collect2 のセグメント連鎖 (満杯時に追加セグメントを取る)
  — GC 本体の変更。
- gen1 position が小さいうちに major collect を早発する
  トリガ追加 — ただしライブ集合自体が大きい場合は無効
  (ライブ集合の実測は未実施。インタプリタ版が完走する理由も
  そちら側は未計測のまま)。

### 棄却済み候補 (再掲、前任分を含む)

GC チェックイン待ち (activeCount=1)、クラスモニタ保持、
ファイル I/O ハング、ゲストサスペンド、killZombies の join
(W11 A/B)、VM Mutex/Monitor 待ち (waitobj/waitctx=0)、
malloc 内部 (カウンタ均衡)、abort=ExitThread によるスレッド
消失 (STILL_ACTIVE)、Monitor::wait の lost-wakeup (コード実読)、
診断 jar の人工物説 (W2 で原デモ再現)。

### 環境メモ

- ビルド再現手順 (build-w/ の obj 再構築 + pelink_map リンク) は
  後任が再構成し、未変更ソースの再コンパイルでバイト一致を
  確認済み (ce-watchdog.o / sys-wince-w.o)。heap-w.o は .text が
  W33/W34 変更分のみ差分。
- 2026-12-01 の run 途中でホスト VM が再構築され clang-19 が
  一時消失した (apt の os-intent リプレイで復旧)。W32 run は
  外部 SIGTERM で 364s に切断されたが、凍結配置は採取済みで
  判定に影響なし。

## MEMORY 追記案 (サンドボックス MEMORY.md へは親ラインが反映すること)

- キャンペーン W (自前ビルド Avian の AOT/JIT ウェッジ) は
  2026-12-01 に締め。原因は W21 で完全同定済み: tap3 の collect
  が約7.44MB の次世代セグメントを要求し、32MB CE スロットで
  確保できず、expect → abort → crash() の故意フォルトが
  WinCE の例外ホールド (未処理例外でもプロセスは死なず、
  フォルトしたスレッドがカーネルに保持され続ける) に入り、
  exclusive/collecting を握ったまま永久凍結する。
- 修正は未達 (到達限界)。実測で棄却: セグメント cap (W24/W26)、
  ctor 下限引下げ (W22/W33)、-Xmx clamp (W25)、予約プール
  (W27〜W30、起動ストール)、VirtualAlloc 直接化 (W32)。
  W34 で 687KB セグメントは確保できたが collect2 が abort し、
  「見積り未満ではコピー式 collect は完走しない」ことが確定。
  ピーク時の VA 連続空きは 1.87MB 未満。
- 残る方向 (提案のみ): 次世代セグメント VA の先行予約、
  collect2 のセグメント連鎖、major collect の早発トリガ。
  ライブ集合サイズとインタプリタ版が完走する理由は未計測。
- 記録: work-jvmown/CAMPAIGN-W.md (W1〜W34)、
  reports/jvm-ownbuild.md §6。ビルド再現手順は確立済み
  (build-w/、未変更 TU のバイト一致で検証)。

---

# キャンペーン W 続編 (2026-12-01、ユーザー指示「いろいろやってみて」)

W 本編が提案に留めた3方向 (次世代 VA 先行予約 / major collect
早発トリガ / collect2 セグメント連鎖) を順に実測する。成功条件は
従来どおり: AwtDemo が3タップ完走して Count 3 に到達し、
ハートビートが60秒継続すること (ドライバ SUCCESS)。

## W35 (試行1 初版): VA リージョン先行予約 — 予約は成功したが リージョン内断片化で失敗

- 実装 (build-w/src/wince-w.cpp): 最初の大口割当にて 20MB を
  MEM_RESERVE のみで先行予約 (ラダー 20→8MB)。>=256KB の要求は
  リージョン内を MEM_COMMIT して供給。メタデータはリージョン外の
  静的 extent テーブル (256件) で管理し PoolGuard で直列化
  (W27 の in-band フリーリストとは構造的に別物)。供給できない
  要求は W32 の単独 VirtualAlloc → CRT malloc へフォールバック。
  heap は W19 計装状態 (素のセマンティクス) に復元。
- 結果: **WEDGE** (421.7s)。ただし新しい実測が取れた:
  - 予約は成功: poolSize=20,971,520 (20MB)、regionBase=0x00580000。
  - 凍結時 poolUsed=7,254,016、致命的要求 loopSize=7,435,312、
    loopData=0、loopStage=53 (従来型の abort→例外ホールド)。
  - 空き総量は約13.7MB あるのに単一 extent が 7.44MB に届かず、
    regionFb=2 (致命的要求を含むフォールバック) の末に失敗した。
    → 失敗の実体はリージョン内部の断片化 (中間で解放された旧
    セグメントの穴が生きている extent に分断される) と確定。
- W36 (試行1 改良): 大口 (>=1MB、セグメント級) はリージョン
  上端から、<1MB は下端から割当てる両端方式にし、大セグメント
  同士だけが隣接する配置にして致命的 collect の時点で旧 gen1 の
  下に一続きの空きが残るようにする。

## W36 (試行1 改良): 両端割当でも失敗 — 配置だけでは説明できない

- 実装: regionAllocate を両端方式に変更 (>=1MB はリージョン
  上端から最高位置の空き extent の末尾へ、<1MB は下端から
  first-fit)。それ以外は W35 と同一。
- 結果: **WEDGE** (386.4s)。凍結配置は W35 と同型:
  loopSize=7,468,588、loopData=0、loopStage=53、
  poolUsed=7,262,208、poolSize=20,971,520、regionFb=2。
  tick 4 で 4,654,884 バイトのセグメントがリージョン内で成功
  (loopData=013D9004 はリージョン内) した後の致命的 collect。
- 考察: 空き総量約13.7MB に対し最大連続空きが両方式とも
  7.47MB 未満という結果は、単純な配置モデルでは説明がつかない。
  切り分け不足のため W37 で計装を追加して再走する:
  (1) watchdog に extent テーブルのスナップショット
  (offset/size/使用中フラグ) を毎 tick 出力、(2) GlobalMemory
  Status の availPhys/availVirt を併記し、「VA 断片化」説と
  「物理メモリ枯渇で MEM_COMMIT が失敗」説を判別する。

## W37 (試行1 診断): 真因は VA でなく物理メモリ枯渇と確定

- W36 と同一バイナリ + watchdog 計装追加 (extent テーブルの
  スナップショットと GlobalMemoryStatus を毎 tick 出力)。
  結果は WEDGE (363.6s) だが、凍結時の実測がモデルの誤りを正した:
  - リージョン内の空きは単一 extent で **13,717,504 バイト**
    (offset 1,331,200〜) あり、7.44MB の要求に対して VA は
    十分足りていた。extent 配置は健全 (使用中は両端と中央下部、
    空きは一続き)。
  - 一方 **availPhys は 724,992 バイト** (totalPhys 93,745,152)。
    推移: tick 0 = 12,963,840 → tick 4 = 4,485,120 (健全な
    4.65MB セグメントのコミット後) → tick 16 = 1,966,080 →
    凍結時 724,992。リージョン外の消費 (CRT ヒープ増殖・
    ネイティブ側割当) も含め物理空きは単調減少する。
  - よって致命的失敗の実体は **MEM_COMMIT に必要な物理ページの
    枯渇**。W22/W33 で 1.86〜1.87MB が失敗し W34 で約687KB が
    成功した事実も、当時の物理空きの量で一貫して説明できる
    (従来の「VA 連続性の不足」という W32/W33 の解釈は訂正する)。
- W38 (試行1 変種「先行コミット」): リージョン初期化時に
  次世代用スロット (8.5MB、ラダーで縮小可) をリージョン上端に
  MEM_COMMIT まで済ませて保持し、大口要求はまずそこから渡す。
  解放時もデコミットしない。ピーク時点で新規物理ページを
  必要としないことが狙い。コミットは最初の大口割当時点
  (物理空きがまだ大きい VM 起動初期) に行う。

## W38 (試行1 変種「先行コミット」): 起動時ストールで不成立

- 実装: リージョン初期化時に上端 8.5MB (ラダー 8.5/7.5/6.5/
  5.5MB) を MEM_COMMIT まで済ませたピン留めスロットを保持し、
  大口要求はまずそこから渡す。解放時もデコミットしない。
  コミット自体は成功した (tick 0 の extent は
  [0+12058624F][12058624+8912896U]、availPhys は W37 の
  12,963,840 に対し 5,033,984 で、差分がコミット分と整合)。
- 結果: 2回ともタップに到達せず。1回目はホスト OOM で QEMU が
  kill され不成立 (証拠不採用)。2回目は **TIMEOUT (1205.9s)**:
  デモは "main start" + heartbeat 1 までで停止し、watchdog の
  VM 状態 (mallocIn=7744、t=12 a=2、exclusive=main、
  waitra=000DF014) が 1000 秒以上不変の起動時ストール。
  W35〜W37 (ピンなし) は全てタップまで進行したことと対照的で、
  先行コミットが起動を止める決定的な回帰と判断する。機序の
  特定は追わない (W27 のプール起動ストールと同型の「割当層の
  変更が起動過程を止める」事象。物理空きが tick 0 で約5MB、
  凍結時 1,884,160 バイトまで落ちており、シェル/GWES 側を含む
  起動過程の物理飢餓が最有力)。
- **試行1 の総括 (棄却)**: VA の先行予約は W37 で「ピーク時に
  13.7MB の連続空き extent が実在する」ことまで確認でき、
  VA 側の問題は実在しない。拘束条件は物理ページであり、
  予約だけではコミットが通らず (W35〜W37)、先行コミットは
  起動を壊す (W38)。割当層での解決はここまでとする。

## 試行2 (major collect 早発) の設計

- W39a (対照): heap は W19 計装 + collect 回数カウンタ
  (総数/major 数) のみ。ベースラインの collect 回数を実測する。
- W39b (本試行): local::collect の入口で mode を常に
  MajorCollection にし、全 collect を major 化する。見積り
  (minimumNextGen1Capacity) が縮むか、collect 回数がどれだけ
  増えるかを W39a と比較する。割当層は W34 状態 (VA 直接化)
  に戻し、試行1 の変更と混ぜない。

## W39a (試行2 対照): ウェッジまでの collect は僅か2回

- heap は W19 計装 + collect カウンタのみ、割当層は W34 状態。
  結果は従来型 WEDGE (377.7s)。凍結時 **collects=2, majors=0**:
  collect #1 (minor) が 4,654,272 バイトのセグメントを確保して
  成功し、collect #2 (minor) の 7,473,564 バイト要求で従来型に
  凍結した。availPhys は凍結時 856,064 バイト。
- 含意: バーストの過程で collect は何度も走るのではない。
  「早めに発火させる」対象の列自体が存在せず、見積りは
  collect #1→#2 の間に (gen1 への直接割当で) 4.65MB→7.47MB に
  育つ。早発トリガの前提がこのワークロードでは成立しない。

## W39b (試行2 本試行): 全 collect major 化は別様相の硬直停止

- local::collect 入口で mode を常時 MajorCollection にした。
- 1回目: 初期描画中に停止し watchdog も tick 13 で停止
  (シリアルに起動時自己テストの Data Abort も無く、交絡の
  疑いで不採用とし再走)。
- 2回目: **WEDGE 判定 (377.2s)** だが様相が異なる。count 2 まで
  完走し tap3 配送後に停止。watchdog は tick 23 (collects=1,
  majors=1, collecting=0 の健全状態) を最後に停止し、従来型の
  「collect 中に exclusive を握って凍結」とは違う。major collect
  はこのワークロードでは通常到達しない経路 (W39a で majors=0)
  であり、その経路を含む実行が VM/watchdog 双方の停止に至った。
  機序の特定 (major 経路の潜在不具合か、共有資源でのフォルトか)
  は本試行の判定には不要と判断し追わない。
- **試行2 の総括 (棄却)**: (根拠1) 対照実測で collect は2回
  しかなく早発の余地がない。(根拠2) 見積り式は mode に依存
  せず、major 化しても 7.47MB の要求は変わらないはずで、
  実際にも完走しなかった。(根拠3) 性能計測以前の問題として
  major 化は別の停止様相を導入した。

## W40 (試行3 の前提測定): 見積りの内訳と実コピー量

- 試行3 (セグメント連鎖) の成否は「実際にコピーされるライブ
  量 L」と「見積り 7.47MB の内訳」に懸かる。W24/W34 から
  L > 4MB の下限だけが分かっている。initNextGen1 で見積りの
  構成要素 (gen1 position/capacity、tenureFootprint、
  incomingFootprint、gen1Padding、minimum) を記録し、
  copyTo で nextGen1 への累計コピーバイト数を数える診断 run
  を W39a 構成で実施する。

## W40 (見積りの内訳、2サンプルで再現): 主犯は incomingFootprint

- W39a 構成 + initNextGen1 での見積り構成要素の記録と
  copyTo での nextGen1 への実コピーバイト数カウンタ。
  2回とも従来型 WEDGE (w40: 375.2s / w40b: 381.9s、
  w40b は環境再起動後に再インストールした clang-19 で
  W40 ソースを再ビルドしたもので、toolchain の健全性も兼ねて確認)。
- 致命的 collect の見積り内訳 (バイト):

  | 要素 | W40 | W40b |
  |---|---|---|
  | gen1.position (実在内容) | 2,595,432 | 2,594,948 |
  | gen1.capacity | 4,376,960 | 4,371,936 |
  | tenureFootprint | 0 | 0 |
  | incomingFootprint | 4,417,900 | 4,257,436 |
  | gen1Padding | 4,272 | 544 |
  | minimum (= 要求の核) | 7,017,604 | 6,852,928 |

- incomingFootprint は Machine::footprint(rootThread) =
  全スレッドの (heapOffset + heapIndex + backupHeapIndex) 合計、
  すなわち全スレッドローカルヒープの未回収内容。見積りの
  約63% はこちらで、collect #1 の実コピー量は 2,595,432 /
  2,594,948 バイト (collect #1 後の gen1.position と一致)。
- 凍結時 availPhys の実測系列: 528,384 (W40) / 626,688 (W40b) /
  724,992 (W37) / 856,064 (W39a)。いずれも 0.9MB 未満。

## W41 (L2 の直接測定の試み): 交絡により不成立

- 4MB キャップ (W24 と同じ条件) + copyGen1 カウンタで
  「collect2 が何バイトコピーしてから詰まるか」を直接測る
  計画だった。5回試行し、4回が collect 到達前のプロセス全体
  停止 (est 全て 0、watchdog も数 tick で停止)、1回が
  ホスト側 QMP 接続失敗。期間中ホスト負荷は 8〜11 で
  他ライン (QEMU サンドボックス) のゲストも稼働していた。
  キャップのコードは collect 時にしか実行されず、est=0 が
  collect 未到達を証明する以上、この停止はキャップ起因では
  あり得ない (環境交絡と判定)。直接測定は不成立として記録し、
  試行3 の判定は既存実測 (W24/W26/W34) に依拠する。

## 試行3 (collect2 のセグメント連鎖): 実測算術により到達不能

- 連鎖の要否は「実コピー量 L2 を collect 中に新規コミット
  できるか」に尽きる。W40 で判明した構造:
  - L2 の下限: W34 で 687KB のセグメントが collect2 の途中で
    abort (L2 > 約0.69MB、直接)。W24 では 4MB のセグメントが
    collect2 に到達して abort し、W26 の残留マーカー解析で
    copyTo の assert (セグメント満杯) と判定済み
    (L2 > 約3.9MB)。collect #1 の実コピー量 2.59MB という
    実測も、このワークロードのコピー量が MB 規模である
    ことを裏付ける。
  - collect 中はソース側メモリを一切解放できない。
    copy2 は転送ポインタをソースオブジェクトの先頭ワードに
    書き込み、後続の訪問がそれを読む (in-place forwarding)
    ため、gen1 セグメントもスレッドヒープのチャンクも
    collect 終了まで読み取り可能でなければならない。
    チャンクの解放は doCollect の collect 復帰後、旧 gen1 の
    差し替えは replaceWith (collect2 後) である。
  - よって連鎖してもピーク時の新規コミット必要量は L2 全量
    であり、分割は助けにならない。必要量 > 約3.9MB に対し
    致命的時点の availPhys は実測 0.53〜0.86MB。
    **約3MB 以上の不足** であり、VA の配置の問題ではない。
- in-place forwarding を側表方式に置き換えてソースを漸進
  解放する案は「セグメント連鎖」の範囲を超えるコレクタ
  再設計であり、本続編の試行としては実施しない (未実施と
  明記する)。仮に完全な漸進解放ができたとしても、解放可能な
  上限は gen1 内容 2.60MB + チャンク 4.42MB で、コピー順序が
  ルート/グラフ順である以上ピークは L2 と解放ペースに依存し、
  保証は得られない。

## 続編の締め (2026-12-01)

ユーザーの「いろいろやってみて」を受けた3方向の結果:

| 試行 | 結果 | 決定的な実測 |
|---|---|---|
| 1. 次世代 VA の先行予約 | 棄却 | 予約のみではピーク時に物理ページをコミットできない (凍結時に領域内に 13,717,504 バイトの空き extent があり availPhys は 724,992)。先行コミット版は起動 stall で回帰 |
| 2. major collect の早発 | 棄却 | 対照実測でウェッジまでの collect は2回のみで早発の余地なし。見積り式は mode 非依存。全 major 化は count 2 後に別様相の全体停止 |
| 3. collect2 のセグメント連鎖 | 到達不能 (算術) | L2 > 約3.9MB (W24/W26)、collect 中は in-place forwarding のためソース解放不可、ピークの新規コミット必要量 = L2、availPhys 実測 0.53〜0.86MB |

副次的な確定事項:
- **W 本編の根本原因解釈を訂正する**: 拘束条件は VA の連続性
  ではなく物理メモリである。W37 の extent スナップショットが
  決定的証拠 (空き 13.7MB の VA を抱えて 7.44MB のコミットが
  失敗)。W32/W33 の「予約に占有されて確保不能」という解釈は
  誤りで、正しくは「コミット用の物理ページ不足」。
- 見積り 7.44MB の内訳は gen1 実在 2.60MB + スレッドヒープ
  未回収分 4.26〜4.42MB (63%)。後者はバーストの若い割当で、
  実生存率は collect #1 の実績 (2.59MB) から見て低いと
  推測されるが、L2 自体の直接測定は W41 の交絡により未達。
- 成功条件 (AwtDemo 3タップ完走・Count 3) を満たした試行は
  なし。修正は未達成のまま、3方向すべてに数値根拠つきの
  判定がついたことをもって続編を到達限界として締める。
  残る方向はコレクタ再設計 (転送方式の変更、スレッドヒープ
  の分割回収、過大見積りの前提そのものの変更) であり、
  本キャンペーンの範囲外として明記する。
- 環境メモ: 続編中にランタイム再起動があり clang-19 が
  一時消失、apt で再インストールして復旧した (W40b 以降の
  バイナリは再インストール後の clang-19 製。W40 の数値が
  W40b で再現したことで toolchain 差異の影響なしを確認)。
  ホスト負荷 8〜11 + 他ラインのゲスト稼働が起動 stall の
  交絡要因になった (W38 再走・W39b 1回目・W41)。

## MEMORY 追記案 (続編分、親側でマージ)

- キャンペーン W 続編 (2026-12-01、ユーザーの「いろいろ
  やってみて」): 3方向すべて判定つきで終了、修正未達成。
  試行1 (VA 先行予約): 棄却。拘束は VA でなく物理メモリ
  (凍結時、予約領域内に 13.7MB の空き extent、availPhys
  0.72MB) — W 本編の根本原因解釈を訂正。先行コミット版は
  起動 stall の回帰。試行2 (major 早発): 棄却。ウェッジまで
  collect は2回のみで早発の余地なし、見積りは mode 非依存、
  全 major 化は別様相の全体停止。試行3 (セグメント連鎖):
  実測算術で到達不能。実コピー量 L2 > 約3.9MB (W24/W26)、
  in-place forwarding のため collect 中はソース解放不可、
  ピーク新規コミット = L2 に対し availPhys 0.53〜0.86MB。
- 見積りの内訳 (W40、2サンプル再現): 7.44MB = gen1 実在
  2.60MB + 全スレッドヒープ未回収分 4.26〜4.42MB (63%) +
  padding 数KB。tenure は 0。
