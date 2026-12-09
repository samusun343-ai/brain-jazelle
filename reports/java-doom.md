# Java DOOM 移植 (Brain 上の Mysaifu JVM で DOOM を動かす)

> **位置づけ注記 (2026-12-09)**: 本書は旧ラインの応用実験の記録であり、本文は当時の記録のまま残してある。Mysaifu JVM 上で DOOM を動かした移植記録で、Jazelle 仕様の確定事項を述べる文書ではない。Jazelle 仕様の現行の確定事項は正本 `specs/latest/jazelle-scrapbox-fixed.txt` (内部版は `specs/jazelle-spec.md`) による。

任務: Brain 上の Mysaifu JVM (Java 1.6、AWT 実動実証済み、
jvm-feasibility.md §5〜§9) で、純 Java 製 DOOM を実際に動かし、
画面と速度を実測する。

## 1. 候補選定 (2026-11-27)

- 第一候補 **Mocha Doom** (純 Java の DOOM ソースポート、
  LinuxDoom の手作業移植。描画は BufferedImage ベースの AWT 経路)。
  要求は JRE 6 以上 (公式 FAQ)。
- 入手経路の実測:
  - gaborbata/vanilla-mocha-doom (現行フォーク): `java.util.function` /
    `Optional` / `stream` 等の **Java 8 API を多用** しており、
    Java 1.6 への吸収は大規模になるため不採用。
  - SourceForge 公式 zip (mochadoom-alpha-16.zip、2012) は
    ミラー経由のダウンロードが途中で切断され取得未達。
  - **AXDOOMER/mochadoom の git 履歴から、SourceForge SVN クローン
    直後の状態 (commit 6889593、2015-03-10) を採用**。
    387 ファイル、**Java 7/8 API の使用 0 件** を grep で確認。
    Java 8 化リファクタ (2017-04) より前の純 Java 6 コードベース。
- 作業コピーは work-doom/src (mocha-orig は参照用に無変更で保持)。

## 2. WAD

- シェアウェア版 DOOM1.WAD v1.9 を vanilla-mocha-doom リポジトリ
  同梱分から取得 (シェアウェアは配布可能。同梱の
  doom-wad-shareware-license.txt が根拠)。
- 実測照合: サイズ 4,196,020 バイト、MD5
  f0cefca49926d00903cf57551d901abe、SHA-1
  5b2e249b9c5133ec987b3ea77596381dc0d6bc1d
  — DoomWiki 記載の v1.9 既知値と完全一致。

## 3. Mysaifu rt.jar の棚卸し (実物: sd-jvm46.img から抽出)

- rt.jar は GNU Classpath フルセット (7,862 ファイル)。
  - javax/swing: 1,383 クラス (DoomFrame の JFrame 用)
  - javax/sound/sampled 35 + midi 26 クラス、さらに
    **gnu/javax/sound/sampled/wce (18) と midi/wce (13)** という
    WCE 専用プロバイダが存在 → 音が出る可能性が残る
  - java/awt 176、awt/image 55、awt/event 43、nio 34、
    util/concurrent 134、util/logging 21 — Mocha の要求は概ね充足
- Mocha 側の前提: 起動は `i.Main`。描画の要は awt パッケージの
  DoomFrame (JFrame 継承、Swing の使用は窓枠まわりのみ) と
  AWTDoom (Canvas + drawImage(BufferedImage))。

## 4. ビルド (2026-11-27)

- ecj で rt.jar を bootclasspath に `-source 1.6 -target 1.6` で
  コンパイル。初回は 102 件のエラーで、内訳は全て「元コード側の
  未完成・対象外・Classpath 欠落 API」に切り分けできた:
  - 除外 (参照ゼロまたはコメント内のみ): g/Overflow.java (C の生
    コード混入)、doom/net.java (解決不能 import の残骸)、
    rr/parallel/ParallelRenderer2.java と v/ParallelTrueColorRenderer
    .java (並列レンダラの未完成実験。DoomMain 内の使用は全て
    コメントアウト)、awt/SwingDoom.java (参照ゼロ)
  - 最小改変: DoomMain から ParallelRenderer2 の import 削除、
    i/DoomSystem の未使用 `import sun.misc.VM` 削除、
    w/DoomIO の `String(byte[],int,int,Charset)` → Charset 名文字列
    版へ (3 箇所。Classpath の String に Charset 版コンストラクタ
    が無い)、s/DavidMusicModule の `MidiSystem.getSequencer(false)`
    → 引数なし版 + `Sequencer.setLoopCount` 削除 (Classpath の
    Sequencer に無い。音楽は -nosound で無効化するため実害なし)
- 再コンパイル: **エラー 0 件、671 クラス**、クラス版数 50 を実測。
- ランチャ BrainDoom.java を自作: stdout/stderr を
  \Storage Card\doom_result.txt へリダイレクトし、i.Main を
  `-iwad \JT\doom1.wad -config \JT\default.cfg -nosound`
  (timedemo 時は `-timedemo DEMO1` 追加) で呼ぶ。FPS は Mocha
  組込みの timedemo 終了時出力「timed %d gametics in %d realtics
  = %f frames per second」で実測する設計。
- doom.jar (672 クラス、1,107,382 バイト) を作成。
- ゲスト用 default.cfg は color_depth 行を外して Indexed (8bit)
  レンダラを選択、use_mouse=false、音量 0。
- probe31 (jvm_probe31.c、probe30 改変): jtest から DOOM.JAR /
  DOOM1.WAD / DEFAULT.CFG を \JT へステージングし、BrainDoom を
  2 フェーズ (200 秒 + ウィザード通過待ち 300 秒 + 600 秒) で
  起動する SDU entry0。clang+pelink でビルド (10,240 バイト、
  coredll 輸入 24 件)、SDU 検証合格 (版数 3700)。
- SD (sd-doom1.img = sd-jvm46.img の複写へ外科的編集):
  SDU をインプレース差替え。jtest の第1クラスタ内 SFN スロットを
  SFN のみのエントリで乗っ取り (slot4=DOOM1.WAD、slot7=DOOM.JAR、
  slot13=DEFAULT.CFG。前任ライン §9.4 の知見: 第2クラスタの
  追加エントリは名前で開けないため)。fatcat 読み戻しで
  WAD の MD5 一致・jar サイズ一致を確認。
- ホスト側スモークテスト: WAD 読込みと起動バナー表示までは到達
  (V_Init 直前)。その先はホスト JRE の AWT ネイティブ lib の
  依存 (libXtst) がホストに無く中断 — ホスト環境の問題であり
  コードの問題ではないため、実測はゲストで行う。

## 5. ラン A (attract) 第1回 — V_Init で NPE (2026-11-27)

- ステージングは完全成功 (COPY_JAR/WAD/CFG 全て成功、JT_*_EXISTS=1)。
  JVM 起動、WAD 読込み、起動バナー表示、「Indexed 8-bit mode
  selected...」まで到達。
- **V_Init で NullPointerException**:
  `ColorModel.createCompatibleWritableRaster` →
  `ComponentSampleModel.createDataBuffer` →
  `DataBufferByte.<init>` (DataBufferByte.java:85)。
  呼出元は `v.BufferedRenderer.setScreen` (icm が dummy の
  IndexColorModel(8,256,...) の状態で呼ばれる経路)。

## 6. ラスタ切り分け (RasterTest、ラン C/D)

- 単体テスト RasterTest をゲストで実行 (probe33/34、sd-doom3/4)。
  途中、probe33 はコピー元パスにドットを欠いた
  ("RASTER~1CLA" と書くべきところ) ため GLE=2 で失敗 — 自分の
  凡ミスで、FAT 構築自体はホスト読み戻し MD5 一致で正常だった。
- 結果: **320x200 では createCompatibleWritableRaster は成功**
  (len=64000)、`new BufferedImage(icm, raster)` も成功、
  Frame+Canvas への無拡縮 drawImage でテストグラデーションが
  画面に実際に描画された (shots/doom4-s027.png)。
  ただし拡縮版 drawImage (第2描画) は画面に現れなかった —
  Mysaifu の WCE ピアでは拡縮 drawImage が描画されない可能性。
  DoomFrame.paint は無拡縮版 drawImage(screen, X_OFF, Y_OFF, this)
  を使うため本線には影響しない見込み。
- Doom 側の差分: Mocha の既定ビデオスケールは **3 倍**
  (v/VisualSettings: default_scale=triple_vanilla) で、
  レンダラは 960x600 で生成される。320x200 が通り 960x600 が
  落ちる、というサイズ依存が NPE の最有力仮説。
- 対策: BrainDoom の引数に **`-multiply 1`** を追加 (320x200 化)。
  800x480 の画面にも適合し、速度面でも有利。コード改変なし。

## 7. ラン A' (-multiply 1) — NPE はサイズ依存ではなかった

- BrainDoom の行番号が変わっており新 jar の実行は確認できたが、
  同一スタックで NPE が再発。サイズ仮説は棄却。
- 切り分け用に BufferedRenderer.setScreen へ実引数のログと
  手動ラスタ (DataBufferByte + createInterleavedRaster) への
  フォールバックを追加して再実行 (ラン A''):
  - 実引数は w=320 h=200 (-multiply は効いていた)
  - **idx=0,1 は成功、idx=2,3 は NPE** → 呼出回数依存の失敗
  - 手動ラスタへの切替は成功したが、その直後に
    **OutOfMemoryError** (スタックなし)
  - つまり根本因はメモリ圧: Mysaifu の既定ヒープが小さく、
    割当て圧で Classpath 側が NPE を化けて出す。
- RasterTest2 (ラン E) では A=素、B=可視 Frame 後、C=パレット
  形式 icm、D の全段で createCompatibleWritableRaster が成功
  しており、「文脈」ではなく「累積割当て量」が引き金と整合。

## 8. ヒープ拡大 (-Xmx64M) と次の壁 (ラン A3)

- Mysaifu の jvm バイナリに `-Xmx` オプションがあることを
  文字列から確認 (" -Xmx%dK" 等)。probe36 で
  `jvm.exe -Xmx64M -cp ...` とし、BrainDoom に
  Runtime.maxMemory() の出力を追加。
- 実測: **heap max=67,108,864 (64MB)**、total=64MB。
  **setScreen は 4 件全て成功** (NPE 消滅、手動フォールバック
  は保険として残置)。V_Init/Z_Init/W_Init/VI_Init (パレット
  14 種・ガンマ 5 段の構築) まで通過。
- 次の壁: **InitGraphics で "Error creating AWTDoom frame.
  Exiting. Reason: width<=0 height<=0"**。
  真因は MochaEvents.createInvisibleCursor():
  `Toolkit.getBestCursorSize(2,2)` が WCE ピアでは 0x0 を返し、
  `new BufferedImage(0,0,TYPE_INT_ARGB)` が SampleModel の
  検証例外を投げる。対策として寸法を 1 以上にクランプし、
  失敗時は既定カーソルを返すよう最小改変した。
  (副次観測: "Could not set the input context to US! Keyboard
  input will be glitchy!" の警告が出る。入力確認時に要注意。)

## 9. ラン A4 (カーソル修正後) — 起動は TranMap で長期停滞

- InitGraphics を通過し、"Shareware!" バナー、Tables/M_Init/
  R_Init を進行。プローブのウィンドウ列挙で
  **"Mocha Doom Alpha 1.6" というタイトルのフレーム
  (800x480、Canvas 子ウィンドウ付き) の存在を確認**。
- ただし **R_InitTranMap ( translucency 表の自前計算)** で
  長時間停滞: 256×256×256 の float 距離計算で、エミュレーション
  下の解釈実行では 25 分以上経っても終わらなかった (画面は
  黒いキャンバスのまま)。計算自体は決定的な純粋計算。
- 対策: RendererState の計算をホストで逐語複製 (TranGen.java)
  して **tranmap.dat (65,536 バイト) を事前生成** (ホストでは
  0.9 秒)。MD5 b8f98054a8e1ebb835f4555a9f8edbb0。
  Mocha は `-tranmap <file>` で外部表を読めるため、
  BrainDoom の引数へ `-tranmap \JT\tranmap.dat` を追加し、
  probe37 で jtest スロット 10 を TRANMAP.DAT に乗っ取って
  ステージングするようにした。

## 10. ラン A5 (tranmap 事前配置) — タイトル画面に到達

- 起動が完走: TranMap はファイルから読込、R_Init/P_Init/
  I_Init/S_Init/HU_Init/ST_Init を全て通過し、ステータスバー用
  の第 5 画面 (320x32) まで生成。
- **タイトル画面 (TITLEPIC) が画面に表示された**
  (DOOM ロゴと id ロゴ、シェアウェア表記が 320x200 で描画。
  当該 PNG は後のランの同名ファイルで上書きされ現存しないが、
  表示自体はその場で目視確認した。フレームの実在はプローブの
  列挙でも確認: "Mocha Doom Alpha 1.6"、800x480、Canvas 子
  あり)。
- この回 (高負荷) では attract のページ遷移が観測時間内に
  進まずタイトル表示のまま静止したが、後の軽負荷の再捕捉ラン
  (A6/A7) ではタイトル→デモ再生へ速やかに遷移したため、
  静止は負荷による tic 進行の遅さとみられる (確定ではない)。
  キー送信 (ret/down/down/ret/esc) では key1 直後に 1 回だけ
  画面が変化したが、key2 以後の画面には **jvm.exe の
  Application Error ダイアログ** (ネイティブクラッシュ) が
  写っていた。2 つの JVM インスタンス (フェーズ 1/2) が
  併存する構成だったため、どちらのインスタンスが落ちたか、
  キー入力が原因かは特定できていない。入力の可否はこの回
  では未確定。

## 11. ラン B (timedemo、単一インスタンス) — E1M1 描画、途中でクラッシュ

- probe38 (単一起動、watch 1500 秒) で `-timedemo DEMO1`。
- 起動完走し、**E1M1 の 3D 画面とステータスバー (AMMO 50 /
  HEALTH 100% / 顔グラフィック) が描画された**。デモ再生が
  進行することも画面の変化で確認。(当該 PNG 群も後のランで
  上書きされたため、E1M1 の現存する証拠は §14 の再捕捉分を
  参照。)
- しかし再生開始から約 10 分で **JVM がネイティブクラッシュ**
  (Application Error ダイアログ)。
  Java 例外ではなく VM/ピア側の異常終了で、doom_result.txt
  はレベル読込直後で途切れ、"timed ..." 行は出なかった。
  原因の特定はできていない (描画繰返しによる WCE ピアの
  資源リーク等が候補だが未検証)。
- DEMO1 は実測 5,026 gametics (WAD のランプ 20,118 バイト
  から算出)。ラン B は再生開始 (最初のフレーム確認) から
  クラッシュまで約 640 秒で全量を再生し終えなかったので、
  **平均フレームレートは 7.9 FPS 未満** (軽負荷条件:
  サービス再起動直後で他ゲストほぼ不在)。フレームが実際に
  進んだことは複数ショットの差分で確認済み (0 ではない)。

## 12. ラン C/D (FPS の精密測定の試み) — 未達

- ラン C: FinishUpdate に 100 tic 毎の時刻ログを入れた計装版
  jar で timedemo。ST_Init の直後 (最初の tic 処理前) で
  CPU を焼いたまま 25 分以上進まなくなった。計装コード
  自体は一度も実行されていない (ログ行なし) ため直接の
  原因とは考えにくいが、この版での再現は 0/1。
- ラン D: ラン B とバイト同一構成 (jar 1,108,235 バイトで
  再現一致) を他ラインのゲストと並行する高負荷 (load 6.9)
  で実行。レベル読込 (P_GetNodesVersion) までは到達したが、
  その後 35 分以上 timedemo は完走せず、画面は JVM
  コンソール窓 (白) が前面でゲーム画面は確認できなかった。
  高負荷下では 2.4 FPS 未満相当か、ループ入口で楔状態に
  なったか、外からは区別できていない。
- 結論として **timedemo の完走値 (Mocha の "timed %d
  gametics in %d realtics = %f frames per second") は取得
  未達**。得られたのはラン B の上限 7.9 FPS 未満という
  実測 bound のみ。

## 13. まとめ (到達と未達)

到達:
- Mocha Doom (AXDOOMER/mochadoom @6889593、Java 1.6 化) が
  Brain の Mysaifu JVM 上で **実際に起動し、タイトル画面と
  E1M1 のゲーム画面を描画し、デモ再生が動く**ことを実証。
- 移植の障壁と対策を全て実測で特定:
  ①既定 3 倍解像度 (960x600) と小さな既定ヒープの組合せで
  V_Init が NPE/OOM → `-multiply 1` と `-Xmx64M`
  (maxMemory=67,108,864 を実測) で解消。ラスタ生成には
  手動フォールバックも併設。
  ②getBestCursorSize が 0x0 を返し InitGraphics が例外で
  中断 → MochaEvents にクランプ+既定カーソルへの退避を追加。
  ③TranMap の自前計算が実用時間内に終わらない →
  ホストで逐語複製計算した tranmap.dat を `-tranmap` で供給
  (ゲスト側の計算結果との照合は未実施)。
  ④音声は -nosound で無効化 (音楽 Sequencer の Classpath
  欠落 API はソース側で回避)。
- 描画経路: DoomFrame.paint の無拡縮 drawImage は WCE ピアで
  実際に描画される (RasterTest と本編の両方で確認)。拡縮版
  drawImage は描画されない様子 (RasterTest の第 2 描画が
  画面に出なかった)。

未達:
- timedemo 完走による FPS の確定値 (上限 bound のみ)。
- キーボード入力の確定的な確認 (メニュー操作の画面変化
  として捉えられなかった)。
- 長時間再生の安定性: 約 10 分の再生で JVM がネイティブ
  クラッシュする事象が 1 回 (ラン B)、attract でも
  クラッシュダイアログが 1 回 (ラン A5、帰属不明)。
- 実機 (QEMU ではなく実物の Brain) での確認。
- ゲーム本編の手動プレイ (メニュー→新規ゲーム開始) の完走。

成果物: work-doom/ に一式 (BrainDoom.java、改変済み src、
doom.jar、tranmap.dat + TranGen.java、probe31-38、
build_sd_doom1.py、drive_*.py、shots/)。SD イメージは
dynamic/jvm/sd-doom1.img (attract) と sd-doom2.img
(timedemo)。pristine eMMC の sha256 は終了時も baseline
(2987f8e9...) と一致。

## 14. 証拠の再捕捉 (ラン A6/A7、軽負荷)

- ラン A5/B の代表スクリーンショット (タイトル画面・
  E1M1) が、後続ランの撮影で同名ファイルに上書きされ
  失われたため、軽負荷 (load 0.7) で再捕捉した。
- ラン A6 (attract): 起動後、黒キャンバス→ワイプ→
  **E1M1 のデモ再生**へ遷移し、3D 画面+ステータスバーが
  描画された (shots/cap-a5t-043.png ほか連続フレーム)。
  attract のページ遷移が機能することもこれで確認できた。
- ラン A7 (attract、1 秒間隔撮影): 同様に E1M1 が全画面で
  描画 (shots/cap-tt2-389.png)。タイトル画面は軽負荷では
  壁時計で数秒しか滞留せず、1 秒間隔でも捕捉できなかった
  (黒→ワイプ→E1M1 の遷移のみ)。A5 でタイトルが長時間
  留まったのは高負荷で tic 進行が遅かったためと整合する。
- 別ラン (ttl) では E1M1 の背後に Application Error
  ダイアログが写ったフレームも得た
  (shots/cap-ttl-103.png) — 2 インスタンス併存時に
  一方がネイティブクラッシュする事象の再確認。

## 15. 第2回 (速度確定と安定化、2026-11-27 夜)

第1回の未達 3 件を対象とする: ①FPS の確定値、②約 10 分再生での
JVM ネイティブクラッシュの原因特定、③キーボード入力の確定的確認。

### 15.1 計測設計

- **FPS**: 前回 (ラン C) は FinishUpdate へのログ挿入で楔状態に
  なった疑いがあるため、ゲームループには触らない方式にする。
  DoomStatus に static volatile な gametic ミラー
  (`brainGametic`) を追加し、`gametic++` の 2 箇所
  (DoomMain.java:411 の singletics 経路と :3993 の TryRunTics
  経路) の直後で同期するだけの最小改変 (3 行)。BrainDoom 側に
  デーモンスレッドを立て、10 秒毎に
  「起動後 ms / gametic / Java ヒープ free・total」を
  \Storage Card\doom_fps.txt へ open→追記→close で書く
  (ネイティブクラッシュでも書けた分は残る)。timedemo では
  1 gametic = 1 フレーム描画なので、Δgametic/Δ秒 がそのまま
  実効 FPS になる。
- **クラッシュ帰属**: ネイティブ側の証拠として probe39
  (probe38 改変) が watch ループ中に 30 秒毎に
  GlobalMemoryStatus (空き物理/空き仮想/メモリ負荷) を
  \Storage Card\memlog.txt へ記録する。Java ヒープ推移
  (doom_fps.txt) と突き合わせ、「Java ヒープ安定・システム
  空きが単調減少」ならネイティブ側リーク、「両方安定で突然死」
  なら特定イベント起因、と切り分ける。JVM プロセスの終了
  コードも probe が記録する (従来どおり)。
- **入力**: 単一インスタンスの attract で、タイトル滞留中に
  キーを送る。メニュー表示→New Game→スキル選択→E1M1 開始→
  前進キーで視点が変わること、を各段のスクリーンショットで
  確認する。前回 A5 のクラッシュダイアログは 2 インスタンス
  併存時のもので、キー起因かは単一構成で切り分ける。

### 15.2 開始時点の状態

- pristine eMMC sha256 は baseline と一致を確認して開始。
- ストレージは空き 102G で整理対象なし。

### 15.3 ラン R2-TD (timedemo、計装 jar 初版) — 楔状態＋物理メモリ枯渇

- probe39 (probe38 に GlobalMemoryStatus の 30 秒毎サンプリングを
  追加、SD は sd-doom3.img) は正常動作し、新 jar (gametic ミラー＋
  10 秒毎サンプリング) も起動した。Mysaifu マネージャ画面で
  BrainDoom/timedemo/-Xmx64M の実行を確認、E1M1 第 1 フレームの
  描画も確認 (shots/r2-td-s060.png、既知の開始フレームと一致)。
- しかし **gametic は 1 で張り付いた** (doom_fps.txt の全サンプル。
  Java ヒープは free 38〜48MB で GC が働き健全)。ラン C/D の
  楔状態の再現。なお本ランのホスト負荷は load 5.78 (Avian ラインの
  ゲストと並行) で、ラン D (load 6.9 で楔) と同条件帯。
  ラン B (軽負荷) は同じコードで進行した。
- **memlog が決定的**: ゲスト物理メモリ (総量 93.7MB) の空きが
  起動直後 52.2MB → 108 秒で 19.7MB → 240 秒で **0.27MB
  (load 100%)** まで単調減少した。Java ヒープは上限 64MB で
  頭打ち・GC 健全なため、消費主体は **ネイティブ側**。
  物理枯渇が進むと割当て失敗でゲーム進行が止まり (本ラン)、
  致命的な割当てで落ちればネイティブクラッシュになる (ラン B の
  約 10 分クラッシュ) という統一仮説が立つ。リーク候補は
  WCE AWT ピアのフレーム毎のネイティブ確保 (drawImage 経路)。
- 切り分けの次手: (a) watch スレッドに全スレッドスタックの
  60 秒毎ダンプと nanoTime/実時間の突合せを追加した jar を用意
  (doom_r2b.jar、作成済み)。(b) -Xmx を下げてネイティブ側の
  余白を増やすと楔までの gametic が伸びるか、でリーク仮説を
  検定する。
- ラン R2-TD の完走結果: doom_fps.txt は JVM t=273 秒で停止
  (watch スレッド自体が止まった)、memlog も probe t=240 秒で
  停止し、probe の watch ループも進まなくなった (終了記録なし、
  画面は黒)。**枯渇点で JVM・計装・probe の全てが凍る** —
  ラン B では同じ枯渇が Application Error (ネイティブ
  クラッシュ) として現れた。現れ方の違いは、枯渇時にどの
  ネイティブ割当てが最初に失敗するかの差とみられる。
  消費速度の実測: 起動相で約 300KB/秒、再生相で約 150KB/秒
  (memlog の区間差分)。Java ヒープの free は 41〜48MB で
  振動し続け、消費主体が Java ヒープでないことは確定。

### 15.4 ラン R2-AT (attract＋入力、-Xmx64M) — タイトル再捕捉とクラッシュ撮影

- **タイトル画面 (TITLEPIC) を再捕捉した**
  (shots/r2-at-frame0.png。第 1 回 A5 で目視のみだったものの
  現存証拠)。attract の gametic は JVM t=226 秒で 5、257 秒で
  10 と、バースト状に極めて遅く進んだ (ホスト高負荷)。
  nanoTime は currentTimeMillis と完全一致で進んでおり、
  タイマ凍結説は否定できた。
- キースクリプト (esc→down→down→up→up→ret→ret→前進→旋回) を
  実行。画面ハッシュの時系列: esc/down/down ではタイトル画面は
  **ピクセル同一のまま (メニューは現れなかった)**。up の後に
  全面黒 (ワイプ相当) → ret 後に黒＋サイドバー → 前進キーの
  後に **jvm.exe の Application Error ダイアログを撮影**
  (shots/r2-at-after-fwd1.png、「Application jvm.exe
  encountered a serious error and must shut down.」)。
- 判定: ①メニュー表示は確認できなかった。タイトル消失は
  キー起因かデモ自動遷移か、gametic 記録がキー相の前に
  止まっており切り分け不能。②クラッシュはキー相で発生したが、
  同時刻は物理メモリ枯渇点と一致し、キー無しでも同型の
  凍結/クラッシュが起きる (15.3) ため、**キー起因とは
  言えない**。第 1 回 A5 の「キー直後にダイアログ」も、
  キーが常にランの後半 (枯渇後) に送られていたことで
  説明がつく。
- 副次所見: Thread.getAllStackTraces() は Mysaifu では
  UnsatisfiedLinkError (VMThreadMXBeanImpl のネイティブ
  未実装) で使えない。スレッドダンプによる楔位置特定は
  この経路では不可能。

### 15.5 ラン R2-A32 (attract＋入力、-Xmx32M) — 入力は届かない

- ドライバのフレーム検出が起動スプラッシュ (189KB) に誤発火し、
  自動キースクリプトは起動中に空振りした (マネージャ画面で
  -Xmx32M の有効化は確認)。その後タイトル画面の表示中に
  keycmd 経由で esc / ret を、さらにドライバを止めて直接
  QMP で「キャンバスをタップしてフォーカス→esc→down」を
  試行した。**いずれも数分待ってもメニューは現れず、画面は
  タイトル (の微差分) のままだった**。
- この間も attract の gametic は前進していた (JVM t=439〜
  552 秒で 31→41、約 0.1 tic/秒と極端に遅いが停止は
  していない)。ループが回りイベント処理の機会があるのに
  キーに反応しないことから、**QMP sendkey のキーイベントは
  ゲーム (WCE AWT ピア上の Canvas/Frame) に届いていない**
  と判断する。起動時の警告 "Could not set the input context
  to US! Keyboard input will be glitchy!" とも整合する。
  判定は「この経路 (QMP→CE→WCE ピア) ではキーボード入力は
  機能しない」であり、実機キーボードやタップ由来の入力の
  可否は未検証 (タップは AWT ボタン操作が第 1 回の GuiDemo で
  実証済みだが、ゲーム側のマウス割当ては use_mouse=false)。
- メモリ: -Xmx32M でも availPhys の減少速度は同程度
  (約 218KB/秒、probe t=181 秒で空き 13.1MB) だったが、
  watch スレッドは JVM t=552 秒以降も生存し、64MB 時
  (273 秒で停止) より長く持った。枯渇までの時間は延びるが
  消費そのものはヒープ上限と無関係に進む — ネイティブ消費
  説を補強する。

### 15.6 ラン R2-T32 (timedemo、-Xmx32M、probe40) — 第 1 tic 前に凍結

- レベル読込 (P_GetNodesVersion) までは到達したが、
  **gametic は 0 のまま** 第 1 tic が回らず、画面は黒
  キャンバスのままだった。watch スレッドは JVM t=300 秒で
  停止、probe40 のサンプリングも probe t=272 秒で停止
  (memlog 最終値: 空き物理 5.2MB、load 95%)。probe の
  終了記録も出ず、ゲスト全体が凍結した。32MB 化で起動相の
  GC 圧が上がり (fps サンプルの free は 7〜17MB で激しく
  振動)、枯渇点までにデモ開始へ至らなかった。
- これで -Xmx64M/32M の両条件とも、timedemo の FPS 確定値は
  得られなかった。得られた速度の実測は次の 2 点のみ:
  (a) 第 1 回ラン B (軽負荷) の上限 **7.9 FPS 未満**、
  (b) 本回 attract (実時間ペース) の gametic 進行
  **約 0.1 tic/秒** (ホスト load 4.6 の競合下。端末能力の
  値ではない)。

### 15.7 第2回のまとめ (3 任務への判定)

1. **FPS の確定値: 未達。** 計装方式 (ループ外スレッドから
   gametic ミラーを定期記録) は機能し、ラン C のような
   計装起因の楔は再現しなかった。しかし timedemo は
   2 条件ともメモリ枯渇でデモ完走どころか序盤で凍結し、
   意味のある Δgametic/Δt が取れなかった。ボトルネックは
   描画速度そのものではなく、後述のネイティブメモリ枯渇と
   ホスト競合によるゲスト低速化である。確定値を取るには
   「他ゲスト不在の軽負荷」＋「枯渇を遅らせる手当て」が
   揃うランが要る。
2. **約 10 分クラッシュの原因: ネイティブ側の物理メモリ
   枯渇と特定した。** 根拠: (i) JVM 起動から約 150〜300KB/秒で
   ゲスト空き物理 (総量 93.7MB) が単調減少し、数分で底を
   突く (memlog、3 ランで再現)。(ii) Java ヒープは上限で
   頭打ちし GC は健全 (doom_fps の free 推移) — 消費主体は
   Java ヒープではない。(iii) 枯渇点で現れる失敗はランに
   より凍結 (JVM・計装・probe の全停止) か Application
   Error ダイアログ (本回撮影) のいずれかで、同根である。
   (iv) -Xmx を半減しても消費速度は変わらず、延命のみ。
   (v) nanoTime は正常 (タイマ説は否定)。残る未特定は
   「どのネイティブ割当てが消費主体か」で、WCE AWT ピアの
   フレーム毎確保が第一候補だが、割当て箇所の単一同定には
   至っていない。スレッドダンプ経路は Mysaifu に無い
   (15.4)。
3. **キーボード入力: この経路では届かないと判定した。**
   タイトル表示中・attract ループ稼働中に esc/ret/down を
   複数方式 (ドライバ自動投入、keycmd、タップでフォーカス
   後の直接 QMP) で送ってもメニューは現れず応答も無かった
   (15.5)。第 1 回 A5 の「キー後にクラッシュダイアログ」は、
   キーが常にラン後半＝枯渇後に送られていたためで、
   キー起因ではない (本回はキー無しのランでも同型の
   凍結/クラッシュを確認)。実機キーボードの可否は未検証。

成果物 (第2回分): work-doom/r2/ に一式 (fatkit.py、
build_sdu39.py、drive_r2.py、jvm_probe39/40/41at の
ソースと exe、doom_r2.jar / doom_r2b.jar、SDU 3 種、
evidence/ の回収ファイル群)。SD イメージは
sd-doom3.img (TD 64M)、sd-doom4.img (AT 64M)、
sd-doom5.img (TD 32M)、sd-doom6.img (AT 32M)。
代表スクリーンショット: タイトル
shots/r2-at-frame0.png、クラッシュダイアログ
shots/r2-at-after-fwd1.png、E1M1 shots/r2-td-s060.png。
pristine eMMC の sha256 は終了時も baseline と一致。
自ラインの QEMU は全て停止済み。

## 16. 第3回 (FPS 確定キャンペーン、2026-11-29〜30) — 到達限界

完了定義: timedemo 完走による FPS 確定値の取得。**結果: 確定値は
未達 (到達限界として締める)**。理由は推測ではなく下記のとおり
実測で特定した。得られたのは条件つき上限 bound のみで、数値の
確定とは扱わない。

共通条件: QEMU pw-aj2 (TCG)、ホスト共有 1.5 vCPU、Mysaifu JVM
1.6 (インタプリタ)、jvm.exe -Xmx64M、320x200 (-multiply 1)、
-nosound、tranmap 事前供給、probe39td (SDU) + drive による
9 秒間隔スクリーンショット観測。SD は sd-jvm74.img をベースに
第2回と同一の手術で再構築した (sd-doom*.img は消滅していたため。
構築は work-doom/fps/build_sd_doomfps{,2,3,4}.py、読み戻し MD5
全件一致で検証)。

### 16.1 ラン FPS-1 (計装 jar + DEMO1 timedemo) — 第1 tic 前で楔

- doom_r2.jar (gametic ミラー+watch スレッド) では、起動は
  P_GetNodesVersion (レベル読込) まで完走するが、doom_fps.txt
  のサンプルは JVM t=40.3 秒で停止し gametic=0 のまま。
  QEMU の CPU 時間は 60 秒で +2 秒のみ (駐車型凍結)。
  第2回の R2-TD (gametic=1 で張り付き)・R2-T32 (gametic=0) と
  合わせ、**計装 jar の timedemo は 3 構成全てで第1 tic 前後に
  楔** になり、gametic 観測方式は timedemo では成立しない。

### 16.2 ラン FPS-2 (素 jar + DEMO3 全量 2,134 tics、ホスト load ≈1.0)

- 計装を全て外した jar (doom_d3.jar、BrainDoom は DEMO3 指定
  のみ) では再生が進行し、E1M3 の描画を実画面で確認。
  フレーム変化は drive 262→1918 秒 (再生区間 1,656 秒) の間
  連続観測されたが 2,134 tics は完走せず、**平均 <1.29 FPS**。
- memlog (probe 側 30 秒毎): 空き物理は JVM 起動前 53.2MB →
  61.6 秒で 12.3MB → 93 秒で 0.57MB → 127 秒以降は
  0.14〜0.26MB の床で推移。**再生は全区間メモリ飽和 regime**。
- 終了: drive 1927 秒に WinCE の Out Of Memory ダイアログ
  (「There is not enough memory...」) が出現し画面凍結。

### 16.3 ラン FPS-3 (素 jar + DEMO3 を 500 tics に切断、load 3〜6)

- WAD の DEMO3 ランプを先頭 500 ticcmd + 終端 0x80 に切断
  (make_wad_d3cut.py。他ランプはバイト同一を検証)。
  フレーム変化は drive 192→1674 秒 (1,482 秒) まで観測された
  が 500 tics は完走せず **平均 <0.34 FPS**。jvm.exe の
  Application Error ダイアログで終了 (〜1975 秒)。
  (初回投入分はホスト再起動でゲストごと消滅し、再投入した。)

### 16.4 ラン FPS-4 (素 jar + DEMO3 を 200 tics に切断、load 3.5〜7.9)

- フレーム変化は drive 221→1949 秒 (再生 1,728 秒) まで連続
  観測されたが 200 tics は完走せず **平均 <0.12 FPS**。
  その後ゲーム画面 (E1M3、AMMO 12) のまま無言凍結 (2288 秒
  時点で静止を確認)。doom_result.txt に完了行は無い。

### 16.5 到達限界の理由 (実測で特定した連鎖)

1. 計装 jar では timedemo が第1 tic 前で楔になり (16.1)、
   gametic 観測が使えない。完走が唯一の oracle になる。
2. 素 jar では再生は進むが、JVM 起動後 約90 秒でゲスト物理
   メモリが飽和し (16.2)、描画レートは飽和 regime の値
   (軽負荷で <1.29 FPS) に落ちる。健全 regime は起動直後の
   約90 秒しかなく、その間に完走できるデモ長は存在しない。
3. JVM は起動後 1,400〜2,300 秒でメモリ枯渇由来の終了
   (OOM ダイアログ / Application Error / 無言凍結) に至り、
   200 tics まで切断した timedemo でも完走に届かない。
4. ホスト load は他ラインのビルド等で 1.0〜7.9 と変動し、
   壁時計レートはゲスト固有の性質として確定できない。

以上により、本環境 (QEMU ゲスト + Mysaifu + 本ホスト) での
FPS 確定値の取得は到達限界と判定する。参考値として残るのは
飽和 regime の上限 bound (16.2〜16.4) と、第1回ラン B の
健全 regime 寄りの bound (DEMO1 で <7.9 FPS) のみ。

成果物: work-doom/fps/ 一式 (BrainDoom.java / doom_d3.jar、
make_wad_d3cut{,200}.py / doom1_d3cut{,200}.wad、
build_sd_doomfps{,2,3,4}.py、run_doomfps.sh、
drive_doomfps.py、peek_doomfps.py、evidence1〜4/、
drive/qemu ログ)。代表スクリーンショット:
shots/r2-fps4-s059.png (ラン2 E1M3 再生)、
shots/r2-fps4-s230.png (ラン2 OOM ダイアログ)、
shots/r2-fps6-s227.png (ラン3 Application Error)、
shots/r2-fps7-s163.png / s250.png (ラン4 再生/凍結フレーム)。
作業 SD (sd-doomfps{,2,3,4}.img) とオーバーレイは構築
スクリプトで再生成可能なため削除。pristine eMMC の sha256
は開始・終了とも baseline (2987f8e9...) と一致。
自ラインの QEMU は全て停止済み。
