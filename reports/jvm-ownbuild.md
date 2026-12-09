# JVM 自前構築 可行性調査 (Brain / WinCE ARM)

> **位置づけ注記 (2026-12-09)**: 本書は旧ラインの可行性調査の記録であり、本文は当時の記録のまま残してある。自前 JVM の到達限界を追った作業記録は `campaigns/CAMPAIGN-W.md`。Jazelle 仕様の現行の確定事項は正本 `specs/latest/jazelle-scrapbox-fixed.txt` (内部版は `specs/jazelle-spec.md`) による。

ユーザー問い:「jvmを自前構築することはできないか？/コミュニティで公開したいから自前のが欲しい。/自前のだと最適化とか色々できるから。」

- 対象: SHARP Brain (ED-AJ2、WinCE 6.0、ARM) 向け JVM を自前ビルドできるかの可行性。
- 現行実証構成: Mysaifu JVM 0.4.8 既製バイナリ (GPLv2、J2SE 互換、Java 1.6)。経緯は reports/jvm-feasibility.md。
- ビルド土台候補: WinCE SDK サンドボックス (~/workspace/wince-sdk-sandbox/、clang + pelink で CE PE 生成・実行実証済み)。
- pristine eMMC: 着手時 sha256 = baseline 一致 (2987f8e99f934ef82c41f4cd66399f57e3dfba4321e54f47b0d766c1a7cae64f)。
- 作業領域: ~/workspace/brain-analysis/work-jvmown/

## 0. 到達点サマリ (随時更新)

- **Mysaifu 0.4.8 のソースは実在し、取得経路を確保した**: OSDN SVN の
  タグ `v0_4_8` が Software Heritage にアーカイブされており、Vault で tarball 化を依頼済み。
  並行して旧世代 **0.3.9 の -src.zip を JAIST ミラーから取得・展開済み**
  (work-jvmown/src/mysaifu-0.3.9、6,058 ファイル / 84MB) で棚卸しとコンパイル試行に使用。
- **自前ツールチェーンでのコンパイル試行を実施**: VM コア 16 ファイル中
  StdAfx.o の生成に到達。残りも「根本的な不可能」ではなく、エラーは
  互換ヘッダ層の不足・void* キャスト・欠落ヘッダ等の機械的クラスに分類できた ( §2 )。
- phoneME はソース入手可能だが、規模とビルド前提が Mysaifu と桁違いで現実的でない ( §3 )。
- 結論: **Mysaifu の自前ビルド (フォーク) が現実的な経路**。最初のマイルストーンは
  「自前ビルドの jvm.exe が既製 rt.jar 流用でゲストで Hello World を書くこと」 ( §5 )。
- pristine eMMC: 終了時も sha256 = baseline 一致を確認。本ラインはゲスト未使用。

## 1. Mysaifu ソースの取得と棚卸し

### 1.1 配布形態と取得経路
- バイナリ: OSDN ファイルリリース (release 46208 = jvm.0.4.8-bin.zip、先行ラインが
  JAIST ミラーから取得済み)。
- ソース: 0.4.x 世代はファイルリリースが無く、OSDN (旧 SourceForge.JP) の SVN
  リポジトリ (svnroot/mysaifujvm、モジュール `jvm`) でのみ公開されていた。
  OSDN は 2025-03-31 に閉鎖済み。
- **Software Heritage が当該 SVN を丸ごとアーカイブ済み** (origin
  http://svn.osdn.net/svnroot/mysaifujvm、snapshot 19db48f9…、HEAD は 2011-02-27)。
  タグは v0_4_0〜**v0_4_8** まで揃っており、0.4.8 タグのディレクトリ
  (swh:1:dir:05bfa235…) と モジュール全体 (swh:1:dir:7ebcf169…) の2件について
  Vault の flat tarball 調理を依頼済み (本報告書執筆時点で調理待ち)。
- フォールバック: JAIST の OSDN ミラーに 0.3.6〜0.3.9 の -src.zip が残存。
  本ラインは **jvm.0.3.9-src.zip (15,812,650 B、sha256 5f31bd95727b0015…) を取得済み**。
- 先行ラインが言及した GitHub の取得元 (freebeans/mysaifu) は現在 404 で実在しない
  ことを確認した (GitHub 上に Mysaifu JVM 本体のミラーは無い)。

### 1.2 棚卸し (0.3.9 ソースで実施、0.4.8 タグの目次で差分確認)
- 全体: 6,058 ファイル / 84MB。構成は3層:
  1. **VM コア** (`jvm/jvm/`): C++ 約37,000 行 (16 .cpp + include/)。
     クラスファイル解析・検証器・インタプリタ・JNI・スレッド・モニタ。
     0.4.8 では Profiler.cpp が追加され JVMTI (jvmti.h) 対応が入っている。
  2. **クラスライブラリ** (`jvm/lib/classpath/`): GNU Classpath の丸ごと収録
     (classpath-org = 原典コピー、classpath = 作業コピー、modified/ = 独自改変分)。
     Java 側ソースがファイル数の大半を占める。rt.jar の生成はこの層の Java ビルド。
  3. **ネイティブ部品群** (`jvm/lib/` 以下): JNI ライブラリ群 (classpath / java-io /
     java-lang / java-net / java-nio / java-util / jawt-wce / wce-peer / native-lib /
     fdlibm) と支援ライブラリ (libwce = CE 用 POSIX 互換層 (pthread 含む)、
     libiconv、libxml2、libxslt、zlibce)。0.4.8 では freetype が追加。
     成果物名は現行バイナリの DLL 群 (jvm.exe + classpath.dll 等) と一致する。
- 本来のビルド方式: **Visual Studio 2005 の .vcproj/.sln**、プラットフォームは
  "Pocket PC 2003 (ARMV4)" と "Windows Mobile 5.0 Pocket PC SDK (ARMV4I)"。
  定義は UNDER_CE / WINCE / _UNICODE 等。部品ごとに .sln が分かれている。
- CE 依存部分: StdAfx.h が windows.h / aygshell.h / Tchar.h を要求。
  SEH (__try/__except) の使用は java_thread.cpp の1箇所のみ。
  C++ の例外・RTTI は VM コアでは不使用 (throw/catch は識別子・コメントのみ)。
  instruction.cpp は Armintr.h を include するがコプロセッサ組込み関数の使用は無し。
- 注意点 (実測で確定): frame.h / monitor.h が include する **"types.h" は
  0.4.8 タグの全 include パス (jvm/include、lib/classpath/include (232ファイル)、
  lib/libwce/include) の何処にも存在しない**。0.3.9 の -src.zip でも同様。
  当時のビルドは SDK/Platform Builder 側の types.h か、作者ローカルの未収録ファイルに
  依存していたとみられ、自前ビルドでは必要シンボル範囲での再構成が要る
  (試行ではスタブで代替し、コンパイルが先へ進むことを確認済み)。
- 0.4.8 タグの tarball は Vault 調理を依頼済み (id 422731640 (タグ)、
  422731632 (モジュール全体))。本報告書の完了時点では調理待ち (status=new) で、
  fetch_url から後日取得できる。棚卸しと試行は 0.3.9 実物 + 0.4.8 タグの目次・
  個別ファイル実読で実施した。

## 2. 自前ツールチェーンでのビルド試行

土台: WinCE SDK サンドボックスの clang 18 (work/toolroot) + out/include の
クリーンルームヘッダ + pelink の流儀 (armv4t-none-eabi、-ffreestanding)。
対象は 0.3.9 の VM コア 16 ファイル。作業物は work-jvmown/build/ (試行用コピーと
スタブはこちら側に置き、サンドボックス本体には手を入れていない)。

### 2.1 到達点
- **StdAfx.o の生成に成功** (StdAfx.cpp がエラー0件でコンパイル完了)。
- 残り15ファイルも、後述の互換層を足すごとにエラーが桁で減る推移を確認
  (例: instruction.cpp は 20件超→3件、java_thread.cpp は 1件まで)。
  「clang では原理的に通らない」部品は見つかっていない。

### 2.2 判明した障壁 (クラス別、いずれも bounded)
1. **ヘッダの C++ 非互換 (2箇所)**: サンドボックスの coredll_runtime.h / k.coredll.h が
   引数名に `new` を使う。コピー側でリネームして解消 (実測2件のみ)。
2. **CRT 宣言の衝突 (54件)**: coredll_runtime.h は CRT 関数群 (malloc/free/memcpy/
   strlen/sprintf 等55名) を観測ベースの汎用型 (wce_status 返し) で宣言しており、
   本物の CRT 署名と衝突する。C++ 化にはこの層の宣言を実署名へ是正する作業が要る。
3. **標準 C ヘッダ不在**: サンドボックス out/include に assert.h / stdlib.h / string.h /
   math.h / Tchar.h 等が無い。試行では宣言のみのスタブを自作して供給した。
   実ビルドでは coredll 内蔵 CRT の実署名で著述し直す必要がある。
4. **Win32 伝統名の互換層**: サンドボックスの型語彙は wce_* のみで、DWORD / HWND /
   BOOL / LARGE_INTEGER / CRITICAL_SECTION / MAX_PATH 等の伝統名が無い。
   1ファイルの typedef 互換層 (試行で作成) で大半を吸収できた。残りは
   commctrl のツリービュー型 (HTREEITEM 等)、編集コントロール定数 (EM_SETSEL 等)、
   汎用名→W 版のマッピング (RegQueryValueEx→W 等) の追加分。
5. **void* からの暗黙変換 (VM コアで約200件)**: MSVC (旧世代) が通していた
   `void*` → 任意ポインタの暗黙変換を clang は -fms-extensions でも許さない。
   明示キャストへの機械的置換が要る (実測: ClassFile 57件、class_loader 39件、
   frame 9件、instruction 系等。verifier の 263 件中 224 件は switch 崩れの
   カスケードで、根因は1箇所とみられる)。
6. **欠落ヘッダ**: "types.h" ( §1.2 )、Tlhelp32.h (java_thread.cpp。toolhelp は
   coredll の実在機能なので宣言の著述で足りる)、sipapi.h (jvm.cpp。SIP API の小ヘッダ)、
   Armintr.h (実使用なし、空スタブで可)。
7. **enum 前方参照** (class_loader.h の1箇所) と **SEH** (java_thread.cpp の1箇所):
   いずれも単発の書き換えで処理できる規模。
8. **リンク段 (未試行)**: pelink は C 前提 (序数輸入) で、C++ オブジェクトが参照する
   operator new/delete・memcpy 等の実行時シンボルの供給 (libwce + 自前グルー) と、
   DLL 部品ごとの輸出定義が別途要る。ここが試行の範囲外で残った最大の未知数。
   ただし部品が「exe 1本 + DLL 群」という構成で、各 DLL の輸出は JNI 命名規則で
   機械的に列挙できるため、設計不能な類ではない。

- 参考: C 部品 (JNI ライブラリ java-io の CE 側ファイル) も試行した。
  ぶつかるのは同じく CRT 宣言衝突のクラス (広文字版 wprintf/_wfopen 等を含む)
  と __int32/__int64 の定義不足で、C++ 固有の追加障壁は出なかった。

### 2.3 クラスライブラリ (rt.jar) 側
- Java 側のビルドは GNU Classpath のビルド系 (autotools + Java コンパイラ) が前提。
  当面は **0.4.8 既製の rt.jar を流用**し、ネイティブ側だけを自前ビルドするのが
  現実的な段階分け (JNI の境界は版数間で安定)。rt.jar 自体の再ビルドは後段の課題。

## 3. 代替候補 phoneME の評価

- **ソース入手性: 良い**。Sun の CDC 実装 (CVM) で、GitHub ミラー
  (tberthel/phoneme-components-cdc 等) に build/ + src/ が現存し、
  build/ には **win32-arm-wince50 / win32-arm-wm5** のターゲット定義が含まれている
  (本ラインで実在確認)。公式ダウンロード (java.net) は消滅しているが、
  phonej2me.github.io に文書が保存され、ソースバンドル (MR2 で約18〜25MB) の
  存在も記録されている。ライセンスは GPLv2。
- **ビルド経路の評価: Mysaifu より桁違いに重い**。
  - 独自の make ベースのビルド系が前提で、ホスト側 JDK ツール群と
    MSVC 世代の Win32 ツールチェーンを想定している。自前ツールチェーン
    (clang/pelink) へ載せるには、ビルド系そのものの移植が先行作業になる。
  - CVM 本体は Mysaifu の VM コア (約37k行) より遥かに大きな C コードベースで、
    JIT コンパイラを含む。CE 向けポート層は実在するが、検証・是正の対象面積が大きい。
  - プロファイルが CDC + Foundation/Personal 系であり、先行ラインで実証した
    「J2SE 互換 + GNU Classpath + AWT」という Mysaifu の構成とは一致しない
    (edjdb の JNI 動作や GUI デモの前提がそのままは成り立たない)。
- 結論: 「公開できる自前 JVM」という目的に対しては予備候補に留める。
  Mysaifu 経路が頓挫した場合の次善。

## 4. 自前ビルドで得られるもの / 公開時のライセンス条件

### 4.1 最適化の余地 (誇張なし)
- **コンパイラ世代の差**: 現行バイナリは VS2005 世代の MSVC 製。clang 18 の
  -O2/-O3 でビルドし直すだけで、インタプリタ主ループ等の素直な高速化が見込める
  (効果の大小は実測するまで断言できない)。
- **ディスパッチ方式**: Mysaifu のインタプリタは switch 方式
  (instruction.cpp + instruction_inc.h)。clang のラベルポインタ拡張で
  スレッドディスパッチ化する改造が可能な構造で、インタプリタ系 JVM の
  定番の高速化ポイント。
- **Brain 固有の適正化**: 素の CE 6.0 で不安定という既知の問題
  (先行ラインが aygshell シムで回避した起動時クラッシュ等) を、回避ではなく
  ソース側で直せる。メモリ既定値も Brain の事情 (CE 6.0 のプロセス空間、
  実 RAM) に合わせられる。不要な部品 (XML スタック等) を外した軽量構成も選べる。
- **機能追加の自由度**: 起動オプション、フォント/AWT の 800x480 適正化、
  日本語まわりの修正などを本家に依存せず入れられる。

### 4.2 公開時のライセンス条件
- Mysaifu 本体は **GPLv2**。自前ビルド品をコミュニティへ配布する場合の義務は
  標準的な GPLv2 のもの: バイナリと一緒に (または求めに応じて) **対応する
  ソース一式 (自分の改変を含む) を GPLv2 で提供**すること、ライセンス表示の保持、
  追加制限の禁止。GitHub 等でのソース同時公開がそのまま適合する形になる。
- クラスライブラリの GNU Classpath は GPLv2 + **リンク例外** (Classpath exception)
  なので、その上で動く Java アプリ側に GPL は伝播しない。
- 同梱ライブラリは個別ライセンス (libxml2/libxslt = MIT 系、libiconv = LGPL、
  zlib = zlib ライセンス、freetype = FTL/GPL デュアル) で、帰属表示の整理が要る。
- 留意: 「自前ビルド」であって「自作 JVM」ではない。公開時は Mysaifu のフォーク/
  移植であることを明示するのが正確な表示になる (商標上の問題は特に無い)。

## 5. 結論と工数・最初のマイルストーン

### 5.1 結論
- **現実的な経路は Mysaifu の自前ビルド (フォーク) である**。ソースは 0.4.8 タグで
  取得可能、自前ツールチェーンでのコンパイルは「互換層の整備 + 機械的修正」で
  到達可能という実測が得られた。phoneME は規模・ビルド前提・プロファイル不一致の
  3点で主軸に不適。
- 残る最大の未知数はリンク段 (C++ 実行時シンボルの供給と DLL 輸出の構成) で、
  ここは試行範囲外。ただし構成上、設計不能な要素は見当たらない。

### 5.2 工数の目安 (作業項目ベース)
1. ヘッダ層の整備: CRT ヘッダの実署名での著述 + Win32 互換層の完成 +
   ランタイムヘッダの CRT 宣言是正 (約55件) — 日単位。
2. VM コアの修正: void* キャスト約200件 + 根因数件 (types.h 再構成、
   verifier の switch、SEH 1箇所、enum 1箇所) — 日単位。
3. ネイティブ部品群の同種処理: JNI ライブラリ群は主に C で、コアより軽い見込み
   — 日〜週単位。
4. リンク段: pelink 側の C++ 対応 (実行時グルー、operator new/delete の
   libwce/kmmalloc への接続、DLL ごとの輸出定義) — 週単位。これが山場。
5. ゲスト立上げ: 既存の probe + SDU 経路を再利用し、段階的に部品を差し替えて検証
   — 項目4と並行。
- 通しでは「最初の起動まで週単位の集中作業」という規模感。AWT ピアや安定化まで
  含めるとさらにその先になる。

### 5.3 最初のマイルストーン
- **自前ビルドの jvm.exe (+ 最小ネイティブ部品) が、既製 rt.jar を流用して
  ゲストで Hello World の結果ファイルを書くこと**。先行ラインの実証基盤
  (jvm_probe ハーネス、SDU 供給経路、成功構成の SD イメージ) がそのまま使える
  ため、到達判定は既存の物差しで機械的にできる。

## 6. キャンペーン W: AOT/JIT ビルドのウェッジ原因同定 (2026-11-30〜12-01)

段階5の残件 (AOT/JIT ビルドだけ AWT デモが3回目のボタン押下後に
全書込み停止する現象) の原因同定キャンペーン。作業記録の全量は
`work-jvmown/CAMPAIGN-W.md` (W1〜W34)。本節はその要約である。
なお本節の対象は work-avian 側の Avian AOT ビルドであり、
§1〜§5 の Mysaifu 自前ビルドとは別ラインである。

### 6.1 再現条件 (数値で確定)

- AOT バイナリ (`avian-aot.exe`、約4.1MB) + AwtDemo を QEMU
  ゲスト (pw-aj2) で起動し、ボタン中心を約9秒間隔で3回タップ
  すると再現する。経過時間ではなく押下回数/配送がトリガ。
- 停止点は tap3 の `mouse pressed` リスナ書込み直後
  (「button paint begin」の前)。インタプリタビルドは完走する
  (Count 3、段階5 Run E)。プロセスは死なず、ネイティブの
  watchdog スレッドは dump を出し続ける。

### 6.2 採取したウェッジ状態

- exclusive/collecting を握る保持者は AWT-EventDispatchThread
  (EDT)。保持者のユーザ CPU 時間は凍結し、deep capture では
  PC=0x80236A7C (カーネル) で停泊、GetExitCodeThread=259
  (STILL_ACTIVE)。他スレッドは全てセーフポイントで Idle、
  activeCount=1。
- 保持者は heap->collect の内側、initNextGen1 の Segment 構築中
  (段マーカー 36 = Segment ctor の割当ループ) で停止。凍結時の
  ループ状態は loopN=2、要求サイズ約7.44MB、malloc の戻り NULL。
- VM Mutex 待ちでも Monitor::wait でも malloc 内部でもない
  (waitobj=0、waitctx=0、malloc 入出カウンタ均衡 19508)。

### 6.3 原因 (確定)

1. tap3 の割当バーストで EDT のローカルヒープが満杯
   (heapIdx=16340/16384) になり、EDT 上で GC collect が走る。
2. collect は gen1 の高水位位置から導かれる約7.44MB の
   次世代セグメントを要求する (見積り = position − tenure +
   incoming + padding で、desired==minimum で渡される)。
3. 32MB の CE プロセススロットではその時点で約7.4MB の連続
   空きがなく、coredll malloc が NULL を返す (健全時に約4.65MB
   のセグメントが取れた同一 run 内での失敗)。
4. desired==minimum のため shrink できず、expect 版割当も
   失敗し、MySystem::abort() に入る。トレース用 CreateFileW も
   同じ枯渇で失敗する。
5. abort の末尾 `avian::system::crash()` が故意にフォルトする。
   この WinCE では未処理ネイティブ例外はプロセスを終了させず、
   フォルトしたスレッドはカーネルの例外ホールドに残る
   (段階1 §8.5-5 のプラットフォーム制約。起動時自己テストの
   フォルトは VEH で処理されるが、通常実行時の VEH は実効で
   ないことが対照で示された)。
6. EDT が exclusive/collecting を握ったまま永久に保持され、
   全 VM スレッドがセーフポイントで停泊し続ける = ウェッジ。

### 6.4 修正試行 (全て実測、work-jvmown/build-w/ 内のみ変更)

| 試行 | 内容 | 結果 |
|---|---|---|
| W22 | Segment ctor 下限を見積り/4 | shrink は回るが 1.86MB でも CRT malloc NULL |
| W24 | セグメント desired を 4MB cap | 確保成功、collect2 で abort |
| W25 | heapLimit を 12MB に clamp | 要求サイズ不変 — 要求は上限でなく高水位駆動と判明 |
| W26 | gen1 のみ 4MB cap | W24 と同型 |
| W27〜W30 | 起動時 16MB 予約プール (自前フリーリスト) | 起動時に決定論的ストール (別問題) |
| W31 | プール無効化の二分実験 | 正常起動 + 従来型ウェッジ。ストール原因はプール割当経路と特定 |
| W32 | 大口割当を VirtualAlloc/VirtualFree 直接化 | 起動正常。7.45MB の VA 確保が失敗 (既存予約5件・約7.47MB 占有下) |
| W33 | W32 + ctor 下限/4 | shrink 23回、1.87MB の VA も確保失敗 |
| W34 | W32 + ctor 下限/16 | 約687KB のセグメント確保成功 → collect2 で abort |

結論: collect ピーク時のスロット VA には 1.87MB の連続空きが
なく、確保できる小さなセグメント (687KB〜4MB) ではコピー式
collect が完走しない。旧世代と見積り全額の新セグメントの
同時保持が 32MB スロットに収まらないことが構造的な原因で、
サイズ調整と割当経路の差し替えでは解けない。**修正は未達を
到達限界として記録する。**

### 6.5 残る方向 (提案のみ)

- 次世代セグメントの VA を前回 collect 完了時に先行予約する
  (heap のライフサイクル変更)。
- collect2 のセグメント連鎖 (満杯時に追加セグメントを取る)
  (GC 本体の変更)。
- major collect の早発トリガ (gen1 position が小さいうちに
  collect する)。ただしライブ集合サイズが未計測であり、
  ライブ集合自体が大きい場合は無効。インタプリタビルドが
  完走する理由 (そちら側の割当レイアウト) も未計測のまま。

### 6.6 棄却した候補 (証拠つき)

GC チェックイン待ち (activeCount=1 で全員チェックイン済み)、
クラスモニタ保持、ファイル I/O ハング、ゲストサスペンド、
killZombies の join 待ち (A/B 実験 W11 で棄却)、VM Mutex/
Monitor 待ち (マーカー 0)、malloc 内部での停止 (カウンタ
均衡)、abort=ExitThread によるスレッド消失 (STILL_ACTIVE)、
Monitor::wait の lost-wakeup (コード実読で棄却)。

## 7. キャンペーン W 続編: GC 構造変更の3方向を試行 (2026-12-01)

§6 で「GC 構造変更を要する」として提案に留めた3方向を、
ユーザーの指示 («いろいろやってみて») を受けて順に試した。
詳細な実測は `work-jvmown/CAMPAIGN-W.md` の W35〜W41。
結論: **3方向すべて判定つきで不成立。修正は未達成**。

### 7.1 根本原因の解釈訂正 (VA ではなく物理メモリ)

試行1 (次世代セグメント用 VA の先行予約) の診断 run (W37) で、
凍結時点の予約領域内に **13,717,504 バイトの単一空き extent**
が実在しながら 7.44MB 級のコミットが失敗し、同席の物理空き
(availPhys) は 724,992 バイトまで低下していた。拘束条件は
アドレス空間の連続性ではなく **物理ページの不足** であり、
§6/W32〜W33 の「既存予約に占有されて確保不能」という解釈は
誤りとして訂正する。先行予約のみではピーク時にコミットが
通らず、先行コミット版は起動過程の物理飢餓で起動 stall を
起こした (W38)。試行1 は棄却。

### 7.2 major collect の早発 (試行2)

対照実測 (W39a) で、ウェッジまでに走る collect は **2回だけ**
(1回目 minor が 4.65MB を確保して成功、2回目が致命的) であり、
「早めに発火させる」対象の列が存在しない。次世代サイズの
見積り式は collect の mode に依存しないため、major 化しても
要求は縮まない。全 collect を major に強制した版 (W39b) は
count 2 まで進んだ後に watchdog ごと止まる別様相の停止と
なり、完走しなかった。試行2 は棄却。

### 7.3 見積りの内訳 (W40、2サンプルで再現)

致命的 collect の見積り (minimumNextGen1Capacity) の内訳を
初めて実測した:

| 要素 | 実測 (バイト) |
|---|---|
| gen1.position (実在内容) | 2,595,432 / 2,594,948 |
| incomingFootprint (全スレッドヒープ未回収分の合計) | 4,417,900 / 4,257,436 |
| gen1Padding | 4,272 / 544 |
| tenureFootprint | 0 |
| minimum 合計 | 7,017,604 / 6,852,928 |

見積りの約63% は、バーストで生じた若い割当 (スレッド
ローカルヒープの未回収分) であり、見積りはその全生存を
仮定する。collect #1 の実コピー量は 2.59MB だった。
凍結時 availPhys の実測系列は 0.53〜0.86MB。

### 7.4 セグメント連鎖 (試行3) は算術的に到達不能

実コピー量 L2 の下限は W24/W26 (4MB のセグメントが collect2
の途中で満杯 abort) から約3.9MB、W34 から約0.69MB (直接)。
copy2 は転送ポインタをソースオブジェクト内に書く
(in-place forwarding) ため、collect 中は gen1・スレッド
ヒープとも解放できず、セグメントを分割してもピーク時の
新規コミット必要量は L2 全量のままである。必要量
(> 約3.9MB) に対し物理空きは 0.53〜0.86MB で、約3MB 以上
不足する。L2 の直接測定 (W41、4MB キャップ + コピー
カウンタ) は、ホスト高負荷下の起動 stall で5回中4回が
交絡し不成立だった (キャップは collect 時にしか実行されず
起因性は否定できる)。転送方式そのものの置換はコレクタ
再設計であり、本続編の範囲外として未実施と明記する。

### 7.5 続編の総括

成功条件 (AwtDemo 3タップ完走・Count 3) を満たした試行は
なかった。残る方向はコレクタ再設計 (転送方式の変更、
スレッドヒープの分割回収、見積りの全生存仮定の変更) のみ
であり、本キャンペーンは到達限界として締める。なお
インタプリタ版が同等負荷を完走する理由とライブ集合の
正確なサイズは引き続き未計測である。
