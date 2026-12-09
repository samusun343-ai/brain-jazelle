# Avian 土台の自前 JVM (Brain / WinCE ARM) — 移植ライン報告書

> **位置づけ注記 (2026-12-09)**: 本書は旧ラインの移植ライン報告書であり、本文は当時の記録のまま残してある。Avian への Jazelle 統合の作業経緯は `campaigns/CAMPAIGN-JB.md` と併せて読む。Jazelle 仕様の現行の確定事項は正本 `specs/latest/jazelle-scrapbox-fixed.txt` (内部版は `specs/jazelle-spec.md`) による。

## ユーザー決定と到達目標

1. **土台の選択**: 条件の緩いライセンスの JVM である **Avian (ISC ライセンス)** を土台にする。
   Mysaifu (GPLv2) の派生ではなく、「緩いライセンスの第三者部品 + 自前の移植・実装分」
   という形で、公開時に「自分のビルド」として出せることを目的とする。
2. **到達目標は完全な JVM をちゃんと作り込むこと** (ユーザー是正:「一部とかではなくて
   ちゃんと。最低限とかではなくてちゃんと。」)。完成形の範囲は、完全なクラスロードと
   バイトコード実行、GC、スレッド、JNI、クラスライブラリ、AWT までを含む、
   Java として正規に使える JVM である。サブセット版や「動くものだけの最小構成」を
   完成形としない。工程上のマイルストーン (Hello World 等) は中間地点であって、
   到達目標の縮小ではない。
3. **この端末 (ED-AJ2) への最適化が要件**: CPU は i.MX28 (ARM926EJ-S、ARMv5TEJ、
   約454MHz)、RAM 128MB、画面 800x480 (RGB565)、OS は WinCE 6。
   - コード生成・インタプリタは ARMv5TE に合わせる (ARMv6 以降の前提を入れない)。
   - ヒープ既定値と GC 挙動は端末総量 128MB 前提で適正化する。
   - AWT の描画経路は 800x480・16bpp 前提で無駄のない形にする。
   - Avian の bootimage/AOT が端末向けに効くなら積極的に使う。
   - 最適化の効果は可能な範囲で実測 (前後比較) を残す。QEMU のタイミングは
     実機と完全には一致しないため、速度の絶対値は参考値として扱う。

- 現行の実証構成 (比較対象): Mysaifu JVM 0.4.8 既製バイナリ (reports/jvm-feasibility.md)。
- ビルドの土台: WinCE SDK サンドボックス (~/workspace/wince-sdk-sandbox/、
  クリーンルームのヘッダ/def、clang 18 + 自作リンカ pelink で CE PE の生成・実行実証済み)。
- 作業領域: ~/workspace/brain-analysis/work-avian/

## 0. 到達点サマリ (随時更新)

- 着手時・終了時とも pristine eMMC sha256 = baseline 一致
  (2987f8e99f934ef82c41f4cd66399f57e3dfba4321e54f47b0d766c1a7cae64f)。
  ゲスト作業は自ライン専用オーバーレイ+SD のみ (第2回でゲスト実行に到達)。
- ストレージ整理: 空き 105G (全体 150G)。大容量ファイルは全て並行稼働中ライン
  (JVM テーブル名 / Java DOOM) の SD イメージ群 (dynamic/jvm/sd-jvm*.img、本日生成)
  であり、削除対象は無し。他ラインの作業物には触れていない。
- **Avian ソース取得済み**: github.com/ReadyTalk/avian (master、浅い clone)。
  ライセンスは **ISC** (LICENSE.txt 実物確認、§2.1)。
- **棚卸しの要点** (§2): VM 本体は C++、プラットフォーム層は posix / windows の2系統で
  WinCE は未対応。ARM 対応はあるが**既定は ARMv7 前提**で、v6 止まりの切替
  (`armv6=true`) しか用意されていない → ARMv5TE 対応は自前作業 (§4)。
- **クラスライブラリの要点** (§2): Avian 自前クラスパスに **java.awt は存在しない**。
  AWT を含む選択肢は OpenJDK クラスパス (ただし GPLv2+例外で、本ラインの
  ライセンス方針と衝突) と Apache Harmony (Apache-2.0、AWT あり) で、
  いずれも WinCE 用ネイティブピアは自前実装が要る。
- **ホストビルド検証済み** (§4.1): 最小是正3箇所で現行ホスト環境でもビルドが完走し、
  Avian が Hello を実行 ("hello, world!")。原典ツリーは健全。
- **CE コンパイル試行の到達点** (§4.2): VM 中核 (machine.cpp)、インタプリタ、
  GC (heap.cpp)、util、boot が **ARMv5TE 向けにエラー0件** でコンパイルできた。
  Avian は -fno-exceptions/-fno-rtti 設計で C++ 例外ランタイム不要。
- **段階1マイルストーン達成** (§8、2026-11-27 第2回): 互換ヘッダ層の完成、
  CE 版プラットフォーム層 (System 54メソッド全実装)、pelink リンク
  (avian.exe 591,360 バイト、輸入は coredll+ws2 のみ)、自ライン専用 QEMU で
  **自前ビルドの Avian が Hello World を実行し結果ファイル出力まで完走**
  (exit_code=0、sum=499999500000 で 64 ビット演算も正答)。計測の土台:
  VM 起動+実行の通し 11,579ms (QEMU ゲスト時間、-Xmx24m)。
  切り分けで確定した要点: 生成型テーブルは対象ワード幅で再生成が必須
  (POINTER_SIZE=4)、Avian_*/Java_* ネイティブ244件は静的表で結線、
  CE では未処理例外がセッションを固着させる。
- **段階2マイルストーン達成** (§9、2026-11-27 第3回): プラットフォーム層を
  実用水準化した。スレッド基本要素は ThreadDiag 全6段 PASS、ファイル I/O は
  FileTest 全17項目 PASS、Runtime.exec は全9項目 PASS (CE 方式で新規実装)、
  埋め込み jar による単一 exe 配布形を厳密証明 (SD に jar 無しで完走、
  avian.exe 1,560,064 バイト)。ヒープ適正値は -Xmx24m 推奨 (28m まで完走
  実績、既定 128MB は約32MB のコミットで停滞するため不可、起動時に必ず
  -Xmx 明示)。GC ストレスは canary 400 個全生存で PASS し、attach スレッド
  visit 制約の無害を動的に裏付けた。異常系 classpath は4態様全てクリーンな
  失敗 (exit -1) でセッション固着なし。過程で実バグ/欠落を6件同定し修正した
  (File.length の FILE_READ_DATA、RAF の DataOutput 一式と長さキャッシュ、
  FileWriter/FileOutputStream の append 付きコンストラクタ、
  OutputStreamWriter の charset 付きコンストラクタ、exec の
  lpApplicationName)。未達は §7 に集約 (ThreadTest 大規模節の完走、
  -Xmx16m の OOM 付近の未完事象、nanoTime/時計粒度、lastModified の単位、
  availableProcessors)。
- **段階3マイルストーン達成** (§10、2026-11-27 第4回): **JIT
  (process=compile) が ARMv5TE で実動**し、段階2スイートが JIT でも
  全 PASS (ThreadDiag 6/6、FileTest 17/17、ExecTest 9/9)。暗黙例外
  (NPE/除算ゼロ/配列境界) のハードウェアフォルト→Java 例外変換も
  実証 (NpeTest 各 2,000 回全配送)。**bootimage/AOT も有効化**
  (avian-aot.exe 4,091,392 バイト) し同スイート全 PASS、Bench の
  intmix は JIT 3,000ms に対し AOT 1,000ms。速度比較: longsum は
  解釈 5,000ms に対し JIT/AOT とも計測粒度以下 (0ms)。到達までに
  障壁 4 件を同定・解決 (CE 版 SignalRegistrar をベクタ例外ハンドラで
  実装、clang の NULL this 最適化を -fno-delete-null-pointer-checks で
  回避、C++ グローバル初期化子の未実行、nextFrame の非アライン読み)。
  float/double 演算は両モードともビット正確と実証されたが、
  Float/Double.toString の文字列化に既存欠陥を発見 (§7)。
  ThreadTest 大規模節は JIT でも完走せず (§10.6)。
- **段階4マイルストーン達成** (§11・§12、2026-11-28 第5回):
  前提修正として Float/Double.toString 欠陥を根治した
  (原因は AAPCS と MSVC ARM の可変長引数レイアウト不一致が
  coredll _vsnprintf 境界で 8 バイト引数を割ること。厳密な
  最短往復変換を自前実装し、ホスト 514,199 件の仕様検証と
  ゲスト StrTest 38 項目・JIT 版でも全合格。§11)。
  AWT は Apache Harmony 5.0 M15 (Apache-2.0) の Java 側 +
  自前 CE ピア (Java 層 WTK 実装 + ce-awt.cpp、800x480・
  RGB565、確保再利用設計) で実装し、剪定集合は 570 ソース →
  awt-ce.jar (約1.25MB) に確定。ゲストで AWT デモ (Frame +
  Canvas カスタム描画 + Button + Label) が表示・描画・
  タップ対話 (Count 1→2→3) まで完走し、画面証拠も取得
  (§12.6)。実証過程で実バグ 7 件を同定・修正した (DIB
  スタック溢れ、insets 入れ替え、子ウィンドウ座標規約、
  汎用ブリッタの病的コスト等)。Mocha Doom 実行と JIT/AOT
  への AWT 反映は未達 (§7)。
- **段階5ライン完了** (§13、2026-11-28 第6回): ①段階4の
  AOT/JIT 反映 — bootimage 再生成 (差分は Double/Float の
  2クラスのみ) し、AOT で段階2スイート全 PASS 相当+
  StrTest ALL OK、AOT/JIT とも AWT デモの表示・描画・
  クリック対話 (Count 2 まで) を実証。ただし **AOT/JIT では
  3 回目の press 後にプロセスがウェッジする事象**を新規に
  確認 (解釈版は完走。原因未同定、§7)。②クラスライブラリ
  補完 — parse 側の厳密変換を自前実装し strtod 欠陥を根治
  (ホスト 1,597,628 件全件合格)、Runtime.
  availableProcessors 追加、File.lastModified ミリ秒化、
  Long/Short/Byte.decode 追加。全てゲスト実証済み。
  ③Mocha Doom は未達: decode 追加と -Xmx32m 化で初期化が
  ビデオモード選択まで進行したが、シェルの低メモリ
  ダイアログとフレーム生成直前の停滞で停止 (§13.4)。
  新たな欠落として System.setOut/setErr と Thread.
  getAllStackTraces の不在を確認し §7 へ追加。

## 1. Avian の取得と棚卸し

### 1.1 ライセンス (実物)
- `LICENSE.txt`: **ISC License**、Copyright (c) 2008-2015, Avian Contributors。
  使用・複写・改変・配布が帰属表示 (著作権表示と許諾表示の保持) のみで許される
  典型的な緩いライセンスであることを実物で確認した。
- README 冒頭に「本プロジェクトは現在開発・保守・サポートされていない。
  フォークは自由だが issue は無視される」と明記 (上流はアーカイブ状態)。

### 1.2 構成
- 全体 (浅い clone で 6.6MB): VM 本体 `src/` (C++)、クラスライブラリ `classpath/`、
  テスト `test/`、ビルドは単一の `makefile` (GNU make) が主、CMake/gradle の定義も同梱。
- VM 本体: `machine.cpp` (VM 中核)、`interpret.cpp` (インタプリタ)、
  `compile.cpp` + `codegen/` (JIT コード生成)、`heap/` (GC)、`jnienv.cpp` (JNI)、
  `boot.cpp` / `bootimage-*.cpp` (AOT ブートイメージ)、アーキテクチャ別
  アセンブリ (arm.S / compile-arm.S / x86_64.S 等)。
- プラットフォーム層: `src/system/` に posix と windows の2系統
  (`{posix,windows}.cpp` 本体 + 各 `crash.cpp / memory.cpp / signal.cpp`)。
  スレッド・メモリ・ファイル I/O・時刻等の OS 依存はここに集約されている。
  **WinCE 用の系統は存在しない** → 新規に CE 系統を書くのが移植の中心作業。
- 対応プラットフォーム (README/makefile): linux / windows / macosx / ios / freebsd、
  アーキテクチャは i386 / x86_64 / arm / arm64。歴史的に Windows Phone 8 向け
  ターゲットも存在した (makefile に「Windows Phone 8 target requires bootimage=true」
  の分岐が残存) — 制約の強い Windows/ARM 環境への移植実績がコード内に痕跡としてある。
- ビルド要件: GNU make、GCC 4.6+ または Clang 3.1+、**JDK 1.6+ (ホスト側、クラス
  ライブラリとブートイメージの生成に使用)**、zlib。
- 主要なビルド選択肢 (makefile):
  - `process={compile,interpret}` — JIT か純インタプリタかを選択可能。
    最初のマイルストーンは interpret が現実的 (コード生成の移植を後回しにできる)。
  - `bootimage={true,false}` — クラスライブラリを事前解析+AOT コンパイルした
    ブートイメージを生成 (process=compile のときのみ)。端末での起動・実行負荷の
    削減に使う想定 (§4)。
  - `mode={debug,debug-fast,fast,small}`、`tails`、`continuations` 等。

### 1.3 ARM コードの前提 (端末最適化に直結する棚卸し)
- makefile の `armv6` オプションの説明: 「true のとき ARMv6 より新しい命令を使わない。
  **既定ではターゲットは ARMv7 以降と仮定**し、キャッシュ coherency のための
  明示的メモリバリア命令を要求する」。
- すなわち既定の ARM コード生成・アセンブリは ARMv7 前提であり、ARM926EJ-S
  (ARMv5TEJ) ではそのまま動かない。v6/v7 固有命令 (排他ロード/ストア、
  movw/movt、バリア命令等) の使用箇所の全数棚卸しと、v5TE 代替 (swp、コプロセッサ
  操作等) への置換が移植作業に含まれる (詳細は §5 の試行で実測する)。

## 2. クラスライブラリと AWT の見通し

### 2.1 Avian 自前クラスパス (classpath=avian、既定)
- Java 側ソースは `classpath/java/` の 351 ファイル。パッケージは
  **io / lang / math / net / nio / security / text / util のみ**。
- **`java.awt` は存在しない** (ディレクトリ・ファイルとも 0 件を実測)。
  Avian 上流自体が「Java の有用なサブセット」を名乗る構成であり、AWT は範囲外。
- ネイティブ実装は `classpath/*.cpp` (java-lang.cpp、java-io.cpp 等) に集約。

### 2.2 選択肢の評価 (AWT まで届くか)
- **OpenJDK クラスパス** (`openjdk=` オプション、Avian が公式に用意):
  java.awt を含む完全な Java SE クラスライブラリが得られる。しかし
  (a) ライセンスが **GPLv2 + Classpath 例外**であり、「第三者部品は条件の緩い
  もののみ」という本ラインの方針と衝突する (例外によりアプリ側へは伝播しないが、
  ライブラリ自体は GPL のまま)、(b) AWT のネイティブ側 (libawt) は X11/デスクトップ
  Windows 前提で WinCE には存在せず、ピア層は結局自前になる。
  → 完成形の土台としては採用しない。開発途中の比較・検証用に使う可能性は残す。
- **Apache Harmony クラスライブラリ**: **Apache License 2.0** (緩いライセンス) で、
  java.awt を含む (Harmony は AWT/Swing を自前実装していた)。Java 側 AWT クラスと
  ピアのインタフェース設計を土台にでき、WinCE 用ネイティブピア (800x480・RGB565
  前提) を自前で書く分担が現実的。Harmony 自体はアーカイブ済みプロジェクトで、
  取得可否と CE での不足分は今後実測する。
- **Android libcore** (`android=` オプション): AWT を含まないため不適。
- **自前クラスライブラリの段階的拡大**: 完成形の方針 (ユーザー決定2) に沿い、
  最終的には必要な範囲を自前で用意する方向を取る。ただし Java のクラスライブラリは
  量が膨大 (java.lang の基礎クラスだけでも VM と密結合) で、全量自前化は長期工程。
  段階計画 (§6) では「Avian 自前クラスパスを基礎に、不足パッケージを Harmony 由来
  (Apache-2.0) で補い、端末向けに要る部分から自前実装へ置換していく」順序を置く。

### 2.3 AWT についての正直な判定
- **どの選択肢でも、WinCE 上の AWT ネイティブピアは現存しない。自前実装が必須。**
- Mysaifu の実証では GNU Classpath の AWT + wcepeer (CE 用ピア) が実在し実動した
  (jvm-feasibility.md §9) が、Classpath は GPL 系のため完成形の部品には使わない
  (動作仕様の参照としてのみ価値がある。なお本ラインはクリーンルームの規律に従い、
  実装の複写はせず仕様・振る舞いの事実のみを参照する)。

## 3. 端末最適化の方針 (ED-AJ2)

- **ARMv5TE 適合**: §1.3 の棚卸しに基づき、v6/v7 命令の使用箇所を v5TE で
  置換する。アトミクスは swp、バリアは不要 (単一コア+CE のメモリモデルで整理)、
  コード生成 (JIT) は後段で、まずインタプリタ (process=interpret) を v5TE で通す。
- **メモリ**: 端末 RAM 128MB (OS・常駐アプリと共用)。ヒープ既定値は PC 向け
  既定から引き下げ、GC の閾値を小ヒープ向けに適正化する。具体値はゲスト実測で決める。
- **AOT/bootimage**: クラスライブラリの事前コンパイルで起動時と初回実行の
  インタプリタ負荷を削る。bootimage は process=compile 前提のため、JIT の v5TE
  適合とセットで後段の段階に置く。
- **描画**: AWT ピアは 800x480・RGB565 のフレームバッファへ直接描く経路を基本にし、
  変換・中間バッファを挟まない形にする。
- **実測の扱い**: 最適化の前後比較は QEMU 上の計測を参考値として記録する
  (実機との絶対値一致は保証されない旨を結果に併記する)。

## 4. 移植ビルド試行

作業物: work-avian/ (avian-src = 取得した原典、avian-work = 作業コピー (git 管理)、
jdk8 = ホスト用 Temurin JDK 8、trial/ = CE 試行の互換ヘッダとログとオブジェクト)。

### 4.1 ホストビルドによる原典の健全性検証 (Linux x86_64、process=interpret)
- 取得した原典はそのままでは現行ホスト環境 (gcc 13 / glibc) でビルドが1点で止まる:
  glibc の新設した狭幅 math 関数 `fadd/fsub/fmul/fdiv` が Avian の命令コード列挙子
  (vm::fadd 等) と衝突する (machine.cpp と interpret.cpp の case ラベル計8箇所、
  `vm::` 修飾で解消)。もう1点は classpath/java-lang.cpp の `#include <sys/sysctl.h>`
  (現代 glibc では削除済み。同ファイル内で sysctl の実使用は無く、Linux では
  除外するガード是正のみ)。
- 上記3箇所の最小是正 (avian-work 側) で **ホストビルドが完走し、生成した Avian が
  Hello を実行して "hello, world!" を出力**した。すなわち原典ツリーは
  クラスライブラリのコンパイル (JDK 8 の javac) から VM の実行まで一貫して健全。
- なお Avian は `-fno-exceptions -fno-rtti` でビルドされる設計 (makefile の
  common-cflags) で、**C++ 例外/RTTI のランタイムを必要としない**。Mysaifu 路線で
  最大の未知数だったリンク段の C++ 実行時問題が、この土台では大幅に小さい。

### 4.2 WinCE / ARMv5TE 向けコンパイル試行 (実測)
条件: SDK サンドボックスの clang 18、`-target arm-none-eabi -march=armv5te
-mfloat-abi=soft -ffreestanding -std=c++11 -fno-rtti -fno-exceptions`、
サンドボックスのクリーンルームヘッダ + 試行用互換層 (trial/include)。
試行ドライバは trial/ce-cxx.sh、ログは trial/*.log。

| 対象 | 結果 | 備考 |
|---|---|---|
| src/util.cpp | **エラー0件** | |
| src/boot.cpp | **エラー0件** | |
| src/machine.cpp (VM 中核) | **エラー0件** | |
| src/interpret.cpp (インタプリタ) | **エラー0件** | C99 浮動小数分類 (fpclassify/signbit) と fmod の宣言を互換層に自前実装して解消 |
| src/heap/heap.cpp (GC) | **エラー0件** | |
| src/finder.cpp (jar 読込) | zlib 型のみ不足 | zlib は外部依存として供給が必要 (ヘッダ+inflate 実装) |
| src/arm.S (アセンブリ) | 命令1件のみ不合格 | `ldmneia` の UAL 記法順序。v5 記法への機械的書換えで解消可能なクラス |
| src/system/windows.cpp (デスクトップ層) | Win32 伝統名の不在で停止 | 想定内。CE 層は新規作成する (§4.3) ため、このファイル自体は移植対象でない |
| classpath/java-lang.cpp (Windows 分岐) | 小ヘッダ8件の自前供給で進行し、残りは Win32 伝統名互換の1クラス (20件) | §4.3 の互換層で吸収する対象 |

- 試行で自前供給した小ヘッダ: `<new>` (配置 new)、inttypes.h、jni_md.h (CE 版)、
  errno.h、fcntl.h、io.h、winbase.h、sys/stat.h、sys/types.h、sys/timeb.h。
  いずれも「C/CRT ヘッダ層を実署名で著述する」作業の一部であり、Mysaifu 行で
  既に同型の作業が bounded と実測されている。
- **ARM のアトミクス**: Avian の ARM 実装は `__sync_bool_compare_and_swap` 等の
  コンパイラ組込み関数を使う。ARMv5TE には ldrex/strex が無いため、これらは
  ライブラリ呼出しになり、**swp ベースの補助関数を自前プラットフォーム層で
  供給する**必要がある (単一コア端末では実装は小さい)。バリア (__sync_synchronize)
  は単一コアではコンパイラバリア相当で足りる。

### 4.3 プラットフォーム層 (CE) の実装仕様 (棚卸しで確定)
- Avian の System インタフェースは `include/avian/system/system.h` (183行、
  **純粋仮想 54メソッド**) に集約されている。CE 層はこの実装として新規作成する。
- デスクトップ Windows 層が使う Win32 API は実測で **約49種** (スレッド、イベント、
  ミューテックス、ファイル、VirtualAlloc、TLS、モジュール読込、時刻、
  スレッドコンテキスト等)。ほぼ全てが WinCE 6 の coredll に実在する API であり、
  CE に無いのは WinRT 系の Ex/FromApp 変種 (デスクトップ経路では未使用) のみ。
- クラスパス側ネイティブ (java-lang.cpp) には、Windows 分岐でも子プロセス用の
  パイプ+fcntl という POSIX  assumption が残る箇所がある (Process 実装)。
  CE では CreateProcess ベースの別実装が要る箇所として記録する。

### 4.4 リンク段の要求 (オブジェクト実測)
- コンパイル済み5オブジェクトの未定義シンボル (計140件) の大半は Avian 内部の
  相互参照 (リンクで解消)。外部ランタイム要求は以下の bounded な集合:
  - `__aeabi_*` ソフト浮動小数・整数補助 (約30種): compiler-rt から供給する標準作業。
  - `__cxa_pure_virtual`: 小スタブ1件。
  - `__sync_*` 補助: §4.2 のとおり自前供給。
  - CRT 関数群 (abort/fclose 等): coredll 内蔵 CRT + 自前グルー。
- pelink (序数輸入の C 前提リンカ) での C++ オブジェクトのリンク自体は未試行で、
  段階1の残作業。構成上、設計不能な要素は見当たらない。

### 4.5 ゲスト実行 (段階1マイルストーン)
- **未達**: CE 向けリンク済みバイナリがまだ無いため、ゲストでの Hello World は
  未実施。残作業は (a) Win32 伝統名互換層と CRT ヘッダ層の完成、(b) CE 版
  System 層 (54メソッド) の実装、(c) リンク段 (pelink での C++ 対応と
  ランタイムグルー)、(d) SD 供給とゲスト駆動 (先行ラインの基盤を流用)。
  コンパイル到達点は Mysaifu の初回試行より大幅に先 (VM 中核・GC・インタプリタが
  無修正で通過) にあるが、起動までの残りは上記 (a)〜(d) の実装作業である。

## 5. ライセンス整理 (完成形での内訳)

完成形における部品の帰属は以下の方針で整理し、実態が変われば本節を更新する。

| 部品 | 由来 | ライセンス | 扱い |
|---|---|---|---|
| VM 本体 (中核) | Avian | ISC (帰属表示のみ) | 土台として使用。改変分は自前分 |
| プラットフォーム層 (WinCE) | **自前実装** | 自前 | Avian の posix/windows 層を雛形に新規作成 |
| ARMv5TE 適合 (コード生成・アセンブリ) | **自前実装** | 自前 | v6/v7 前提部の置換 |
| クラスライブラリ (基礎) | Avian 自前クラスパス | ISC | 土台として使用し、段階的に自前化を拡大 |
| クラスライブラリ (AWT 等の不足分) | Apache Harmony 由来を検討 | Apache-2.0 | Java 側の土台。自前化の対象 |
| AWT ネイティブピア (CE) | **自前実装** | 自前 | 800x480・RGB565 前提で新規作成 |
| OpenJDK クラスパス | (不採用) | GPLv2+例外 | 方針と衝突するため完成形には入れない |
| GNU Classpath / Mysaifu 部品 | (不採用) | GPL 系 | 仕様参照のみ、部品として使わない |

- 「第三者部品として残るもの」については、残る理由 (例: クラスライブラリ基礎部の
  全量自前化は量的に長期工程であり、ISC の Avian 分はライセンス上も問題がないため
  土台として維持する) を本節に実態どおり記録する。

## 6. 完全形への段階計画

到達目標は §冒頭の完全な JVM であり、以下はその工程順序である (各段階の完了は
完成を意味しない)。

1. **段階1 (中間地点)**: Avian を WinCE/ARMv5TE でビルドし、ゲストで Hello World
   相当 (結果ファイル出力) を実行する。プラットフォーム層 (CE) の初版、
   process=interpret、Avian 自前クラスパス。
2. **段階2**: スレッド・ファイル I/O・時刻等のプラットフォーム層を実用水準にし、
   JNI (edjdb 経由の辞書接続を含む) を通す。ヒープ/GC の端末適正化。
3. **段階3**: JIT (process=compile) の ARMv5TE 適合と bootimage/AOT の有効化。
   最適化の前後実測。
4. **段階4**: AWT — Harmony 由来の Java 側 AWT + 自前 CE ピアで、ウィンドウ・
   描画・入力を通す (800x480・RGB565 前提)。Java DOOM 等の実アプリでの検証。
5. **段階5**: クラスライブラリの自前化拡大と不足パッケージの補完、安定化、
   公開形態 (自前ビルドとしての配布物一式) の整備。
   (2026-11-28 に第1次を実施 (§13): AOT/JIT 反映、parse 厳密化・
   availableProcessors・lastModified ミリ秒化・decode 群の補完まで。
   AWT ウェッジ事象と DOOM 到達が残件。公開形態の整備は未着手。)

## 8. 段階1マイルストーン完走ライン (第2回、2026-11-27)

前任の §4.5/§7 の未達4項目 (a) 互換ヘッダ層の完成、(b) CE 版 System 層
(54メソッド) の実装、(c) リンク段、(d) SD 供給とゲスト駆動を引き継ぎ、
段階1マイルストーン (自前ビルドの Avian でゲスト Hello World) の完走を狙う。

- 着手時 pristine sha256 = baseline 一致
  (2987f8e99f934ef82c41f4cd66399f57e3dfba4321e54f47b0d766c1a7cae64f)。
  ストレージは空き約104G、削除対象なし (大容量ファイルは他ラインの SD
  イメージ群のみ)。作業領域は work-avian/ce/ を新設し、Avian ツリー側の
  追加は avian-work 内に置く。
- 設計判断 (着手時に確定):
  - リンクは pelink (実証済み) を使う。制約: 再配置は ABS32/REL32/PC24/
    CALL/JUMP24/GOT_PREL のみ、.init_array はグループ外で落ちる
    → 静的コンストラクタの有無を棚卸しし、有ればマージ後に歩行する。
  - `arm.h` の atomicCompareAndSwap32 は Linux カーネルヘルパ
    (0xffff0fc0) 前提であり CE では使えない → 自前の __sync_* (swp ベース)
    経路へ切替える是正を入れる (記録対象)。
  - SignalRegistrar は interpret 構成では登録されず (interpret.cpp の
    実読で確認)、CE では no-op 実装 + crash() のみで意味的に正しい。
  - Memory (VirtualAlloc/VirtualFree) と crash.cpp は CE でもほぼそのまま
    使える。stat は GetFileAttributesExW が本個体の coredll.def に実在
    (序数1237) するため使用可。GetCommandLineW (序数1231) も実在。
  - __aeabi_* は compiler-rt builtins のソースから自前コンパイルで供給する
    (ARM 向け既製アーカイブは環境に無い)。zlib もソースから供給する。
  - System::map (ファイルマッピング) は CE の CreateFileMapping の癖を
    避け、ファイル全読み+メモリ確保で実装する (Region の意味は保たれる)。
  - ゲスト駆動は先行ラインの実証済み方式 (pristine への qcow2 オーバーレイ
    + SD イメージ + SDU entry0 プローブで avian.exe を起動し結果を SD 上の
    ファイルで回収) を、自ライン専用 TAG/ソケットで流用する。

### 8.1 結果サマリ — 段階1マイルストーン達成

**自前ビルドの Avian (CE/ARMv5TE) がゲストで Hello World を実行し、結果ファイル
出力まで完走した** (run 5、2026-11-27)。

- ゲスト SD 上の `hello-result.txt` の実物:
  ```
  Hello from Avian on WinCE!
  sum=499999500000
  computeMs=7000
  ```
  sum は 0..999999 の 64 ビット累算で期待値と一致 (compiler-rt builtins の
  64 ビット演算が正しく動作)。プローブ記録: hello の wait_result=0、
  **exit_code=0**、stderr ログは 0 バイト (無エラー)。
- 計測の土台 (素の状態、QEMU ゲスト時間・参考値): プローブ実測の
  VM 起動+実行の通し時間 **elapsed_ms=11579** (-Xmx24m、bootclasspath は
  964,177 バイトの classpath.jar をファイル経由)。Hello 内の
  System.currentTimeMillis 実測では 100 万回の long 累算ループが
  computeMs=7000 (ゲスト RTC 粒度の影響を含む参考値)。
- 成果物: `work-avian/ce/out/avian.exe` = 591,360 バイト、エントリ RVA
  0x10304、輸入 coredll.dll(92) + ws2.dll(24) のみ (序数輸入、pelink リンク)。
- 終了時 pristine eMMC sha256 = baseline 一致
  (2987f8e99f934ef82c41f4cd66399f57e3dfba4321e54f47b0d766c1a7cae64f)。

### 8.2 互換ヘッダ層と glue (任務1)

- `work-avian/ce/include/` に自前ヘッダ群を構築: windows.h (CE 6 coredll の
  サブセットを実署名で宣言、約400行)、winsock2.h (ws2.dll サブセット)、
  ws2tcpip.h、direct.h、share.h、unistd.h、sys/stat.h (struct _stat 完備)、
  sys/types.h、io.h、fcntl.h、ce-compat.h (force-include: C++ 用 NULL 是正、
  fpclassify/isnan、CRT 伝統名の宣言等)。サンドボックスの観測型 windows.h は
  使わず、本ラインで実署名を書き起こした。
- `work-avian/ce/glue/` に不足分の実装を集約:
  - ce_entry: GetCommandLineW をトークン化して UTF-8 argv 化し main を呼ぶ。
    終了は ExitThread (CE に ExitProcess は無い)。
  - **TLS エミュレーション**: 本個体の coredll は TlsGetValue/TlsSetValue を
    輸出するが TlsAlloc/TlsFree が無い (def 実測)。スレッド同定は
    「登録時のスタックアンカーより上にある最小アンカー」方式で自前実装。
  - SetEvent/ResetEvent/PulseEvent は EventModify (序数494、実測値
    SET=3/RESET=2/PULSE=1) へ写像。GetCurrentThread/Process/Id 系は def に
    無く 0 を返す (Avian 側の使用箇所が未使用経路のみと確認済み)。
  - fd 層96本 (_open/_read/_write/_lseek/_stat 等、fd 0/1/2 はログへ)、
    CRT 補完 (strdup、strerror、ctime、_vsnwprintf 自前実装ほか)、
    snprintf/vsnprintf の C99 意味論への是正。
  - **アトミクス**: ARMv5TE には ldrex/strex が無いため、swp ベースの
    全域スピンロックで __sync_*/__atomic_* 一式を実装 (コンパイラ組込み名は
    asm ラベル方式で供給)。__sync_synchronize は単一コア in-order のため
    関数として存在のみ。
  - C++ 側: operator new/delete (malloc/free)、__cxa_pure_virtual、
    __cxa_guard_* (スピンロック+ceCas4)。
- ライブラリ: compiler-rt builtins は ARM asm 版が v6 命令を含むため汎用 C
  実装を採用し、__aeabi_* 35種を全て充足 (検証済み)。zlib はソースから
  全ファイルコンパイル。
- Avian ツリー側の是正は4件のみ (記録): arm.h の atomicCompareAndSwap32 に
  AVIAN_WINCE 分岐 (__sync_* 使用)、arm.S の ldmneia→ldmiane (UAL 化)、
  classpath/java-lang.cpp の Runtime.exec を CE では早期 throw (根拠:
  coredll に CreatePipe が無く CE の CreateProcessW は子 stdio を結線
  できない)、新規 src/system/wince.cpp + wince/{crash,memory,signal}.cpp。

### 8.3 CE 版プラットフォーム層 (任務2) と coredll 実測

- System インタフェース **54メソッドを全実装** (src/system/wince.cpp、
  windows.cpp が雛形)。主な CE 差分:
  - Directory は WIN32_FIND_DATAW + UTF-8 変換。Library::resolve は
    GetProcAddressW (名前をワイド化)。
  - map は CreateFileMapping の癖を避けファイル全読み+メモリ確保。
  - toAbsolutePath は相対パスをルート相対として "\\" 前置。yield は
    Sleep(0) (SwitchToThread は def に無し)。
  - visit は ARM CONTEXT の Pc/Sp/Lr を使用。attach() は実ハンドル無し
    (本個体の coredll は GetCurrentThread/GetCurrentProcess を輸出せず、
    呼出スレッドの実ハンドル取得手段が無い)。join() は null ハンドルで
    即復帰、visit() は null ハンドルで失敗を返すよう処置。
  - exit は ::exit (glue 経由で ExitThread)。
- **本個体 coredll の実測 (def = 実物輸出表が正本、最大序数2928)**:
  存在しない — ExitProcess、SetEvent/ResetEvent (→EventModify)、
  TlsAlloc/TlsFree、GetCurrentThread/GetCurrentProcess/GetCurrentThreadId/
  GetCurrentProcessId、CreatePipe、GetFullPathNameW、GetFileSizeEx、
  FormatMessageA、OutputDebugStringA、SwitchToThread。CRT は下線形のみ
  (_snprintf 等) か皆無 (snprintf 素名、exit、abort、ctime、strerror、
  environ、errno 変数、stderr 変数)。存在する — CreateProcessW、
  FormatMessageW、CreateFileMappingW、MapViewOfFile、GetProcAddressW、
  LoadLibraryW、EventModify、ExitThread、InitializeCriticalSection 系、
  stdio 本体、malloc/free。Winsock の実体は ws2.dll。

### 8.4 リンク段 (任務3)

- 全 TU (VM 中核・インタプリタ・GC・classpath・JNI・wince 層・glue) が
  エラー0件。ネット未定義116件は全て coredll.def/ws2.def から輸入可能と
  検証済み。pelink でリンク成功 (序数輸入)。
- 静的コンストラクタ (.init_array/.ctors/_GLOBAL__sub_I) は全オブジェクトに
  皆無と棚卸し済み → ce_entry の ctor 歩行は不要だった。

### 8.5 ゲスト実行と障害の切り分け (任務4)

実行系は自ライン専用 (ce/run/、TAG=avian1、オーバーレイ+SD+SDU entry0
プローブ)。切り分けの過程で確定した事実:

1. **wchar 幅不一致 (修正済み)**: 初期ビルドに -fshort-wchar が無く、
   wchar_t 32ビットのまま CE の16ビット WCHAR と食い違い、wide パスの
   ファイル生成が化けた (SD に 0 バイトのファイル "a" ができたのが証拠)。
   全再ビルドで解消。以後は CFLAGS/CXXFLAGS 両方に必須。
2. **Machine ctor の abort (修正済み)**: シリアルログの Data Abort を
   静的同定したところ、PC は crash() 本体、RA は MySystem::abort() 内で、
   VM が意図的に abort していた。原因は load(&libraries, NULL):
   avian.bootstrap 未指定時の自プロセス load で、CE では
   LoadLibraryW(exe パス) が失敗する。処置: 自プロセスはセンチネル
   ハンドルで成功を返し、resolve は静的表 (次項) を引く。
3. **生成型テーブルのワード幅 (根本原因、修正済み)**: boot 中の GC mark で
   NULL 参照により Data Abort (PC=avian.exe+0x43838)。真因は、
   machine.h/machine.cpp が取り込む生成ファイル type-*.cpp を
   x86_64 ホストビルド (8バイトワード) のものを使っていたこと
   (GcClass の FixedSize が 136 バイト等、全フィールドオフセットが
   64ビット前提)。Avian の type-generator は -DPOINTER_SIZE で対象
   ワード幅を受けるため、`make process=interpret arch=arm` で
   32ビット用に再生成 (GcClass 72 バイト) し、全 TU を再ビルドして解消。
   **教訓: 生成ファイルは対象ワード幅ごとに再生成が必須。**
4. **静的ネイティブ表 (実装)**: Avian の Avian_*/Java_* ネイティブは
   ブートライブラリへの resolve で引かれる (process.cpp 実読)。静的
   リンクでは輸出表が無いため、リンク対象オブジェクトから該当シンボル
   **244件** (ホスト版 avian バイナリの実測と同数) を抽出して
   名前→アドレス表 (ce/glue/ce-symbols.cpp、生成スクリプトで再生成可)
   を作り、センチネルハンドルの resolve が引くようにした。これで
   System.arraycopy 等が結線され Hello が完走した。
5. **CE の例外はセッションを固着させる (観測)**: avian.exe で未処理例外が
   起きるとプロセスがカーネルの例外保持状態に残り、起動側プローブの
   WaitForSingleObject がタイムアウトを含め返らなくなる。診断用の
   異常系実行 (存在しない bootclasspath 等) はゲストで安全に試せない。
   なお run 3/4 の crash は上記3が原因であり、異常系 classpath 自体の
   挙動は未検証のまま (段階2で、例外を起こさない形の検証方法と併せて
   確認する)。
6. 環境事故: 作業中にホスト再起動相当のサービス再起動があり mtools が
   消失した。apt-get download + dpkg-deb 展開で ce/tools/mtools/ に
   ローカル復旧済み (mtools 4.0.43)。clang は toolroot 側のため無事。

### 8.6 段階2以降の見通し

- 埋め込み jar 経路 ([classpathJar]→BuiltinElement がブートライブラリから
  "classpathJar" シンボルを引く) は段階1では使わず、ファイル classpath を
  -Xbootclasspath で渡した。単一 exe 配布形にするには段階2で
  ce-symbols 表に classpathJar を加える配線が要る。
- ヒープ既定 128MB は端末 RAM と同量のため実行時は -Xmx24m を指定した。
  段階2で端末適正値 (プロセススロット32MB 制約との兼ね合い) を実測する。
- Runtime.exec は CE の制約 (CreatePipe 無し) で throw のまま。段階2で
  必要なら Process 実装の代替設計を行う。
- attach スレッドの visit() が失敗を返す点 (実ハンドル取得手段なし) は
  GC のスタック走査に制約として残る。段階2で影響範囲を実測する。
- 段階3 (JIT/bootimage) では生成ファイルのワード幅に加え、bootimage の
  ポインタ幅も対象依存である点に注意 (本節 8.5-3 の教訓)。


## 9. 段階2ライン (第3回、2026-11-27): プラットフォーム層を実用水準にする

§6 の段階2 (スレッド・ファイル I/O・時刻等の実用水準化、JNI の前提整備、
ヒープ/GC の端末適正化) と §8.6 の残件5件を引き継ぐ。

- 着手時 pristine sha256 = baseline 一致
  (2987f8e99f934ef82c41f4cd66399f57e3dfba4321e54f47b0d766c1a7cae64f)。
  ストレージは空き約103G、自ラインの整理対象なし (大容量ファイルは
  他ラインの SD イメージ群のみ)。作業基盤は work-avian/ce/ を継続使用。
- 着手時の静的確認 (実読):
  - ヒープ: -Xmx 未指定時の heapLimit は **128MB** (jnienv.cpp 実読)。
    確保は Memory::allocate が VirtualAlloc(MEM_COMMIT|MEM_RESERVE) で
    行う。CE のプロセススロット 32MB との兼ね合いは実測で詰める。
  - visit() の使用箇所: System::visit/ThreadVisitor を使うのは
    compile.cpp (JIT) のみで、**interpret 構成の GC ルート走査は
    使わない** (interpret.cpp の visitObjects が Thread 構造体内の
    スタック配列を直接走査する)。getStackTrace も interpret では
    未実装 (空配列)。→ attach スレッドの visit 失敗は現構成では
    GC に影響しない見通しで、動的には GC ストレスで裏付ける。
  - Runtime.exec: Java 側 (classpath/java/lang/Runtime.java) は
    native exec が long[5] = {プロセスハンドル, スレッドハンドル,
    in/out/err の fd} を埋め、別スレッドが native waitFor/kill を
    呼ぶ設計。waitFor/kill は CE でもそのまま使える API
    (WaitForSingleObject/GetExitCodeProcess/TerminateProcess) で
    実装済み。欠けているのは exec 本体の CreateProcessW 化と、
    パイプ無し環境での stdio の扱いのみ。
  - crash() は NULL 書込みで意図的にネイティブ例外を起こす実装
    (wince/crash.cpp)。VM の abort はこれを呼ぶため、異常系の
    検証は「Java 例外として処理される経路」と「VM abort に落ちる
    経路」を分けて設計し、後者は単独ブート・最終順序で実施する。

### 9.1 実装 (段階2のコード変更)

作業基盤に link.sh (pelink での avian.exe リンク) を追加し、再リンクが
段階1と同一のエントリ RVA・輸入構成で再現できることを確認した。

**(a) 埋め込み jar 経路の配線** (§8.6 残件):
- classpath.jar (964,177 バイト、段階1で SD から読み戻した実物と
  ホストビルド品が md5 一致) を C 配列化する生成スクリプト
  ce/gen-classpath-jar.py を新設し、glue/ce-classpath-jar.cpp に
  `classpathJar(size_t*)` を実装した。
- ce/glue/ce-symbols.cpp の静的表に "classpathJar" を追加
  (BuiltinElement がブートライブラリ=主イメージから引く)。
  AVIAN_CLASSPATH の既定は元々 "[classpathJar]" のため、配線後は
  -Xbootclasspath 無しで埋め込み jar からブートするのが既定になる。
- 新 avian.exe は 1,558,016 バイト (段階1: 591,360 + jar 964,177 +
  exec 実装分)、輸入は coredll 93 + ws2 24。

**(c) Runtime.exec の代替設計と実装** (§8.6 残件):
- 設計: CreatePipe が無く子の標準ハンドルを結線できない CE では、
  パイプ方式の stdio は不可能。代替として「起動・終了待ち・終了
  コード・強制終了は完全対応、子の stdio はヌルデバイス (読むと
  EOF、書くと破棄)」とする方式を採用した。根拠: Java 側
  Runtime.MyProcess は native exec が返す {プロセスハンドル,
  スレッドハンドル, in/out/err の fd} から組み立てられ、waitFor/
  kill の native 実装は CE の API でそのまま動作するため、欠けて
  いたのは exec 本体と stdio の表現だけだった。
- 実装: classpath/java-lang.cpp の AVIAN_WINCE 分岐を早期 throw
  から CreateProcessW による実装へ置換 (コマンドラインの
  エスケープはデスクトップ Windows 版と同じ copyAndEscape を
  使い、UTF-16 化して渡す)。glue (ce-glue.c) にヌルデバイス fd
  (ceNullFd: _read=EOF、_write=破棄、_lseek=0、_fstat は文字
  デバイスとして応答) を追加した。
- 制限の明記: 子プロセスの出力取得・入力供給は Process の
  ストリームではできない (子自身の出力先は CE の既定に従う)。

**(b)(d)(e) の検証設計**:
- 検証プログラム群を ce/tests/ に新設 (javac -source/-target 6、
  版数50): ThreadTest (synchronized/wait-notify/sleep/join/
  interrupt/多スレッド)、FileTest (読み書き・バッファ・ランダム
  アクセス・追加書込み・UTF-8・メタデータ・ディレクトリ操作)、
  TimePropsTest (currentTimeMillis 粒度、nanoTime、プロパティ
  全量、Runtime メモリ値)、HeapTest (OOM までの実確保量)、
  GcStressTest (アタッチされた主スレッドのローカル参照のみで
  保持したカナリアを、他スレッドの GC 圧下で検証)、ExecTest、
  BadThrow (未捕捉例外)。
- プローブは ce/guest/avian_probe2.c (セット別テーブル駆動、
  各ランの前後に GlobalMemoryStatus を記録)。ブートは検証の
  危険度で分離した: セット1=機能一式、セット2=埋め込み jar
  (SD に classpath.jar を置かない)、セット3=ヒープ掃引
  (既定 128MB は最後)、セット4=GC ストレス単独、セット5=
  異常系 (未捕捉例外→存在しないクラス→存在しない bootclasspath
  →破損 bootclasspath の順)、セット6=ExecTest 修正版の単独再検。
- ExecTest の設計中に判明: Runtime.exec(String) は空白で
  トークン化する JDK 仕様のため、"\Storage Card" を含むパスは
  String 形式では原理的に起動できない (配列形式を使うこと)。
  これは CE 固有ではなく JDK の仕様どおりの挙動で、実測でも
  確認する (セット6)。

### 9.2 実測: セット1 (機能検証一式、ファイル classpath)

ブート1回で mini → hello (回帰) → ThreadTest → FileTest →
TimePropsTest → ExecTest の順に実行する計画だったが、ThreadTest
で前進が止まった。

- mini: exit 0、272ms。
- hello (ファイル classpath 回帰): exit 0、4,117ms、結果ファイルは
  段階1と同一 (sum=499999500000)。新バイナリ (埋め込み jar 同梱・
  exec 実装入り) でも回帰なし。
- **ThreadTest: 「ThreadTest start」の出力のみで停止**。プローブの
  WaitForSingleObject (タイムアウト 600 秒) も返らず、ドライバ
  期限 (1,500 秒) まで回復しなかった。段階1 run 3 と同じ型で、
  **avian.exe がスレッド実行中にネイティブ例外を起こし、CE の
  セッションごと固着した**と判断する (画面も静止)。FileTest 以降
  はこのブートでは未達。
- 切り分け材料: 同一 ThreadTest はホスト版 Avian (x86_64
  interpret) では全7項目 PASS で完走する (実測)。よってテスト
  自体と Avian 本体のスレッド意味論は正しく、問題は CE 層
  (glue/プラットフォーム) 側にある。静的な疑いは glue の TLS
  エミュレーション: 遅延生成エントリと登録エントリが併存すると、
  呼び出し深さによって同一スレッドでも別の値集合を引く余地が
  ある (登録時に深い遅延エントリを除去していない)。
- 対策として段階的切り分けテスト ThreadDiag (start/join →
  synchronized ブロック → synchronized メソッド → sleep →
  wait/notify → 多スレッド の順に各段を記録) を用意し、セット7
  (file/timeprops/exec の後に threaddiag を最後に配置) で再検する。

### 9.3 実測: セット7/7f (file/timeprops/exec/ThreadDiag)

ThreadTest の切り分け用に順序を組み替えたセット7 (mini → hello →
file → timeprops → exec → threaddiag) を2回 (2回目は FAT を
新規フォーマットしたイメージで) 実行し、同じ結果パターンを得た。

**ThreadDiag は全6段 PASS** (2回とも同一):
start/join、synchronized ブロック (単独)、synchronized メソッド
(2スレッド×1000)、子スレッドの sleep (要求 500ms に対し実測
1000ms — 時計粒度の影響、下記)、wait/notify (単一アイテム)、
8スレッド×1000 同期加算 (counter=8000)。**基本スレッド機能は
CE 上で動作する**。ThreadTest の停止はこの範囲の外 (規模
(8×100,000) か interrupt/32スレッド等の後段) にある。

**時刻 (TimePropsTest)**:
- currentTimeMillis の粒度は **1,000ms** (busy loop での差分が
  全て 1000)。sleep(3000) 後の進みは 3000 (7f では 1000 と
  ばらつき — 粒度が粗いため境界依存)。実用水準としては
  「秒精度の時計」であり、ミリ秒精度を要する用途には不足。
  原因の切り分け (ゲストのシステム時計自体の粒度か、VM の
  時刻源の実装か) は未達。
- **System.nanoTime が進まない** (300ms の busy loop で差分 0)。
  glue の clock() 実装側の問題とみられ未達 (要調査)。
- システムプロパティ実測: os.name=Windows、os.version=6.0、
  os.arch=arm、file.separator=\、path.separator=;、
  java.io.tmpdir=\Temp\、user.dir=\、user.home=(null)、
  file.encoding=UTF-8、avian.version=1.2。

**Runtime.exec (第1回実装): 失敗 — エラー 87**。
exec 本体 (配列形式) が IOException "Failed to run ...: 87"
(ERROR_INVALID_PARAMETER)。プローブ自身の CreateProcessW は
lpApplicationName を渡して成功していることとの対比で、CE の
CreateProcessW は **lpApplicationName=NULL を受け付けない**
(デスクトップ Windows との差異) と同定し、プログラム名を
明示する形に修正した (再検はセット8以降)。
String 形式は空白トークン化のため "\Storage" に対して 87 と
なり、配列形式でなければ起動できないことも実測で確認した
(設計時の予測どおり)。

**ブート初期フェーズの異常 (セット9で同定済み)**: 両回とも
先行する4ラン (mini/hello/file/timeprops) が exit_code=-1 で
終わり結果ファイルが残らなかった件は、環境の異常ではなく
**プローブ表 (セット7/7f) の記述ミス2件＋CE の起動仕様1件**
だった。切り分け用の argdump (GetCommandLineW をそのまま
記録するネイティブプログラム) を挟んだセット9で確定した:
- 起動経路とコマンドライン受け渡しは正常 (argdump は全回
  exit 0、引数を完全な形で受領)。
- hello の -1 は **NoClassDefFoundError** (セット7/7f の
  hello ランに -cp を書き落としており、クラスが見つからず
  Avian が通常の失敗終了として -1 を返した。avian.log に
  「M3 main returned -1」の実記録で確認)。exit_code=-1 は
  Avian の通常の異常終了コードである。
- file の 0 バイトは FileTest の第2引数 (作業ディレクトリ) の
  書き落としによる即時例外 (Log.open でファイルだけ作られ、
  最初の行の前に落ちた)。
- mini の -1 は **空のコマンドライン (lpCommandLine="") で
  起動された**ため (セット1/段階1では引用符付き自パスを
  渡しており exit 0)。空コマンドラインで生成された CE
  プロセスは、本環境では起動直後に -1 で終わりファイル
  書込みも残らない (argdump は非空で全回正常)。運用上の
  教訓: 子プロセスには必ず非空のコマンドラインを渡す。
- セット8 (開始時に 100 秒 Sleep) では Sleep 後の全 avian
  ランが引数を失い usage で終了した。Sleep を挟まない
  セット9では再現せず、長時間 Sleep との相関だけが観測
  された (機構は未同定。プローブに長い待機を入れないこと)。
- 残る未同定は timeprops の末尾欠落: プロパティ出力の後、
  Runtime メモリ節 (maxMemory/totalMemory/freeMemory) か
  その直後で終了し RESULT 行が残らなかった。セット10で
  単独再検する (stderr を回収する)。

### 9.4 実測: セット10 (引数を正した再検)

プローブ表を正して (mini は引用符付き自パス、hello は -cp 付き、
FileTest は作業ディレクトリ引数付き) 再検した。

- mini: exit 0、mini.log 正常 (空コマンドライン説を裏付け)。
- hello: exit 0、結果は従来どおり正答。
- **Runtime.exec: 全9項目 PASS**。lpApplicationName 明示の修正が
  効き、配列形式で mini.exe が起動・終了コード 0・子が実際に
  動作 (mini.log 生成) まで確認した。ストリームは設計どおり
  (stdout/stderr は即 EOF、stdin への書込みは破棄)。String
  形式と存在しない exe は IOException で、エラーコードは 87
  から 2 (ファイル無し) に変わった — 起動経路が正しくファイル
  解決まで進むようになった証拠。
- TimePropsTest の末尾欠落は同定済み: **Runtime.
  availableProcessors() が Avian のクラスパスに無く**
  NoSuchMethodError で落ちていた (テスト側で使うメソッドが
  未実装だったもの。例外自体は正常に伝播し、スタックトレース
  つきで main が -1 終了した)。Runtime メモリ値の取得は
  テストを直してセット11で再検する。
- **FileTest: 実バグ2件を発見**。
  1. **File.length() が 0 を返す**: 10,000 バイト書いて閉じた
     ファイルを読み戻すと全バイト正しく読めるのに、length()
     は 0。ネイティブ実装 (java-io.cpp の PLATFORM_WINDOWS
     分岐) は CreateFileW(FILE_READ_DATA) + glue の
     GetFileSizeEx を使う。静的には glue の GetFileSizeEx は
     正しく見えるため、FILE_READ_DATA (0x1) での CreateFileW が
     CE で失敗している疑いが濃い (読み取りは fd 層の
     GENERIC_READ で成功している)。sizetest で直接測定中
     (セット11)。
  2. **RandomAccessFile の節で停止** (buffered の節の直後で
     結果が止まり exit -1)。stderr を回収するため FileTest を
     最終ランにしてセット11で再検する。
  なお mkdir/mkdirs、書込み、読み戻し (10,000 バイトの
  チェックサム一致)、バッファ付き 50,000 バイト往復は PASS。

### 9.5 実測: セット11 (sizetest / FileTest の stderr 回収)

- **File.length() の原因を確定**: sizetest (ネイティブ単体) で
  10,000 バイトのファイルを測ると、GENERIC_READ での
  CreateFileW + GetFileSize は 10000 を正しく返し、
  GetFileAttributesExW も sizeLo=10000 で正常。一方
  **FILE_READ_DATA (0x1) での CreateFileW はエラー 87 で失敗**
  した。Avian の File.length / File.lastModified (java-io.cpp
  の PLATFORM_WINDOWS 分岐) は FILE_READ_DATA を渡すため、
  CE では常に開けず 0 を返していた。修正: AVIAN_WINCE では
  GENERIC_READ を使うよう java-io.cpp の2か所を変更した
  (セット12で再検)。
- **FileTest の停止点も同定**: RandomAccessFile.writeBytes
  (String) が Avian のクラスパスに無いための
  NoSuchMethodError だった。Avian の RandomAccessFile は
  DataInput 側は完備だが DataOutput 側は write(int) のみで、
  クラス宣言も DataOutput を実装していなかった。修正:
  RandomAccessFile に DataOutput を実装し、write の一族
  (byte 配列/Boolean/Byte/Short/Char/Int/Long/Float/Double/
  Bytes/Chars/UTF) を Java で追加した (DataOutputStream と
  同じ符号化)。クラスパス jar を CE 用に再構築した
  (classpath-ce.jar、全エントリ STORED 形式で元 jar と同形、
  623 エントリ)。セット12で再検する。
- TimePropsTest は完走するようになった (exit 0):
  Runtime メモリ値は max=25,165,824 (= -Xmx24m)、total=同値、
  free=24,489,748。availableProcessors は Avian の Runtime に
  宣言自体が無く NoSuchMethodError (捕捉して記録)。
  ネイティブ表 (builtin) の再生成を伴うため今回は見送り、
  未達として記録する。
- currentTimeMillis の粒度の切り分け: 実装は
  GetSystemTimeAsFileTime を直接使う (java-lang.cpp /
  wince.cpp の now()) ため、1 秒粒度は **ゲストのシステム
  時刻源 (RTC) の粒度**であり VM 側の欠陥ではない。
  nanoTime は Avian の実装が currentTimeMillis から導出する
  (System.java) ため、同じ粒度を継ぐ。sleep の実測が
  ばらつく (3000ms 要求で進み 0〜3000ms) のも、Thread.sleep
  が currentTimeMillis 基準で残り時間を計算する実装
  (Thread.java) と RTC 粒度の組合せで説明できる。実機の
  RTC 粒度は別途確認が要る (QEMU の RTC は 1 秒刻み)。

### 9.6 実測: セット12 (修正 jar + 修正 java-io での再検)

- **File.length() は直った** (len=10000 で PASS)。GENERIC_READ
  修正の効果を確認。
- **埋め込み jar 経路は動作** (hello-embedded が
  -Xbootclasspath 無しで完走、結果ファイル正答)。SD 上の jar を
  参照しない構成での厳密な証明はセット2f で行う。
- FileTest は RAF の節でなお停止: raf-length が 0 のまま。
  原因は RAF の長さキャッシュ — length() は refresh() で
  File.length() と比較するが、自プロセスが書込みで伸ばした
  長さがキャッシュに反映されず、共有モードの関係で
  File.length() 側も開けず 0 のままになるため、再読込が
  起きない。その後の readFully はキャッシュ長 0 に対して
  EOFException になり、未捕捉で終了していた (exit -1)。
  修正: RAF の write 系で position が length を超えたら
  キャッシュを伸ばすよう RandomAccessFile.java を変更し、
  jar を再構築した (セット13で再検)。
- TimePropsTest: RESULT pass=2 fail=1 (nanoTime のみ)。
  millis の差分に **-83000** (RTC が 83 秒巻き戻る) を観測 —
  この QEMU の RTC は後退もする。currentTimeMillis の単調性は
  保証されない環境であることを記録する。
- **ThreadTest (フル) は今回も完走せず**: sync-counter 節
  (8 スレッド×100,000 回の synchronized 加算) に入ったまま
  1,000 秒超 (壁時計) を経過し、打ち切った。QEMU プロセスは
  CPU を消費し続けており (20 秒で 8.7 秒分の CPU 時間)、
  デッドロックではなく処理が極端に遅い状態と判断する。
  ThreadDiag の同型テスト (8×1,000、カウンタ正確) は通過
  しているため、基本要素の正しさは担保されている。大規模節の
  完走は未達として残す (実機では QEMU より高速な見込みだが
  未検証)。

### 9.7 実測: セット13/2f (FileTest 完走、埋め込み jar 厳密証明)

クラスパスの欠落を3件補いながら FileTest を完走させた:
- RAF の write 一族と長さキャッシュ修正の後、raf-length /
  raf-content (seek して上書きし "01234ABCDE") / raf-byte が
  PASS。
- FileWriter の append 付きコンストラクタが無い →
  FileOutputStream(File, boolean) と FileWriter(String/File,
  boolean) を追加し、append が PASS (len=12)。
- OutputStreamWriter の charset 付きコンストラクタが無い →
  InputStreamReader と対称に "UTF-8" のみ受付ける形で追加し、
  UTF-8 の書込み・読戻し (日本語6文字) が PASS。
- **FileTest 全17項目 PASS、exit 0** (mkdirs、書込み、length、
  読戻しチェックサム、バッファ付き50KB、RAF 一式、追記、
  UTF-8、lastModified、list、createNewFile、rename、delete、
  canRead/canWrite)。ファイル I/O は実用水準と判定する。
  副次的な発見: File.lastModified の返値が秒単位に見える
  (実測 1033410010 = ゲスト RTC の 2002-10-01 を秒で表した
  値。Java の仕様はミリ秒) — 単位の不整合として記録する
  (未修正)。
- **埋め込み jar の厳密証明 (セット2f)**: SD に classpath.jar を
  置かず、-Xbootclasspath も指定しない条件で、Hello と
  ThreadDiag (全6段) が exit 0 で完走した。avian.exe 単体で
  JVM が起動・実行できる配布形が成立した。現在の avian.exe は
  1,560,064 バイト (うち埋め込み jar 966,368 バイト)。

### 9.8 実測: セット14 (ヒープ掃引 / GC ストレス / 既定ヒープ)

HeapTest (64KB チャンクを最大 600 個 = 38,400KB まで蓄積) を
-Xmx 別に実行した。結果ファイルが正本 (このブートではプローブ
ログの後半が SD に反映されず、ラン別の結果ファイルで判定した)。

- **-Xmx8m: PASS** (9.8 秒で完走)。OOM を捕捉し、チャンク解放後
  の GC で free が 7,605,900 まで回復。
- **-Xmx16m: 未完**。15,360KB 蓄積 (free=480,320) の記録を最後に
  結果ファイルが凍り、プローブは次ランへ進んだ (タイムアウト
  終了か、捕捉側の記録割当て自体が OOM で落ちた可能性。
  機構は未同定)。8m/24m/28m が同じ経路で完走しているため、
  16m のヒープ形状に固有の事象とみられる。
- **-Xmx24m: PASS**。24,000KB まで蓄積して OOM、GC 回復で
  free=24,522,440。
- **-Xmx28m: PASS**。28,096KB まで蓄積して OOM、GC 回復で
  free=28,718,784。**28MB ヒープが 32MB プロセススロットの
  中で実働する**ことを確認。
- **GcStressTest: PASS** (残件 (d) の動的裏付け)。アタッチされた
  主スレッドのローカル参照だけで保持した canary 200 個が、
  ワーカー 4 本の churn (26,846 個のガベージ生成) と GC 圧の
  後も全て生存し、内容も正しかった。ワーカー側 canary 200 個も
  全生存。解釈モードでは attach スレッドの visit() 制約は
  GC の正しさに影響しない (静的読解どおり)。主スレッドの
  getStackTrace は長さ 3 を返した (interpret でも空ではない)。
- **既定 (128MB、-Xmx 無し): ヒープ自体は生成できた**
  (Runtime.totalMemory = 134,217,728 を報告) が、蓄積が
  **32,000KB で停滞**し、10 分以上進まなかった。大きな
  VirtualAlloc 予約は CE の大容量メモリ領域に置かれるため
  128MB の予約自体は通るが、コミットが約 32MB (プロセス
  スロット相当) に達したところで先へ進めない、というのが
  観測事実に最も合う。既定のままでは実用にならない。
- **端末適正値の結論**: 実測で安定完走した最大は **-Xmx28m**。
  ただし 16m の未完事象があるため、安全側の推奨は
  **-Xmx24m** (完走実績が複数回あり、GC 回復も健全)。
  いずれも起動時に必ず -Xmx を明示すること (既定 128MB は
  不適)。プロセスの常駐メモリは、プローブの
  GlobalMemoryStatus で availPhys が約 52.8MB → 実行中
  41.8〜50.3MB の範囲で推移した。

### 9.9 実測: セット5f (異常系 classpath)

危険度順に4ランを実行し、**全てセッションを固着させずに
exit -1 (Avian の通常の失敗終了) で終わった**。プローブは
最後まで進み "avian_probe done" に到達した。

- thrower (未捕捉の Java RuntimeException): 結果ファイルに
  書込みを済ませてから投げ、VM は -1 で終了 (4.5 秒)。
  未捕捉例外の経路は正常に働く。
- noclass (存在しないメインクラス): -1 で終了 (3.2 秒、
  NoClassDefFoundError)。
- badboot-missing (存在しない bootclasspath の jar): -1 で
  終了 (1.9 秒)。結果ファイルは作られない (VM が起動しない)。
- badboot-corrupt (ランダムデータの jar): -1 で終了 (0.8 秒)。
  stderr は "java/lang/NoClassDefFoundError: java/lang/Object"
  — 破損 jar からはクラスが読めず、Object 欠落として
  クリーンに失敗する。ネイティブ例外や固着は起きなかった。

すなわち異常系 classpath の失敗は全て Java 例外/起動失敗の
範囲で処理され、§8.5 の「未処理例外でセッションが固着する」
事象はネイティブ障害 (VM abort の crash() 等) に固有で、
classpath の異常では発現しないことが分かった。

## 10. 段階3ライン (第4回、2026-11-27): JIT と bootimage/AOT の ARMv5TE 適合

§6 の段階3 (JIT (process=compile) の ARMv5TE 適合と bootimage/AOT の
有効化、最適化の前後実測) を引き継ぐ。段階2の未達のうち ThreadTest
大規模節の完走可否も JIT で再検する。

- 着手時 pristine sha256 = baseline 一致
  (2987f8e99f934ef82c41f4cd66399f57e3dfba4321e54f47b0d766c1a7cae64f)。
  ストレージは空き約102G、自ラインの整理対象なし。
- 着手時の静的棚卸し (実読):
  - **JIT の浮動小数点は VFP 前提**: codegen/target/arm/operations32.cpp は
    float/double 演算に VFP 命令 (fadds/faddd 等) を生成し、レジスタ
    割当ても FPR 16本を前提とする。ソフトフロート経路は Avian の ARM
    コード生成に存在しない。**ARM926EJ-S には VFP が無い**ため、
    float/double を含むメソッドの JIT は実機・QEMU (926 モデルは VFP
    なし) ともそのままでは実行できない。整数・long 系の JIT と
    浮動小数点の扱いは分けて実測・記録する。
  - movw/movt は compile-arm.S の4行のみで、いずれも `#ifdef __APPLE__`
    かつ AVIAN_CONTINUATIONS 配下 (本ビルドは continuations 無効のため
    コンパイル対象外)。非 Apple 経路は GOT 相対だが同じく continuations
    配下。実質の v7 前提は (a) JIT 生成コード内の DMB 命令語
    (operations32.cpp の memoryBarrier、AVIAN_ASSUME_ARMV6 で抑止可。
    ARM926 は単一コア・インオーダのため Avian 自身の armv6 扱いに倣う)
    と (b) 上記 VFP に局在する。
  - 定数の生成は定数プール方式 (assembler.cpp) で movw/movt は使わない。
  - 命令キャッシュ同期は compile.cpp が syncInstructionCache
    (avian/arm.h) を呼び、実体は __clear_cache。本個体 coredll には
    CacheRangeFlush (序数1765) と FlushInstructionCache (序数508) が
    実在するため、glue で CacheRangeFlush により __clear_cache を
    実装する (プロセスハンドル不要の CE ネイティブ API)。
  - JIT コード用メモリに実行保護の切替は不要 (ARMv5 のページテーブルに
    XN ビットは無く、コミット済み RAM は実行可能)。
  - 生成コード (type-*.cpp) は makefile 上 types.def と type-generator
    のみに依存し process には依存しないため、段階1の
    build/linux-arm-interpret (POINTER_SIZE=4) の生成物を compile 構成
    でも再利用する。

### 10.2 JIT 実動到達 (セット24)

**JIT (process=compile) で Hello がゲスト完走した。** hello-result.txt =
"Hello from Avian on WinCE! / sum=499999500000 / computeMs=1000"、exit_code=0、
所要 7,754ms (VM 起動+コンパイル+実行の通し)。解釈モードの同一ループ
computeMs=7,000 に対し JIT は 1,000 (ゲスト RTC 粒度 1 秒のため下限側の
参考値。精密比較は Bench で別途)。jitlog には String.trim / Character.<clinit> /
FileOutputStream.close 等の実メソッドのコンパイル記録が残った。

到達までに潰した障壁は 3 件、いずれも「解釈構成では踏まない」ものだった:

1. **SignalRegistrar の CE 実装**: MyProcessor::boot は SegFault/DivideByZero
   ハンドラ登録の成否を expect で検証するが、段階1の CE 版 signal.cpp は
   常時 false を返す no-op で、boot が abort した (フレームチェーン記録を
   abort() に追加して同定)。段階1の前提「CE にベクタ例外ハンドラは無い」は
   誤りで、本個体 coredll は AddVectoredExceptionHandler (序数2546) /
   RemoveVectoredExceptionHandler (序数2547) を輸出する。desktop Windows 版と
   同方式で実装 (EXCEPTION_ACCESS_VIOLATION を拾い ARM CONTEXT の Pc/Sp/R8 を
   SignalHandler::handleSignal に渡し、true なら書き戻して
   EXCEPTION_CONTINUE_EXECUTION)。**実測で登録・発動とも機能した**
   (ネイティブ側フォルトでは handleSignal が false を返し通常処理へ
   落ちることも fault-trace で確認)。
2. **clang の NULL this 最適化**: Avian の util::List::count() は NULL の
   this で呼ばれることを前提に書かれている (GCC 前提)。clang -O1 は
   this 非 NULL を仮定して先頭の NULL チェックを削除し、コンパイラ内部
   (saveState の c->saved->count()) が NULL+4 読みで落ちた。
   **-fno-delete-null-pointer-checks を全 TU に付けて解決** (逆アセンブルで
   チェックの復活を確認)。Avian を clang でビルドする際の必須フラグ。
3. **C++ グローバル初期化子の未実行**: pelink は .init_array を PE に
   含めず、ce_entry はコンストラクタを走らせない。JIT 構成でのみ現れる
   arm/assembler.cpp の RegisterFile 2 個 (MyRegisterFileWith/WithoutFloats)
   がゼロのままとなり、registerSite の assert (thread レジスタ 8 が
   マスク空のため不一致) で abort した。.init_array のセンサスで
   動的初期化を要する TU は arm-assembler.o の 1 件のみと確定 (段階1・2で
   踏まなかった理由)。生成初期化子はローカルシンボルで外部から呼べない
   ため、assembler.cpp に CE 専用 ce_init_register_files() を置き、
   ce_entry から呼ぶ形で解決。

診断基盤として恒常化したもの: abort() のフレームチェーン記録
(abort-trace.txt)、ベクタハンドラの未処理フォルト記録 (fault-trace.txt)、
pelink のシンボルマップ出力 (link3.sh、out/avian-jit.map)。

### 10.3 実測: JIT スイート (セット20) と Bench (セット21)

セット20 (段階2スイートの JIT 再検、全て埋め込み jar・-Xmx24m):
**全 6 ラン exit_code=0**。ThreadDiag pass=6 fail=0、FileTest pass=17
fail=0、ExecTest pass=9 fail=0 — いずれも解釈モードと同一の全 PASS。
TimePropsTest は pass=1 fail=2 で、失敗 2 件 (nanoTime deltaMs=0 /
millis-advance delta=0) は段階2で既知のゲスト RTC 粒度問題と同一
(JIT の退行ではない)。フォルト記録なし。

セット21 Bench (カーネル別、ゲスト内 currentTimeMillis 計測、RTC 粒度
1 秒で量子化される点に注意):

| カーネル | JIT | AOT | 解釈 |
|---|---|---|---|
| longsum (long 200万回) | 0 ms | 0 ms | 5,000 ms |
| intmix (int 2,000万回) | 3,000 ms | 1,000 ms | (未完、下記) |
| calls (メソッド呼出 500万回) | 1,000 ms | 1,000 ms | (未完) |
| arraysum (int[10000]×500) | 1,000 ms | 2,000 ms | (未完) |
| alloc (200万個) | 4,000 ms | 2,000 ms | (未完) |

チェックサムは JIT/AOT で全カーネル一致 (longsum sum=1999999000000
等。alloc の sink のみオブジェクト同一性由来で変動)。解釈版 Bench は
並行ラインとの CPU 競合下で壁時計約 48 分走らせ、longsum のみ完了
(intmix 以降は未完のまま打ち切った)。ゲスト内計測の longsum で
解釈 5,000ms に対し JIT/AOT は粒度以下 (0ms) — 少なくとも 5 倍超の
高速化。intmix は JIT 3,000ms に対し AOT 1,000ms と、事前コンパイル
済みコードがさらに速い (RTC 粒度と競合のため参考値)。
**GcStressTest も JIT で pass=2 fail=0** (GC のルート走査が JIT
フレームを含む構成でも生存確認が成立。段階2で懸念した visit() 制約は
実害なし)。

### 10.4 実測: 暗黙例外 (セット25、NpeTest)

JIT の暗黙 null チェックはハードウェアフォルト経由のため、ベクタ例外
ハンドラの実効性が要る。新規テスト NpeTest (ホットループ内で例外を
各 2,000 回発生させ、Java 側で捕捉できるか数える) で検証:

- **全 PASS (pass=4 fail=0、exit_code=0)**: NullPointerException /
  ArithmeticException / ArrayIndexOutOfBoundsException が各 2,000 回
  全て正しい型で配送され、捕捉後も正常実行が継続した。

到達までに追加で 1 件の障壁を潰した:

4. **非アライン命令ワード読み**: 例外変換時のスタックトレース構築で
   arch の nextFrame が *ip (フォルトアドレス+1、行番号用にずらした値)
   をワード読みする。Linux ARM では非アライン読みが回転値で済むが、
   **WinCE はアライン不良で Data Abort (例外コード 0x80000002) を
   ハンドラ内で起こし**、変換が wedged した。arm/assembler.cpp の
   nextFrame の命令ワード読みを memcpy 経由に変更して解決 (上流コード
   への最小変更、CE 以外の環境でも意味は不変)。

### 10.5 bootimage/AOT (セット20・AOT ビルド)

**bootimage/AOT が有効化でき、ゲストで実動した。**

生成 (ホスト側): Avian の make 再帰構成をそのまま使い、
build/linux-arm-bootimage/bootimage-generator (ホスト x86_64 バイナリ、
対象ワード幅 4 でクロス生成) をビルドして bootimage-bin.o
(1,599,460 バイト、ヒープイメージ 1,540,264 バイト) と codeimage-bin.o
(922,765 バイト、AOT コード 650,600 バイト) を生成した。クラス数 647。
生成時の障壁: (a) 対象側オブジェクトは arm-linux-gnueabi-g++ が無い
ためプレースホルダで代替 (生成器のレシピは対象オブジェクトを実際には
使わない)。(b) ホスト側コンパイルで compile.cpp / debug-util.cpp の
`case fadd:` 等が glibc の ::fadd と曖昧になりエラー — 段階1の
interpret.cpp / machine.cpp と同型の是正 (vm:: 修飾) を適用。

CE 側リンク: build4.sh 系 (obj4/) で全 TU に -DBOOT_IMAGE と
-DAVIAN_CLASSPATH="" を付け、埋め込み jar の代わりに上記 2 オブジェクト
をリンク → **avian-aot.exe 4,091,392 バイト**。初回は
NoClassDefFoundError: java/lang/Object で全滅したが、原因は VM が
プロパティ avian.bootimage/avian.codeimage の指す関数 bootimageBin /
codeimageBin を静的シンボル表 (ceResolveBuiltin) で引けなかったこと
(表に無いため bootimage を無視し、空クラスパスで起動していた)。
AOT 専用の表 (glue/ce-symbols4.cpp) に 2 件を追加して解決。

実測 (セット20、AOT): **全 6 ラン exit_code=0**、ThreadDiag 6/6、
FileTest 17/17、ExecTest 9/9、Hello sum 一致。所要時間 (プローブ計測の
壁時計、QEMU 競合下の参考値): hello-embedded 6,454ms (JIT 6,212ms と
同水準)、threaddiag 11,713ms (JIT 20,003ms)、file 12,974ms
(JIT 15,982ms)、exec 6,453ms (JIT 6,433ms)、timeprops 14,029ms
(JIT 15,529ms)。コンパイル量の多いランで AOT の短縮が大きい
(クラスパス読み込みとオンデマンドコンパイルの削減)。

### 10.6 ThreadTest 大規模節の JIT 再検 (セット22)

**JIT でも完走しなかった。** 8 スレッド×100,000 回の synchronized
加算 (sync-counter 節) が、壁時計約 50 分の観測窓内 (ゲストは
58% 前後の CPU を消費し続け、デッドロックではない) に節を抜け
られなかった。解釈モード (1,000 秒超未完) と同型の結果で、支配的な
コストはバイトコード実行ではなく競合モニタの park/unpark
(エミュレーション下で高価) とみられる。実機での完走可否は引き続き
未検証。ThreadDiag の基本要素 (生成・開始・合流・sleep・割込み・
モニタ基本動作) は JIT でも全段 PASS 済み (§10.3)。

### 10.7 浮動小数点の切り分け (セット23 FloatTest / セット26 FloatBits)

当初の静的予測 (VFP 前提のため JIT では実行不可) は、実測では
異なる形で現れた。クラッシュも未定義命令トラップも起きず
exit_code=0 で完走するが、FloatTest の表示値が全て化けた
(floatsum f=2、sqrt2 v=5.30859e+185 等)。**解釈モードでも同一の
誤値**だったため JIT 固有の問題ではなく、ビット列で切り分けた:

- Double.doubleToLongBits / Float.floatToIntBits の値は
  **全項目ホスト計算の期待値と完全一致** (調和級数 1000 項の
  double/float、sqrt(2)、混合演算)。すなわち **float/double の
  演算 (加減乗除・変換・Math.sqrt) は解釈・JIT の両方でビット正確**。
- 壊れているのは **Float.toString / Double.toString による文字列化
  のみ** (7.485470860550343 が "1.03486e+029"、6.375f が
  "4.94066e-324" と表示される)。
- これは段階3の退行ではなく、段階1・2では浮動小数点を表示する
  テストが無かったため未検出だった**既存欠陥**。原因の深掘り
  (クラスパスの文字列化アルゴリズム内部) は本段階の範囲外とし
  §7 に残件として記録する。
- JIT の float 演算が VFP の無い 926 で正しく動く機構 (生成コードが
  ヘルパ呼び出しに下りる経路の有無等) は未同定。少なくとも結果の
  正確さは実証された。

### 10.8 JIT ビルドの詳細 (ホスト側) — リンクまで完走

- ビルド基盤: ce/build3.sh + ce/compile-all3.sh + ce/link3.sh を新設
  (オブジェクトは obj3/、ログは log3/ に分離)。makefile の
  process=compile のソース一覧どおり、interpret.o を外し compile.cpp、
  codegen/compiler*.cpp 群、codegen/runtime.cpp、codegen/targets.cpp、
  debug-util.cpp、util/fixed-allocator.cpp、codegen/target/arm/*.cpp、
  compile-arm.S を追加。全 54 TU がエラー0件でコンパイルできた。
- 追加した定義: AVIAN_TARGET_ARCH=AVIAN_ARCH_ARM、
  AVIAN_TARGET_FORMAT=AVIAN_FORMAT_PE (codegen の environment.h が要求)、
  AVIAN_ASSUME_ARMV6 (DMB 抑止)、CFLAGS にも TARGET_BYTES_PER_WORD=4
  (compile-arm.S の target-fields.h 用)。
- glue の追加: __clear_cache を CacheRangeFlush で実装 (ce-glue.c)。
  宣言は ce-compat.h に追加 (arm.h は Android/Linux でしか宣言しない)。
  あわせて AEABI メモリ関数群 (__aeabi_memcpy4 等、clang のコード生成が
  JIT 系 TU で参照) を glue に実装した。
- **成果物: out/avian-jit.exe = 1,835,520 バイト、輸入 coredll 96 +
  ws2 24** (pelink、エントリ RVA 0x60630)。段階2の解釈版 (1,560,064
  バイト) との差は主にコード生成器の分。
- 検証用に tests/Bench.java (演算カーネル5種、チェックサム付き) と
  tests/FloatTest.java (float/double 探査) を新設し、プローブに
  セット20 (JIT スイート一式)、21 (Bench+GcStress)、22 (ThreadTest
  フル)、23 (FloatTest 単独・犠牲ブート) を追加した
  (guest/build-probes3.sh、SD は sd/sd3jit-set*.img と
  sd3interp-set*.img)。

## 11. 段階4ライン (第5回、2026-11-28): AWT

§6 の段階4: Harmony 由来の Java 側 AWT + 自前 CE ピアでウィンドウ・
描画・入力を通す。着手順は (1) 前提修正として段階3で発見した
Float/Double.toString 欠陥の原因特定と修正、(2) Harmony の取得・
棚卸し、(3) CE ネイティブピア実装、(4) ゲストでの AWT デモ実証。

### 11.1 Float/Double.toString 欠陥の切り分け (静的)

- Avian クラスパスの `Double.toString` はネイティブ
  `fillBufferWithDouble` (classpath/java-lang.cpp) に委譲され、その
  実装は `snprintf(buf, 20, "%g", val)` の1行。Float.toString は
  Double.toString へ委譲。
- **ホストビルド (linux-x86_64-interpret) では値は正しい** (実測:
  7.485470860550343 → "7.48547"、sqrt(2) → "1.41421"、6.375f →
  "6.375")。%g の有効数字6桁という上流の割り切りはあるが、値の
  化けは CE 固有。
- CE では snprintf は ce-glue.c のラッパ経由で coredll の
  `_vsnprintf` に委譲される。ビルドは clang
  `-target arm-none-eabi -mfloat-abi=soft` (AAPCS) で、coredll は
  MSVC 製 (Windows ARM 規約)。
- **仮説**: 可変長引数の 8 バイト引数が「レジスタ r3 に半分載る」
  位置に来たときのレイアウト不一致。AAPCS は偶数レジスタペアが
  無ければ 8 バイト引数を丸ごとスタックに置くが、MSVC の
  Windows ARM 規約は下位ワードを r3 に、上位ワードをスタックに
  分割する。snprintf(buf=r0, count=r1, fmt=r2, double) はまさに
  この位置で、coredll 側は下位ワードを r3 (呼び出し側が置いて
  いないゴミ) から、上位ワードをスタック先頭 (= AAPCS 配置の
  下位ワード) から読む。観測値と整合する: 6.375 (bits
  0x4019800000000000、下位ワード 0) は r3 の残留値 1 を読んで
  bits=0x1 = Double.MIN_VALUE の文字列表現 "4.94066e-324" に
  なったと説明できる。
- 切り分け用に専用プローブ guest/fmt_probe.c を新設した: glue 経路
  の複製、_snprintf 直接呼び (定数/変数)、手置きメモリ va_list
  {lo,hi} での _vsnprintf、%lld、対照 (%d %s)、r0-r3 をワード
  引数で埋めて double を完全スタック配置にした呼び出し、MSVC 式
  分割 (r3=下位/[sp]=上位) を行うアセンブリシム経由の呼び出し、
  の8系統を1回のゲスト実行で記録する (結果ファイル
  fmt_result.txt)。

### 11.2 実測: プローブ結果と原因確定 (セット avian4fmt)

fmt_probe のゲスト実測 (fmt_result.txt) で仮説は全面的に裏付け
られた:

- glue 経路・直接呼び (定数/変数とも) で段階3の化けを完全再現
  (6.375 → "4.94066e-324"、7.485470860550343 → "1.03486e+029")。
- 手置きメモリ va_list {lo,hi} での _vsnprintf は "6.375" と正常
  → **coredll の整形コア自体は健全**で、壊れているのは引数の
  受け渡しレイアウトのみ。
- %lld も同型に化ける (0x5566778800000001 が
  6153737366847619073 = (実下位<<32)|r3ゴミ と化けた)。
- ワードサイズ引数 (%d %s) は正常。r0-r3 をワード引数で埋め
  double を完全スタック配置にすると正常 ("6.375")。
- MSVC 式分割 (r3=下位ワード、[sp]=上位ワード) をアセンブリ
  シムで明示的に行うと正常 ("6.375"、"7.48547")。

**原因確定**: AAPCS (clang) と Windows ARM (MSVC) の可変長
引数レイアウト不一致。8バイト引数が「r3 に半分載る」位置では、
AAPCS は丸ごとスタックに置くが MSVC 規約は r3 とスタックに
分割する。coredll の可変長関数は下位ワードを r3 のゴミから、
上位ワードをスタック先頭 (= AAPCS 配置の下位ワード) から読む。
監査の結果、この位置で 8 バイト引数を coredll 可変長関数へ渡す
現行の呼び出しは当該 snprintf と、ce-glue.c の自前 _vsnwprintf
内の %lld/%llu/%llx 用 snprintf 3件のみだった (残りの全呼び出し
はワードサイズ引数のみで安全)。

### 11.3 修正: 正確な最短往復変換の自前実装

修正は規約側でなく変換側で行った (coredll 整形に二度と
double/64bit を渡さない):

- 新規 `avian-work/classpath/fp-to-string.h`: Burger–Dybvig /
  Steele & White の厳密整数演算による最短往復変換 (固定 bignum
  最大128ワード、浮動小数点も printf 系も使わない)。値と丸め
  区間 [v-m-, v+m+] を有理数 R/S で厳密に保持し、剰余が区間に
  入るまで桁を生成する。区間端点は仮数の偶奇で開閉を切り替え
  (中点タイは偶数仮数へ)。同長候補では最近接、タイでは末尾
  偶数桁を選択。
- Java 固有の桁数えへの適合: 整形形 "d.dd..." の小数部必須
  1桁も桁予算に数えるため、最短が1桁の場合は2桁候補と比較し
  近い方を取る (Double.MIN_VALUE → "4.9E-324"、Float.MIN_VALUE
  → "1.4E-45"。JDK 19 以降の Schubfach 実装が特例として
  ハードコードする 4.9E-324 / 9.9E-324 とも一致する)。
- 整形規則は Java 仕様どおり: 10^-3 ≤ |v| < 10^7 は通常表記
  (小数部最低1桁)、それ以外は科学表記 (d.dddE、'+' なし)。
- `java-lang.cpp`: fillBufferWithDouble を新変換へ置換し、新規
  ネイティブ `Java_java_lang_Float_fillBufferWithFloat` を追加。
  Float.toString は従来 Double.toString への委譲だった (float
  精度での最短にならない) ため、自前ネイティブ経由に変更。
  Double のバッファは 20 → 32 バイト (最長
  "-1.7976931348623157E308" = 23文字 + 余裕)。
- シンボル表 ce-symbols.cpp / ce-symbols4.cpp の両方に
  Java_java_lang_Float_fillBufferWithFloat を追加。
- ce-glue.c の _vsnwprintf 内 %lld 系3件は自前 u64 整形
  (fmt_i64 / fmt_u64) へ置換。
- 付随発見として Double.MIN_VALUE / Float.MIN_VALUE 定数が
  最小正規数 (MIN_NORMAL 相当) になっていた上流の誤りを仕様値
  (4.94065645841246544177e-324 / 1.40129846432481707092e-45f)
  へ修正。クラスパス内に当該定数の利用箇所は他に無い。

ホスト検証 (tests/hostcheck、GenFP.java + fptest.cpp): 境界値・
2の冪とその近傍・10の冪とその近傍・ランダムビット列を含む
514,199 件を JDK 8 の toString と比較し、有理数演算で全件を
仕様基準に照らして検証した: 自分の出力は **全件往復する**、
JDK 8 と異なる 22,726 件は全て「整形桁数が JDK 8 以下、かつ
同桁では JDK 8 より真値に遠くない」(= JDK 8 の FloatingDecimal
が最短でない既知の癖の範囲で、現行 JDK の振る舞いと整合)。
化けの具体例 7.485470860550343 / 6.375f / sqrt(2) も正しい
文字列になることを確認済み。

### 11.4 実測: ゲスト検証 (セット40、解釈版)

新規テスト StrTest (tests/StrTest.java、38 項目) を追加し、
FloatTest / FloatBits とともにゲストで実行した (プローブは
PROBE_SET=40、guest/build-probes4.sh)。

- **StrTest ALL OK**: 段階3で化けた値 (7.485470860550343、
  sqrt(2)) が完全精度で正しく出る。表記境界 (1e6/1e7、
  1e-3/1e-4)、最大値 "1.7976931348623157E308"、非正規数の
  特例 (4.9E-324 / 9.9E-324 / 4.9E-323、float の 1.4E-45 /
  2.8E-45 / 9.8E-45)、1e23 近傍の "1.0E23"、NaN / Infinity /
  ±0.0、float 精度での変換 (f-harm "7.485471")、修正後の
  MIN_VALUE 定数 (4.9E-324 / 1.4E-45) まで全て一致し、
  有限値の parse 戻し (ビット往復) も一致した。
- FloatTest / FloatBits も再検合格 (doublesum
  7.485470860550343、draw 7.485470860550343、graw 6.375)。
- 検証過程で見つけた併発事項2件:
  1. **上流 Double.toString のバッファ長リテラル**: 呼び出しが
     `fillBufferWithDouble(v, buffer, 20)` とリテラル 20 を
     渡していたため、32 バイト確保しても 20 文字で切れた
     (MAX_VALUE の "…E308" が "…E3" になった)。buffer.length
     を渡すよう修正済み。
  2. **parse 側の別件欠陥 (未修正)**: coredll の strtod は
     非正規数の結果を 0 に潰すため、parseDouble("4.9E-324")
     は +0.0 を返す (文字列は消費される)。Avian の
     doubleFromString / floatFromString は strtod の薄い
     ラッパで、"NaN" / "Infinity" リテラルも読めない
     (NumberFormatException)。toString 方向とは独立の欠陥で、
     原因は特定済み。修正するなら fp-to-string.h と対になる
     厳密な decimal→binary 変換の自前実装が要る (残件として
     §7 に記録)。
- 解釈版 avian.exe は再リンク済み (1,567,744 バイト)。
  JIT / AOT 版への反映は §11.5 以降で行う (AOT は bootimage
  再生成を伴う)。

### 11.5 実測: JIT 版の検証と、ビルドガードの事故

JIT 版 (avian-jit.exe、1,849,344 バイト) でもセット40を
ゲスト実行し、**StrTest ALL OK・FloatTest 正常・Data Abort
0件** で解釈版と同一の結果を得た。ただし初回の再リンクでは
JIT 版だけが起動時に GC 確保コード (machine.o の
makeZeroed / makeShort) で Data Abort (BVA=0xd630fbe4) を
起こして停止する事故があった。A/B で切り分けた結果:

- 段階3の JIT バイナリ (sd3jit-set23.img 内) は同条件で正常
  完走 (旧い化け値のまま)。旧 jar に戻した自前ビルドも停止
  → jar は無実で、差分は glue-c / glue-symbols / java-lang の
  いずれか。
- **真因は自分の #if ガード**: 解釈版リンクを通すために
  ce-glue.c の ce_init_register_files() 呼び出しを
  `#if defined(AVIAN_TARGET_ARCH)` で囲ったが、このマクロは
  build3.sh の **CXXFLAGS にしか無く CFLAGS には無い**
  (ce-glue.c は C としてコンパイルされる)。結果、JIT 版で
  レジスタファイル初期化が黙って消え、コード生成器が未初期化
  の RegisterFile 表で動作してメモリを壊した。段階3では呼び
  出しが無条件だったため顕在化しなかった。
- 修正: ガードを build3.sh/build4.sh の CFLAGS が定義し
  build.sh の CFLAGS が定義しない `TARGET_BYTES_PER_WORD` に
  変更 (根拠を ce-glue.c のコメントに明記)。obj3/glue-c.o が
  ce_init_register_files を参照することを nm で確認してから
  再リンクし、上記の合格結果を得た。解釈版は従来どおり呼び
  出し無しで再リンク済み。

AOT 版 (avian-aot.exe) は bootimage (ヒープ+コードイメージ)
に旧クラスが焼き込まれているため、今回の修正は**未反映**の
まま段階3のバイナリを残した (中途半端な再リンクはしない)。
反映には build/linux-arm-bootimage の生成器で
bootimage-bin.o / codeimage-bin.o を再生成し、obj4 の
java-lang / glue-c / glue-symbols (ce-symbols4.cpp) /
glue-classpath-jar を再コンパイルして link4.sh で再リンク
する必要がある (残件として §7 に記録)。

## 12. 段階4: AWT (Harmony + CE ピア)

### 12.1 Harmony の取得と素性

Apache Harmony 5.0 M15 (r991518、2010-09) のソース一式を
Apache アーカイブから取得した
(`archive.apache.org/dist/harmony/milestones/5.0/M15/
apache-harmony-5.0-src-r991518-snapshot.tar.gz`、17,795,818
バイト、MD5 は公開値 fc346e1189918a95c6864d3689644a50 と一致)。
ライセンスは Apache-2.0 で、§2 の方針どおり完成形の土台に
使える。展開先は `work-avian/harmony/src/classlib/modules/`
(awt のほか依存切り分け用に beans / accessibility / text /
luni / luni-kernel / misc を展開)。

awt モジュールは Java ファイル 844 件 (共通部 538 件 +
unix / windows プラットフォーム部)。公開 API は java.awt
一式 (349 ファイル、peer インタフェース含む) で、内部実装は
org.apache.harmony.awt.* にある。

### 12.2 Harmony AWT の構造 (実読)

- `java.awt.Toolkit` (Harmony 実装) がプラットフォーム別の
  `org.apache.harmony.awt.wtk.WTK` 抽象クラスを生成し、
  WindowFactory / NativeEventQueue / GraphicsFactory /
  CursorFactory 等をそこから得る。プラットフォーム実装は
  wtk.linux / wtk.windows パッケージで、どちらも
  nativebridge (X11 / Win32 の構造体ラッパ JNI) の上に
  構築されている。**nativebridge は Harmony 固有の巨大な
  JNI 層で CE への移植対象にはしない**。代わりに WTK の
  インタフェースに対する CE 実装を新規に書く (12.4)。
- 描画は `org.apache.harmony.awt.gl` に共通実装がある:
  `CommonGraphics2D` (Graphics2D の状態機械を Java で実装)、
  `Surface` インタフェース、`CommonGraphics2DFactory`、
  純 Java のラスタライザ/ブリッタ群 (gl.render の JavaBlitter /
  JavaShapeRasterizer / JavaLineRasterizer / JavaTextRenderer)。
  つまりプラットフォーム側が Surface とテキスト描画を用意
  すれば Graphics2D の大半は無償で付いてくる。
- フォントは gl.font の共通部 + プラットフォーム別の
  NativeFont (nativebridge 経由) という構造。CE では当面、
  自前ビットマップフォントによる TextRenderer で代替する
  (12.4)。

### 12.3 Avian クラスパスとの依存閉包 (実測)

awt 共通部 538 ファイルを Avian の classpath-ce.jar を
ブートクラスパスにしてコンパイルし、不足を全数測った
(ce/tests/harmony-probe/)。モジュール丸ごとの追加は依存が
爆発する (text→ICU、beans→swing/print) ため、AWT が実際に
参照するクラスだけを採る方針で確定した内訳:

- **追加する** (兄弟モジュールから):
  - javax.accessibility 一式 (accessibility モジュール、
    自己完結)。java.awt 側 23 ファイルが参照。
  - java.beans の一部: PropertyChangeEvent / Listener /
    Support、VetoableChange 系、PropertyVetoException
    (Component / Container / Window / Toolkit /
    KeyboardFocusManager が参照する分のみ)。
  - java.text の一部: AttributedCharacterIterator /
    Annotation / AttributedString (Font と font パッケージが
    参照。Avian の java.text は最小実装で ACI が無い)。
  - org.apache.harmony.luni.util の一部 (nls の Msg 等) と
    org.apache.harmony.misc の SystemUtils / HashCode 等の
    小物ユーティリティ (geom 等 21 ファイルが参照するが
    実体は軽い)。
  - org.apache.harmony.awt.internal.nls.Messages が
    org.apache.harmony.kernel.vm.VM を使う点は適合ポイント
    (VM クラスのスタブ/置換で吸収する)。
- **v1 では除外する** (理由つき。完成形では後段で扱う):
  - java.awt.print 一式と javax.print 依存 (印刷は対象外。
    参照は PrinterJob の 2 ファイルのみで切り離せる)。
  - 入力メソッド (java.awt.im / org.apache.harmony.awt.im、
    java.util.prefs と javax.swing.text に依存)。
  - テキストコンポーネント (TextComponent / TextArea /
    TextField。BreakIterator と swing テキストモデルに依存)。
  - datatransfer / dnd (DataFlavor が java.nio.charset を
    要求するが Avian クラスパスに charset が無い (jar 内
    0 件を実測)。クリップボード/DnD は後段)。
  - font の TextLayout / TextMeasurer / LineBreakMeasurer
    (ICU 依存の BreakIterator を要求。当面の drawString は
    CE TextRenderer が担う)。
  - gl.opengl、awt.www (画像コンテンツハンドラ)、
    nativebridge 依存部 (gl.font の NativeFont 実装等)。

### 12.4 CE ピアの設計 (実装は 12.5 以降)

- Java 側に新パッケージ `org.apache.harmony.awt.wtk.ce` を
  置き、WTK / WindowFactory / NativeWindow /
  NativeEventQueue / GraphicsFactory (CommonGraphics2DFactory
  継承) / Surface を CE 実装する。Toolkit の生成クラス名は
  システムプロパティで差し替える (Toolkit 実読: 生成クラス名
  を読む実装あり)。
- ネイティブは新規 Java クラス (同パッケージの CENative) の
  少数の native メソッドに集約し、ceBuiltins 表へ登録する:
  ウィンドウ生成/破棄/表示、タイトル設定、RGB565 ブリット、
  イベントポーリング (符号化整数配列への書き込み)、
  画面サイズ取得。
- **確保再利用 (DOOM 第2回の教訓)**: ピクセルバッファは
  ウィンドウ生成時に 1 本だけ確保する short[] (800x480 でも
  750KB) を毎フレーム再利用し、イベントは固定長リング +
  Java 側でイベントオブジェクトを使い回す。フレーム毎の
  ネイティブ確保は行わない。
- 描画経路: Harmony の Surface 実装 (int[] ラスタ、
  JavaBlitter/JavaShapeRasterizer) で描き、表示時に
  RGB565 へ変換しながら CE ウィンドウへブリットする
  ネイティブ呼び出し 1 回で画面へ出す。テキストは自前
  5x7 ビットマップフォントの TextRenderer。

### 12.5 剪定集合のコンパイル確定 (ホスト)

12.3 の方針で組み立てた 548 ソース (Harmony 本体 + 兄弟
モジュールからの抽出 + パッチ済み複写 24 件 + 自前スタンド
イン 9 件) が、Avian の classpath-ce.jar をブートクラスパス
として **エラー 0 でコンパイルできた** (804 クラス、
awt-ce.jar 1,218,572 バイト。ce/awt/build-awt.sh で再現可能)。
パッチは全て ce/awt/apply-patches*.py に機械適用の形で記録し、
複写側に CE PORT PATCH コメントを付けた。パッチの理由は
ほぼ次の 2 系統である:

- **Avian クラスパスの欠落への適合**: Hashtable/HashSet/
  HashMap/LinkedHashSet の clone() 非公開、ListIterator の
  add/nextIndex/previousIndex 欠落、Vector.setSize、
  Collections.list、Math.rint/toDegrees/toRadians、
  Integer.getInteger、Character.isValidCodePoint と
  Character.Subset、SecurityManager の check* 系、
  AccessController の doPrivileged 例外版、ResourceBundle.
  getLocale、Locale.US/CANADA、File.deleteOnExit、
  ObjectInputStream.GetField (ICC が使用)、BigInteger が
  実質スタブ (ZERO/ONE/TEN/valueOf のみ)、Externalizable が
  throws を宣言しない、FileInputStream が IOException を
  投げる、MalformedURLException が IOException の下位でない、
  URL が Serializable でない、Reader に lock フィールドが
  ない、等。いずれも AWT 側の小さな置換で吸収した (詳細は
  パッチスクリプト)。**これらは Avian 本体側の残件リスト
  として §7 にも転記する。**
- **v1 スコープの切断**: テキストコンポーネント (Toolkit/
  Component/ComponentInternals から TextKit・テキストピア
  参照を除去)、入力メソッド (InputContext は基底クラスの
  no-op を返し、WTK.getNativeIM と ContextStorage の委譲を
  除去)、ICC カラーマネジメント (ColorSpace の定義済み空間
  は自前の恒等変換 SimpleColorSpace で代替)。

残る実装は CE プラットフォーム層 (WTK 実装 + ネイティブ)
とデモ実証で、12.6 以降に記録する。

### 12.6 CE ピアの実装 (Java 層 + ネイティブ) とゲスト実証

**Java 層** (`ce/awt/java/org/apache/harmony/awt/wtk/ce/`):
WTK 実装一式を新規作成した。CEWTK / CEWindowFactory /
CEWindow / CEEventQueue / CEEvent / CEGraphicsFactory /
CEGraphics2D / CEWindowSurface / CEImageSurface /
CEVolatileImage / CEGraphicsEnvironment / CEGraphicsDevice /
CEGraphicsConfiguration / CEFontManager / CEFontPeer /
CEGlyph / CEBitmapFont / CESystemProperties / CECursorFactory /
CENativeCursor / CEMouseInfo / CERobot / CENative (JNI 境界)。
Toolkit の選択は §12.5 のパッチで `awt.wtk` システムプロパティ
優先とし、起動時に
`-Dawt.wtk=org.apache.harmony.awt.wtk.ce.CEWTK` を渡す。
クリップボードは WinDTK スタンドイン (メモリ内
NativeClipboard、DnD ピアは例外) で吸収した。

**描画経路**: ウィンドウ毎に int[] ARGB ラスタと short[]
RGB565 ステージングを各1本だけ確保し、リサイズ時のみ再確保
する (DOOM 第2回の Mysaifu 教訓=フレーム毎確保の禁止)。
Harmony の Java ラスタライザでラスタへ描き、
CEGraphics2D.dispose() で RGB565 変換+ネイティブ blit 1回で
提示する。テキストは自前 5x7 ビットマップフォント
(CEBitmapFont、ASCII 32..126、サイズで整数スケール) を
drawString override で描き、フォントメトリクスも同じ寸法で
答えるためレイアウトと描画が一致する。

**ネイティブ** (`ce/glue/ce-awt.cpp`): CENative の18メソッド
+ Harmony 自身のネイティブ書記用スタブ5件
(Surface.initIDs、ImageSurface の createSurfStruct/dispose/
setImageSize/updateCache は全て no-op) を ceBuiltins 表へ
登録した。ウィンドウクラス登録、WndProc (マウス/キー/
PAINT/SIZE/MOVE/CLOSE/フォーカスを符号化イベントとして
固定長リング 256×12 int へ push、確保は初期化時のみ)、
生成スレッドでのポンプ (PeekMessage +
MsgWaitForMultipleObjectsEx — 本 coredll は Ex 形のみ輸出)、
blit はウィンドウ毎にメモリ DC + 16bpp RGB565 DIBSection を
1組だけ保持し拡大時のみ再生成する。ピクセル転送は
GetShortArrayRegion → 再利用スクラッチ → DIB 行コピー →
BitBlt。

**実証中に同定・修正した実バグ (いずれも再現条件つき)**:
1. **DIB マスク書込みのスタック溢れ**: BITMAPINFO の
   bmiColors[1] に BITFIELDS マスク3ワードを書いて構造体末尾
   から 8 バイト溢れ、ensureDib のスタックを破壊していた
   (Data Abort + SP 破損で観測)。マスク分の領域を持つ構造体
   に変更して解消。
2. **insets の順序入れ替え**: CEWindow.refreshInsets が
   ネイティブの {top,left,bottom,right} を
   Insets(top,left,bottom,right) へ詰める際に top/left と
   bottom/right を入れ替えていた。全レイアウトと座標報告が
   キャプション高さ分ずれる症状で同定し是正。
3. **子ウィンドウ座標の規約**: Harmony は Label/Canvas/
   Button 等にも子ネイティブウィンドウを作り、その bounds は
   「親ウィンドウ原点基準 (insets 込み)」。当初 BOUNDS
   イベントを画面座標で返し setBounds をクライアント相対で
   渡したため、全子部品が (親位置+insets) だけずれてボタンが
   ウィンドウ外へ落ちた。Harmony 本家の WinWindowFactory.
   getWindowBounds / WinWindow.setNormalBounds と同じ変換
   (BOUNDS: 画面位置−親ウィンドウ原点、setBounds: 親 insets
   を引いて SetWindowPos) をネイティブ側に実装して解消。
   マウスの localPos もクライアント座標→ウィンドウ座標
   (insets 加算) に是正 (CEEvent)。
4. **汎用ブリッタの病的コスト**: 固形色フィルが
   fillMultiRectAreaPaint → JavaBlitter.alphaCompose の
   ピクセル単位合成 (ピクセル毎の割当を伴う) を通り、
   474x253 の背景フィル1回で EDT が数分単位で固着した
   (イベント配送全体が停止して見えた主因)。CEGraphics2D.
   fillMultiRectAreaColor に不透明 SRC_OVER + int パック
   ラスタ向けの直接フィル (行単位書込み) を実装し解消。
   描画系の他の経路 (図形・線・文字列) は実用速度で動く。
5. **loadLibrary の吸収**: Surface 等のクラス初期化子が
   ネイティブライブラリ "gl" を要求して EDT が死んだ。
   Utils.loadLibrary を no-op 化 (本ポートに AWT 用 DLL は
   無く、必要なネイティブは全て VM 組み込み) し、
   ImageSurface の書記ネイティブは上記スタブで受ける。
6. **FontManager 初期化順序**: CEFontManager の static
   初期化で FAMILIES より先に inst を生成すると、基底クラス
   コンストラクタの仮想呼び出し getAllFamilies() が null を
   引いて NPE になった。宣言順を是正。
7. **GetPrimitiveArrayCritical の回避**: blit のピクセル
   取得を GetShortArrayRegion + 再利用スクラッチへ変更
   (クリティカル節の VM 側簿記に依存しない形にした)。

**ゲスト実証 (2026-11-28、解釈版 avian.exe 1,575,424
バイト、PROBE_SET 50)**: デモ `AwtDemo` (Frame 480x320 +
BorderLayout: Label NORTH / 自前 Canvas CENTER / Button
SOUTH) を `-cp awtdemo.jar` (awt-ce.jar + デモ class) で
実行。java.* パッケージのアプリクラスパス読込みは Avian
では問題なく通った。結果:
- ウィンドウ生成・レイアウト確定 (frame 480x320@10,10、
  insets 24,3,3,3、label (3,24,474,21)、canvas
  (3,45,474,253)、button (3,298,474,19) を実測)。
- 描画: Canvas.paint の全要素 (矩形枠/塗り、楕円枠/塗り、
  対角線、塗り多角形、文字列3行 — うち "sqrt(2)=
  1.4142135623730951" と "pi=3.141592653589793" は §11 の
  toString 修正が GUI でも正しいことの実証を兼ねる) が
  ゲスト画面に表示された。
- 対話: QMP タップ×3 が全て Button へ pressed/released/
  clicked として配送され、ActionListener が Count を
  1→2→3 と進め、ラベル表示も "Count: 3" に更新された
  (証拠: `ce/run/awt-demo-count3.png`、結果ファイル
  awt-result.txt の count 行)。
- Data Abort 0件 (DIB 修正後)。デバッグ計装 (Dispatcher 等
  への一時ログ) は全て除去したクリーンビルドで同じ結果を
  再確認済み (awt-ce.jar 1,250,799 バイト)。

**運用上の注意 (実証環境)**: 更新適用後の Brain シェルは
初回ウィザード (初期化確認・日付設定) と更新エラー通知を
前面に出す。デモは表示を 25 秒遅延させ、その間にドライバが
ダイアログを片付ける手順で安定して実証できた。実機では
通常のアプリ起動経路のためこの配慮は不要。

**未達 (段階4 内)**: Mocha Doom の Avian 実行は未実施
(伸展目標、本節のデモ完走を優先した)。JIT 版での AWT
実行、AOT 版への段階4反映 (クラスパス jar 差し替え +
bootimage 再生成) も未実施で §7 に残す。

## 13. 段階5ライン (第6回、2026-11-28): クラスライブラリ拡充・段階4の AOT/JIT 反映・安定化

任務は優先順に (1) 段階4 (toString 修正 + AWT) の AOT/JIT への反映と
再実証、(2) §7 欠落カタログからの不足補完、(3) 安定化 (反復起動・
長時間放置・回帰)、(4) 伸展目標として Mocha Doom の Avian 実行。

着手時の実物確認:
- pristine eMMC sha256 = baseline 一致 (開始時)。
- ストレージ整理: ce/run と ce/sd の旧 SD イメージ (再生成可能) を
  削除し run 6.0G→185M、sd 3.3G→128M (最新の段階4系3点のみ保持)。
  他ラインの作業物には触れていない。
- **bootimage 再生成の前提を実測で確定**: 段階4の classpath-ce.jar
  (jarwork/) を展開し段階3 bootimage のクラスパス dir
  (avian-work/build/linux-arm-bootimage/classpath、587 クラス) と
  全件照合したところ、差分は **java/lang/Double.class と
  java/lang/Float.class の2件のみ** (§11 修正そのもの。他の段階4
  変更は全てネイティブ側)。よって生成器の -cp を段階4 jar 展開先へ
  差し替えるだけで段階4反映済み bootimage が得られる。
- 事故開示: ストレージ整理で土台 SD イメージ run/sd-avian1.img
  (全 build-probes のコピー元) まで削除した。保持していた
  sd5awt1-set50.img (この土台から build-probes5.sh が生成した物)
  から、セット50 固有ファイル (BTUPD SDU・avian.exe・awtdemo.jar)
  を除いて土台を再構成した (残存は mini.exe / classpath.jar /
  Hello.class / 旧結果2件で、元の土台の残存物と同等)。
- bootimage 再生成 (ホスト): 既存の bootimage-generator を
  -cp=段階4 jar 展開先で実行し成功。**class count 647 (段階3と
  一致)、heap 1,540,404 (段階3比 +140)、code 650,844 (+244)** で
  差分は Double/Float 修正分のみと整合。新 bootimage-bin.o
  (1,599,612) / codeimage-bin.o (923,009) を設置 (旧物は
  *.stage3bak に退避)。
- obj4 の java-lang / glue-c / glue-symbols / glue-classpath-jar /
  glue-awt と obj3 の glue-symbols / glue-awt を再コンパイル
  (全て rc=0・エラー0)。再リンク: **avian-aot.exe 4,107,264
  バイト** (旧 4,091,392 は avian-aot-s3.exe に退避)、
  **avian-jit.exe 1,857,024 バイト** (旧は avian-jit-s4.exe に退避)。
### 13.1 任務2: クラスライブラリ不足補完 (実装分)

着手前の実物確認で取捨した結果、以下の3件を実装した。

1. **parse 側の厳密変換 (strtod 欠陥の根治)**: 新規
   `avian-work/classpath/fp-from-string.h` — Java 文法
   (trim・符号・"NaN"/"Infinity"・10進/16進リテラル・
   [fFdD] 接尾辞、16進の p 指数は必須) を受理し、bignum の
   割り算で round-to-nearest-even の正確な変換を行う
   (非正規数も正確。float は double 経由でなく直接変換し
   二重丸めなし)。有効数字は 1100 桁まで厳密、超過分は
   sticky で同点タイを上に倒す (Go strconv の 800 桁方式と
   同種の割り切りをヘッダに明記)。java-lang.cpp の
   doubleFromString / floatFromString を strtod/strtof から
   差し替え。**ホスト検証 (tests/hostcheck/fpfromtest.cpp):
   ランダム10進文字列 30万件 × double/float を glibc
   strtod/strtof (正しく丸める参照) と照合、ランダムビット
   列の往復 (fp-to-string と対) 約100万件、境界値・有名な
   中点ケース (2.2250738585072011e-308 は中点より小さいため
   最大非正規数が正解 — 当初ハーネスの期待値が誤っていた
   ことも切り分け済み)・文法拒否 26 件を含め 1,597,628 件
   全件合格**。
2. **Runtime.availableProcessors**: Runtime.java に
   `public native int` を追加し、java-lang.cpp に JNI
   ネイティブ (単一コアのため 1 を返す) を実装、両シンボル
   表 (ce-symbols.cpp / ce-symbols4.cpp) に登録。jar は
   cpbuild から再構築 (classpath-ce.jar 966,551 バイト、
   Runtime.class のみ差分)、bootimage も再生成
   (heap 1,540,488、class count 647 不変)。
3. **File.lastModified のミリ秒化**: 欠陥は Windows/CE 側の
   1行 (`/ 10000000L` = 秒) と特定 (POSIX 側は元々ミリ秒で
   正しい)。`/ 10000L` に修正。

検証は StrTest に parse 専用チェック 16 件と拒否 4 件を
追加し、FileTest に lastModified-ms チェックを追加
(17→18 項目)、TimePropsTest の processors 行で
availableProcessors を確認する形にした (ゲスト実証は
§13.2 以降)。

### 13.2 任務1: ゲスト再実証 (段階4反映の確認)

- **Run A (AOT・セット20 = 段階2スイート、TAG avian5aot20)**:
  旧 bootimage のまま据え置かれていた AOT で段階2スイートが
  全項目段階3ベースラインと一致 (Hello / ThreadDiag 6/6 /
  FileTest 17/17 / ExecTest 9/9、TimeProps は既知の RTC 粒度
  問題で pass=1 fail=2 のまま。INFO 行には availableProcessors
  未実装の NoSuchMethodError が出る — これはこの時点では
  クラスが無いためで、任務2適用後の再実証で解消を確認する)。
  exit_code=0、elapsed 12,218ms。
- **Run B (AOT・セット40 = StrTest、TAG avian5aot40)**:
  **StrTest ALL OK** — §11 の toString 修正が bootimage に
  反映されたことを AOT で実証。FloatTest / FloatBits も
  fail=0。
- **Run C (AOT・セット50 = AWT デモ、TAG avian5awt1aot)** と
  **Run D (JIT、同セット)**: いずれもウィンドウ表示・描画・
  イベント配送は動作し **Count 2 まで到達**したが、3 回目の
  クリックが完結しなかった。当初は入力配送の停滞を疑ったが、
  Run F (AOT・低速タップ) の停止後イメージの全件読解で
  **真因が確定した: セット50 のプローブタイムアウトは
  420 秒**で、共有ホスト負荷下ではウィザード解除+起動に
  時間を食い、3 回目のクリック前後にプローブがデモを
  終了させていた (Run F の結果ファイルには心拍 18・
  count 2 の後に2つ目の "main start" があり、サスペンド
  復帰でシェルが SDU を再処理してプローブが再起動した
  痕跡も残る)。**Avian 本体の欠陥ではない**。対処として
  セット50 のタイムアウトを 1,500,000ms へ延長し、AOT で
  再実証する (Run G)。なお Run E (解釈版・低速タップ) は
  時間内に収まり **Count 3 完走 (389.5 秒)** した
  (証拠: run/awt-int-s5-count3.png)。
- 任務4の予備作業で新たな欠落2件を実物確認 (いずれも
  BrainDoom のコンパイルで顕在化): **java.lang.System に
  setOut/setErr が無い** (out/err は final 固定)、
  **Thread.getAllStackTraces が無い**。§7 のカタログへ追加
  する。DOOM 側はランチャ (BrainDoomA) で迂回した。

なお着手時には obj3/obj4 の陳腐化も実測している: obj4 は java-lang / glue-c /
  glue-symbols / glue-classpath-jar が全て段階3時点 (15:03〜15:10)、
  obj3 も glue-symbols が段階4の AWT 追加 (ce-symbols.cpp 18:47) より
  前 (17:23)。glue-awt.o は obj3/obj4 とも未生成。ce-symbols.cpp /
  ce-symbols4.cpp の両表には CENative 36 件と Float ネイティブが
  既に含まれる (段階4で両表とも更新済み)。

### 13.3 任務1の残りと任務3 (安定化)

- **Run G (AOT・セット50・タイムアウト延長後)**: 再起動なしで
  デモは継続動作し Count 2 まで到達したが、3 回目の press
  配送後にプロセス全体のファイル書込みが止まった (心拍も
  停止、プローブ上はプロセス生存 = ウェッジ)。Run C/D でも
  同じ箇所 (3 回目の press、心拍 15〜18 = デモ時間 300〜
  360 秒付近) で止まっており、**AOT/JIT のコンパイル済み
  コードでのみ起きる事象**と判断する (解釈版は段階4・
  Run E とも Count 3 完走)。ただし Run C/D については
  420 秒タイムアウトによる終了と重なっており、純粋な
  ウェッジと確定できるのは Run G のみ。根本原因は未同定
  (候補: writeResult の synchronized を保持したまま
  ネイティブ側で止まったスレッド、ピアのイベント経路の
  コンパイル済みコード固有のデッドロック)。§7 に残件として
  記録する。
- **Run H (AOT・セット40)**: 任務2適用後の **StrTest
  ALL OK** (parse 専用 16 件+拒否 4 件を含む全項目)。
  FloatTest / FloatBits も fail=0。
- **Run I (AOT・セット20)**: FileTest **18/18 PASS**
  (lastModified-ms: lm=1033409986000、now との差 1 秒)、
  TimePropsTest の processors 行が **1** を返すように
  なった (従来は NoSuchMethodError)。他項目も段階3
  ベースラインと一致、全 run exit_code=0。
- 安定化の観点: AWT デモは本ラインで通算 6 回起動し
  (解釈×2・JIT×1・AOT×3)、いずれも起動・表示・描画・
  イベント配送までは再現性よく動作した。長時間放置の
  専用ランは上記ウェッジ事象のため完走扱いにせず、
  DOOM ラン (約25分) も含め「AWT アプリの長時間連続
  動作」は未達として §7 に残す。スイート類の回帰は
  Run A/B/H/I で全てベースライン一致または改善を確認。

### 13.4 任務4: Mocha Doom の Avian 実行 (未達・証拠付き)

資産: work-doom/r2/doom_r2b.jar (パッチ済み Mocha 一式+
BrainDoom)、tranmap.dat、default.cfg、doom1.wad。
Avian 用に BrainDoomA (JT フォルダを SD 上に変更、
System.setOut と Thread.getAllStackTraces の欠落を
ランチャ側で迂回) を新規作成し、awt-ce.jar と統合した
doomcp.jar (4,392,059 バイト) + プローブセット51
(-Xmx64m→32m、タイムアウト 1,500,000ms) で実施した。

- 試行1 (JIT・-Xmx64m): **Long.decode の欠落**で即死
  (NoSuchMethodError)。→ Long/Short/Byte.decode を
  クラスパスへ追加 (Integer.decode と同型) し全ビルドへ
  反映 (bootimage heap 1,542,276)。これは DOOM 以外にも
  効く欠落補完として任務2に数える。
- 試行2 (JIT・-Xmx64m・decode 後): BrainDoom 起動直後に
  シェルの **「Program Memory is Low」ダイアログ**が出現し
  ブロック。Avian は -Xmx のヒープを起動時に一括確保する
  (起動直後から total=max) ため、空き物理約 52MB の
  ゲストでは 64MB が成立しない (証拠:
  run/doom-lowmem-dialog.png)。
- 試行3/4 (JIT・-Xmx32m): BrainDoom 起動、Mocha の初期化が
  進行し **M_LoadDefaults (設定読込) → "Indexed 8-bit mode
  selected..." (ビデオモード選択) まで到達**。しかし
  フレーム生成の直前で進まず、低メモリダイアログが
  シェル前面に居座り続けた (ドライバの Convert+OK タップ
  周期投入でも解消せず、ダイアログが再出現し続ける)。
  doom_fps.txt (watchdog) は最後まで生成されず、タイトル
  画面表示・gametic 進行は **未達**。
- 切り分け: (i) 32MB ヒープでもシェルの低メモリ判定に
  掛かるのは、JVM の一括確保+Mocha の WAD/ゾーン確保が
  空き 52MB に対して大きいため。(ii) フレーム生成の
  停滞がダイアログによるものか、ピア側のブロッキングかは
  未同定 (ダイアログを消せていないため分離不能)。
  次に試すなら: ヒープを遅延確保型にできないか (Avian の
  ヒープ確保方式の変更)、実機 (QEMU より空きに余裕が
  ある構成) での再試行、の2方向。

## 7. 未達・障壁

(段階1に関する未達4項目は §8 で全て解消した。以下は段階2以降の残件。)

- (解消) Harmony の取得・棚卸しは段階4 (§12) で完了
  (5.0 M15、MD5 一致確認、Apache-2.0)。CE ピアも実装し
  ゲスト実証まで到達 (§12.6)。
- (解消) JIT (process=compile) の ARMv5TE 適合は段階3 (§10) で達成。
  bootimage/AOT も有効化済み。
- 速度の実測 (最適化の前後比較) の土台は §8.1 に1点残した (素の状態、
  QEMU 参考値)。最適化自体は段階3以降。
- (解消) §8.6 の残件 (a)〜(e) は段階2 (§9) で全て処理した:
  埋め込み jar は厳密証明済み、ヒープ適正値は -Xmx24m 推奨で決着、
  Runtime.exec は CE 方式を実装し全項目 PASS、attach visit 制約は
  GC ストレスで無害を実証、異常系 classpath は全態様クリーン失敗を確認。
- ThreadTest の大規模節 (8 スレッド×100,000 回の synchronized 加算) が
  QEMU で完走しない。解釈モードで 1,000 秒超、**JIT でも壁時計約
  50 分の観測窓で未完** (§10.6。QEMU は CPU を消費しており
  デッドロックではない)。支配的コストは競合モニタの park/unpark と
  みられる。基本要素は ThreadDiag で全て実証済み。実機での完走可否は
  未検証。
- (解消) **Float.toString / Double.toString の文字列化欠陥**は
  段階4 (§11) で根治した。原因はクラスパス内部ではなく、
  AAPCS→MSVC 可変長引数境界で 8 バイト引数が分割される
  ことにあった。残件だった **parse 側の別件欠陥** (coredll
  strtod が非正規数を 0 に潰し "NaN"/"Infinity" も読めない)
  も段階5 (§13.1) で根治した: 厳密変換 fp-from-string.h を
  自前実装し、ホスト 1,597,628 件全件合格+ゲスト StrTest
  ALL OK (Run H)。
- (解消) **段階4の AOT/JIT 反映**は段階5 (§13.2) で実施:
  bootimage 再生成 (差分は Double/Float の2クラスのみ)、
  AOT で段階2スイート+StrTest+AWT デモ表示/対話を実証、
  JIT でも AWT デモの表示/対話を実証。ただし下記の
  ウェッジ事象が残る。
- **AWT デモが AOT/JIT で3回目のボタン press 後にウェッジ
  する** (§13.3、Run G で確定): プロセスは生存したまま
  全スレッドの書込みが停止する。解釈版では発生しない。
  根本原因は未同定。AWT アプリの長時間連続動作の検証も
  このため未達。
- (解消) **Runtime.availableProcessors** を段階5で追加
  (ネイティブは 1 を返す。Run I で確認)。**File.
  lastModified の秒返却** (CE 側のみの欠陥) もミリ秒化
  した (Run I で 18/18 PASS)。**Long/Short/Byte.decode**
  も追加した (DOOM 試行で顕在化、§13.4)。
- **Mocha Doom の Avian 実行は未達** (§13.4): Long.decode
  追加と -Xmx32m 化を経て Mocha 初期化がビデオモード
  選択まで進行したが、シェルの低メモリダイアログと
  フレーム生成直前の停滞でタイトル画面に到達せず。
- **AWT v1 のスコープ制限** (§12.3/§12.5): テキスト
  コンポーネント (TextComponent/TextArea/TextField)、入力
  メソッド、ICC カラーマネジメント、印刷 (java.awt.print)、
  画像デコーダのネイティブ (GIF/JPEG/PNG のデコード経路)、
  Robot の入力注入、フォントは自前ビットマップ1書体のみ
  (アンチエイリアスなし)。いずれも土台の欠陥ではなく
  v1 の切断として記録済み。
- **Avian クラスパスの欠落カタログ** (§12.5 で実測):
  Hashtable/HashSet/HashMap/LinkedHashSet の public
  clone()、ListIterator の add/set/nextIndex/previousIndex、
  Vector.setSize、Collections.list(Enumeration)、
  Math.rint/toDegrees/toRadians、Integer.getInteger、
  Character.isValidCodePoint と Character.Subset、
  SecurityManager の check* 系、AccessController.
  doPrivileged の PrivilegedExceptionAction 版、
  ResourceBundle.getLocale、Locale.US/CANADA 定数、
  File.deleteOnExit、ObjectInputStream.GetField/PutField、
  java.math.BigInteger が実質スタブ (ZERO/ONE/TEN/
  valueOf(long) のみ)、Externalizable が throws
  IOException を宣言しない、FileInputStream コンストラクタ
  が IOException を投げる (FileNotFoundException でない)、
  MalformedURLException が IOException の下位でない、
  java.nio.charset パッケージ自体の欠落、java.text.
  CharacterIterator 欠落、BasicPermission の
  (String,String) コンストラクタ欠落。Harmony AWT は
  パッチ複写と自前スタンドインで吸収済みだが、Avian 本体側
  の改善候補として残す。
- -Xmx16m の HeapTest が OOM 付近 (15,360KB 蓄積、free=480,320) で
  未完になった事象の機構は未同定 (8m/24m/28m は同経路で完走)。
- currentTimeMillis はゲスト RTC の粒度 (1 秒) と不安定さ (83 秒の
  巻き戻りを観測) をそのまま受ける。nanoTime は Avian の実装上
  currentTimeMillis 由来のため同じ粒度。実機 RTC での再測は未実施。
  Thread.sleep も currentTimeMillis 基準の実装のため粒度の影響を受ける。
- (解消) File.lastModified の秒単位返却と Runtime.
  availableProcessors の欠落は段階5で修正・追加した (§13.1)。
- **java.lang.System に setOut/setErr が無い** (out/err は
  final 固定。段階5の DOOM 試行で実物確認)。標準ストリーム
  の差し替えを前提とするアプリ (ログ転送系) が動かない。
- **Thread.getAllStackTraces が無い** (同上)。全スレッドの
  スタック取得を前提とする診断・監視系が動かない。
- 子プロセスの stdio はヌルデバイス方式 (出力取得・入力供給は不可)。
  ファイル経由の受け渡しが実務上の代替になる (ExecTest で実証済みの
  範囲)。パイプ相当の仕組みは段階3以降の検討事項。
- 空のコマンドラインで生成した CE プロセスが起動直後に -1 で終わる
  現象と、プローブに長い Sleep を入れると後続の子が引数を失う現象を
  観測した (いずれも運用回避策は確立: 子には必ず非空のコマンドラインを
  渡す、プローブに長い待機を入れない。機構は未同定)。
