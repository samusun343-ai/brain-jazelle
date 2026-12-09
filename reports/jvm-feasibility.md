# JVM 導入可行性と実動試行 (edjdb.dll の JNI 層を動かせるか)

> **位置づけ注記 (2026-12-09)**: 本書は旧ラインの調査記録であり、本文は当時の記録のまま残してある。Entier の edjdb.dll (JNI 層) を実動させる可行性調査の記録で、Jazelle の仕様書ではない。Jazelle 仕様の現行の確定事項は正本 `specs/latest/jazelle-scrapbox-fixed.txt` (内部版は `specs/jazelle-spec.md`) による。

ユーザー指示: 「JVMを作れないか？」
対象: 休眠中と判明した edjdb.dll (Entier 辞書エンジンの JNI ネイティブ実装、全59輸出) を、
WinCE (ARM) ゲストに JVM を用意して実際に動かせるか。

- pristine eMMC: 開始時 sha256 = baseline 一致を確認 (2987f8e9…)
- 作業領域: `~/workspace/brain-analysis/work-jvm/`

## 1. 静的側の要件確定 (edjdb.dll が要求する JNI の形)

### 1.1 輸出とバインディング方式
- 輸出59件は全て `Java_jp_co_hitachi_1solutions_entier_EntierJniCall_*` の
  **JNI 短縮名のみ** (シグネチャ接尾辞つき長名は無し)。
- **`JNI_OnLoad` は輸出されていない** → RegisterNatives ではなく、
  JVM が native メソッド初回呼出時にシンボル名で解決する古典的方式。
  よって **JNI 1.1 以降に対応する JVM ならバインド可能**。
- 短縮名のみであることから、Java クラス側は同名 native のオーバーロード無しが前提。
- 対象クラス: `jp.co.hitachi_solutions.entier.EntierJniCall`
  (マングル名の `_1` は `hitachi_solutions` のアンダースコアのエスケープ)。

### 1.2 輸入 (依存)
- edwecli.dll (35関数: e_rdb_SQL* 本体エンジン)、edwsta.dll (12関数: e_rdb_STA*)、
  COREDLL.dll (11関数)。いずれも ROM (\Windows) に実在し、ゲスト内プロセスからの
  ロードで解決可能な構成。

### 1.3 引数・戻り値の実測 (逆アセンブル)
最も単純な4関数は引数を一切使わず定数を返す (RVA 0x1780〜、実測):
- jniGetFTSTrieBufferDef → 34 (0x22)
- jniGetFTSIndexBufferDef → 34 (0x22)
- jniGetCOMPBufferNumberDef → 8
- jniGetMemoryLimitSizeMax → 1048576 (0x100000)

→ Java 側で `static native int` として宣言すれば、(env, クラス/オブジェクト) 以外の
引数なしで安全に呼べる。最初の到達確認はこの4件で行う。

一方 ctlGetSystemVersion / ctlGetSystemEndian 等は (env, obj, int系, バッファ系) の
4引数をとり、e_rdb_SQLGetSystemInfo を呼ぶため、システム起動 (ctlStartSystem) が
前提になるものが多い。到達確認の対象外。

### 1.4 エラー経路が要求する Java クラス
DLL 内文字列から、エラー時に以下を参照する:
- `java/sql/SQLException` (コンストラクタ `(ILjava/lang/String;Ljava/lang/String;)`)
- `jp/co/hitachi_solutions/entier/EntierMessage`
- `java/lang/OutOfMemoryError`

成功経路 (定数ゲッタ) では不要。本格運用 (DB 接続等) では java.sql を含む
プロファイル (CDC + JDBC) と EntierMessage クラスの自作が要る。

## 2. 候補 JVM の調査

本 VM からインターネット取得は可能 (実測)。

| 候補 | 概要 | 入手性 | JNI | 判定 |
|---|---|---|---|---|
| **Mysaifu JVM 0.4.8** (2010) | GPLv2、J2SE 互換、Windows Mobile (ARM) 向け。JNI の実利用例あり (ネイティブ DLL を jre\bin に置く運用) | 公式サイト (biglobe) は消滅、OSDN は 2025-03 閉鎖。**JAIST の OSDN ミラー (ftp.jaist.ac.jp/pub/sourceforge.jp/mysaifujvm/46208/) から jvm.0.4.8-bin.zip (10,571,668 B) を取得成功** | あり | **第一候補として実動試行** |
| phoneME Advanced (CDC) | Sun のオープンソース CDC。WinCE 向け非公式ビルドが過去に存在 | バイナリの現行入手先なし。ソースからのビルドは旧世代 CE 開発環境が前提で重い | あり | 予備 (Mysaifu 不発時の次善) |
| CrEme (NSIcom) | 商用 PersonalJava/CDC VM | 商用・配布終了 | あり | 入手不能 |
| IBM J9 (WEME) | 商用 | 商用・入手困難 | あり | 入手不能 |
| PersonalJava (Sun) | JDK1.1 世代 | 配布終了 (2003) | 1.1 世代 | 世代が古く除外 |

注意点: Mysaifu は Windows Mobile 向けであり、素の Windows CE では動作が
不安定という報告が過去にある (sourceforge.jp チケット由来の Wikipedia 記述)。
Brain の CE 6.0 で起動するか自体が本試行の第一の関門。

取得物 (解析領域内に隔離、配布物へは混入しない):
- `work-jvm/jvm048.zip` → CAB (jvm.Release.CAB, 13,254,203 B) を展開し、
  _setup.xml の配置どおりのツリーを SD カード上に再構成:
  `\MysaifuJVM\jre\bin\jvm.exe` + ネイティブ DLL 18本、
  `\MysaifuJVM\jre\lib\rt.jar` (9.29MB) / resource.jar / security\java.policy 等。

## 3. 実動試行

### 3.1 試行の設計
- Java 側テスト (ECJ 4.6.3 でクラスファイル v46 形式、Mysaifu 自身の rt.jar に対してコンパイル):
  - `Hello`: 結果ファイルへ HELLO_OK と java.version 等を書く純 Java テスト。
  - `EntierTest`: `System.loadLibrary("edjdb")` 後、定数ゲッタ4件を呼び結果を書く。
  - `jp.co.hitachi_solutions.entier.EntierJniCall`: 上記4件の static native 宣言のみ。
- ネイティブ probe (jvm_probe.exe、clang+pelink 製 CE PE) を SDU entry0 とし、
  Update.exe 文脈から jvm.exe を CreateProcess で2回起動し、終了コード/タイムアウトを
  `\Storage Card\jvm_probe.txt` に記録する (各 300 秒タイムアウト)。
- ゲストは自ライン専用 QEMU (gdb tcp::12361、オーバーレイは pristine 上の qcow2)。

### 3.2 第1ラン (jvm1) の結果 — JVM は起動したが Java 側の書込みが確認できず

probe ログ (`jvm_probe.txt`、SD 上に生成) は最後まで完走:
```
PROBE_START / JVMEXE_EXISTS
HELLO  LAUNCH -> PID取得、EXITCODE=0x00000000、HELLO DONE
ENTIER LAUNCH -> PID取得、EXITCODE=0x00000000、ENTIER DONE
PROBE_DONE
```
すなわち **jvm.exe は Update.exe 文脈から CreateProcess で起動でき、正常終了 (0) した**。
しかし hello_result.txt / entier_result.txt は SD のどこにも生成されなかった
(全ツリー走査で生成物は jvm_probe.txt のみ)。

切り分け (第2ランで実施中):
- (a) 引数 (-cp / クラス名) が解釈されず main が実行されなかった可能性。
- (b) main は実行されたが、java.io のパス形式 (バックスラッシュ) が Mysaifu の
  ファイル層で通らず、FileWriter が例外になった可能性 (Hello は例外を握って
  終了コード 0 で終わる設計だった)。
- 第2ランでは所要時間 (GetTickCount) の計測、結果ファイル存在確認、
  Java 側の複数パス形式 (\\ / / 相対) への書込みを併記して切り分ける。
- 画面側: 第1ランでは初回ウィザードのキー送信が早すぎて「初期化しますか」
  ダイアログが残ったが、probe (Update.exe) はその前に「しばらくお待ちください」
  画面で実行されていた。Mysaifu コンソール窓は観察画面に現れなかった。

### 3.3 第2ラン (jvm2) の結果 — 即時終了と判明、main 未実行が確定

probe v2 (所要時間計測つき) の実測:
```
HELLO : ELAPSED_MS=882,  EXITCODE=0x00000000, HELLO_RESULT_EXISTS=0
ENTIER: ELAPSED_MS=636,  EXITCODE=0x00000000, ENTIER_RESULT_EXISTS=0
```
- **jvm.exe は1秒未満で終了コード 0 で終わる**。9MB の rt.jar を読み VM を
  初期化したとは考えられない所要時間であり、Java 側の3形式パス書込みも
  全て不発 (SD 全域の FAT 走査で生成物は jvm_probe.txt のみ)。
  → **main クラスは実行されていない**。失敗点は JVM 起動より前段
  (GUI/引数処理層) にあると切り分けた。

### 3.4 jvm.exe の静的解析 (即時終了の機序)

jvm.exe (310,272 B) を逆アセンブルし、起動経路を同定した:
- WinMain はまず `FindWindowW("Mysaifu JVM", "Dialog")` で単一インスタンス
  確認をし、無ければクラス登録→メイン窓 (JVM list GUI) 作成→
  `PostMessageW(hwnd, 0x8002, 0, lpCmdLine)` でコマンドラインを自窓へ渡し、
  メッセージループに入る。
- 0x8002 ハンドラ: コマンドラインが接頭辞 **`-Xconfig `** (9文字) で
  始まれば残りをファイル名として読み、その**内容**を引数文字列として
  パーサ (0x4d2a4) に渡す。そうでなければコマンドライン自体をパーサに渡す。
  パース失敗 (NULL) なら MessageBoxW 表示後に窓を破棄し、プロセスは
  終了コード 0 で終わる (観測と整合)。
- パーサ (0x4d2a4) は `-cp ` / `-classpath ` / `-jar ` / `-Xbootclasspath:` /
  `-Xmx` を解釈する Java 形式であり、値の抽出は引用符 ("...") にも対応する
  (実測で確認)。よって第1/2ランの `-cp "\Storage Card\jtest" Hello` は
  形式上は受理可能なはず。
- CAB の _setup.xml: レジストリ登録は無し (NumRegKeys=0)、インストーラの
  ショートカットは引数なし (GUI 起動専用)。実運用でアプリを起動する
  ショートカットは GUI が `-Xconfig <設定ファイル>` 形式で作るものと推定。

残る仮説: (i) CE のコマンドライン受け渡し (先頭トークンの扱い) で
lpCmdLine が想定形になっていない、(ii) パースは通るが実行メッセージ
(0x8001) 側で静かに失敗する。第3ランで起動形式のバリエーション
(引数のみ / lpApplicationName 無し / -Xconfig 設定ファイル経由 UTF-16・
ASCII) を一括試行して切り分ける。

### 3.5 第3ラン (jvm3) の結果 — 起動形式を変えても全滅

probe v3 で5形式を試行 (Hello のみ):
```
V1 標準形 (app+cmd に exe パス):      813ms,  exit 0, 結果なし
V2 引数のみ (cmd="-cp ..."):         1314ms, exit 0, 結果なし
V3 app=NULL:                         CreateProcess 失敗 gle=0x57
V4 -Xconfig (UTF-16 設定ファイル):   3342ms, exit 0, 結果なし
V5 -Xconfig (ASCII 設定ファイル):    387ms,  exit 0, 結果なし
```
GUI 自身の起動経路である -Xconfig 形式でも実行に至らない。
**コマンドライン形式は主因ではない**と切り分けた。V4 が他より長く
(3.3秒) 動いた点だけが差分。

### 3.6 第4ラン (jvm4) の結果 — DLL ロード段にブロッカーを特定

probe v4: (A) Mysaifu DLL 全18本 + 関連 DLL の LoadLibraryW テスト、
(B) -Xconfig 起動中の子プロセス窓の監視 (25秒)。
```
LOAD_OK : javalangreflect.dll, zlibce.dll, libwce.dll, jawt.dll
LOAD_FAIL gle=0x7e (ERROR_MOD_NOT_FOUND): 上記以外の Mysaifu DLL 全14本
  (javaio, javalang, javanet, javanio, javautil, xmlj, wcepeer, wcesound,
   wcesecurity, libiconv, libxml2, libxslt, classpath, native-lib)
LOAD_FAIL gle=0x7e: aygshell.dll (裸名)
LOAD_OK : edjdb.dll (\Windows からも), edwecli.dll, edwsta.dll
窓監視: 子プロセスは 314ms で終了、窓は1つも観測されず
```
静的突合 (ホスト側):
- **aygshell.dll は Brain の全ファイル目録 (8,730件) に存在しない**
  (ceshell.dll は XIP に実在)。ところが **jvm.exe は AYGSHELL.dll から
  5関数を輸入**している → **jvm.exe はローダ段で起動不能**。
  窓が一切現れず即終了する観測と一致する (終了コード 0 の読みは
  CE ローダ失敗時の挙動として記録)。
- classpath.dll は libwce.dll + COREDLL のみに依存し、その COREDLL
  序数7件・libwce 名前輸入3件は全て実在を確認したのに LOAD_FAIL 0x7e。
  他の失敗 DLL の多くは classpath.dll 依存で連鎖説明できるが、
  classpath 本体・javautil・libiconv・wcesound (いずれも libwce+COREDLL
  のみ) の失敗は別因。第5ランで「まっさらな子プロセス」でのロードを
  試し、Update.exe プロセス文脈 (アドレス空間等) の影響と切り分ける。

### 3.7 第5ラン (jvm5) — 新品プロセスでも同結果、DllMain は無実

loader_probe.exe を独立プロセスとして起動しても classpath.dll 等は
gle=0x7e で失敗 (libwce/zlibce/jawt/javalangreflect は成功)。
プロセス文脈説は棄却。静的には classpath.dll の DllMain は
DisableThreadLibraryCalls を呼んで無条件に TRUE を返すだけであり、
DllMain 失敗説も棄却。輸入 (COREDLL 序数・libwce 名前) は実物の
coredll 輸出表 (1,794件) と突合して全件実在を確認済み。

### 3.8 第6ラン (jvm6) — 機序の決着とシムによる起動到達

loader_probe.exe を **jre\bin の中**に置いて実行すると、失敗していた
全 DLL が LOAD_OK になった。**CE ローダは依存 DLL を「実行ファイルの
あるディレクトリ」から探す** (ロードする DLL 自身のディレクトリでは
ない) ことが実証された。第4/5ランの失敗は probe の exe 配置による
人為的結果であり、Mysaifu DLL 群自体は健全。

次に jvm.exe の起動不能因は輸入先の不在と特定し、シム DLL を自作
(PE を Python で直接構築、序数輸出のみの最小 DLL):
- **aygshell.dll シム** (序数 9,34,40,56,65,69,75,83,84,188)
- **CEShell.DLL シム** (序数 9,11,12,75。Brain の ceshell は輸出22件
  しかなく ord75 等が無いため、exe ディレクトリ配置で優先解決させる)
を jre\bin に置いて起動した結果:
- **jvm.exe はロード・起動に到達した** (従来はローダ段で即死)。
- しかし「Application Error / Application jvm.exe encountered a serious
  error and must shut down.」ダイアログ (子プロセスの窓として実測) が
  出て実行が停止した。
- 静的照合で原因候補を特定: CEShell ord75 は FindFirstFile 型の呼出
  (失敗値は -1 のはずが、シムの 0 返却を有効ハンドルと誤認)、
  ord9 はインターフェース生成型の呼出 (0 返却で未初期化構造体の
  vtable を呼ぶ経路に入る)。シム v2 で両者を -1 返却に変更し再試行する。
- なお VM 本体は jvm.exe 内蔵 (libwce.dll の JNI_CreateJavaVM は
  -1 を返すスタブで、実 VM は Mysaifu_SetJavaVM 経由で exe 側から
  登録される) ため、GUI 経路の突破が必須。

## 4. 未達・境界

(試行後に記入)

## 5. 継続ライン (2026-11-26 夜): CEShell シム v3 の構築と再試行

前任ラインは最終報告のみで §3.9〜§4 が未記入だったため、継続ラインが
引き継ぐ。到達点の再確認 (実物照合):
- 開始時 pristine sha256 = baseline 一致 (2987f8e9…a7cae64f)。
- ストレージ整理: dynamic/jvm の旧ラン SD イメージ (sd-jvm*.img 10本) と
  旧オーバーレイ (10本) を削除 (722M→76M)。最新 jvm11 の SD/オーバーレイと
  全ログは保持。
- **重要な実物確認: 現在 shims/CEShell.DLL と sdroot 配置分は v2 のまま**
  (ord12 は `mov r0,#0; bx lr` で out ポインタへ何も書かない)。
  v3 のソース (ceshell_stub.c) とビルダ (build_ceshell_shim.py) は
  書かれていたが、**clang 消失のためビルドが一度も実行されていなかった**
  (これが前任の「構築途中で中断」の実体)。第7〜11ランのクラッシュは
  全て v2 シムでの結果であり、v3 は未検証。
- ツール復旧: /var/cache/apt/archives のキャッシュ .deb から
  clang-18 一式と mtools をローカル展開して復旧する (apt 系が壊れている
  ため dpkg-deb -x による展開)。
- capstone 5.0.7 は ~/.local/lib/python3.12/site-packages にあり利用可。

### 5.1 CEShell シム v3 のビルドと検証 (静的)

- 抽出ツールチェーンの clang 18.1.3 で ceshell_stub.c をコンパイル。
  ビルダ側は2点を修正 (build_ceshell_shim3.py): (1) clang パスを抽出先へ、
  (2) 再配置が無名のセクションシンボル (STT_SECTION) + 位置内加数 (REL)
  形式だったため、セクション基底+加数で解決するよう対応 (元の名前前提
  実装では KeyError で一度も完走していなかった)。
- 生成物 (shims/CEShell-v3.DLL、2,560 B) を逆アセンブルで検証:
  - ord12 (RVA 0x1000): literal から fake_iface の VA を読み `[r0]` へ
    格納して 0 を返す (out ポインタへの書込みを確認)。
  - ord11 (RVA 0x1014): r1≠0 なら `[r1]` へ半ワード 0 を書き 1 を返す。
  - ord9/ord75: -1 を返す (v2 と同一)。DllMain: 1 を返す。
  - .data: fake_iface[0] = &fake_vtbl、vtable 20 要素は全て ret0 スタブ。
  - 絶対ポインタ 22 箇所全てが .reloc に登録済み (配置基底に追随)。
- jvm.exe 側の呼出契約も再検証した (逆アセンブル): ord12 の呼出3箇所
  (0x1cb08 / 0x1cc8c / 0x1cf24) は全て r0 = ローカル変数のアドレスを
  渡し、戻り値は無検査。直後に `[sp]` のインタフェースポインタの
  vtable +0x14 (引数: iface, オブジェクト) と +0x8 (引数: iface) を
  `mov lr,pc / ldr pc` 形式で呼ぶ。ord11 の呼出2箇所 (0x1cb00 /
  0x1cc78) は r0=オブジェクト、r1=構造体バッファで戻り値無検査。
  → v3 スタブの形はこの契約と一致する。
- 第12ラン用 SD イメージ (dynamic/jvm/sd-jvm12.img) を mtools で新規
  構築し、内包 CEShell.DLL の md5 が v3 と一致することを確認。
  他の構成要素 (probe8 入り SDU、aygshell シム、Mysaifu ツリー、
  jtest) は第11ランと同一。

### 5.2 第12ラン (jvm12): v3 シムでの再試行

(実施中)

### 5.2 第12ラン (jvm12) の結果 — v3 でも同一クラッシュ、CEShell 説は棄却

- probe8 ログ: Phase A (loader2) は全 DLL LOAD_OK・終了 0 (不変)。
  Phase B: 起動後 t≈3.2 秒で Application Error ダイアログ出現 (第11ラン
  t≈2.2 秒と同型)。今回は制限時間内にプロセスが自力終了せず probe が
  終了させた (STILL_RUNNING_TERMINATE)。HELLO_RESULT_EXISTS=0。
- シリアルには同一スレッドの Data Abort が3件 (単一の異常エピソード):
  第1報は PC=kernel.dll+0x15690、**RA=aygshell.dll+0x400c**、BVA=0。
  以後は RA=1 等の二次的破綻。→ **主因は CEShell 側ではなく aygshell
  シム側 (またはその先) にある可能性が浮上**。aygshell シムは全輸出が
  `mov r0,#0; bx lr` の v1 のままで、契約未検証の輸出が残っている。
- 次段: jvm.exe と wcepeer.dll の aygshell 輸入全件について呼出箇所を
  静的監査し、契約 (引数・out ポインタ・戻り値検査) を確定する。

### 5.3 CEShell 輸出の正体を同定 (ROM ceshell.dll の輸出表から)

Brain の ROM 内 ceshell.dll (輸出22件) の輸出ディレクトリを実解析し、
序数対応を確定した (輸出 base=6)。jvm.exe が輸入する4件は:
- **ord9 = SHGetDesktopFolder** (IShellFolder* を out 引数へ書く)
- **ord11 = SHGetPathFromIDList** (pidl, パスバッファ) — 呼出形と一致
- **ord12 = SHGetMalloc** (IMalloc* を out 引数へ書く) — 直後の
  vtable +0x14=IMalloc::Free / +0x8=IMalloc::Release の呼出形と一致。
  v3 の偽インタフェースはこの契約とは互換だった
- **ord75 = SHGetDocumentsFolder** (パスバッファへ書く BOOL 関数)
  — 前任の「FindFirstFile 型」という同定は誤り。v2 で -1 返却に
  変えたのはこの誤同定に基づく

→ 新たな主容疑は **ord9 SHGetDesktopFolder**: out ポインタへ
インタフェースを書く契約をシム (v1〜v3 全て) が果たしておらず、
呼出側が未書込みのポインタを使う経路が残っている。第12ランの
シリアル第1報 (RA=aygshell.dll+0x400c、BVA=0) とも矛盾しない。

**訂正 (§5.3 の一部)**: WinMain 内 0x1f53c の呼出はサンク 0x11650 経由で、
そのリテラルは 0x56004 = **AYGSHELL ord9** であり CEShell ord9 では
なかった (監査スクリプトのサンク帰属に混同があった。ord11/ord12/ord75 の
帰属はリテラル実値で再検証済み)。よって SHGetDesktopFolder の実際の
呼出箇所は別途同定が必要。commctrl ord1 = InitCommonControls (ROM 輸出表で
確認) の直後に呼ばれる AYGSHELL ord9 は引数なし級の初期化呼出とみられる。

### 5.4 SHGetDesktopFolder の実呼出箇所と契約違反の確定

CEShell ord9 の実呼出は 0x45fa8 の1箇所。呼出形: r0 = sp+0x10
(out スロット、未初期化)、戻り値 0 (成功) のときだけ
[sp+0x10] のインタフェースを使い vtable +0xC
(IShellFolder::ParseDisplayName) と +0x8 (Release) を呼ぶ。
現行シムは「0 を返して何も書かない」ため、成功扱いで
未初期化スタック値をインタフェースとして解釈する確定的な
契約違反が成立している。これが第12ランまでのクラッシュの
最有力経路。対策は CEShell シム v4: ord9 は偽 IShellFolder
(ParseDisplayName が空 pidl を返す実装) を書き出して 0、
ord11 はバッファへ空文字列、ord75 はバッファへ有効なパス
(ルート) を書いて TRUE、ord12 は v3 の偽 IMalloc を維持。

### 5.5 第13ラン: CEShell シム v4 で再試行

- v4 実装 (work-jvm/ceshell_stub4.c + build_ceshell_shim4.py、
  shims/CEShell-v4.DLL 2,560B): ord9 は偽 IShellFolder
  (ParseDisplayName が空 pidl を返す) を書出し、ord75 は
  バッファへ L"\\" を書いて TRUE、ord11/ord12 は v3 を踏襲。
  生成コードの逆アセンブルで全件契約どおりと検証済み。
- 環境復旧: セル再起動で QEMU の共有ライブラリ (liblzfse 等) が
  再び消失していたため、他ラインの展開済み .deb 群から必要分を
  work-jvm/qemu-libs/ へ複製し LD_LIBRARY_PATH で供給
  (run_jvm13.sh に組込み)。pristine は開始時 baseline 一致。
- 実行中: dynamic/jvm/sd-jvm13.img (CEShell のみ v4 に差替え、
  他は第12ランと同一構成)。

### 5.6 第13ラン結果: v4 でも同一シグネチャで落下 — CEShell 説は棄却

第13ラン (CEShell v4) は第12ランとバイト単位で同一の例外列
(第1報 PC=8022d690 RA=41b1400c (aygshell.dll+0x400c) BVA=0、
第2報 BVA=000bff08、第3報 RA=00000001 BVA=000bfefc) で落下した。
よって SHGetDesktopFolder の契約違反は主因ではなかった
(当該経路に到達する前に落ちている)。焦点は aygshell シム側へ移る:
RA が示す +0x400c はシムの .reloc セクション内であり、輸出表の
不整合 (呼出先アドレスそのものが壊れている) の可能性を精査する。

### 5.7 第14ラン: aygshell をログ付きシムへ差し替えたらクラッシュが消えた

第14ランは aygshell シムのみを v1 (手組み・全序数が同一 8 バイト
RET0 スタブを共有) からログ付きビルド (コンパイル済み C・序数ごとに
{ord, LR} を .data のリングバッファへ記録、戻り値は v1 と同じ 0) へ
差し替えた (CEShell は v4 のまま)。結果:
- シリアルに Data Abort は **0 件** (第12/13ランは同一シグネチャで落下)
- probe ログ: Phase B で **"Mysaifu JVM" クラスの主ウィンドウが出現**、
  jvm.exe は **EXITCODE=0 で正常終了**
- ただし HELLO_RESULT_EXISTS=0: Hello の実行結果ファイルは生成
  されなかった (ウィンドウタイトルは "\Storage..." で、ランチャ
  画面が開いた形跡。起動引数/クラスパスの与え方が次の課題)
v1 シムの何が致命的だったかは未同定 (候補: 実行された呼出の
いずれかがスタブ共有レイアウトと競合、GetProcAddress 経由の
動的解決、タイミング競合)。AYGL ログの回収で呼出実績を確定する。

### 5.8 第15ランの準備: 起動引数の空白問題を切り分ける probe9

第14ランの "Mysaifu JVM" ウィンドウのタイトルが `"\Storage` で
止まっていたことから、jvm.exe の引数パーサが空白で分割し
`-cp "\Storage Card\jtest"` を壊した可能性が高いと判断。
probe9 (jvm_probe9.c、clang+pelink で新規ビルド、SDU 検証合格) は
B1=従来形 (対照)、クラス群をデバイス FS 上の空白なしパス \JT へ
複製、B2=`-cp \JT Hello` (無引用) を試行し、成功した形で
EntierTest まで進む。ウィンドウ監視も全子孫 (深さ3)・テキスト
256 文字へ拡張した。

### 5.9 第15ラン途中経過: 起動形を変えても管理ウィンドウで即終了

probe9 の B1 (従来形) / B2 (-cp \JT、空白なし) とも結果は同一:
"Mysaifu JVM" 管理ウィンドウ (子に "JVM is running" の static と
SysListView32) が開き、3〜5秒で終了コード 0。結果ファイルは
生成されず。タイトルの `"\Storage` は B2 でも同一のため、
壊れたトークンではなくコマンドライン先頭トークンの表示と判明
(空白説は棄却)。jvm.exe はランチャとして別プロセスへ引き継ぐ
可能性が残るため、セッション終了後の SD 全量と最終ログで
遅延生成の有無を確認する。

### 5.10 第16ランの準備: 終了コードで Java 実行を切り分ける

「JVM は起動し Hello も走るが書込みが全て失敗している」可能性を
切り分けるため、probe10 を用意した: ExitProbe (System.exit(42))、
InfoProbe (user.dir 等を複数パスへ書き exit 43)、結果ファイルの
内容ダンプ機能を追加。クラスは Mysaifu 自身の rt.jar を
bootclasspath に ECJ で v48 コンパイル。SDU 検証合格。

### 5.11 第16ラン結果: Java アプリは実行されていないと確定

probe10 の結果 (Data Abort 0件、PROBE10_DONE 到達):
- ExitProbe (System.exit(42)): jvm.exe の終了コードは **0**
  → アプリは実行されていない (42 にならない)
- InfoProbe (exit 43 + 複数パス書込み): 終了コード 0、ファイル無し
- Hello: 終了コード 0、ファイル無し
→ `-cp <dir> <Class>` 形式では jvm.exe は管理ウィンドウを開いて
終了するだけであり、この起動形が誤りと確定。残る候補は
(a) .mysaifujvm 定義ファイルを引数に渡す (b) -jar (c) .class
ファイルパスを引数に渡す、の3形。

### 5.12 静的解析: 起動文法の確定と残る疑問

jvm.exe の WinMain は自窓へメッセージ 0x8002 (lParam=lpCmdLine) を
送り、WndProc が定義構造体へ解析する。先頭フィールドが
'-Xconfig ' (9文字) で始まれば残りをファイルパスとして読み込み
内容を再解析する。定義パーサ 0x4d2a4 は '-cp ' (4文字) /
'-classpath ' (11文字) / '-jar ' (5文字、パスを +0x204 へ格納し
+0x832 にフラグ) / '-Xbootclasspath:' (16文字) を受理する。
よって -cp 形自体は文法上有効で、解析成功後に JVM 起動へ進む。
残る疑問は「起動した JVM が即終了する理由」で、コンソール表示
(例外表示) を画面で直接読むため連続撮影ランを行う。

### 5.13 根本原因の確定: コマンドラインに exe パスを含めたのが誤り

第17ラン (連続撮影) で Mysaifu JVM 管理ウィンドウの JVM
プロパティ表示を撮影した (dynamic/jvm/shots/jvm17-w22.png):
- Class name: `"\Storage` (コマンドライン先頭トークン)
- Command line: `"\Storage Card\MysaifuJVM\jre\bin\jvm.exe"
  -cp \JT Hello` (渡した文字列そのまま)
- Classpath: `\My Documents` (既定値。-cp が適用されていない)
- Current directory: `\` / Max heap size: 2MB

すなわち Mysaifu のパーサは lpCmdLine の先頭トークンをクラス名と
解釈する。CE の CreateProcessW は lpApplicationName を別に与えても
lpCommandLine をそのまま子へ渡すため、exe パス込みの文字列を
渡していた probe 側が文法を壊していた。修正は lpCommandLine を
`-cp \JT ExitProbe` のように引数部分のみにすること。

### 5.14 第18ラン: クラス解釈は正常化、書込み経路が残件

probe11 (引数のみのコマンドライン) で決定的に改善:
- 管理ウィンドウのステータスに "Initializing" / "Initializing GC"
  が現れ、アプリ窓のタイトルが **ExitProbe / InfoProbe / Hello**
  と正しいクラス名になった
- プロパティ表示 (shots/jvm18-w14.png): Class name=InfoProbe、
  **Classpath=\JT**、Current directory=\、Max heap=2MB、
  "JVM is running"
- しかし終了コードは全て 0 (System.exit のコードは Mysaifu の
  プロセス終了コードへ伝播しないとみられる。第16ランの
  「終了コード 0 = 未実行」の解釈はこの点で訂正する)、
  結果ファイルは SD 全域にも存在しない
→ 残件は「Java からのファイル書込みが成立するか」に絞られた。
生存時間で成否を測る SleepProbe / CondProbe で切り分ける。

### 5.15 第19ラン: main は完走していない

probe12 の結果: SleepProbe (main で 25 秒 sleep) でも JVM
インスタンスは "JVM is running" 表示後 ~3 秒で終了 (ELAPSED
14.1 秒は起動の遅さを含む)。CondProbe/Hello も同様に 1〜3 秒。
→ クラスは見つかり JVM は起動するが、メインスレッドが即死して
いる。コンソール表示 (例外) を読むのが決定打になるため、
アプリ窓を前面化する probe13 + 撮影ランで臨む。

### 5.16 コンソール出力の回収手段: -Xlogfile

jvm.exe の文字列から '-Xconsole ' と '-Xlogfile:' オプションを
発見 (構築テンプレート ' -Xlogfile:"%s"'、エラー文 'Failed to
open logfile')。JVM のコンソール出力 (例外トレース + "JVM exit")
をファイルへ書き出せるため、probe14 で
-Xlogfile:\JT\jvm_console_t.log を付けて ThrowProbe を起動し、
例外の実文を回収する。

### 5.17 真因: SocketPermission の静的初期化で JVM が死ぬ

第22ランでコンソールログ (UTF-16) の回収に成功。内容:
```
java.lang.ExceptionInInitializerError
    at java.lang.ClassLoader.getSystemClassLoader(ClassLoader.java:791)
    at java.lang.VMMainThread$1.run(VMMainThread.java:94)
    at java.lang.VMThread.run(VMThread.java:121)
Caused by: java.lang.ExceptionInInitializerError
    at java.net.SocketPermission.setHostPort(SocketPermission.java:271)
    at java.net.SocketPermission.<init>(...)
```
すなわち JVM は起動しメインクラスへ向かうが、システムクラス
ローダの初期化中に java.net.SocketPermission の <clinit> が
例外を投げて VMMainThread が死ぬ。これが全アプリ共通の
即死パターンだった。根本原因 (最内側の Caused by) はダンプ
上限 800 バイトで切れたため、上限を広げて全量を回収する。

### 5.18 根本原因の全容 (コンソールログ全文)

```
Caused by: java.lang.UnsatisfiedLinkError: Native library `javanet'
not found (as file `javanet') in gnu.classpath.boot.library.path
and java.library.path
   at java.lang.Runtime.loadLibrary(Runtime.java:763)
   at java.net.VMInetAddress.<clinit>(VMInetAddress.java:50)
   at java.net.InetAddress.<clinit>(InetAddress.java:77)
   at java.net.SocketPermission.setHostPort(SocketPermission.java:271)
   at gnu.java.security.PolicyFile.parse (java.policy の
   "localhost:1024-" listen 項目の構築)
   at java.lang.ClassLoader.getSystemClassLoader
```
JVM のネイティブライブラリ探索パスに javanet.dll のある
jre\bin が含まれておらず、ポリシー初期化で必ず落ちる。
対策候補: -Djava.library.path の指定、DLL の探索先への配置。

### 5.19 -D では不発。探索パスの散布実験へ

第24ラン: -Djava.library.path=\JT (DLL 複製込み) と
-Djava.library.path="jre\bin" (引用形) はいずれも同一の
UnsatisfiedLinkError で不発。レジストリキー
HKLM\Software\Mysaifu\Mysaifu JVM には DefaultBootClassPath /
DefaultClassPath の値があり (CAB が書く)、不在時の既定値が
探索パスの元とみられる。次は候補ディレクトリ群 (ルート、
\MysaifuJVM\bin、\Program Files\Mysaifu JVM\bin、\Windows、
SD ルート等) へ DLL 一式を散布し、エラーの変化で探索先を特定する。

### 5.20 散布実験は不発。次は「拡張子なし」ファイル名

第25ラン (probe18): javanet.dll 等を \ / \Windows /
\Program Files\Mysaifu JVM\bin / \MysaifuJVM\bin / SD ルート /
\Storage Card\MysaifuJVM\bin / \JT の全てへ配置しても
コンソールは同一の UnsatisfiedLinkError (SCATTER_* は全て 1 =
複製成功)。エラーメッセージの "(as file `javanet')" の通り、
探索ファイル名が拡張子なし `javanet` そのものの可能性が高い。
次ランで拡張子なしの複製を試す。なお第25ランの probe は
ランタイム再起動前に完走していた (PROBE18_DONE を SD から回収)。

### 5.21 拡張子なしも不発。探索は Runtime.class (Java 側) と確定

第26ラン: 拡張子なし複製 (\JT、jre\bin、\) も不発。
エラー文字列は rt.jar の java/lang/Runtime.class 内にあり、
探索は boot.library.path と java.library.path の各要素+
mapLibraryName で行われる。残候補は相対形 \bin と
別ホーム形 \MysaifuJVM\jre\bin 等で、散布第2弾で検証する。

### 5.22 散布第2弾も不発。CAB レイアウト再現へ

第27ラン: \bin、\MysaifuJVM\jre\bin 等への散布も不発。
残る本命はレイアウトそのもの: CAB の実配置は「インストール
ルートに jvm.exe と全 DLL が同居し、lib\rt.jar が直下」という
形で、当ラインの jre\bin / jre\lib 分離とは異なる。ライブラリ
探索が exe 位置基準なら、この再現で通るはず。第28ランで
SD 上とデバイス FS 上 (\Program Files\Mysaifu JVM) の両方に
CAB レイアウトを再現して起動する。

### 5.23 レプリカ起動: GC 初期化で滞留 (未決着)

第28ラン: SD レプリカ (R1) と PF レプリカ (R2) はどちらも
アプリ窓 "ThrowProbe" + "Initializing GC" 表示のまま 75〜84 秒
滞留し、probe が終了させた (コンソールは BOM のみ、例外なし)。
jre レイアウトでは通過していた GC 初期化で止まる点が新しい。
負荷による遅延か真の滞留かは未分離 (次ランで監視時間を延長)。
副次: PF への rt.jar 複製は失敗していた (PF_RT_EXISTS=0) のに
R2 も GC 初期化までは到達した。

### 5.24 レプリカは GC 初期化で真に滞留

第29ラン R1 (SD レプリカ、監視 300 秒): "Initializing GC" のまま
357 秒滞留し probe が終了。コンソールは BOM のみ。レイアウト
変更は本筋ではないと判断し、元の問題へ戻る: Java 層の探索が
全配置で失敗するのは、javanet.dll 自体の Win32 依存不足で
LoadLibrary が落ちている可能性 (エラー文は「見つからない」に
見える)。javanet.dll の輸入を検証する。

### 5.25 真因の確定: iphlpapi.dll は XIP2 にのみ存在する

javanet.dll の輸入は libwce/COREDLL/classpath/WS2/iphlpapi/
native-lib。WS2 は本体 XIP にあり必要14関数を全て輸出するが、
**iphlpapi.dll は XIP2 (工場診断用バンク) にのみ存在し、通常
起動のシステムには無い** (reports/nonfile-regions.md の
「XIP2 にのみある22件」にも一致)。よって javanet.dll の
LoadLibrary は置き場所によらず依存解決で失敗し、Java 層には
「javanet が見つからない」と見えていた。散布が全て不発だった
理由もこれで説明がつく。対策: GetAdaptersInfo (javanet が
必要とする唯一の関数) を実装する iphlpapi.dll シムを
jre\bin (javanet.dll と同居) へ置く。

### 5.26 完全突破 (第30ラン): Hello World 実行、EntierTest 到達

iphlpapi.dll シムを jre\bin へ追加した第30ランで全てが通った:
- ThrowProbe: コンソールに自前の RuntimeException
  (THROWPROBE_MARKER) → main 実行を確認
- SleepProbe: 25 秒 sleep を完走 (ELAPSED 32.2 秒)、ログ空
- CondProbe: cond_result.txt に "COND_OK" を書込み
- **Hello: hello_result.txt (113B) に HELLO_OK + プロパティ
  (java.version=1.6、java.vendor=Mysaifu、os.name=Windows CE)**
- **EntierTest も実行され、entier_result.txt (198B) を生成**:
  TEST_START → LOAD_FAIL (UnsatisfiedLinkError: `edjdb' not
  found)。edjdb は ROM モジュールとしては存在するが、JVM の
  ライブラリ探索はファイルとして jre\bin 等を探すため、
  ファイルとして配置すれば native ゲッタ呼出まで届く見込み。
  なお javanet が jre\bin で見つかったことから、ライブラリ
  探索パスには jre\bin が含まれていたと確定 (不発の原因は
  徹頭徹尾 iphlpapi.dll の不在だった)。

### 5.27 edjdb のファイル化: CopyFile は不可、メモリイメージ採取へ

第32ラン: \Windows\edjdb.dll への CopyFileW は GLE=2 で失敗
(ROM モジュールはファイル表に無いためファイルとして見えない)。
一方 §3 の実績どおり名前指定 LoadLibraryW では読める。次は
probe 内で LoadLibraryW("edjdb.dll") してモジュールのメモリ
イメージ (SizeOfImage 分) をそのままファイル化し jre\bin へ
置く方法を試す (再配置の二重適用で壊れる可能性はあるが、
成立すれば EntierTest の native ゲッタまで届く)。

### 5.28 次の実験: ROM モジュールを先行ロードして名前解決させる

第33ラン: probe 内のメモリイメージ読み取りは Data Abort で
失敗 (XIP モジュールのヘッダページはユーザ空間にマップ
されない)。代案: CE の DLL は共有領域にシステム全体で同じ
VA で常駐するため、probe が先に LoadLibraryW("edjdb.dll")
で ROM モジュールを常駐させておけば、JVM の loadLibrary が
名前で既存モジュールを返す可能性がある。第34ランで検証。
不発なら輸出59件のフォワーダ DLL (ROM 実行 VA への
トランポリン) を構築する。輸出 RVA は flat bin から全件抽出済み
(ゲッタ4件: 0x1780/0x1788/0x1790/0x1798)。

### 5.29 完全達成 (第34ラン): edjdb の native ゲッタ呼出に成功

probe が先行して LoadLibraryW("edjdb.dll") で ROM モジュールを
常駐させた状態で EntierTest を実行した結果 (entier_result.txt):
```
TEST_START path=\Storage Card\entier_result.txt
LOAD_OK
jniGetMemoryLimitSizeMax=1048576
jniGetCOMPBufferNumberDef=8
jniGetFTSTrieBufferDef=34
jniGetFTSIndexBufferDef=34
TEST_DONE
```
**定数ゲッタ4件すべてが §1 の静的同定値と一致** (1048576 / 8 /
34 / 34)。JVM の loadLibrary は、モジュールが名前で常駐して
いればそれを返すため、ファイルとして存在しない ROM
モジュールでも JNI 層がそのまま使えることが実証された。
EDJDB_HANDLE=0x84dceae0 (ROM モジュールのハンドルはカーネル
側ポインタで、ユーザ空間から参照してはならない。第33ランで
ヘッダ読み取りが Data Abort になった理由もこれで確定)。

## 6. 継続ラインの総括 (第12〜34ラン)

前任の到達点 (jvm.exe のロード・起動開始、実行段で
Application Error) から継続し、以下を順に解消して
**Hello World の Java 実行と edjdb の native 呼出まで到達**した:

1. **起動時クラッシュ (0xC00000FD)**: CEShell 側の契約違反説は
   v3/v4 シム (ROM 輸出表から SHGetDesktopFolder /
   SHGetMalloc / SHGetPathFromIDList / SHGetDocumentsFolder と
   同定し契約を実装) でも同一シグネチャで再現し棄却。
   aygshell シムを v1 (手組み・全序数が同一スタブを共有) から
   コンパイル済み C のログ付きビルドへ差し替えると消失した
   (機構の同定までは至っていない。差分はスタブ実装・.data
   サイズ・再配置数・輸出アドレスの相異)。
2. **起動引数**: CE の CreateProcessW は lpCommandLine を
   そのまま渡すため、exe パス込みの文字列は Mysaifu の
   パーサ (先頭トークン=クラス名) を壊す。引数部分のみを
   渡す形に直して解決 (管理ウィンドウのプロパティ表示で実証)。
3. **JVM の即死**: コンソールログ (-Xlogfile) で
   UnsatisfiedLinkError `javanet' を回収。真因は javanet.dll
   の依存 **iphlpapi.dll が通常バンクに存在しない** (XIP2 のみ)
   ことで、GetAdaptersInfo を返すシム (ERROR_NO_DATA) を
   jre\bin へ置いて解決。ライブラリ探索パス自体は jre\bin を
   含んでいた。
4. **edjdb のロード**: ファイルとして存在しない ROM
   モジュールは、名前で先行ロードして常駐させれば JVM の
   loadLibrary が解決する (上記 5.29)。

副次成果: CEShell 輸出の序数対応表 (ROM 実解析)、Mysaifu の
起動文法 (-cp/-classpath/-jar/-Xbootclasspath:/-Xconfig/
-Xlogfile: の各ハンドラ)、JVM コンソールのファイル回収手法、
管理ウィンドウのプロパティ表示による内部状態の可視化。

未達・残件:
- 本格運用には java.sql 入りプロファイルと EntierMessage
  クラスの自作が別途必要 (§1.4 のまま。今回の到達確認は
  定数ゲッタ4件まで)。
- レプリカ (CAB) レイアウトでは GC 初期化で滞留する現象を
  観測したが未追求 (jre レイアウトで実用上問題なし)。
- aygshell v1 シムで落ちる機構そのものは未同定。
- edjdb の先行ロードは probe (Update.exe 文脈) からの実施。
  実運用では辞書アプリ等の常駐側から名前でロードする形が
  想定される (JVM と同一プロセスである必要はないことは
  第34ランで実証済み)。

## 7. 本格運用化 (2026-11-27、JVM 本格運用化ライン)

§6 の残件2点 (java.sql 入りプロファイル、EntierMessage 自作) と、
定数ゲッタより先の到達確認を処理する。作業は work-jvm/、
ゲストは自ライン専用 (タグ jvm35 以降)。pristine は開始時
sha256 が baseline と一致。

### 7.1 java.sql の所在 — rt.jar に既に含まれていた (実測)

前ラインが配置した Mysaifu の rt.jar (全7,862エントリ) を
実測したところ、**java/sql/ は30エントリ既に存在**する
(SQLException、DriverManager、Connection、Statement、
PreparedStatement、ResultSet、Types 等の一式。javax/sql/ も
存在)。したがって「java.sql 入りプロファイル」の実体は
新規入手ではなく、(i) この事実の確認と、(ii) 後述の
EntierMessage が返す SQLException が Mysaifu 上で実際に
ロード・リンク・送出できるかの実動確認である、と整理した。

なお §1.4 の記述には訂正が要る: rt.jar 実物の
java.sql.SQLException のコンストラクタは
(String,String,int) / (String,String) / (String) / () の
4つのみで、§1.4 が記した (int,String,String) という形は
**存在しない**。7.2 のとおり、あのシグネチャは
コンストラクタではなく EntierMessage 側の静的メソッドの
ものだった (DLL が SQLException を直接生成することはない)。

### 7.2 EntierMessage の要求形 — 静的解析で確定

edjdb.dll 内で EntierMessage を参照するのは単一のヘルパ
(RVA 0x15c0) のみ (クラス名・シグネチャ文字列へのリテラル
参照は各1件のみ)。ヘルパの動作を全復元した:

1. FindClass("jp/co/hitachi_solutions/entier/EntierMessage")
2. GetStaticMethodID(clazz, name, "(ILjava/lang/String;Ljava/lang/String;)Ljava/sql/SQLException;")
   — name は呼出元が渡す文字列で、実在の呼出元3件
   (RVA 0x1a98 / 0x1b5c / 0x5524) が渡すのは
   **"KFWJ00100" と "KFWJ00101"** の2種のみ。
3. CallStaticObjectMethod(clazz, mid, int, jstring, NewStringUTF(char*))
   で SQLException を得て、呼出元が JNI Throw で投げる。

すなわち EntierMessage に必要な形は
`public static java.sql.SQLException KFWJ00100(int, String, String)` と
`public static java.sql.SQLException KFWJ00101(int, String, String)`
の2メソッドのみ。SQLException の生成は EntierMessage 側の
責務であり、(int,String,String) コンストラクタ不在は障壁に
ならない。第1文字列の実例は "''" / "*" / UTF-16LE テキスト
(バイト列→String 変換ヘルパ 0x1670 経由)、第2文字列は
"R3002"/"R3003"/"R3004"。エラーの主経路はもう一つのヘルパ
(RVA 0x19ec) で、エンジン (edwecli) のエラー情報を取得して
上記ファクトリへ渡す。

副次: OOM 送出ヘルパ (RVA 0x17a0) は
FindClass("java/lang/OutOfMemoryError") + ThrowNew
("KFWJ00800-E Memory allocation failed.") で、呼出元19件。

### 7.3 定数ゲッタより先の JNI シグネチャ復元 (静的)

JNI 短縮名バインディングは名前のみで解決されるため、Java 側
宣言はネイティブが実際に読む引数スロットと一致させる必要が
ある。主要輸出を逆アセンブルで全読し、次を確定した
(詳細な根拠は work-jvm/ の解析メモと本節の実施結果):

- jniAllocBuffer(int) -> long: malloc ラッパ。失敗時は OOM。
- jniFreeBuffer(long): 低位ワードを free。
- jniCopyDataJavaToNative(byte[], int): 配列全長を GetByteArrayRegion
  でネイティブアドレス (int) へ複写。
- jniCopyDataNativeToJava(int, int, byte[]): SetByteArrayRegion で
  ネイティブアドレスから長さ分を配列へ複写。
- ctlStartSystem(String, int[], Object, Object, Object, Object) -> int:
  第1引数は String→UTF-16 変換されエンジンの
  SQLStartSystem(path, 構造体) へ。int[] は15要素以上の
  パラメータ配列 (要素0→+0x08 既定 0xC00、要素13 は 'Y'/'N'
  フラグ化される等、0 の要素には既定値)。4つの Object は
  m_* フィールドを持つ情報オブジェクトを変換するもので、
  全て null 可 (null なら構造体フィールドは 0)。成功時 0、
  失敗時は KFWJ00100 経由で SQLException を送出 (関数内の
  送出地点 RVA 0x5524、文字列実引数は "*" と "R3002")。
- ctlEndSystem(String, int[]) -> int: 第1引数は本ビルドでは
  未使用。第2引数の int[] から部分構造体を作り SQLEndSystem
  を呼ぶ。成功時 0、失敗時はエラー送出ヘルパ経由。
- ctlGetSystemVersion(String, int) -> byte[]: SQLGetSystemInfo
  (文字列→UTF-16 変換した第1引数、第2引数、0x84 バイト級の
  出力構造体) の先頭16バイトを byte[16] で返す。失敗時は
  エラー送出ヘルパ (0x19ec) 経由で SQLException。
- ctlGetSystemEncoding(String, int) -> int: 同構造体の
  +0x12 バイト。ctlGetSystemEndian(String, int) -> int: +0x13
  バイト。(TaskModel/CreatedDate/FormatCode は同型とみられる
  が未読 — 未達として明記する)
- ctlConnect(String, String, String, int[], int[], int, String,
  Object, Object, int, int) -> long: 引数スロット全11個を
  特定した。第1〜3・第7引数が String (UTF-16 変換、第1引数は
  非null 必須だが変換値自体は本ビルドではエンジンへ渡され
  ない)、第4・5引数は int[] (null 可、第5引数の要素が接続
  構造体を埋める)、第6・第10引数は未使用スロット、第8・9
  引数は情報 Object (null 可)、第11引数は接続ハンドル
  構造体の +8 へ格納される int。内部で SQLAllocConnect →
  SQLConnect(ハンドル, 第7文字列, 第2文字列, 第3文字列,
  構造体)。戻り値は接続ハンドルを long 化したもの
  (失敗時は例外送出、それ以外でも -1 を返す経路あり)。
- ctlAllocStatement(long) -> int: 接続ハンドルから文ハンドル
  (16ビット符号拡張) を得る。失敗時は例外送出。
- ctlDisconnect(int): ハンドルを渡し、結果が 0 でなければ
  例外送出。

### 7.4 EntierMessage / EntierJniCall の自作 (クリーンルーム)

7.2 の要求形に基づき、Java 側を自作した (work-jvm/src/):

- `jp/co/hitachi_solutions/entier/EntierMessage.java`:
  静的メソッド KFWJ00100 / KFWJ00101 (int, String, String)
  -> SQLException を実装。引数の対応付け (int をベンダコード、
  第2文字列を SQLState、メッセージ文は引数から自前で組成) は
  本再構築の設計であり、ファーム由来の文言・データは含まない
  (ネイティブが渡す "R3002" 等は実行時値であり実装には
  埋め込んでいない)。
- `jp/co/hitachi_solutions/entier/EntierJniCall.java`:
  既存の定数ゲッタ4件に、7.3 で確定した宣言 (バッファ系4件、
  ctlStartSystem / ctlEndSystem、ctlGetSystemVersion /
  Encoding / Endian、ctlConnect / ctlAllocStatement /
  ctlDisconnect) を追加。
- `EntierTest2.java` (テスト本体): ロード → ゲッタ確認 →
  バッファ往復 (alloc/copy/free) → 起動前の
  ctlGetSystemVersion (エラー経路の踏襲) → ctlStartSystem
  (SD 上の作業ディレクトリ) → 起動後の system info 群 →
  ctlConnect (候補3件) → ctlAllocStatement / ctlDisconnect →
  ctlEndSystem。各段を entier_result2.txt へ逐次 flush する。

コンパイルは前ラインの方式 (ecj で Mysaifu の rt.jar を
bootclasspath に指定、クラスファイル版数は 46 へ調整) で
行い、sdroot/jtest/ へ配置した。ゲスト実行は第35ラン:
SDU entry0 = jvm_probe26.exe (probe25 を改変し、ステージング
対象に EntierTest2 / EntierMessage を追加、EntierTest2 の
ウォッチは 300 秒)。SD イメージは sd-jvm35.img
(sd-jvm34.img を複写し fatadd で SDU とクラスを差し替え。
なお fatadd のディレクトリ拡張パスには末尾マーカー以降の
空きスロットを使えない欠陥があり、EntierMessage.class の
追加は専用スクリプト work-jvm/fatadd_manual.py で行った。
SFN エイリアス ENTIER~1.CLA の衝突も ENTIER~2.CLA へ修正)。
ブート前の確認: pristine 実サイズ 8,589,934,592 バイト、
オーバーレイの virtual size も同値、SD は 67,108,864
バイトで不変。

### 7.5 第35・36ランの失敗と切り分け (SD イメージのディレクトリ破損)

第35ラン (sd-jvm35.img) ではゲストが SDU を受理せず、画面に
「SH_DIC_UPDATE_V370_AJ2.SDU データが破損しています」の
ダイアログ、シリアルには `Found [...] Version=3` (検証器の
失敗コード3) が出た。切り分けの結果:

- SDU のバイト列自体は無罪: 第36ランで run34 の SDU と
  バイト同一のもの (ビルダは決定論的で sha 一致) を連続
  配置で入れても Version=3 のままだった。sdu_tool の検証は
  両者とも合格する。
- 原因はホスト側の FAT 編集ツール fatadd.py の delete/add
  サイクルによるディレクトリ破損だった。sd-jvm35 の実測:
  ルートに幽霊 LFN エントリ (seq=3) が残り jvm_probe.txt の
  LFN が喪失、jtest では SFN エイリアス ENTIER~1CLA が
  EntierTest と EntierTest2 で衝突、entier ディレクトリの
  チェーンには拡張パスの暴走で約1,170クラスタが連結されて
  いた。緩い Python リーダでは読めても、ゲストの検証器は
  この状態を正常に処理できない。
- 対策 (sd-jvm37.img): sd-jvm34.img から作り直し、編集は
  レイアウト保存型の外科的操作のみとした (work-jvm/
  build_sd37.py)。SDU は既存チェーンへ in-place 上書きし
  サイズ欄のみ変更、EntierJniCall はチェーンへ2クラスタ
  連結して拡大、EntierTest2 は ExitProbe の3スロットを
  引き継ぎ、EntierMessage は entier の END スロットへ
  追加 (エイリアスは ENTIER~2CLA で衝突回避)。全数照合で
  変更はこの4ファイルのみ、クラスタ二重所有 0 件を確認。

### 7.6 第37ラン: SDU 受理、EntierTest2 はバッファ往復の第2段で Data Abort

sd-jvm37.img ではシリアルに `Found [...] Version=3700` が
出て SDU が受理され、probe26 が完走経路に入った。Hello は
従来どおり成功。EntierTest2 は TEST2_START → LOAD_OK →
ゲッタ一致 (1048576) → **BUF_ALLOC addr=0xc1bc0
(jniAllocBuffer(64) 成功)** まで進んだが、その先で
jvm.exe が Data Abort で死亡した (シリアル:
`PC=40058168 (coredll.dll+0x48168) RA=41911874
(edjdb.dll+0x1874) BVA=00000018`)。

RA は jniCopyDataNativeToJava (RVA 0x1848) の
SetByteArrayRegion 呼出の戻り先であり、BVA=0x18 は
NULL+0x18 の参照である。再逆アセンブルで当該関数の
引数読みを精査したところ、**真のシグネチャは
(long addr, int len, byte[] out)** であった。r2/r3 の
long アドレスの低位ワードをバッファに使い、長さは
スタック第1引数、配列はスタック第2引数から読む。
§7.3 の復元 (int, int, byte[]) は誤りで、(int) 宣言で
呼んだため引数が1スロットずれ、長さとして配列ハンドルを、
配列としてスタックのゴミを渡したことが墜落の原因である。
対の jniCopyDataJavaToNative も (byte[], long) が正しい
(こちらは r3=低位ワードのみ使うため (byte[], int) 宣言
でも偶然動作した)。§7.3 の該当2件は本節で訂正する。
なお ctlStartSystem (Object×4) と ctlConnect の
スタック引数配置はフレーム計算 (push 9 + sub 分) で
再検証し、従来復元の正しさを確認した。ctlAllocStatement /
ctlDisconnect は低位ワードのみ使用で宣言に問題なし。

修正した EntierJniCall / EntierTest2 (long 化 + 往復の
中間ログ BUF_J2N_OK 追加) を sd-jvm38.img に載せて
第38ランで再試行する。副次観察: 第37ランでは適用後に
ゲストが再起動を繰り返し、3回目のブートでは初期化
プロンプト上に「データが破損しています」ダイアログが
出た (シリアルの走査結果は Version=3700 のまま。SD 上の
SDU バイト列は無改変だった)。適用済み SDU の再提示時の
シェル表示仕様とみられるが、機構の同定までは未達。

### 7.7 第38ラン: 往復成功、EntierMessage 機構の実動証明、Start は -959

long 化した宣言で再試行した結果 (entier_result2.txt):

- BUF_J2N_OK / **BUF_ROUNDTRIP_OK** / BUF_FREE_OK:
  バッファ往復 (alloc→Java→Native 複写→Native→Java
  複写→照合→解放) が全段成功。シグネチャ訂正を実動で証明。
- **EntierMessage の実動証明**: 起動前の
  ctlGetSystemVersion(null, 0) がエンジンエラー経路
  (0x19ec → 0x15c0) を踏み、自作 EntierMessage の
  KFWJ00100 が生成した java.sql.SQLException が Java 側へ
  投げられ、テストが捕捉して code=-317 / state=R3002 /
  自作メッセージ文を読み出せた。**EntierMessage の要求形
  (静的ファクトリ2件) と自作実装は実動で正しい**。
  あわせて java.sql は Mysaifu 付属 rt.jar のもので足り、
  別プロファイルの用意は不要と確定した (任務1の決着)。
- ctlStartSystem は失敗: 空ディレクトリ
  \Storage Card\entier_sys (Java から mkdir 成功) に対し
  パラメータ NULL で rc=**-959** の SQLException
  (KFWJ00100, detail="*", reason=R3002 — RVA 0x5524 の
  直接送出経路)。末尾バックスラッシュ付きも同じ -959。
  -959 の意味はエンジン側のコードで未同定。候補は
  (a) パラメータ構造体 NULL の拒否、(b) システム
  ディレクトリに必要なファイルの不在、(c) パス形式。
  第39ランで開始マトリクス (パラメータ int[15]=既定値化、
  ディレクトリ事前作成の有無、パス変種) を試す。

### 7.8 第39・40ラン: -959 の切り分けと実システムでの -1890

第39ラン (開始マトリクス): SD 上の空ディレクトリへの
開始は、パラメータ有無・ディレクトリ事前作成の有無・
末尾バックスラッシュの有無によらず**全て -959**。
パラメータ/パス形式/事前作成は原因ではないと確定した。

製品の出荷設定 EntierOptionFile.dat (hidden-routes-3 で
実読) によれば、DAL のシステムディレクトリは
**DirectoryName=NAND\SHARP\EDDIR**、UserID=ENTIER。
第40ランでこの実システムへ開始を試した結果:

- "NAND\SHARP\EDDIR" (出荷表記そのまま) → **-1890**
  (パラメータ有無によらず)。-959 とは別のコードであり、
  エンジンが実システムを認識した先で失敗している。
- 先頭バックスラッシュ付き ("\NAND\SHARP\EDDIR" 等) は
  -959 (見つからない扱い)。

-1890 の候補は「当該システムは既に起動済み」(ゲストの
シェルの DAL が同じシステムを起動している) が最有力。
第41ランでは、開始失敗を前提に GetSystemVersion と
ctlConnect (UserID=ENTIER) が開始なしで通るかを試す。

### 7.9 第41・42ラン: 実システムの情報取得は開始なしで成功、セッション確立が障壁

第41ランで、開始に失敗した状態のまま実システムへ
問い合わせたところ、情報系 API が動作した:

- **ctlGetSystemVersion("NAND\SHARP\EDDIR", 0) が成功**し、
  16バイト "0.3-03" (UTF-16LE、空白パディング) を返した。
  製品の実 Entier システムのバージョンを Java API 経由で
  取得できた。
- 第42ランで再現し、さらに **ctlGetSystemEndian(path, 0) = 1**、
  **ctlGetSystemEncoding(path, 0) = 2** も取得できた。
  (パスが NULL の場合は -317 で、パス指定が必須。)
- 一方セッション系は確立できなかった:
  ctlConnect は DB 名の候補全てで **-727**、
  ctlEndSystem も **-727**。-727 は「自プロセスで
  システムが開始されていない」ことを示すコードと
  解釈できる (開始できていない以上、接続も終了も
  できない点で一貫)。
  ctlStartSystem の -1890 は EndSystem を挟んでも不変で、
  自プロセスの残留状態が原因ではない。

### 7.10 本格運用化の総括

任務ごとの到達:

1. **java.sql 入りプロファイル — 決着 (用意は不要だった)**。
   Mysaifu 付属 rt.jar に java.sql 一式 (30エントリ) が
   既に含まれており、それで足りた。§1.4 の
   「(int, String, String) コンストラクタが必要」という
   記述は誤りで、当該シグネチャは EntierMessage の
   静的メソッド (次項) のものだった。
2. **EntierMessage の自作 — 完了し実動証明済み**。
   要求形は `public static SQLException KFWJ00100(int,
   String, String)` と `KFWJ00101(int, String, String)`
   (edjdb のヘルパ RVA 0x15c0 が GetStaticMethodID で
   引き、返された例外を Throw する)。クリーンルームで
   実装し (work-jvm/src/)、ゲストでエンジンエラー時に
   自作メソッドが生成した SQLException が Java 側へ
   投げられ、コード/SQLState/メッセージを読み出せる
   ことを実証した (観測コード: -317, -727, -959, -1890)。
3. **定数ゲッタより先の処理 — 部分到達**。
   到達したもの: (a) ネイティブバッファの確保・双方向
   複写・解放の往復 (jniAllocBuffer / jniCopyData
   JavaToNative / NativeToJava / jniFreeBuffer)。
   (b) **製品の実 Entier システム (NAND\SHARP\EDDIR)
   に対するシステム情報取得** — バージョン "0.3-03"、
   エンディアン 1、エンコーディング 2 を Java API
   経由で取得 (開始不要の情報面は完全に動作)。
   到達できなかったもの: 接続セッションの確立
   (ctlStartSystem → -1890、ctlConnect → -727) と、
   その先の文実行・検索。
   **障壁の所在**: エンジン (edwecli) のシステム開始
   セマンティクスに局在する。切り分け済みの無罪項目:
   JVM と JNI バインディング (同経路の他呼出は成功)、
   EntierMessage と java.sql (例外経路は完全動作)、
   パス表記 (出荷表記でのみ -1890 に変化し実システム
   認識を確認)、パラメータ構造体の有無、ディレクトリの
   事前作成。-1890 のエンジン内部での正確な意味は
   未同定 (候補: 他プロセス (シェルの DAL) が開始済みの
   システム環境エリアに対する排他/不一致。環境エリアは
   共有メモリ方式で e_f_sys_omm_getarea 等が実在)。
   追加の同定には、DAL がシステムを開始していない
   ブート文脈での開始試行か、edwecli の開始経路の
   完全な静的読解が必要。
4. 副次成果: §7.3 のシグネチャ復元2件を実動で訂正
   (jniCopyData 系は long アドレス)。SD イメージ編集で
   fatadd.py の delete/add がディレクトリを破損させる
   欠陥を同定し、レイアウト保存型の構築手順
   (work-jvm/build_sd37.py 系) を確立した。第42ランの
   証拠は work-jvm/entier_result42.txt / probe42_log.txt、
   最終構成の SD は dynamic/jvm/sd-jvm42.img。
   なお本ラインの Java コンパイルには Temurin JRE 8 を
   取得して ecj を駆動した (ホストに Java が無かったため。
   取得物は work-jvm/jdk8u514-b01-jre/、再取得可能)。

## 8. -1890 突破ライン (2026-11-27、JVM -1890 ライン)

§7 の残件は1点のみ: 製品の実 Entier システム
(NAND\SHARP\EDDIR) に対する ctlStartSystem が -1890 を
返し、セッション確立 (ctlConnect 以降) に届いていない。
本ラインの任務は (1) 静的: edwecli の開始経路を完全読解し
-1890 の発生源と開始成功条件を同定する、(2) 動的: シェルの
DAL が開始していない文脈での開始試行、(3) 到達目標:
ctlStartSystem 成功 → ctlConnect 成功 → 文実行/検索を
少なくとも1件。

着手時の確認 (2026-11-27): pristine eMMC の sha256 は
baseline と一致。作業ディスク空き 88G (自ラインの大きな
再生成可能ファイルは証拠 SD イメージのみで保全対象、
整理不要と判断)。解析対象の edwecli 抽出物は
extract-meta/tranche3/xip/edwecli.dll.flat.bin
(1,331,200 バイト、仮想基底 0x41930000、ファイル
オフセット=RVA) を用いる。

### 8.1 静的: -1890 の発生源を同定 (決着)

呼出連鎖を全読した。edjdb の JNI ctlStartSystem
(edjdb RVA 0x5170) は int[] から 0x80 バイトのパラメータ
構造体を構築し e_rdb_SQLStartSystem を呼ぶ。結果が負なら
生コードのまま例外化する。つまり -1890 は edwecli の
SQLStartSystem の戻り値そのものである。

e_rdb_SQLStartSystem (edwecli RVA 0x1145FC) は
e_f_ctl_css0 (RVA 0x513C) の薄いラッパで、結果を int16
から符号拡張して返す。css0 の手順は次の通り (全読済み):

1. 0x9FBC (パス検証・正規化情報の構築。失敗時は記録
   ヘルパ 0xA098 経由でコード返却)
2. **0x56CC (ディレクトリロック取得)** ← -1890 はここ
3. サンク 0x1149A8 = edwopt e_f_opt_time (無検査)
4. e_f_sys_env_set (RVA 0xFFDC、無検査)
5. パラメータ検証 ([param+4] が [0xC8, 0x200000] 範囲外
   なら -317) と環境エリア設定 0xBBC80
   (size = [param+4]<<10、NULL 時は 0x300000)
6. setjmp (環境 +8) の設置
7. 0x1E44 (大域 +0x1D0 を取る登録処理、結果は直接返却)
8. 0xBAD8 (無検査)
9. 0xBBFA0 (開始本体。失敗時は [sys+0x8C] のエラー欄を
   css0 が読んで返す。欄が 0 なら -317)

**-1890 の生成箇所は 0x56CC の末尾の2命令**:
`mvn r3, #0x3B0` (−945) の後 `lsl r0, r3, #1` で
−1890 (0xFFFFF89E) になる。定数としての -1890 は
イメージ内に存在しない (u32/u16 リテラル、文字列
"1890" ともに 0 件) ため、mvn+eor 合成と rsb 写像の
走査では検出できず、lsl 合成が盲点だった。

0x56CC の意味 (全27命令を読解):
- 大域フラグバイト (edwecli .data RVA 0x13564、初期値
  'x') が既に 'Y' なら即 -1890 を返す (同一プロセスで
  開始済みの再開始)。
- そうでなければ swprintf でロック名
  **"edlck_" + 正規化済みシステムパス** を構築し、
  edwopt の **e_f_opt_wdirlock** (RVA 0x30AC) を呼ぶ。
  失敗すれば -1890。成功すればフラグを 'Y' にして 0。
- 正規化は 0x9FBC 配下の 0x4838 が行う: パス長 1〜200、
  文字 '<' '>' '"' を拒否、先行・連続区切りを畳み、
  **区切り文字を全て '/' に統一**する。製品システムの
  ロック名は "edlck_NAND/SHARP/EDDIR"。
- 解放側は 0x5764 (css0 の後始末から呼ばれる):
  フラグが 'N' でなければ e_f_opt_wdirunlock を呼び
  フラグを 'N' にする。wdirlock の実体は edwecli へ
  逆輸入された e_f_nts_per_wgetexauth で、名前付きの
  システム全体で一意なロック (カーネルオブジェクト型)
  と見られる。EDDIR 内にロックファイルは存在しない
  (ブート前後の EDDIR 抽出物に差分なし)。

### 8.2 -1890 の意味と開始成功条件

**-1890 = 「そのシステムのディレクトリロックが既に
保持されている」**。製品システム NAND\SHARP\EDDIR は
ブート時にシェル (wceprj) の DAL が開始し、シェルの
生存期間中ロックを保持し続ける。別プロセスが同じ
システムを開始しようとすると wdirlock が失敗し
-1890 になる。§7 の実測 (run 42) と整合する:
プロセス内初回の StartSystem でも即 -1890 (自プロセス
フラグ説は否定)、先頭 '\' 付きパスは正規化結果が
異なる経路で -959、再試行も一貫して -1890。

開始が成功する条件は「対象システムのロックが空いて
いること」。経路は2つある:
- (a) シェルがそのシステムを開始していない文脈
  (ブート早期など) で製品システムを開始する。
- (b) **別のパスにあるシステムコピーを開始する**
  (ロック名がパス由来のため、コピーは別ロックになる)。
  エンジン側の後段 (EDMST 検査等) はパス引数で対象を
  決めるため、コピーでも通る見込みが高い。

なお 0xBBFA0 後段の EDMST 検査 (0xBE1C8 + ワーカー
0x1179AC) は実ファイルで全項目一致を確認した
(EDMST ヘッダ +0x1004 基準: +9=2、+0x58=1、+0x59='M'、
+0x88 の12バイト署名もテンプレートと一致)。この段の
失敗コードは -5001/-5003〜-5006/-959 系で -1890 では
ない。ios 層の OS エラー写像は -20000−errno と
[sys+0x8C] への -959 格納であり、これも -1890 では
ない。以上により障壁はロック段に局在すると確定した。

### 8.3 動的計画 (run 45)

仮説 (b) を検証する: 製品 EDDIR のコピーを SD カード上
の別パスに置き、JVM から ctlStartSystem("\Storage Card\
EDDIR" 系の表記) を試す。対照として製品パス (期待値
-1890) と、コピーへの2回目開始 (成功後は自プロセス
フラグ 'Y' で -1890 のはず)、EndSystem 後の再開始
(成功のはず) を同じランで測る。開始が成功すれば
ctlConnect → 文実行/検索へ進む。

(ラン番号の注記: 43/44 は並行する GUI ライン (§9) が
sd-jvm43/44 を使用したため、本ラインは 45 を使用する。)

### 8.4 run 45 の準備 (構築済み)

- EntierTest3.java (work-jvm/src/): 対照開始 (製品パス、
  期待 -1890) → コピーへ開始 → バージョン/エンディアン/
  符号化 → 開始中の再開始 (期待 -1890) → ctlConnect
  (UserID=ENTIER、dbName 候補3件) → ctlAllocStatement
  → 切断 → ctlEndSystem → 再開始 (期待成功) → 終了。
  結果は entier_result45.txt へ逐次 flush。ecj で
  コンパイルし版数 46 を確認 (4,790 バイト)。
- jvm_probe_e45.exe: probe26 から生成 (ステージング対象
  を EntierTest3 へ差し替え、ウォッチ 420 秒)。clang +
  pelink でビルド (8,704 バイト、coredll 輸入 20 件、
  probe26 と同形)。SDU は検証合格 (41,705 バイト、
  Version=3700)。
- EDDIR コピー: pristine p1 の \SHARP\EDDIR を読み取り
  抽出 (71 ファイル 364,620,494 バイト、
  work-jvm/eddir_copy/ + eddir_manifest.txt)。SD へは
  subset 57 ファイル 24,087,246 バイトを収めた
  (EDSYS の .0X0 で 2MB 超の巨像 14 件 324.8MB を除外。
  .0H0 全件と辞書系ファイルは含む)。
- sd-jvm45.img (build_sd45.py、sd-jvm42 の複写へ外科的
  編集): SDU を in-place 上書き、EntierTest3.class を
  jtest の END スロット 23-25 へ追加、EDDIR ツリーを
  ルートへ新規構築 (全て SFN エントリ、手書きディレ
  クトリ)。検証: EDDIR 57 ファイル全てバイト一致で
  読み戻し、SDU/EntierTest3 も読み戻し一致。
- **番号衝突と再実行 (run 47)**: 最初の run 45 は無効。
  GUI ライン (§9) が独立に「45」を選び、本ラインの
  QEMU 起動後に dynamic/jvm/sd-jvm45.img を自ライン版
  (probe29 の SDU) で上書きしたため、本ラインのゲストは
  probe_e45 ではなく probe29 を実行した (証拠:
  sd-jvm45.img 内の jvm_probe.txt が PROBE29_START で、
  entier_result45.txt は生成されなかった)。対策として
  同一内容を sd-jvm47.img へ再構築 (build_sd47.py、
  SDU sha256 先頭 313a542d6ffb で同一性を確認) し、
  TAG=jvm47 / gdb 12382 で再実行した。以後の結果は
  run 47 のものとして記録する。なお結果ファイル名
  entier_result45.txt は Java 側の固定名で衝突しない。

### 8.5 run 47 の結果と run 48

run 47 (sd-jvm47、EntierTest3) の実測
(work-jvm/entier_result47.txt = ゲスト上の
entier_result45.txt):

- START_PROD (対照) → **-1890** (期待通り)。
- START_COPY ("Storage Card\EDDIR") → **-959**。
  START_COPYB (先頭 '\' 付き) も -959。
- ただし開始は深く進行していた: ゲストがコピー内に
  **EDJNL900 (ジャーナル管理ファイル、"jnlm" 形式、
  EDJNL001〜004 の台帳) を新規作成**していた。静的
  読解と合わせると、検証 (css0 step1、失敗時は -317)
  とディレクトリロック (step2、失敗時は -1890) を
  通過し、EDMST 検査 (0xBE1C8) も通過した先の段
  (0xBBFA0 後段のファイル処理) で ios 層の失敗が
  [sys+0x8C] に -959 として残ったと判定できる。
  **-1890 のロックはコピーで回避できた**ことが実証
  された。残る -959 の原因候補は (a) 除外した巨像
  .0X0 (EDSYS 内 14 件) のいずれかの open、(b) CE 側
  でのコピーの可視性の問題。
- run 48 (sd-jvm48、EntierTest4): 中型 .0X0 4 件
  (00F2/00F4/00F5/011B、subset は 61 ファイル
  48,892,622 バイト) を追加し、開始前に Java の通常
  ファイル open でコピーの可視性を全数確認する
  プリフライトを入れた。

### 8.6 run 48 の結果と run 51 (完全コピー)

run 48 の実測 (work-jvm/entier_result48.txt):

- プリフライト全件 OK: Java の通常 open でコピー内の
  EDMST/EDMMAP/EDDIC/EDU0011/EDWRK001/.0H0/.0X0/
  USERRULE が全て読めた。CE 側の可視性は無罪。
- START_COPY は依然 **-959**。中型 .0X0 4 件の追加でも
  変わらず。残る除外分は真の巨像 10 件 (00FD/010B/
  0120/0121/0125/0126/0127/0128/0140/0142)。
- 静的の裏付け: [sys+0x8C] へ -959 を書くのは ios
  ラッパ群 (0xB706C open / 0xB71BC / 0xB72BC /
  0xB73E4 read / 0xB7538 / 0xBEB58 / 0xBEDF0 /
  0xBEE98) に限られることを全ストア走査で確認した。
  つまり開始後段のいずれかのファイル操作が失敗して
  いる。gdb による実況特定は、ホスト再起動で gdb が
  消失したため自作 RSP クライアント (work-jvm/
  rsp_trace*.py) で代替したが、ホスト競合による
  ゲストの極端な低速と stub の ack デシンクで
  JVM フェーズの観測には至らなかった (DAL の
  SQLStartSystem ポーリング 5 回/秒・lr=0x41AF1420
  は観測できた)。
- run 51: 512MB の SD (sd-jvm51.img、mtools で構築)
  に **EDDIR 完全コピー (71 ファイル 364,620,494
  バイト、manifest と一致)** を載せ、EntierTest4 を
  そのまま再実行する。ファイル不足説の最終判定になる。

### 8.7 run 51・52 の結果

- run 51 (完全コピー): START_COPY は依然 **-959**。
  EDJNL900 のみ新規作成され、他の新規ファイルなし。
  **ファイル不足説は棄却**された。
- run 52 (プローブが entry0 文脈で直接
  e_rdb_SQLStartSystem を呼ぶネイティブ実験):
  - NATIVE_PROD_RC = **-1890**: 更新フェーズの文脈でも
    製品システムは既にロックされていた。シェルの DAL
    (またはそれ以前のブート要素) は SD 更新の適用より
    先に Entier を開始している。ブート早期の窓は
    このフローには存在しない。
  - NATIVE_COPY_RC = **-959**: ネイティブプロセスでも
    再現。-959 は JVM 固有でもプロセス文脈固有でも
    なく、コピー自体 (内容/所在) に起因する。
- 残る候補は (i) SD ボリューム/空白入りパス形式、
  (ii) コピーの内容状態 (工場出荷状態のシステムは
  未初期化で、開始には別途初期化が要る等)、
  (iii) 稼働中システムと同一のシステム ID の競合。
  run 53 で NAND 上のコピー (NAND\EDDIR2、subset) を
  ネイティブ開始し、(i) を切り分ける。

### 8.8 run 53・54 の結果と run 55

- run 53: プローブ (entry0 文脈) からの NAND への
  コピーは **57 件全件失敗**した。
- run 54 (GLE 付き診断): entry0 文脈では
  **\NAND が存在しない** (製品 EDMST の存在確認=0、
  \NAND への作成は GLE=2、コピーは GLE=3、
  ディレクトリ open は GLE=5)。SDU entry0 は通常の
  FS 名前空間が揃う前の特殊文脈であり、NAND ストアは
  未マウント。アップデータラインの「Update.exe 文脈
  では \NAND 書込みが媒体へ届かない」知見と整合する。
  したがって NAND コピー試験は完全なシステム文脈
  (JVM) で行う必要がある。なおこの文脈でも
  NATIVE_PROD=-1890 / NATIVE_COPY=-959 は再現した
  (ロックは名前付きオブジェクトで FS 非依存)。
- run 55 (EntierTest5): JVM から subset 57 件を
  \NAND\EDDIR2 へ複写し、NAND\EDDIR2 を開始する。
  (i) SD ボリューム説の最終判定。

### 8.9 run 55・56 の結果

- run 55: Java からの \NAND\EDDIR2 への複写は
  **57 件全件 FileNotFoundException** で失敗した。
- run 56 (EntierTest6、FS 診断): JVM プロセスからは
  \NAND が **読み取り専用の揮発ビュー**として見える
  (EDMST の読み取りは成功、canWrite=false 全域、
  mkdir は true を返すが実体化せず、既存ディレクトリ
  への書込みも失敗)。SDU entry0 から起動された
  プロセスツリー (プローブ→JVM) は通常の FS 文脈を
  持たず、\NAND への書込みは媒体へ届かない
  (アップデータラインの知見と一致)。よって NAND 上
  コピーの開始試験は、この起動経路からは到達不能。
  なおエンジン経由の読み (ctlGetSystemVersion 等) は
  従来通り動作する (エンジンは独自のボリューム解決を
  持つ)。
- RSP トレース (run 49/50/57): 自作クライアントは
  ブレークポイント設定と DAL ポーリングの観測には
  成功したが、JVM フェーズの失敗 ios 呼出の捕捉は
  stub とのデシンク (force-stop 後の '?' 無応答) と
  ホスト競合によるゲストの極端な低速で果たせなかった。

### 8.10 本ラインの結論

**-1890 は同定完了 (静的+動的で確定)**:
Entier のシステム開始は css0 第2段でディレクトリ
ロック "edlck_<正規化パス>" を取り、取れなければ
-1890 を返す。製品システムはシェルの DAL が保持
するため、他プロセスからは開始できない (DAL 自身が
約5回/秒の開始ポーリングで -1890 を「開始済み」と
して扱う設計)。同一プロセスでの再開始も同コード。

**開始の壁は -959 へ移った (未達、原因は局在済み)**:
別パスのコピーはロックを通過し、EDMST 検査・
ジャーナル管理ファイル (EDJNL900) 作成まで進むが、
0xBBFA0 後段 (0x1173D0 配下: EDMMAP open の
0xC9398、ファイルワーカー 0x11A82C→0x11A42C、
0x1AA20、0x1A14C) のいずれかの ios 操作が失敗し
[sys+0x8C] に -959 が残る。ファイル不足・可視性・
JVM/プロセス文脈・パラメータ・パス表記は全て
実験で否定済み。残る候補は (a) 当該 ios 操作が
SD/FAT スタックまたは当該文脈の読み取り専用
\NAND ビューに触れて弾かれる、(b) 工場出荷状態の
システムイメージには開始前に要る状態 (稼働中
システム側のファイル更新) がある、の2つに絞られた。
特定には、完全なシステム文脈で動作するプロセス
からのトレース (シェル文脈で起動できるランチャ、
または DAL 側の計装) が必要で、本ラインの
SDU プローブ経路からは到達できなかった。

到達目標 (ctlStartSystem 成功→ctlConnect→文実行)
は未達。ただし障壁の第1層 (-1890) は完全に解明し、
第2層 (-959) は発生段と候補を上記の通り局在させた。
証拠: work-jvm/entier_result{42,45(=47),48,55}.txt、
entier_result56.txt (FS 診断)、各ランの
jvm_probe.txt (dynamic/jvm/sd-jvm*.img 内)、
work-jvm/rsp{49,50,57}.log (RSP トレース)。

### 8.11 継続ライン (2026-11-27、-959 発生箇所の特定)

§8.10 の残件 (開始後段の -959 の発生箇所特定と、
完全なシステム文脈での計装) を引き継ぐ。着手時確認:
pristine sha256 は baseline 一致、空き 112G (自ラインの
整理対象なし)。ラン番号は 58 以降を使う。

静的の先行作業で確定したこと:

- **css0 のエラー選択規則を実読で確定**: 0xBBFA0 が
  非ゼロを返すと css0 は戻り値ではなく [sysobj+0x8C]
  をそのまま返す (BBFA0 が -128 の場合のみ -5016 へ
  変換、+0x8C が 0 なら -317 を格納して返す)。よって
  観測される -959 は「誰かが [sysobj+0x8C] へ -959 を
  書いた」ことと等価。
- **ios ラッパ 0xB706C (open) の実読**: OS オープンが
  ハンドル -1 で失敗し errno が再試行対象 (5/4) で
  ない場合、ラッパ自身が [sysobj+0x8C] へ -959 を
  書込み、呼出側へは -20000-errno を返す (但し
  フラグ 0x40000000 立ちかつ errno=2 の場合は
  -20002 を返し +0x8C は書かない)。他の ios ラッパ
  (read 0xB73E4 等) も同型とみられる (要個別確認)。
- **EDMST 検査 0xBE1C8 の実読**: ワーカー 0x1179AC が
  非ゼロを返すと、[sysobj+0x8C] が非ゼロならそれを
  優先して返し、0 なら -959 を返す。つまり EDMST の
  open/read 失敗でも最終コードは -959 になり得る。
  ワーカー 0x1179AC は実際に ios open (0x117AD4) と
  ios read (0x117B24、0x2000 バイト) を行い、失敗時は
  ラッパの生コードをそのまま返す。
- ただし EDJNL900 がコピー内に作成された事実は、
  BBFA0 が EDMST 検査 (BBFA0 冒頭) を通過して後段の
  呼出群 (0xC4584 / 0xC28A0 / 0xBCDB0 / 0xCA15C /
  0x20B8 / 0x116CC8 / 0xEB780 / 0x1173D0 / 0xCAA20 /
  0xCA14C) まで進んだことを示す (EDJNL900 の参照は
  0x11A1xx / 0x11A8xx / 0x11B2xx の関数群のみ)。
  よって -959 の発生は後段側が本命。なお前任の
  「0x1A14C / 0x1AA20」は BBFA0 の実呼出先では
  0xCA14C / 0xCAA20 (0xCA15C も) であり、
  「0x14584 / 0x128A0」も実呼出先は 0xC4584 /
  0xC28A0。本節以降は実アドレスで記す。
- BL グラフ到達性: 0x1173D0 を含む関数は EDMMAP
  open の 0xC9398 を直接呼び、0xC9398 は ios
  ラッパ 0xB7538 を呼ぶ。EDMMAP クラスタ
  (0xC9088〜0xC98C4) には ios 呼出が 12 箇所ある。
  ファイルワーカー 0x11A42C / 0x11A82C の範囲にも
  open/read 等 6 箇所、0x11AA20 付近にも 4 箇所ある
  (これらが BBFA0 後段から到達可能かは個別確認中)。

#### 8.11.1 静的の追加確定 (F_START2=0x1173D0 の全読と EDMMAP/ジャーナル)

- **F_START2 (0x1173D0) の全読を完了**: 失敗は全て
  「8」に潰される (どの検査付き呼出が失敗しても
  後始末 0x117234 を呼んで 8 を返す)。手順は
  ①0x63B54(mode 0、EDMMAP スロット読取)
  ②0x117024 (システムブロック取得)
  ③0x11A82C(引数 0、ジャーナル設定)
  ④0xC8930 ⑤0x2EE88 ⑥0x2FBD0
  ⑦0x11A82C(引数 1) ⑧条件付きポインタ修正
  ⑨②④⑤の再実行 ⑩EDMMAP エントリ走査ループ
  (0x64964) ⑪フラグ初期化 ⑫0xC9398 (EDMMAP open)
  ⑬0x63B54(mode 3)。
  (本節のアドレスは実ファイルオフセット表記。
  初期稿の 0x93B54 等は桁落ちで、実体は 0x63B54 /
  0xC8930 / 0x2EE88 / 0x2FBD0 / 0x64964 /
  0xCF408 / 0x35140 / 0x621A0 / 0x308AC /
  0xCC650 が正。)
- **0x63B54** (EDMMAP スロット get/set): ワーカー
  0xC95EC の失敗で 4 を返し (F_START2 は失敗扱い)、
  EDMMAP 不在 (ENOENT) のときだけ 8 を返し
  (F_START2 は許容して継続)。0xC95EC は EDMMAP を
  自ら open (読取モードは ENOENT 許容フラグ付き)
  し、C92CC/B72BC/B73E4 で読み、二重化スロットの
  世代カウンタ検証まで行う。
- **0xC9398** (EDMMAP open、F_START2 手順⑫):
  mode 1 では open ディスクリプタが EDMST と異なる
  (+4=0x301、+8=0x1B6)。失敗時は 8 を返す。
- **ジャーナル設定 0x11A82C → ワーカー 0x11A42C**:
  対象ファイル名は [sysobj+0x90] のパス。open は
  ENOENT 許容フラグ (desc+0x14=0x40000000) 付きで、
  -20002 (ENOENT) なら作成ヘルパ 0xCC650 を挟んで
  フラグなしで再 open する (この再 open の失敗が
  +0x8C へ -959 を書く)。成功後はサイズ検査
  (2×[ctl+0xB8]=0x1800) と不足時の拡張書込、
  ヘッダ読取まで行う。0x11A42C の戻り 0x10 は
  「新規作成」を意味し、呼出側は正常系として扱う。
  phase 2 では EDJNL001〜004 のレコードファイル群を
  同じ許容 open パターンで順に開く。
- **EDJNL900 の実物** (run 47 で作成された 6,144
  バイト): "jnlm" 形式の二重化台帳 (0xC00×2)。
  レコードは 0x20 バイト×63 (EDJNL001〜063 の名前
  表) で、EDJNL001 のレコードだけ状態値 1,1 を持つ。

#### 8.11.2 横断知見: entier-init ライン (Unicorn 実駆動) の成功シーケンス

別ライン (reports/entier-init.md) が実コードの
エミュレーションで SQLStartSystem を戻り値 0 で
完走させており、そのファイル操作トレース
(extract-meta/entier/init_success.log) が開始後段の
全操作を実測で与える。要点:

- 開始は EDMST/EDMMAP を開き EDJNL900 を作成した後、
  **EDMST カタログ登録の全 80 件 (FILE#### 72 件 +
  BUSI#### 8 件) を順にアタッチ (open+ヘッダ読取)**
  する。工場出荷 EDDIR に実在するのは 19〜20 件のみで、
  最初の欠落 **FILE0100 の OPEN_EXISTING 失敗が
  開始全体を -959 でロールバック**させる (実証済み)。
- 空ファイルではヘッダ検証で -5020 になる。実在
  ファイル FILE0117 を雛形に「名前差替え + EDMST
  カタログのファイル番号を +0x2C へ書く」合成で
  全 80 件のアタッチを通過し開始が完走した。
- アタッチ後、EDJNL001〜003 が新規作成され
  (各 512 バイトのヘッダ書込)、開始が 0 を返す。
- 操作順の全体: EDMST → EDMMAP×2 → EDJNL900 作成
  → EDMST → EDDIC → EDWRK001 (属性プローブ
  EDWRK001.001〜.00F は全て MISS でも許容、
  その後サイズ 0 へ切捨て+ページ再書込) →
  EDU0011 → EDU0012 → カタログ 80 件アタッチ →
  EDJNL900 更新 → EDJNL001〜003 作成 → 完了。

#### 8.11.3 ゲスト側痕跡との照合 (run 51 イメージの実測)

sd-jvm51.img のコピー EDDIR を全件検査した
(work-jvm/fatlist58.py / fatget58.py):

- ラン中に作成されたのは **EDJNL900 のみ**
  (6,144 バイト、run 47 の実物とバイト一致)。
  EDJNL001〜003 は作成されていない。
- **EDWRK001 は工場出荷コピーとバイト完全一致**
  (57,348 バイト)。エミュレーションの成功
  シーケンスでは EDWRK001 は切捨て+再書込される
  (20,484 バイトになる) はずであり、ゲストの開始は
  **EDJNL900 作成完了から EDWRK001 切捨ての間**で
  失敗したと確定する。この窓の操作は EDMST 再 open、
  EDDIC open、EDWRK001 open、EDWRK001.00x 属性
  プローブのみ (いずれもコピー内に実在するファイル
  への操作か、エミュレーションでは許容された MISS)。
- したがって -959 の発生箇所は2群に絞られた:
  (A) この窓のいずれかの操作 (実機 CE/実 DAL 文脈
  でのみ失敗するもの。エミュレーションのファイル
  サービス意味論との差異が候補)、
  (B) アタッチ段の FILE0100 欠落 (ただしゲストでは
  EDWRK001 未改変のため、アタッチ段到達前に
  失敗したはずで、(B) 単独では痕跡と矛盾する。
  (A) を解消しても (B) が次の障壁になる)。
- なおコピー元 (work-jvm/eddir_copy、71 件) は
  工場出荷状態であり、EDJNL001〜004・EDSYS1.LOG は
  元々含まれない (ラン時に作成される側のファイル)。
  run 48 のプリフライトは 9 ファイルのみで、
  カタログ 80 件の可視性は未確認だった (「ファイル
  不足は否定済み」の範囲外)。

#### 8.11.4 run 58 の計画 (動的確定)

- コピー B (EDDIRB) = 完全コピー + カタログ欠落
  61 件の合成ファイル (entier-init のレシピ:
  FILE0117 雛形、名前差替え、+0x2C へカタログ番号)
  を追加したものと、対照コピー A (従来どおり) を
  1 枚の SD に載せ、EntierTest7 で両方を開始試行し、
  試行前後の状態 (EDWRK001 サイズ、EDJNL001〜003
  の有無) を記録する。
- B が成功すれば到達目標 (開始→接続→検索) へ進む。
  B も -959 で EDWRK001 未改変なら窓 (A) の操作を
  個別に狙う計装 (属性プローブ先ファイルの事前
  作成などの条件変更) で切り分ける。

#### 8.11.5 run 58 の結果 — **開始・接続に成功** (-959 解決)

sd-jvm58.img (1GB、mtools 構築) にコピー A (従来の
完全コピー) とコピー B (EDDIRB = 完全コピー + 合成
カタログファイル 60 件) を載せ、EntierTest7
(work-jvm/src/EntierTest7.java) で両方を試行した。
合成ファイルは entier-init のレシピどおり
(FILE0117 雛形、名前差替え、+0x2C へ EDMST
カタログ番号)。カタログ番号の抽出規則は実在
ファイル 3 件 (FILE0116=27、FILE0120=30、
FILE0117=58) で実物照合済み。合成対象 60 件は
エミュレーションの open ログの seed-synth 分と
一致 (FILE 52 件 + BUSI 8 件、番号 13〜91)。

実測 (work-jvm/entier_result58.txt 相当、ゲスト上の
entier_result58.txt):

- **START_B_RC=0** — コピー B への ctlStartSystem が
  成功。VERSION_B = "0.3-03" (製品と同一)。
- **CONNECT_B[EDDIRB] handle=0x10edb928** —
  ctlConnect 成功 (dbName "" では -317、
  "EDDIRB" で成功)。**ALLOC_STMT_B=1** —
  ctlAllocStatement 成功。DISCONNECT・ctlEndSystem
  も RC=0、再開始 (START_B_RE) も RC=0 で反復可能。
- 対照 A は従来どおり **-959**。差は合成ファイル
  60 件のみであり、**-959 の原因はカタログ登録
  ファイルの欠落 (最初に当たるのは FILE0100) と
  実測で確定**した。entier-init ラインの
  エミュレーション結果が実機 (QEMU ゲスト) でも
  再現された。
- 成功した開始は EDDIRB 内に EDJNL001〜003 を
  新規作成した (各 6,291,456 バイトに成長。
  エミュレーションでは 512 バイトのヘッダ書込のみ
  観測されていたが、実 FS ではジャーナル実容量まで
  伸長する)。EDJNL900 も作成 (6,144 バイト)。
  対照 A では EDJNL900 のみ作成され EDJNL001〜003
  は作成されなかった (アタッチ段で失敗するため)。
- 訂正: §8.11.3 の「ゲストは EDWRK001 切捨て前に
  失敗した」という推論は、切捨て自体が実機の開始
  経路では起きない (成功した開始でも EDWRK001 は
  57,348 バイトのまま不変) ため不成立だった。
  切捨てはエミュレーション側ファイルサービスの
  意味論差異による観測と判断する。到達点の判定
  (アタッチ段の FILE0100) 自体は A/B 実測で確定。
- 状態ログの PRE 値は、ゲストが SDU 適用に伴い
  再起動しプローブが 2 回走ったため 2 回目の値
  (1 回目の試行で作成済みのファイルが見えている)。
  戻り値と POST 値の判定には影響しない。
- JDBC ドライバ (jp.co.hitachi_solutions.entier.
  jdbc.EntierDriver) はゲスト内クラスパスに存在
  せず ClassNotFoundException。文実行は edjdb.dll
  の JNI native (ctlPrepare / ctlFetch 等) 経由が
  残路。ctlPrepare の引数構造は逆アセンブルで
  同定済み (第1引数 = jniAllocBuffer のバッファ
  アドレス、第2引数は未使用、第3引数 (スタック)
  = 16 ビット長、第4引数 = SQL 文字列)。
  run 59 で実証を試行する。

#### 8.11.6 run 59 の結果 — 文実行はエンジン到達、ハンドル形式が次の壁

EntierTest8 (work-jvm/src/EntierTest8.java、
EntierJniCall に ctlPrepare 宣言を追加):

- START_B_RC=0、CONNECT handle=0x10edb928、
  ALLOC_STMT=1、jniAllocBuffer 2 件成功
  (0x10ee0000 / 0x10fe0000)。
- PREPARE は 2 文とも **SQLException code=-563**:
  SELECT * FROM EDMST / CREATE TABLE T58 (A INTEGER)。
  クラッシュではなくエンジンの定義済みエラー応答で、
  文は e_rdb_SQLPrepare (edwecli 序数 225、
  ctlPrepare の実体と同定) まで到達した。
- 静的の追加同定: ctlAllocStatement の JNI は
  エンジンが out スロットへ書いた **16 ビットの
  文 ID** を符号拡張して返す (実測の "1" は ID)。
  よって SQLPrepare の第1引数はバッファアドレス
  ではなく文 ID で、run 59 の生バッファ渡しが
  -563 (ハンドル不正系) になったと判断する。
- run 60 で ID 渡し (バッファ先頭 u16 に ID を
  書く形式と、生 ID を渡す形式) を試行する。
  ctlFetch の実体は e_rdb_SQLFetch (序数 211)。

#### 8.11.7 run 60 の結果 — BUFID 形式はハング、生 ID 形式は未試行のまま分離

EntierTest9 (work-jvm/src/EntierTest9.java、
work-jvm/entier_result60.txt):

- START_B_RC=0、CONNECT、ALLOC_STMT1=1、
  ALLOC_STMT2=2 (文 ID のカウンタ性を確認)。
- BUFID 形式 (jniAllocBuffer の先頭 u16 に文 ID を
  書き、そのアドレスを第1引数に渡す) の
  ctlPrepare は **復帰せず JVM プロセスがハング**
  した (結果ファイルは TRY_BUFID 行で停止、
  プローブは待機を打ち切って終了。エンジンが
  不正なハンドル値を構造体ポインタとして走査し
  続けたものと見られる)。
- 生 ID 形式は同一 JVM 内の後段に置いたため
  未試行。run 61 で生 ID 形式のみを分離試行する。

#### 8.11.8 run 61 の結果と本ラインの結論

EntierTest10 (work-jvm/entier_result61.txt):
生 ID 形式 (ctlPrepare(文 ID=1, 0, len, SQL)) も
**復帰せずハング**した (プローブの待機は
434 秒で打切り、結果ファイルは TRY_RAWID 行で
停止)。ctlPrepare の第1引数の形式は 3 形式全て
否定された:

| 形式 | 結果 |
|---|---|
| 生バッファアドレス (run 59) | エンジンエラー -563 |
| バッファ先頭 u16 に ID (run 60) | ハング |
| 生の文 ID (run 61) | ハング |

静的読解では ctlPrepare の成功分岐が第1引数を
構造体として参照・走査するため、第1引数は
「何らかの native が初期化した文作業構造体への
ポインタ」と判断される。その初期化を行う
native (実ドライバの文オブジェクト生成手順) の
同定が文実行の残件であり、本ラインではここを
到達点とする。

**本ライン (継続) の結論**:

- 任務 1 (静的): 開始後段を全読し、-959 の
  発生箇所を「EDMST カタログ登録ファイルの
  アタッチ (欠落した FILE0100 で失敗)」と
  特定した (entier-init ラインの実駆動トレースと
  本ラインの A/B 実測の双方で確定)。
  「開始前の状態が必要」という仮説は正しかった
  が、その実体は初期化済み作業ファイルではなく
  **カタログに登録されたデータファイル群の
  実在**だった (工場出荷 EDDIR には 80 件中
  60 件が存在しない)。
- 任務 2 (動的): 完全な文脈計装の代替として、
  SDU プローブ経由の JVM テストに状態観測
  (試行前後のファイル状態) を組み合わせ、
  A/B 切り分けで発生箇所を実測確定した。
- 任務 3 (到達目標): **コピーへの ctlStartSystem
  成功 (RC=0) → ctlConnect 成功 (handle
  0x10edb928) → ctlAllocStatement 成功 (文 ID
  発行) → 切断・終了・再開始まで実証完了**。
  成功条件は「コピー側にカタログ欠落ファイル
  60 件を合成して足すこと」であり、実施して
  通した。文実行/検索は ctlPrepare の文作業
  構造体プロトコル同定が残件 (上記)。
- pristine eMMC は開始・終了とも baseline
  sha256 一致。作業は全て SD イメージと
  オーバーレイ経由。

#### 8.11.9 後任ライン (2026-11-27、文実行プロトコルの同定)

§8.11.8 の残件 (ctlPrepare 第1引数のプロトコル)
を引き継ぐ。着手時確認: pristine sha256 は
baseline 一致、空き 109G (自ラインの整理対象
なし。sd-jvm58.img は成功構成として保持)。

**静的同定 — 前任の判断を訂正**: 「第1引数は別
native が初期化する文作業構造体へのポインタ」
は誤りだった。edwecli 実体と実ドライバ
EntierDal.dll の呼出元 (RVA 0x2ab4) の実読で、
**e_rdb_SQLPrepare の真の署名は
(接続ハンドルセルへのポインタ, 文 ID (u16・値),
SQL テキストへのポインタ)** と確定した:

- ハンドルの実体: 全 API 共通で「u16 の UCB
  インデックスを保持するセルへのポインタ」。
  解決子 0x45b0 が `ldrh r1, [r1]` でセル先頭の
  u16 を読み、ucbselect (序数外・内部関数) が
  UCB 表 (1件 0xA4C バイト、ID は1始まり) から
  オブジェクトを引く。ctlConnect の戻り値
  0x10edb928 もこのセルのアドレスだった。
- 文 ID はポインタではなく u16 の値そのもの。
  SQLPrepare 実体 (0x4e90) は descriptor
  {u16 文ID, u16 op=1, u32 0} を接続 UCB の
  +0x148 へ付け、共通実行子 (0xad74) が op で
  分岐して処理する (Fetch は op=4 で同形)。
- SQL テキスト取込 (dac, 0x4dac): stub が
  第4引数に -3 を固定で渡すため、テキストは
  **NUL 終端 UTF-16** でなければならない
  (wcslen で長さ取得→接続 UCB の作業領域へ
  u32 バイト長プレフィクス付きでコピー)。
- JNI 側 (edjdb ctlPrepare) の対応: Java
  arg1→エンジン arg0、arg2 は不使用、arg3
  (short) →エンジン arg1 (u16)、arg4 は
  GetPrimitiveArrayCritical で要素ポインタを
  得るため **String ではなく配列 (char[])**
  が正形。成功時の戻り値は int[2] (文情報から
  抽出した2値) で、従来の int 宣言も不正確
  だった。
- 過去3形式の失敗の説明: run 59 (ゼロバッファ
  アドレス) は ID 0 の特殊 UCB を引いて -563、
  run 60 (ID を書いたバッファ) は接続ではない
  UCB を引いたうえ SQL を String で渡したため
  dac の wcslen が暴走してハング、run 61
  (生 ID=1 をポインタとして渡す) はアドレス 1
  の参照でハング、と全て整合する。

次の動的試行 (run 62): ctlPrepare(接続ハンドル,
0, (short)文ID, NUL 終端 char[] SQL) で
SELECT の prepare を試す。

**文実行プロトコル全体 (静的確定)**: edjdb の
サンク→edwecli 輸出の対応を全数解決した
(ctlAux = e_rdb_SQLExecute が実行段)。
Java ドライバ水準の手順は:
1. id = ctlAllocStatement(接続ハンドル) → 文 ID。
2. ctlPrepare(接続ハンドル, 0, (short)id,
   NUL 終端 char[] SQL) → int[2]。
3. ctlAux(接続ハンドル, 0, (short)id) = 実行。
   戻り値は接続セル +8 の先の u32 (行数系)。
4. ctlDescribeOut(接続ハンドル, 0, (short)id)
   → byte[] {u32 列数, u32 総データ長, 列毎
   12 バイト記述子 (型・サイズ等)}。
5. データ/インジケータのネイティブバッファを
   確保し ctlBindCols(接続ハンドル, 0,
   (short)id, int[] 列長, データバッファ, 0,
   インジケータバッファ) で束縛。
6. ctlFetch(接続ハンドル, 0, (short)id,
   byte[] out1, データバッファ, 0, byte[] out2,
   インジケータバッファ) で行を取得し、
   バッファ内容が byte[] へコピーされる。

**run 62 の準備 (構築済み)**: EntierTest11.java
(EDDIRB へ開始→接続→文4本を確保し、CREATE
TABLE T62 (A INTEGER, B CHAR(16)) を prepare+
実行→INSERT (42, 'xyz')→SELECT A, B FROM T62
を prepare+実行+describe+bind+fetch で読み戻し、
対照に SELECT * FROM EDMST も試行。各段の戻り
値と行バッファの hex/ascii を entier_result62
.txt へ記録)。EntierJniCall.java の宣言を
§8.11.9 の同定どおりに是正 (ctlPrepare は
(int, int, short, char[]) → int[]、ctlAux /
ctlDescribeOut / ctlBindCols / ctlFetch /
ctlCommit を追加)。クラスは ecj で major 46。
プローブ jvm_probe_e62.exe (clang+pelink、
8,192 バイト、coredll 輸入 20 件)、SDU 検証
合格 (41,193 バイト、Version=3700)。
sd-jvm62.img は sd-jvm61.img の複写へ mtools で
SDU とクラス2件を差し替え (実サイズ・
qemu-img virtual size とも 1 GiB で一致を確認)。

**run 62 の結果 (証拠 work-jvm/
entier_result62.txt)**: START_B_RC=0、
CONNECT_B handle=0x10edb928 (run 58 と同一)、
ALLOC_IDS=1,2,3,4 の後、**ctlPrepare(DDL) が
成功** (戻り値 int[2] = [201, 308712]、例外
なし)。§8.11.9 の是正済み署名が実証された。
しかし **ctlAux (SQLExecute) が DDL 文に対し
ハング** し、プローブの 420 秒ウォッチが JVM
を打ち切った (経過 429 秒)。INSERT 以降は
未到達。

**帰属の訂正 (§8.11.9 の一部)**: ctlAux /
ctlFetch の JNI 本体として読んだ 0x2068 /
0x2b6c は誤りだった (0x2068 は ctlPrepare
範囲内の内部ヘルパ、0x2b6c は ctlPackFetch)。
輸出表 (coderead JSON) による正しい帰属:
**ctlAux = RVA 0x2a00、ctlFetch = RVA 0x2a64**。
両者を実読した結果、§8.11.9 の結論 (呼出先・
引数対応・戻り値の出所) はそのまま成り立つ
(ctlAux は veneer 0x5ba8 経由で
SQLExecute(接続セル, 文ID) を呼び、成功時は
[セル+8] の先の u32 を返す。ctlFetch は
veneer 0x5bb4 経由で SQLFetch を呼び、コピー
処理は ctlPackFetch と同型)。ctlCommit の
呼出先 veneer 0x5c14 の先は輸出スタブ
0x114400 = **SQLEndTran** と確定した。
よって run 62 のハングは署名の誤りではなく、
**SQLExecute 本体の実行段で起きている**。
DDL 固有か execute 一般かは run 63 (SELECT
を先行させる順序) で分離する。

**run 63 の結果 (証拠 work-jvm/
entier_result63.txt、EntierTest12、所要
9.7 秒で完走)**: ハングは再現せず、全段が
エラーとして返った。
- SELECT * FROM EDMST: prepare が
  **SQLException code=-204** (state=R3002)。
  EDMST は SQL のテーブル名ではない。
- CREATE TABLE T62: prepare 成功
  [201, 308712] の後、**ctlAux が
  SQLException code=-5201** で失敗 (高速に
  返却)。テーブルは作られなかった。
- INSERT / SELECT FROM T62: prepare が
  code=-805 (T62 不在と整合)。
- ctlCommit / ctlDisconnect / ctlEndSystem
  は正常。
run 62 のハングとの差異は未同定 (run 62 は
他ラインの QEMU 再ビルド+ゲスト稼働と重なる
高負荷時間帯で、420 秒打ち切り。run 63 では
同一の aux(DDL) が即座にエラーを返した。
「初回の execute が止まる」可能性と環境要因
の双方を記録に留める)。
残る論点は **-5201 の意味** (DDL 実行の失敗
理由): 候補は (a) 接続モード (共有モードでは
カタログ変更不可、ctlSetExclusiveConnectMode
= SQLSetConnectMode(セル, 1) が別に存在)、
(b) DDL 構文の意味条件、(c) 権限。run 64 で
排他モード化してから DDL を試し、あわせて
実在テーブル名 FILE0117 への SELECT も試す
(EntierDal の SQL テンプレートは
"SELECT WORD_NUMBER FROM <8文字枠> WHERE
CONTAINS(FULLTEXT, ?)=TRUE" で、テーブル名は
実行時に差し込まれる)。

**run 64 の結果 (証拠 work-jvm/
entier_result64.txt、EntierTest13)**:
- SELECT * FROM FILE0117: prepare が
  code=-204。物理ファイル名もテーブル名では
  ない。
- **ctlSetExclusiveConnectMode 自体が
  code=-934 で失敗**。接続後のモード変更は
  この経路では成立しない (呼出順序の前提が
  別にあるか、本個体の構成では不可)。
- CREATE TABLE T64 の execute は再度
  **-5201**。INSERT/SELECT (T64) は -805。
環境注記: run 63 の後にホスト側ランタイムが
再起動し、mtools と PATH 上の java と QEMU の
共有ライブラリが消失した。run 64 以降は
SD 構築を外科的 FAT 書込み (build_sd64.py /
build_sd65.py + fatadd_manual.py) へ切替え、
java は work-jvm/jdk8u514-b01-jre を使用、
QEMU は work-hsw/qemulibs 等を
LD_LIBRARY_PATH に加えて起動している。
**run 65 の結果 (証拠 work-jvm/
entier_result65.txt、EntierTest14)**:
テーブル名候補は全て prepare で **-204**
(EDDIC / EDU0011 / ED010B / SELECT * FROM
EDDIC / SELECT A FROM EDMST / FTS テンプ
レート形 / FILE0117 の WORD_NUMBER 形)。
最小 DDL (CREATE TABLE T65 (A INTEGER)) も
prepare 成功の後 execute が **-5201** で、
列数・CHAR の有無は無関係と分離できた。

**run 66 の結果 (証拠 work-jvm/
entier_result66.txt、EntierTest15)**:
DAL テンプレートの名前枠が 4 文字である点に
着目し stem そのものを試したところ、
**エラーコードが変化した**: "010B" は
**-410**、"00FD" も -410、しかし
**"0125" は -105**。数字のみの名前は数値
として解釈され (0125 = テーブル番号 125 の
不在 = -105 の疑い)、英字混じりは構文側の
-410 になる。EDMST レコードには名前の前に
登録連番とみられる u16 がある (EDDIC=1、
FILE0100=12、FILE0117=57、BUSI0136=78)。
**run 67 の結果 (証拠 work-jvm/
entier_result67.txt、EntierTest16)**:
数値指定は全て **-105** で一様に失敗
(57 / 12 / 1 / 78 / SELECT * / FTS 形)。
数値仮説は消えた。エラーコードの出方は
トークン種別で分かれる: 英字識別子は -204
(テーブル名として未登録)、数字+英字は
-410 (構文側)、純数値は -105 (識別子位置
の数値リテラルへの意味エラー) と解釈できる。
EDMST レコード (0x40 バイト) の全フィールド
も確認したが、ファイル名以外の論理名は
存在しない。

#### §8.11.9 の結論 (本ラインの到達点)

**達成 (実証済み)**:
1. 前任の前提 (文作業構造体の初期化が別途
   必要) は誤りと静的に訂正し、**ctlPrepare
   の真のプロトコルを同定した** (接続セル
   ポインタ、文 ID は u16 値、SQL は
   NUL 終端 char[])。あわせて文実行の全
   プロトコル (alloc → prepare → ctlAux
   (SQLExecute) → describe → bind → fetch、
   commit = SQLEndTran) を edjdb/edwecli/
   EntierDal の実読で確定した。
2. **ゲストで ctlPrepare の成功を実証**
   (run 62〜67、DDL 文で int[2]=[201,
   308712] を返却、例外なし)。開始・接続・
   文確保 (run 58) から prepare までが
   Java API 経由で通しで動作する。

**未達 (障壁を同定して停止)**:
3. **検索行の fetch には到達しなかった**。
   障壁は2つに分離できた:
   (a) SELECT の prepare がテーブル名の
   解決で全て -204 になる。試した名前は
   EDMST / EDDIC / EDU0011 / ED010B /
   FILE0117 / stem 形 (010B 等は別コード)
   / カタログ連番 (別コード) / 製品の FTS
   テンプレート形を含む。製品の DAL は
   テーブル名を辞書記述子 (EntierDal の
   オブジェクト +0x5e4 フィールド、辞書
   オープン時に構築) から差し込むが、その
   具体値の出所 (辞書パッケージ側の登録名)
   は本ラインの材料では確定できなかった。
   (b) CREATE TABLE の execute が -5201 で
   失敗し、自前テーブルも作れない (最小形
   でも同一。排他モード設定は -934 で別途
   失敗)。-5201 の発生箇所の単一同定は
   未達。
4. run 62 で ctlAux が 420 秒打ち切りと
   なった件は run 63 以降再現せず (同一
   呼出が即座に -5201 を返した)。run 62 は
   他ラインの QEMU 再ビルド・ゲスト稼働と
   重なった高負荷時間帯であり、環境要因の
   可能性を残して記録する。

後任への引き継ぎ: 残る鍵は (a) のテーブル
名の具体値のみ。候補は辞書パッケージ
(.0H0/.0X0 ヘッダや DIC_SETTING) 内の
Entier 登録名で、EDSYS/辞書ラインの材料と
突き合わせるのが近道とみられる。環境面の
注意: ホスト再起動で mtools / java / QEMU
共有ライブラリが消えるため、本節の run 64
以降の手順 (build_sd*.py の外科的 FAT
書込み、work-jvm/jdk8u514-b01-jre、
LD_LIBRARY_PATH への qemulibs 追加) を
使うこと。自ライン QEMU は全て停止済み、
pristine は終了時も baseline 一致。

#### 8.11.10 後々任ライン (2026-11-27、登録テーブル名の確定)

§8.11.9 の障壁 (a) (SELECT prepare の -204、
テーブル名の具体値) を引き継ぐ。着手時確認:
pristine sha256 は baseline 一致、空き 107G
(自ラインの整理対象なし)。ラン番号は 68
以降を使う。静的の主軸は EntierDal.dll
(extract-meta/tranche3/xip/EntierDal.dll
.flat.bin、VB=0x41af0000) の辞書記述子
+0x5e4 への書込み経路の実読と、EDSYS/辞書
ライン材料 (EDMST 実物 = extract-meta/
dictgate/EDMST、DIC_SETTING、.0H0/.0X0
ヘッダ) との突き合わせ。

**静的同定 — テーブル名の具体値を確定**:
EntierDal の実読で以下を確定した。
- FTS 関数 (0x45e8) は SQL を
  wcscpy/wcscat で組み立てる: テンプレート
  前半 (RVA 0x69e0 'SELECT WORD_NUMBER
  FROM ') + 名前 + 後半 (0x6a18 ' WHERE
  CONTAINS(FULLTEXT, ?)=TRUE')。名前は
  オブジェクト +0x5e4 のポインタが指す
  文字列で、+0x5e4 は登録マップ (オブジェ
  クト +0x5dc: {配列, 件数}、エントリ
  0x6c バイト = {u32 キー, wchar 名[50]})
  のエントリ +4 を指すよう設定される。
- マップは登録関数 (0x42d8) が CSV
  ファイルをパースして構築する。パーサ
  (0x3128/0x3064/0x3354) の仕様: UTF-16LE
  (BOM 読み飛ばし)、'//' コメント行可、
  各行は「10進キー,名前」形式で、キーは
  全桁数字であること、名前は 50 文字以内。
- **登録ファイルの実物を発見**:
  p1 `/SHARP/setting/ContentFile.dat`
  (7,520 バイト、extract-meta/dictgate/
  contentfile.dat と同一物)。**80 件**の
  「辞書ID,TBL_APL_<名前>」を収録し、
  DAL が差し込むテーブル名は接頭辞込みの
  **TBL_APL_<名前>** そのものと確定した。
  例: 大辞林 (stem 0125) = キー 49191 →
  **TBL_APL_DAIJIRIN**、広辞苑 = キー 6 →
  TBL_APL_KOJI、ビジュアル古典 (0117) =
  49312 → TBL_APL_P_VISUALKOTEN。
  EDDIC のカタログ登録 (TBL_APL_ テーブル
  記録、WORD_NUMBER/FULLTEXT 列記録) とも
  整合する。前任が試した EDMST / EDDIC /
  FILE0117 / stem 形はいずれもこの名前
  体系に無く、-204 は必然だった。

**run 68 の結果 (証拠 work-jvm/
entier_result68.txt、成功構成は
dynamic/jvm/sd-jvm68.img)**:
START_B_RC=0、CONNECT_B handle=
0x10edb928 (従来と同一) の後、
**SELECT WORD_NUMBER FROM
TBL_APL_DAIJIRIN の ctlPrepare が成功**
(戻り値 int[2] = [101, 0]、例外なし)。
-204 の障壁はテーブル名の確定により
突破した。ただし続く ctlAux (実行) が
プローブの監視 420 秒以内に復帰せず、
JVM は強制終了された (結果ファイルは
PREPARE_DAIJIRIN_OK で停止)。全表走査型の
素の SELECT は FILE0125 全体走査で
長時間化している可能性が高い。製品形の
FTS (CONTAINS + 全文索引) なら索引経由で
高速なはずであり、run 69 でリテラル形
CONTAINS(FULLTEXT, '…')=TRUE を先行して
試す (パラメータ '?' 形は JNI 側に
BindParam 相当の宣言が無く後回し)。

**run 69 の結果 (証拠 work-jvm/
entier_result69.txt)**: FTS リテラル形
SELECT WORD_NUMBER FROM TBL_APL_DAIJIRIN
WHERE CONTAINS(FULLTEXT, '日本')=TRUE の
ctlPrepare も成功 (int[2] = [101, 1])。
しかし ctlAux はこのランでも復帰しな
かった。ただし本ランはドライバ終了後に
ゲストがサスペンドし、プローブ (監視
900 秒) と JVM の双方が凍結したまま
ホスト再起動で QEMU ごと終了したため、
ctlAux が得た実効実行時間は不確実 (上限
約 10 分弱) で、「実行が詰まっている」
ことの確定証拠にはならない。run 70 で
ハートビートスレッド (JVM 生存の切り
分け)＋監視 1,560 秒＋ドライバ全程起床
維持の構成で再試行する。

**run 70 の結果 — 実行段の決着 (証拠
work-jvm/entier_result70.txt、
entier_hb70.txt、dynamic/jvm/
jvm70-serial.log)**: FTS 形で再試行。
ctlPrepare 成功 (再現)。ctlAux は
ハートビート実測で **ゲスト時間 837 秒
以上**復帰しなかった (HB 0→42 が
20 秒間隔で正確に進行し、その間 JVM の
生存とスケジューリングは正常)。その後
HB は停止し、シリアルログに **jvm.exe の
Data Abort (PC=edjdb.dll+0x2a58、
RA=edwecli.dll+0x5964、BVA=0 の NULL
参照)** が記録された。すなわち自前開始の
第2システム文脈での SELECT 実行は、
正常復帰せず最終的に JNI 層の NULL
参照で異常終了する。ゲストは後に再起動
し SDU プローブが再走した (証拠の
jvm_probe.txt は第2ブート分)。
以上より本ラインの到達点は:
**文の prepare は実テーブル
(TBL_APL_DAIJIRIN) で静的・動的ともに
確定。実行 (ctlAux) は本構成では正常
完了せず、describe/bind/fetch には
到達しなかった。** 素の SELECT (run 68、
420 秒打ち切り) と FTS 形 (run 69/70)
の双方で同傾向であり、実行段が残る
障壁である。原因の単一同定は未達
(候補: 第2システムでは FTS 索引/trie
バッファ等のシステム資源が製品の開始
手順 (INI 由来パラメータ) なしでは
実行時に欠落し、走査の果てに NULL
参照へ至る)。

**-5201 (CREATE TABLE 実行) の追跡状況**:
単一同定には未達。e_rdb_SQLExecute は
薄いラッパで、本体 (edwecli 内部) は
要求パケット組立 (op 0x4e) と応答待ち
であり、エラー値は接続オブジェクト
+0x8c の応答フィールドから返る。すなわち
-5201 はエンジン側 (システムプロセス側)
で生成されるコードで、発生箇所の同定に
はエンジン本体 (dbapi2ed 側) の DDL
実行経路の実読が別途必要。

### 8.11.11 ロック調査: 開始せずに接続できるか

ユーザー追加依頼 (「ロックされている
というのをせめてみて」) への回答。
製品システム (実 EDDIR) はブート時に
シェルの DAL が開始しロックを保持する
ため、別プロセスの ctlStartSystem は
-1890 になる (確定済み)。「開始せずに
接続だけできるか」を静的＋動的で検証。

**静的 (edwecli.dll 実読)**:
- e_rdb_SQLConnect 本体 (内部 0x2ae0) は
  冒頭でプロセス固有の「開始済み」
  フラグを見ない。代わりにセッション
  取得ヘルパ (0xa9ac → 0x45b0) が、
  edwecli の大域ポインタ (RVA 0x1366ac、
  システムエリアへのポインタ) が非 NULL
  で、かつエリア +0x3fc のビット 0x80
  (開始済み) が立つことを要求し、
  満たさなければ **-727** を返す
  (即値合成 mvn/eor から復元)。
- EntierDal は e_rdb_SQLStartSystem /
  SQLConnect のスタブを持つが、DAL 内に
  呼出元は存在しない (全数走査で 0 件)。
  開始と接続はホスト (wceprj) の責務で、
  DAL は接続済みハンドルを受け取る側。
  「-1890 を許容して接続へ進む」製品内
  フローは存在しない。
- ロック (開始時排他) の効果範囲:
  接続は自プロセスの開始を前提とする
  ため、結果として接続・文実行の全てが
  ロックの内側にある。

**動的 (run 71、証拠 work-jvm/
entier_result71.txt、lock_launcher.txt)**:
通常アプリ文脈 (作業コピー
dynamic/jvm/emmc_work71.img の p1 FAT 内
ToolsApp/Calc/AppMain.exe を自作
ランチャへ差し替え、ホーム→アクセサリー
→ツール→電卓のタップ駆動で起動。SDU
文脈は不使用) で EntierTest20 を実行:
- 変種A (開始なしで直接 ctlConnect):
  **SQLException code=-727** — 静的の
  予測と完全一致。
- 実 EDDIR への ctlStartSystem:
  **-1890** を通常文脈でも再現。
- 変種B (-1890 の直後に ctlConnect):
  再び **-727**。失敗した開始は接続の
  前提を作らない。

**結論 (実測)**: 別プロセスは製品
Entier システムへ「接続だけ」することは
**できない**。接続は呼出プロセス自身の
成功した開始を前提とし、その開始は
シェル保持のロックにより -1890 で
拒否される。製品システムのデータへ
Entier 経由で触れる道は、シェルと同一
プロセスで動く部品 (DAL のように接続を
渡される側) に限られる。

(以下、実測を追記する)

#### 8.11.12 実行段の障壁ライン (2026-11-27、ctlAux ハング/Data Abort の原因同定)

§8.11.10 の未達 (SELECT 実行が正常完了せず
Data Abort、-5201 の単一同定) を引き継ぐ。
着手時確認: pristine sha256 は baseline
一致、空き 104G (自ラインの整理対象なし)。
ラン番号は 72 以降。静的対象は edjdb.dll
(VB 0x41910000)、edwecli.dll (VB
0x41930000)、dbapi2ed.dll (VB 0x40d70000)
の flat 像。

**静的同定 1 — Data Abort の機構を完全同定**:
run 70 の例外 (PC=edjdb.dll+0x2a58、
RA=edwecli.dll+0x5964、BVA=0) を実読で
確定した。
- ctlAux (edjdb RVA 0x2a00) は veneer 経由で
  e_rdb_SQLExecute を呼び、戻り値が 0 以上
  (成功) のとき成功側ブロック (0x2a54) へ
  分岐し、`ldr r3, [r4, #8]` (接続セルの
  +8 フィールド) → `ldr r0, [r3]` (0x2a58)
  でその先の u32 (行数系) を戻り値とする。
- **[セル+8] は ctlConnect が自身の第11
  引数 (opt11) をそのまま格納したもの**
  (ctlConnect 本体 RVA 0x587c の
  `str r1, [r0, #8]`。r1 はスタック渡しの
  Java 引数)。実ドライバの Java 側はここへ
  結果格納用ネイティブバッファのアドレスを
  渡す設計とみられる。
- **run 58〜71 の全テストは opt11=0 を
  渡していた** (EntierTest 各版の
  ctlConnect 呼出で確認)。よって [セル+8]
  は常に NULL で、SQLExecute が成功を
  返した瞬間に ctlAux が NULL 参照で
  落ちるのは必然だった。run 70 の「837 秒
  後に異常終了」の実像は、**SQLExecute は
  約 837 秒かけて成功を返し、その直後に
  JNI 側の後処理が落ちた**ものである。
- RA=edwecli+0x5964 の説明: 例外時の LR は
  SQLExecute の内部で最後に実行された BL の
  戻りアドレスが残ったもの。0x5964 は
  cXX0 系の共通後処理 0x581c (結果コードの
  特殊値 -385/-955 の処理、[UCB+0x8c] から
  結果コードを回収、作業領域の解放) の中の
  BL (0x5960、フラグ設定ヘルパ 0x564c への
  呼出) の直後であり、呼出経路
  (cex0 → … → 0x581c) と整合する。

**静的同定 2 — SQLExecute の実行経路**:
輸出スタブ 0x11442c → 本体 e_f_ctl_cex0
(0x3998)。cex0 は記述子 {op=0x4e} と
{文ID, op=6} を接続 UCB +0x148 へ付け、
0xbbf0 (文コンテキスト取得) と 0xaefc
(共通実行子 0xad74 への入口: op で分岐し
op=11 は 0xacb8、op=6 群は 0xabf0 等) を
呼ぶ。結果コードは [UCB+0x8c] 経由で
回収される。edwecli の輸入は COREDLL /
edwopt / edwgsp のみで、**dbapi2ed への
依存は無い**。dbapi2ed は wceprj が輸入
する SH_* (SH_KeySearchSentence 等 17 件)
の別 API 層であり、Entier エンジン本体
ではない (§8.11.10 の「dbapi2ed 側」は
呼称の不正確さとして訂正する)。実行処理
は edwecli 内 (＋edwopt のセマフォ/IO) で
完結する構造。

**静的同定 3 — 開始パラメータの既定値**:
edjdb ctlStartSystem の変換部 (0x51b8〜)
の実読で、Java int[15] の各要素は 0 の
場合に既定値へ置換されるスロットと、
素通しされるスロットがあることを確認:
置換あり = [0]→0xc00、[1]→2、[2]→10、
[3]→88 (BufferNumber のコンパイル済み
既定値 88 と一致)、[7]→32、[10]→12。
素通し (0 のまま) = [4]、[5]、[6]、[8]、
[9]、[11]、[12]、[13]、[14]。run 58 以降
の全ゼロ指定は「バッファ系は既定値、
その他は 0」の開始だったことになる。

**静的同定 4 — 材料の訂正**: 大辞林の
データ FILE0125 は合成60件 (synth58) に
含まれず、工場 EDDIR の実ファイルである
(synth_list58.txt で確認)。FTS 実行の
対象データは実物。

**-5201 の追跡状況**: リテラル
0xFFFFEBAF は edwecli/dbapi2ed/edjdb の
いずれにも無く、即値合成 (mvn/mov+eor/
lsl/rsb の連鎖) の全数走査でも生成箇所は
検出されなかった (生成は値の受け渡し経由
= 応答フィールド [UCB+0x8c] への書込み
として現れるため、書込み側の同定が別途
必要)。単一同定は未達のまま動的へ進む。

**run 72 の計画 (動的)**: EntierTest21 で
(a) opt11 に jniAllocBuffer(64) の
アドレスを渡す (今回の主修正)、(b) 探査は
軽い順に 無意味語 FTS (索引使用なら高速な
はず) → 稀な語 FTS → 小辞書 FTS → 原件の
『日本』FTS (重い対照)、(c) ctlAux の
所要時間を各探査で計測し、describe/bind/
fetch まで通す。

**run 72 実測 (実行ライン、2026-11-27)**:
ゲスト実行は前任ラインが起動済みで、
ドライバ (drive-jvm72.log) はブート→
ウィザード→ホーム到達 (442.5 秒) を記録。
観測の途中でホスト VM のシャットダウン
(qemu-jvm72.log: systemd-shutdown の
signal 15) により QEMU は終了したが、
テスト本体はそれ以前に完走しており、
結果ファイルは SD イメージ内に完全に
残っていた (sd-jvm72.img の mtime は
シャットダウン前)。entier_result72.txt
(1,818B、TEST21_DONE まで完結) と
entier_hb72.txt を SD から抽出し
work-jvm/ へ保存した。pristine は
開始・終了とも baseline 一致。

- **主結果: opt11 修正が効き、ctlAux は
  全探査で正常復帰した (Data Abort 消滅)**。
  START_B_RC=0、SLOT11_BUF=0xc1bc0、
  CONNECT_B handle=0x10edb928 (run 58
  と同一)。prepare は全探査 [101,1]。
- **ctlAux 所要時間 (同一ラン内の相対
  比較、currentTimeMillis 差分)**:
  NONSENSE (ZZQXW) 74ms、RARE (源氏物語、
  大辞林) 71ms、VISUAL (源氏、ビジュアル
  古典) 25ms、HEAVY (原典の『日本』、
  大辞林) 0ms。**全探査とも 74ms 以下で、
  run 70 の約837秒は再現しなかった**。
  ハートビートは HB 0 の1行のみ (テスト
  全体がハートビート間隔 10 秒より速く
  進んだことと整合)。run 70 の遅延は
  SQLExecute 自体の所要時間と §8.11.12
  で解釈したが、本実測とは両立しない
  (並行ゲスト競合下の壁時計だった可能性
  が高い)。絶対値は参考値、相対比較では
  「重い対照ほど遅い」という傾向も無い。
  実行が遅延評価型 (実走査は fetch 側)
  である可能性が残るが、後述の bindcols
  失敗のため fetch での切り分けは未達。
- **結果ファイル中の探査語が '????' と
  化けているのは書出し側の符号化による
  見かけであることを実物で確定**:
  EntierTest21.class の文字列定数には
  源氏物語・日本 が UTF-8 のまま在り
  ('????' の定数は無い)。エンジンへ
  渡った SQL の char[] は実物の日本語。
- **describe は全探査で成功**: 列数 1、
  総データ長 4、列記述子は type=0xf1・
  size=4 (WORD_NUMBER の1列のみ)。
- **新たな障壁: ctlBindCols が全探査で
  例外 -1515 (state=R3002、
  KFWJ00100-E、detail=[*]) を投げ、
  fetch には到達しなかった**。当時の
  呼出形 (EntierTest21.java 実物):
  colLens=[4] (記述子の size 欄)、
  dataBuf=jniAllocBuffer(4)、
  indBuf=jniAllocBuffer(4)。AUX_RC と
  SLOT11 は全探査とも 0 (行数の確定は
  fetch が前提のため未達のまま)。
  -1515 の意味と bind の正しい呼出形
  (引数の解釈、execute 前後での順序、
  バッファ寸法) の同定は次ラインの課題。
- 副次: DISCONNECT_OK、END_RC=0、
  TEST21_DONE まで正常終了。開始・接続・
  prepare・execute・describe までの
  チェーンが Java API 経由で初めて
  一気通貫した。

#### 8.11.13 bind/fetch 完走ライン (2026-11-27、-1515 の同定と呼出順序)

§8.11.12 の残件 (ctlBindCols の -1515) を引き継ぐ。
着手時確認: pristine sha256 は baseline 一致、
空き 103G (自ラインの整理対象なし。大きな
ファイルは全て並行ラインの SD イメージ)。
ラン番号は 73 以降。

**静的同定 1 — JNI ctlBindCols の引数解釈は
正しい (§8.11.9 を実読で再検証)**: edjdb
ctlBindCols 本体 (RVA 0x27c0) を全読した。
JNIEnv 呼出で colLens 配列の長さ (r8) と
要素ポインタ (r7) を取得し、列番号 r4=1..
に対し veneer 0x5b90 を列ごとに呼ぶ。
引数は (接続セル, 文ID, 列番号 (1 始まり),
データポインタ, バッファ長=colLens[i],
インジケータポインタ=&indBuf[i]) で、
データポインタは呼出ごとに colLens[i]
ずつ進む (パック配置)。veneer 0x5b90 の
先は edjdb IAT スロット 0x9068 =
e_rdb_SQLBindCol と実物で確認。よって
§8.11.9 の同定 (colLens=列ごとのバッファ長、
dataBuf はパック、indBuf は列ごとの 4 バイト)
は実物と一致する。エラー時は veneer の
戻り値 (エンジンのエラーコード) をそのまま
例外化する (末尾 0x28a8〜、ヘルパ 0x19ec)。

**静的同定 2 — 実ドライバ EntierDal の
呼出形と順序 (決定的)**: EntierDal 内の
SQLBindCol 呼出は veneer 0x5758 経由の
1 箇所のみ (ラッパ 0x2b78)。ラッパは
列ごとの 12 バイトレコード {データポインタ,
バッファ長, インジケータポインタ} を読み、
列番号 1 始まりで SQLBindCol を列ごとに
呼ぶ (JNI 側と同型)。順序は DAL の文
オブジェクトのメソッド 0x1ce8 が実証する:
**prepare ラッパ (0x2a7c = SQLPrepare +
SQLBindParam ループ) → bind ラッパ
(0x2b78)、execute は別メソッド (0x1d58 →
0x2c40 = SQLExecute) で後段**。つまり
製品の順序は **prepare → bind → execute →
fetch** で、run 72 の順序 (execute →
describe → bind) とは異なる。なお DAL は
bind 前に describe を使わない (列記述は
自前の知識から構築する)。

**静的同定 3 — エンジン側 worker の検証
条件 (edwecli RVA 0x194d0、op=13 本体)**:
検証は (a) 列番号が 1..列数 内、(b) データ
ポインタ ≠ 0 (失敗コード内部値 1)、
(c) インジケータポインタ ≠ 0 (同 3)、
(d) バッファ長 ≥ 列の必要サイズ (同 2、
サイズ計算は 0x220e8)、(e) 型 0xc5 の
列はバッファ長が偶数。失敗時は
[UCB+0x8c] へ **-1306** を書く。run 72 の
引数 (列番号1、列数1、ポインタ非 NULL、
長さ4 = describe の size) は全条件を
満たすため、**-1515 は worker の検証では
発生し得ない**。ディスパッチャ (0xad74) は
op=13 の前に文状態 ([文ノード+0xe] が
1 または 2) を要求するゲートを持つ。
以上と静的同定 2 を合わせ、-1515 は
「実行済み文への bind」という文状態/順序
エラーの帰結とみるのが最も整合的である
(生成箇所の単一同定は未達: -1515 の即値
合成パターンは edwecli/edwopt/edwgsp の
全数走査で検出されず、値の受け渡し経由で
[UCB+0x8c] へ現れる)。run 73 で順序を
変えた対照実験により動的に判別する。

#### run 73 実測 (2026-11-27、EntierTest22、証拠 work-jvm73/entier_result73.txt)

- 対照 (文A、run 72 と同じ順序 prepare→execute→describe→bind):
  prepare OK、execute RC=0、describe は列数1・type=0xf1・size=4、
  **bind は -1515 を再現**。
- 本命 (DAL 順序 prepare→describe→bind→execute→fetch、文は
  探査ごとに新規): **4 探査全てで BINDCOLS_OK**。describe は
  execute 前でも成功し同値を返した。execute は全て RC=0
  (所要 0〜78ms、fetch 側への遅延評価の兆候なし)。
- しかし **fetch は 4 探査全てで例外 -4005** (state=R3002、
  KFWJ00100-E) を row 0 で投げた。NONSENSE (0 件のはず) でも
  HEAVY (多数件のはず) でも同一であり、結果集合の内容に
  依存しない。**-1515 の障壁は呼出順序の是正で突破、障壁は
  fetch の -4005 へ移動した**。

#### -4005 の静的同定 (run 73 後)

- edjdb の ctlFetch 本体 (RVA 0x2a64) を再読し §8.11.9 の
  解釈が正しいことを再確認 (SQLFetch (接続セル, 文ID) を呼び、
  成功時に SetByteArrayRegion で dataBuf→out1・indBuf→out2 を
  各配列長でコピー、負値は例外化)。-4005 は SQLFetch 本体
  (edwecli) からの戻り値である。
- EntierDal の行取得を全数走査で再確認したところ、製品の
  主経路は **SQLPackFetch** (veneer 0x571c) で、DAL の文
  オブジェクトのメソッド (RVA 0x1900) が
  SQLPackFetch(接続セル, 文ID, &stmt[0x38], &stmt[0x3c]) を
  直接呼び、戻り 100 (SQL_NO_DATA) を EOF=1 に写像する。
  plain SQLFetch のラッパ (RVA 0x2cc0、引数は (接続セル,
  文ID) のみ) も存在し DAL の別メソッドが使う。
- edjdb は JNI として **ctlPackFetch (RVA 0x2b6c) と
  ctlFetchScroll (RVA 0x2c80) も輸出**しているが、SD 上の
  EntierJniCall.class (1,301 バイト) は ctlFetch しか宣言して
  いない。本体実読による ctlPackFetch の JNI 形状:
  (conn, unused, short stmtId, byte[] out1, int dataBuf,
  int unused6, byte[] out2, int indBuf, int unused9,
  int packOff) → SQLPackFetch(conn, stmtId, indBuf+packOff,
  indBuf+packOff+4) を呼び、成功時に dataBuf→out1・
  indBuf→out2 をコピーしてエンジン結果を返す。
  ctlFetchScroll は末尾に short の方向引数を取る
  (SQLFetchScroll (conn, stmtId, 方向))。
- edwecli の SQLFetch / SQLPackFetch 本体は共通の第1段
  (結果オブジェクト [文ノード+0xa04]+8 への間接呼出) を
  持ち、後段の worker op のサブレコード長が違う
  (fetch=4、pack=12 で 2 本の出力ポインタを運ぶ)。
  -4005 の即値合成は edwecli / edwopt / edwgsp の全数走査で
  特定できず (値は受け渡し経由で現れる。-1515 と同型)。

#### 付記: SD 構築ツールのバグ (run 74 構築時)

build_sd 系スクリプト (fatadd_manual 由来) の make_alias に
無限ループがある。/jtest 内の Entier* ファイルの 8.3 エイリアス
ENTIER~1.CLA 〜 ENTIER~9.CLA が枯渇した状態で次の Entier* を
追加すると、候補生成が `cb[:6] + '~' + str(n)` を 8 文字に
切り詰めるため n>=10 で候補が ENTIER~1 に戻り、空きが永遠に
見つからずループする (run 74 構築で実発生、約3.7時間を浪費)。
是正は候補を `cb[:8-len(tail)] + tail` で作ること
(work-jvm74/build_sd74.py に適用済み、エイリアスは
ENTIE~10.CLA 以降が採番された)。work-jvm72/build_sd72.py 等の
同系コピーにも同じ欠陥が残っている。

#### run 74 実測 (2026-11-27、EntierTest23、証拠 work-jvm74/entier_result74.txt)

再コンパイルした EntierJniCall (ctlPackFetch / ctlFetchScroll
宣言を追加) をステージングして 3 変種を比較した。

- **PLAIN (非 FTS、`WHERE WORD_NUMBER=100`、DAIJIROIN) で
  ctlFetch が成功し、行を取得した**: FETCH_PLAIN_0_RC=0、
  行データ `64 00 00 00` = **WORD_NUMBER=100** (照会どおり)、
  インジケータ 0。2 回目の fetch は RC=100 (SQL_NO_DATA、
  所要 17,865ms — EOF 確定までの走査コストとみられる)。
  **Java API 経由の行取得はここに到達**。
- FTS 探査では変種ごとに異なるエラー: ctlFetch = **-4005**
  (run 73)、ctlPackFetch = **-1514**、ctlFetchScroll = **-565**。
  ctlPackFetch は PLAIN でも -1514 であり、こちらの呼出形の
  問題 (後述) とみられる。
- 静的追加同定: ①EntierDal は SQLIncFetch を import して
  おらず、製品の検索行取得は PackFetch 経路。②DAL は文の
  付け替え時に SQLSetStmtAttr(conn, stmtId, **-100**, &値) を
  呼ぶ。edjdb の ctlSetStmtAttr (RVA 0x28f4) も属性 -100 を
  固定で使い、残り引数を 0x1c バイトの値構造体に詰める。
  ③ctlPackFetch の 2 スロットは DAL では文オブジェクトの
  フィールド (&stmt[0x38], &stmt[0x3c]) で、呼出前に初期化
  されている — run 74 ではゼロ初期化のバッファを渡したため、
  スロットは「受信バッファへのポインタとその容量」を
  入力として要求し、ゼロが -1514 (無効なバッファ) を招いた
  という仮説が立つ。

#### run 75 実測 (2026-11-27、EntierTest24、証拠 work-jvm75/entier_result75.txt)

- ctlPackFetch のスロット事前初期化 ({受信バッファ
  ポインタ, 容量 8192}) でも **-1514 は不変** (PLAIN・RARE
  とも)。スロット入力仮説は棄却された。
- ctlIncFetch (params 空) は **-1304** (引数検証系。
  bind worker の -1306 と同じ -13xx 家族)。失敗後の
  ctlFetch は **-1310** (文の状態が壊れる)。
- 実行済み文への 2 回目の ctlAux は **-502**。
- 静的追加同定 (worker 経路): ディスパッチャ 0xad74 は
  op を振り分け、fetch (op 4) と pack (op 12) は状態
  ゲートなしで worker 呼出 A (0xabf0) へ入る。文状態
  [文ノード+0xe] が 2 (実行済み) なら op 4/9/10/12 は
  worker 入口 0xeafc の跳躍表へ、状態 1 (準備済み) なら
  0xbcc0 で自動実行してから戻る。op 4 の worker は
  2 段 (0x17b74 → 0x19ab8) で、第 1 段は結果種別
  ([[文+0x18]+8] の halfword ∈ {0,2,4,5,7}) とモード
  ([ctx+0x14]、fetch=1 / IncFetch=2) で生産関数を選ぶ。
  op 10 (IncFetch) も同じ第 1 段を共有する。
- 開始パラメータの静的同定: ctlStartSystem の JNI は
  **int[16]** を読み (従来テストは int[15] で 1 要素
  読み過ぎていた)、0x80 バイト構造体へ詰める。既定値の
  ある要素は e0=0xc00 (メモリ KB)、e1=2、e2=10、e3=88、
  e4=120、e7=32、e10=12 で、残り (e5,e6,e8,e9,e11,e12,
  e14,e15) は既定値なし。JNI ゲッタの既定値は FTS
  Trie=34、FTS Index=34、COMP バッファ数=8、メモリ上限
  =0x100000。FTS 用スロットがゼロのままでは FTS 検索の
  実行結果が fetch できない (-4005) という仮説が残る。

#### run 76 実測 (2026-11-27、EntierTest25、証拠 work-jvm76/entier_result76.txt)

- ctlIncFetch の params 変種 ({10,0} / {1,0} / 8 バイト
  ゼロ / {10,0,0,0,0,0,0,0}) は全て **-1304** で不変。
  params の内容は -1304 の原因ではない (呼出形そのものか、
  IncFetch の前提条件が別にある)。
- 開始パラメータ全埋め構成 (e5,e6,e8,e9,e11,e14,e15=34、
  e12=8) は **開始自体が -317** (パラメータ検証) で失敗。

#### run 77 実測 (2026-11-27、EntierTest26、証拠 work-jvm77/entier_result77.txt)

開始パラメータを 1 スロットずつ＋組合せで二分探索した
(各サイクル: 開始→接続→FTS RARE の fetch 1 回)。

- 単独: e6=34 / e11=34 / e12=8 / e14=34 / e15=34 は開始 OK
  だが fetch は -4005 のまま。e5=34 / e8=34 / e9=34 は
  単独では開始 -317。
- **組合せ {e8=34, e9=34, e12=8} (C1) では開始 OK で、
  fetch のエラーが -4005 から -4054 へ変化した**。
  e8/e9 (構造体 +0x1c/+0x20) と e12 (+0x38) が FTS
  バッファ系であることが実測で裏付けられた。
- {e11,e15,e6} 構成 (C2) は -4005 のまま。-317 の発生は
  スロット単独の可否だけでは決まらず (C1 は e8/e9 を
  含むのに開始成功)、直前サイクルの終了状態にも依存する
  可能性がある。

#### run 78 実測 (2026-11-27、EntierTest27、証拠 work-jvm78/entier_result78.txt)

- {e8=34, e9=34} だけでも **-4054** (e12 は不要)。
  e14/e15・e6・e11 の追加、e12=34 でも -4054 のまま。
- e8/e9 を 255 や 1024 に増やすと開始が **-930**
  (資源確保失敗) になり、34 が想定規模と分かる。
- **決定的な静的発見**: EntierDal 内の UTF-16 文字列に
  製品の実検索 SQL があった:
  `SELECT WORD_NUMBER FROM <表> WHERE CONTAINS(FULLTEXT, ?)=TRUE`
  — **検索語はリテラルではなく束縛パラメータ `?`**。
  DAL の prepare ラッパは SQLPrepare の後に SQLBindParam
  をパラメータごとに呼ぶ。リテラル形では prepare/execute
  は成功しても FTS の fetch 生産側が検索文脈 (束縛
  パラメータ記述子) を欠いて -4005/-4054 になる、という
  仮説が立つ。
- ctlBindParams の JNI 形状を本体 (RVA 0x261c) から確定:
  (conn, unused, short stmtId, int unused4, byte[][] values,
  long[] bufAddrs)。JNI は各値バイト列を対応する
  ネイティブバッファへコピーしてから
  SQLBindParam(conn, stmtId, 番号, buf, buf+4) を呼ぶ。

#### run 79 実測 (2026-11-27、EntierTest28、証拠 work-jvm79/entier_result79.txt)

- パラメータ形 (prepare → ctlBindParams → ctlBindCols)
  では **ctlAux (execute) が -326** になった (全変種)。
  障壁が fetch から execute へ前進した。prepare の戻りは
  [101,1]、bindParams / bindCols 自体は例外なし。
- 静的追加同定: DAL の prepare ラッパの SQLBindParam
  呼出は引数 (conn, stmtId, 番号, field0, field1) で、
  レコードは 8 バイト {field0, field1}。JNI 側は
  (…, buf+4, buf) の順で渡す。よって値バイト列の
  レイアウトは **{u32 長さ, データ…}** (buf+0 が長さ
  セル、buf+4 がデータ先頭) と読むのが整合的で、run 79
  はデータのみを渡したため長さセルに文字列の断片が
  入り、execute が -326 になったという仮説が立つ。

#### run 80 実測 (2026-11-27、EntierTest29、証拠 work-jvm80/entier_result80.txt)

- 値レイアウトを {u32 長さ, データ} にしても execute の
  **-326 は不変** (UTF-16LE / UTF-16LE+NUL / SJIS、
  {e8,e9} 開始でも同一)。
- 静的追加同定 (bind param worker、edwecli RVA 0x19830):
  パラメータスロットは 8 バイト {field1, field0} で、
  worker は field1 をポインタとして参照し先頭バイトの
  符号を見る (負なら NULL パラメータ扱いで field0 の
  非 NULL 要求を免除)。ODBC の (インジケータ, データ)
  対応では field1=インジケータセル (buf+0)、
  field0=データ (buf+4) となり、run 80 のレイアウトと
  一致する。それでも -326 であるため、原因はレイアウト
  ではなくデータ内容かパラメータ型の解釈側にある。

#### run 81 実測 (2026-11-27、EntierTest30、証拠 work-jvm81/entier_result81.txt)

インジケータ値の変種を検証した (データは buf+4):

- ind=-2 / ind=4 (文字数) / ind=12 (合計長) / UTF-16BE
  はいずれも execute **-326**。
- **ind=0 (NUL 終端文字列として扱う) だけが execute
  成功 (AUX_RC=0)**。ただし fetch は -4005 に戻った
  (ゼロ開始パラメータ時)。
- 静的追加同定: -4005 の生成サイトの一つは edwecli
  RVA 0xe6de8 (mvn #0xf00 / eor #0xa4 の合成、[UCB+0x8c]
  へ書込)。その直前の分岐 (0xe68f0 / 0xe68fc) は
  ある文脈オブジェクトの [ctx+0x1ec] が NULL のときに
  ここへ落ちる — FTS 検索文脈が未構築であることを
  示す形である。

#### run 82 実測 (2026-11-27、EntierTest31、証拠 work-jvm82/entier_result82.txt)

{e8=34, e9=34} 開始＋パラメータ形 (ind=0) で、fetch の
エラーが**検索ヒットの有無で分離**した:

- RARE (源氏物語、ヒットあり) → **-4053**
- VISUAL (源氏、ヒットあり) → **-4053**
- NONSENSE (ヒットなし) → **-4054**
- リテラル形 RARE → **-4054** (リテラルは実質的に
  検索されていない＝空結果と同じ扱い)

すなわち **FTS 検索そのものは束縛パラメータ形で実行
でき、ヒットの有無まで判定できる**。残る障壁は
ヒット行の配送 (-4053) のみ。PackFetch はこの構成でも
-1514 のまま。

#### run 83 実測 (2026-11-27、EntierTest32、証拠 work-jvm83/entier_result83.txt)

- ctlSetStmtScroll (属性 -1) は文の状態によっては
  **-1514**。FetchScroll は -565 のまま。
- ctlSetStmtAttr (属性 -100) は prepare 後の文では
  受理されるが、ゼロ構造体でもバッファ記述子形でも
  その後の **execute が -1305** (検証エラー) になり、
  構造体の内容が正しくないことが分かる。prepare 前の
  文への設定は -1514。
- -4053 の fetch を繰り返すと文が壊れて -1310 になる
  (run 75 と同型)。PackFetch は -1514 のまま。

#### §8.11.13 の結論 (run 73〜83)

1. **-1515 は解決**: 原因は呼出順序。製品ドライバ
   EntierDal の順序 (prepare → bind → execute → fetch)
   に従えば bind は成功する。JNI ctlBindCols の引数
   解釈は §8.11.9 どおり正しい。
2. **検索行の取得に到達**: 非 FTS の SELECT
   (`WHERE WORD_NUMBER=100`) で ctlFetch が
   WORD_NUMBER=100 の行を返し、次行は RC=100
   (SQL_NO_DATA) になった (run 74)。
3. **FTS (CONTAINS) 検索は実行可能で、ヒットの有無
   まで判定できる**: 前提は (a) 検索語をリテラルでなく
   束縛パラメータ `?` で渡す (製品の実 SQL 形)、
   (b) パラメータのインジケータは 0 (NUL 終端文字列)、
   (c) 開始パラメータ int[16] の e8/e9 に FTS バッファ
   既定値 34 を入れる (入れないと -4005、入れると
   ヒットなし=-4054 / ヒットあり=-4053 に分離)。
   リテラル形は実質的に検索されず空結果扱いになる。
4. **残る未達は FTS ヒット行の配送 (-4053) のみ**。
   候補は文属性 -100 (SQLSetStmtAttr) の 28 バイト
   構造体の内容同定で、run 83 ではゼロ/推測形ともに
   execute -1305 となり未同定。PackFetch (-1514) と
   IncFetch (-1304) の呼出形も未解決のまま残る。
   次段は DAL の文属性ブロック (オブジェクト +8 の
   28 バイト) の構築箇所の実読が最短経路である。

#### 8.11.14 FTS ヒット行配送ライン (2026-11-28、文属性 -100 の同定)

§8.11.13 の残件 (文属性 -100 の 28 バイト構造体の
内容同定と FTS ヒット行の配送) を引き継ぐ。
着手時確認: pristine sha256 は baseline 一致、
空き 102G (自ラインの整理対象なし。大きな
ファイルは並行ラインの SD イメージ)。ラン番号は
84 以降。作業物は work-jvm84/。

**静的同定 1 — DAL 文オブジェクトの実読
(EntierDal.dll、veneer 表は輸入名の並びと
12 バイト間隔から全数確定: SQLSetStmtAttr の
veneer は 0x5728、呼出箇所は 0x1bcc の 1 件のみ)**:

- コンストラクタ (RVA 0x1a28): vtable
  (0x41af627c) を設定し、+8 から 32 バイトを
  memset 0、その後 **バイト [+0x1c] = 0x11** を
  書く。属性ブロックは obj+8 の 28 バイトで、
  ブロック +0x14 バイトの既定値は 0x11。
- 作業バッファ設定 (0x1c50、呼出元は親
  オブジェクト構築 0x3c9c で文オブジェクトは
  親 +0x30 に埋め込み): operator new
  (veneer 0x5a08、bad_alloc の RTTI から同定)
  で **900 バイト**を確保し +0x2c (基底) /
  +0x28 (容量 = 900) へ格納、レイアウト関数
  (0x1ab4) を **A=1, B=1** で呼ぶ。
- レイアウト関数 (0x1ab4、引数 (this, A, B)、
  容量 > 5AB を要求、整列補助 0x19ec は
  4 バイト境界への切り上げ):
  [+0x10] (ブロック +8) = bufBase、
  P1 = align4(bufBase + 4AB) を [+0x14]
  (ブロック +0xc) へ格納し P1 の AB バイトを
  memset 0、P2 = align4(P1 + AB) を [+8]
  (ブロック +0) へ、(bufBase + 容量) − P2
  (残量) を [+0xc] (ブロック +4) へ、
  A を [+0x18] (ブロック +0x10) へ、B を
  obj+0x30 へ書く。
- attach (vtable slot 1、0x1b70): 文の
  付け替え時に 0x1ab4 で再レイアウトした後、
  SQLSetStmtAttr(connCell, stmtId, **-100**,
  **this+8**) を呼ぶ。製品の順序は attach
  (属性設定) が prepare より前段だが、JNI 経由
  では未 prepare 文への設定が -1514 になる
  (run 83 実測) ため、JNI では prepare 後に
  設定する。
- PackFetch メソッド (0x1900):
  SQLPackFetch(connCell, stmtId, &obj[0x38],
  &obj[0x3c])。成功後は P1 バッファ
  (obj+0x14) をカーソル (obj+0x34) で走査し
  0xF0 バイトを探す — パック行データは
  エンジンから P1 側へ置かれる形である。

すなわち製品の属性ブロック (900 バイト、
4 整列基底 X) は {+0: X+8, +4: 892, +8: X,
+0xc: X+4, +0x10: 1, +0x14 バイト: 0x11,
+0x18: 0}。

**静的同定 2 — edjdb ctlSetStmtAttr
(RVA 0x28f4) の再読**: JNI の詰めは
{+0: a, +4: b, +8: d+c, +0xc: c, +0x10: e,
+0x14 バイト: **0x10 固定**, 残り 0} で
EntierJniCall の記録どおり。DAL 実物との
唯一の差異は +0x14 バイト (JNI 0x10 /
DAL 0x11)。DAL 幾何への写像は a=X+8、
b=892、c=X+4、d=−4 (d+c = X = bufBase)、
e=1。run 83 の S2 (全ゼロ) / S3 (記述子形)
は +0xc がポインタでない、+0x10 = 0 等、
複数項目が実物と乖離しており、-1305 の
単独原因は切り分けられていない。run 84 で
実物複製形 (タグバイトのみ JNI 固定の
0x10) を試し、受理されるかで 0x10/0x11 の
意味を切り分ける。

**静的同定 3 — edwecli 側の SetStmtAttr
処理 (run 84 中)**: クライアント層
(e_rdb_SQLSetStmtAttr 本体、edwecli
RVA 0x53b0) は属性 -100 の場合、worker
op 0x4e (0xa478 経由) の後に op 0xb の
サブ要求 {stmtId, &{属性 s16, 値ポインタ}}
をディスパッチャ (0xad74) へ送る。
op 0xb の worker (0xacb8) は状態ゲートを
持ち、組み合わせが合わない場合は
[UCB+0x8c] へ **-1514** を書く (生成箇所の
一つを単一同定)。属性 -1 (スクロール) は
値 u16 ∈ {0,1} 以外で -565、未対応属性も
-565 (0x53b0 内)。属性 -100 の配送先は
op 0x4e 側の worker (edwopt 側) とみられ、
記述子の格納はそちらで行われる。

#### run 84 実測 (2026-11-28、EntierTest33、証拠 work-jvm84/entier_result84.txt)

{e8=34, e9=34} 開始＋束縛パラメータ形
CONTAINS (ind=0)、prepare → bindParams →
bindCols の後に ctlSetStmtAttr で DAL
複製幾何を渡した (対照 C0 は属性なし)。

- C0 (属性なし、源氏物語): execute RC=0、
  fetch は -4053 (run 82 の再現、構成の
  正しさを確認)。
- **V1 (900 バイト複製、a=X+8, b=892,
  c=X+4, d=−4, e=1): SetStmtAttr 受理、
  execute RC=0 — run 83 の -1305 は解消**。
  タグバイト 0x10 (JNI 固定) でも DAL 幾何は
  受理され、-1305 の原因は幾何の乖離
  (+0xc がポインタでない等) であったと
  切り分けられた。
- V1 の PackFetch は **-4053** (従来の
  -1514 から変化。記述子が登録され、
  パック配送の段まで到達した証拠)。
  その後の plain fetch は -1514 (文が
  壊れる、従来型)。
- **V2 (8192 バイト複製): execute RC=0。
  plain fetch は -1514** (C0 の -4053 と
  異なる — 属性設定済みの文では plain
  fetch が禁止され、パック経路専用に
  なる)。PackFetch は -4053。
- **V3 (ヒットなし語、900 バイト複製):
  execute RC=0、plain fetch -1514、
  PackFetch は -4053**。すなわち属性
  設定後の PackFetch の -4053 はヒットの
  有無に依存しない (run 82 の -4053/
  -4054 の分離は plain fetch 経路の話)。
- 作業バッファのダンプ (全変種共通):
  エンジンが書いたのは **P1[0] = 0xE0 の
  1 バイトのみ** (領域1 の u32 と領域3 は
  ゼロのまま)。DAL 側の実読では要素ごとに
  (タグバイト, u32 値) の対が並ぶ形式で、
  0xE0 は 0x17ac が「要素あり」と判定する
  タグの一つ。ただし値の u32 は 0 で、
  行データ自体はまだ届いていない。

到達点: **文属性 -100 の構造体は同定完了
し、設定→実行まで実証済み**。残る障壁は
PackFetch の -4053 (パック行の生産失敗)
のみ。未切り分けの候補: (a) attach の
実引数 A/B (製品では接続オブジェクトの
フィールド +0x14/+0xc から供給され、
0x1c50 の初期値 1/1 とは限らない。
A = パック当たり行数、B = 列数の解釈)、
(b) 生産関数が要求する結果種別側の前提。
run 85 で A の変種と実行直後 (fetch 前) の
バッファダンプを試す。

#### run 85 実測 (2026-11-28、EntierTest34、証拠 work-jvm85/entier_result85.txt)

A を変えた複製幾何 (B=1、幅 8192) で再試行。

- U1 (A=20): execute RC=0。**実行直後の
  ダンプで、タグ配列 P1 の先頭 A バイトが
  0xE0 で初期化されている**ことを確認
  (オフセット 80〜99 = P1[0..19]、全て
  0xE0。領域1・領域3 はゼロ)。PackFetch は
  -4053 (スロットは 0 のまま、バッファ
  無変化)。2 回目の PackFetch は -1310
  (失敗した PackFetch で文が壊れる)。
- U2 (A=100): execute RC=0、PackFetch
  -4053。タグは P1[0..99] の 100 バイトが
  0xE0 (オフセット 400〜499)。
- U3 (A=20、ヒットなし語): execute RC=0、
  タグは同じく A バイト 0xE0、PackFetch
  -4053。

切り分け結果: **(a) A/B は主因でない**
(A=1/20/100 のいずれでも PackFetch は
-4053)。execute はタグ配列を A 件 0xE0
(「空」タグ) で初期化するが、値の生産は
fetch 側の生産関数が担い、それが -4053 で
止まる。0xE0 はヒット有無にも無関係
(U3 でも同じ初期化)。残る候補は (b)
生産関数側の前提 — fetch worker 第1段
(0x17b74) の前段検証 (0xbdf8c、引数
0x41) は結果列ごとの検証ループ
(0x419edbe4) を持ち、-4053 はこの段か
種別別生産関数 (型 {0,2,4,5,7} →
0x17ca0/0x20288/0x20488/0x20708/0x20894)
の内部から返る。次段の実測候補として、
スクロール属性 (-1) を prepare 後に設定
して FetchScroll で束縛列へ行を受ける
経路 (製品 DAL は使わないが、行配送の
別経路として) を run 86 で試す。

#### run 86 実測 (2026-11-28、EntierTest35、証拠 work-jvm86/entier_result86.txt)

スクロール経路の検証 (いずれも
CONTAINS 束縛形、源氏物語):

- S1 (prepare → bind → SetStmtScroll):
  **設定自体が -1514** で拒否。execute は
  RC=0、FetchScroll は -565。
- S2 (setAttr → execute → SetStmtScroll):
  設定は **-1515** (呼出順序エラー)。
  FetchScroll は -565。
- S3 (SetStmtScroll → setAttr → execute):
  設定 -1514、execute RC=0、FetchScroll
  -565、PackFetch は -4053 (不変)。

**スクロール経路は閉鎖**: 属性 -1 は
JNI 経由ではどの文状態でも設定できず
(未 prepare/run 83・prepared -1514・
executed -1515)、フラグ 0x59 が立たない
ため FetchScroll は -565 のまま。
op 0xb worker (0xacb8) の実読との対応は
取れておらず (状態値の対応付けが未確定)、
実測を優先して記録する。

**IncFetch の呼出形 (静的同定、run 86)**:
edjdb ctlIncFetch (RVA 0x2d98) の実読で
確定。Java の byte[] params の先頭 u16 を
ヘッダとして要求バッファ長を決め
(0x5ca0)、要求 {u16 stmtId, params の
残り} と JNI 内部生成の 48 バイト作業域
(byte[48] の要素ポインタ) で
e_rdb_SQLIncFetch(connCell, stmtId, 要求,
作業域) を呼ぶ。**作業域は Java 側へ
コピーバックされず** (戻り値は 0 か例外
のみ)、ctlIncFetch 単独では行データを
Java へ配送できない — カーソル前進専用の
プリミティブと同定した。params 本体の
意味論 (エンジン op 10 の要求形式) は
未確定のまま残る。

#### 本ライン (run 84〜86) の総括

- **任務 1 (文属性 -100 の同定): 完了**。
  28 バイト構造体は DAL 実読で完全同定し
  (900 バイト作業域、{P2, 残量, 値配列
  基底, タグ配列基底, A, タグ 0x11, 0})、
  JNI 経由の複製 (タグのみ 0x10) で
  execute の -1305 が解消し、文がパック
  モードへ移行するところまで実証した。
- **任務 2 (FTS ヒット行の Java 配送):
  未達**。残る障壁は fetch 生産関数の
  -4053 のみ。属性なし plain fetch では
  ヒット -4053 / 非ヒット -4054 と分離
  しており、エンジン内ではヒット判定まで
  済んでいるが、行の実データがどの経路
  (plain / Pack / Scroll / Inc) でも
  Java 側へ渡らない。次段の候補は
  (i) fetch worker 前段検証 0xbdf8c と
  種別別生産関数の実読による -4053 の
  生成条件の特定、(ii) 製品 (wceprj) が
  DAL 経由で使う SQL 文形・列集合との
  差分確認 (現行は WORD_NUMBER 単列)。
- 任務 3: PackFetch の呼出形は DAL・JNI・
  worker の3層で同定完了。IncFetch は
  上記のとおり配送不可まで同定。
- 成功構成 SD: dynamic/jvm/sd-jvm84.img
  (属性受理の構成)。証拠は work-jvm84/
  entier_result84.txt、work-jvm85/
  entier_result85.txt、work-jvm86/
  entier_result86.txt。pristine eMMC の
  sha256 は開始・終了時とも baseline
  一致。

#### 8.11.15 FTS 生産関数 -4053 の条件同定ライン (2026-11-28)

§8.11.14 の次段候補 (i)(ii) を引き継ぐ。着手時確認:
pristine sha256 は baseline 一致、空き 101G
(自ラインの整理対象なし)。作業物は work-jvm87/。
ラン番号は 87 以降。

**静的同定 1 — -4053 の生成箇所は全モジュールで
1 件のみ (決着)**: Entier 関連全モジュール
(edwecli / edwopt / edwgsp / edwdif / edwexp /
edwsta / edwmap / EntierDal / edjdb) に対し、
定数リテラル (0xFFFFF02B) と mvn/eor 合成
パターンを全数走査した。-4053 の生成は
**edwecli RVA 0xed98c の 1 件のみ**
(mvn r3, #0xf00 / eor r3, r3, #0xd4 →
[UCB+0x8c] へ書込)。-4054 は同走査で
0xf8134 / 0xf8184 の 2 件 (いずれも関数
0xf8084 内)。よって plain fetch の -4053
(run 82) も PackFetch の -4053 (run 84/85)
も同一箇所の帰結である。

**静的同定 2 — 生成関数 0xed93c の意味と
-4053 の条件 (決着)**: 関数 0xed93c は
接続コンテキスト (UCB) のレジストリ
([UCB+0x954] のリスト) に登録された
ファイル/テーブルオブジェクト (以下ノード)
の「オープン確保＋現在レコード読取り」関数
である。ノードの主要フィールド: +0 次要素、
+4/+8 キー、+0x10 s16 状態、+0x14 値、
**+0x18 オープンハンドル (0 = 未オープン)**、
+0x20 名前文字列、+0x24 所有者オブジェクト、
**+0x80 状態バイト (1 = 登録済み・未オープン、
2 = オープン済み)**、+0x90/+0xa0 は入口で
クリアされる。主経路が成功すると状態バイト
へ 2 を書き、[+0x18] に取得したハンドルを
格納してから読取り段 (0xed7f0) へ進む。
入口の検査は以下のとおりで、**-4053 は
3 条件が全て揃ったときにだけ生成される**:

- [node+0x80] == 1 (未オープン)、かつ
- [node+0x18] == 0 (ハンドルなし)、かつ
- 呼出側が渡すサイズ値 *arg2 > 0x400 (1024)

サイズが 0x400 以下なら主経路へ進んで
オープンを試みる。[node+0x80] != 1
(オープン済み) の場合はサイズ検査自体が
なく直接読取り段へ進む。主経路の内部では
応答レコード検証関数 0xf8084 (状態 s16 が
-1 / 0x28 / 0x29 のいずれでもなければ
**-4054**) が呼ばれ (呼出箇所 0xedb64)、
run 82 の「ヒットなし = -4054」はサイズ
検査を通過した後のこの段の帰結と整合する。
なお [[node+0x24]+0x6c] != 4 の場合は
主経路内で -4011 (0xedb48、mvn #0xf00 /
eor #0xaa) になる分岐もある。

**静的同定 3 — fetch 生産から -4053 への
到達経路**: worker 第 1 段 (0x17b74) は
前段検証 0xbdf8c (引数 0x41) を呼ぶが、
そちらの列ごとの検証ループは 0xbdbe4 で、
対象は別のレジストリ ([UCB+0x9b4]) であり
-4053 とは無関係である (前任ラインの候補
(i) の前段検証はこの意味で決着)。生産関数
(型 0 mode 1 = 0x1f530、型 2 = 0x20288、
型 4 = 0x20488、型 5 = 0x20708、型 7 =
0x20894、型 0 mode≠1 = 0x1f1e4) は全て
保留アイテムの解決へ合流する: 0x1f530 /
0x1f1e4 は 0x23ad8 → 0x23984 (アイテムの
種別 [item+0x24] が 0x64 / 0x65 / 0xc8 の
ものだけを処理)、型 7 は 0x27858 を直接
呼ぶ。アイテム解決ディスパッチャ 0x27858
は [item+0x24] の種別で分岐し (0x64 →
0x27270、0x65 → 0x276a8、0x66 → 0x26bd0、
1..2 → 0x26dfc、0 以下 / 3 / 0x67 は即値
解決、[item+0x19] == 0x59 なら解決済み
として即値)、**それ以外の種別では
0x274e0** を呼ぶ。0x274e0 は値セル記述子
実体化関数 0x209ac でアイテムの部分
オブジェクト ([item+0x10]+4 の値セル) を
実体化し、記述子 +8 の u32 (タグバイトが
0xc1 の場合は +0xc ポインタ先の s16) を
サイズ値として算出して、レジストリ検索
0xe74bc (F) 経由で 0xed93c を呼ぶ。
値セルはエンジンの値グラフのノード
(種別 0x64〜0x6d 等、0x209ac が分岐) で、
サイズ値の出所はその長さ属性 (+4) と
みられる。FTS 検索の生産では、長さが
1024 を超えるセル (FULLTEXT 列または
検索結果セル) がこの経路で解決されると
みられる (どのセルかは動的には未分離)。

**静的同定 4 — 製品の実クエリとの差分
(候補 (ii) の決着)**: EntierDal 内の SQL
構築箇所 (RVA 0x4710 付近) を実読した。
製品の全文検索 SQL は文字列連結で
'SELECT WORD_NUMBER FROM ' + 表名
([obj+0x5e4] の現在表) + ' WHERE
CONTAINS(FULLTEXT, ?)=TRUE' と構築され、
**文形・列集合とも現行テストと完全一致**
する (WORD_NUMBER 単列、CONTAINS 束縛形)。
差分は SQL 側には存在しない。したがって
製品との差は呼出列・状態側にある:
製品では fetch 生産の時点で対象ノードが
オープン済み (状態 2 / [+0x18] != 0) で
あるか、解決されるセルのサイズが 0x400
以下であるか (あるいは両方) とみられる。
属性 -100 の有無はこの条件と無関係で、
run 84/85 で属性設定済みでも -4053 が
出た実測と整合する。

**動的実験 run 87 (EntierTest36、SD は
sd-jvm87.img、結果は work-jvm87/
entier_result87.txt)**: 単一セッション
(開始パラメータ e8/e9 = 34) で 7 プローブ
を順に実行した。

- A (対照): FTS「源氏物語」plain fetch →
  **-4053** (run 82 の再現)。
- B (通常検索): `WORD_NUMBER=100` の
  plain 文 → fetch RC=0 で **WN=100 の行が
  配送**され、2 回目は RC=100 (行末)。
  run 74 の成功形が同一セッション内で
  成立することの再確認。
- C (H2 検証): B の直後に新しい FTS 文で
  fetch → **-4053 のまま**。通常検索の
  fetch 成功では FTS 側のノードは開かれ
  ない (仮説 H2 は棄却)。通常検索の
  アイテム解決は 0xed93c の経路を通らない
  か、対象ノードが FTS 索引オブジェクトと
  別であることと整合する。
- D (語彙外候補): FTS「量子コンピュータ」
  → **execute 自体が -326 で失敗** (新出)。
  語彙/分かち書き水準の検査が execute 段に
  あることを示す。
- E (ヒットなし候補): FTS「ぜったいに
  そんざいしないご」→ execute 成功、
  fetch は **-4053** (run 82 の「ヒット
  なし = -4054」とは異なる帰結)。形態素
  単位では実在語に分解される語では
  ヒットなしにならない可能性があり、
  サイズ値がヒット有無だけでは決まらない
  ことの傍証。
- F (再 execute): fetch 試行後の再 execute
  → **-502** (文状態エラー。再 execute は
  不可)。
- G (パックモード + ウォームアップ後):
  属性 -100 設定 → execute 成功 →
  PackFetch は **-4053** のまま。その後の
  plain fetch は -1514 (パックモード文が
  plain fetch を拒否)。

**動的実験 run 88 (EntierTest37、結果は
work-jvm88/entier_result88.txt)**: 候補
(b) の検証として、ヒットの少ない候補語
8 語を 1 セッションで走査した。

- 麒麟・鳳凰・鸚鵡・超伝導・光合成・
  パイナップルは全て **execute が -326**
  で失敗 (語彙/分かち書き水準の検査が
  execute 段にある。-326 の生成箇所は
  edwecli 内の mvn/eor パターン走査では
  見つからず、別モジュール/別生成法と
  みて保留)。
- 実行できたのは水族館と源氏物語のみで、
  **どちらも fetch は -4053**。水族館は
  ヒット少数が期待される語であり、
  「サイズ = ヒット件数依存」説は弱まった。
  サイズ値は語に依らない固定的な属性
  (FULLTEXT 列の定義長等) である可能性が
  高まった。

**現時点の結論**: -4053 の静的条件は
同定済みだが、製品でゲートを回避させる
要因 (FTS 索引ノードのオープン、または
サイズ値 ≤0x400 になる解決) は、
通常検索の先行実行・属性設定・再 execute・
語の選択のいずれでも再現できなかった。
残る候補は (a) 製品の呼出列/開始構成には
索引ノードを開く操作が検索の前に存在
する、に絞られつつある。開始パラメータの
既定値なしスロット (e5/e6/e11/e14/e15) は
bind 形状修正前の -4005 時代 (run 77) に
しか検証されていないため、現行レジームで
再検証する (run 89)。

**動的実験 run 89 (EntierTest38、結果は
work-jvm89/entier_result89.txt)**: 開始
パラメータの既定値なしスロットを現行
レジームで 1 つずつ変えた開始サイクル
(開始→接続→FTS fetch→終了を反復)。
対照 C0 と終了時の再対照 C0R は共に
-4053 でサイクルの再現性を確認。
e12=8 / e12=34 / e6=34 / e11=34 /
e14=34 / e15=34 は全て開始成功で
fetch は -4053 のまま。e5=34 と
e5 を含む組合せ (各 1 の C8、全 34 の
C9) は開始自体が -317 (e5 は 0 以外を
受け付けない)。**開始パラメータは
-4053 の差分要因ではない**。製品の
entieroptionfile.dat (extract-meta/
dictgate/) も実読し、FTS 系の行は
コメントアウトで製品も既定値運用
(有効なのは DirectoryName / UserID /
SearchLimitNumber=10000 のみ) だった。

**静的精密化 — ゲートのサイズ値の確定**:
0x274e0 は [item+0x10] の指す対
{X=[item+0x10] の +0 セル (セル B)、
+4 セル (セル A)} の両方を 0x209ac で
実体化し、2 つのサイズ (A 由来 = SIZE1、
B 由来 = SIZE2) を F_e74bc へ渡す。
F_e74bc (0xe74bc) が 0xed93c へ転送
するのは **SIZE2 (セル B の記述子長)**
である (0xe7548 でスタック引数 0 を
取り直し 0xe75f4 で r2 へ)。セル B は
述語アイテムの対の先頭セルで、FULLTEXT
列セルか束縛パラメータセルのいずれか
(prepare 時のアイテムグラフ構築の
実読までは未確定)。DAL の bind 記述子は
0x2b78 の実読で 12 バイト {+0: 値
ポインタ、+4、+8} の配列 (SQLBindParam
veneer 0x5758 へ idx と共に渡る) と
確定した。JNI 側の記述子構築 (edjdb
0x261c) との差がセル B の長さに影響する
可能性が残る論点である。

**動的観測 run 90/91 (GDB リモート
プロトコル自作クライアント work-jvm90/
pygdb.py、edwecli 0xed93c へのハード
ウェアブレークポイント)**: ゲスト実機で
以下を直接観測した (証拠 work-jvm90/
pygdb.log、結果 work-jvm90/
entier_result90.txt)。

- edwecli のゲスト内アドレスは静的解析の
  VB 0x41930000 の通り (0xed93c 先頭
  バイト列が flat bin と一致)。
- 0xed93c は FTS fetch の生産ループから
  **少なくとも 20,000 回** (ロギング上限)
  呼ばれ、全て同一ノード (単一アドレス)、
  **サイズ値 = 28304 (0x6E90) で固定**、
  状態バイト = 1、ハンドル = 0。つまり
  サイズは語・ヒット数に依らない固定値で、
  生産は候補行ごとに解決を試みて毎回
  ゲートで失敗し、最後に -4053 が返る。
  セル B の長さ 28304 は FULLTEXT 列の
  定義長 (カタログ上の列記録) である
  可能性が高い (辞書テーブルは
  WORD_NUMBER / FULLTEXT の 2 列構成、
  dict-list-gate.md)。
- したがって製品との差は「このノードが
  製品では開かれている」ことに確定した。
  残る課題は、製品のどの操作がこの
  ノード (ファイル) を開くかである。
  ノードの +0x20 は名前文字列への
  ポインタだった (静的読解の「名前
  埋め込み」は訂正)。次ランでポインタ
  先を読み、ファイル名を特定する。

**動的実験 run 92〜94 (GDB 観測の継続、
証拠 work-jvm90/pygdb92.log /
pygdb93.log / pygdb94.log、結果は
work-jvm90/entier_result93.txt /
entier_result94.txt)**:

- run 92: 呼出元 lr = 0xe7604 で
  F_e74bc 経由を実測確定。[node+0x20]
  の指す先はゼロ埋めバッファで、名前は
  主経路の応答 (0x2248 経由) で埋まる
  構造だった (ファイル名の直接特定は
  未達)。
- run 93 (介入実験): ヒットごとに
  サイズ値を 0x400 へ書き換えてゲートを
  通過させた。サイズ格納先は持続セルで
  以後は 1024 に固定されたが、**ノードは
  開かれず (状態は 1 のまま)、fetch は
  -4053 のまま**だった。ヒットは
  417,000 回を超えて継続した。
- run 94: パッチ併用で主経路内の
  失敗出口 (0xedbc8 = 第 1 段失敗、
  0xedab0 = 0xec300 直後、0xedbbc =
  状態 2 書込み = 成功) にも BP を置いたが、
  **いずれの出口も一度も発火しなかった**。
  ゲート通過後の呼出は主経路の第 1 段
  (0x2248 入口 → 0x1a78、UCB+0x460 の
  作業表を扱う段) の内部で滞留/復帰し、
  ハンドル取得 (0xf8084) 以後の段へ
  進まない。

**本ラインの結論 (到達点と未達)**:

- 到達: -4053 の生成条件は静的・動的の
  両面で完全同定した (生成箇所 1 件、
  条件 = ノード未オープン × サイズ
  28304 > 0x400、サイズは語・ヒット数・
  開始パラメータ・属性・呼出順序の
  いずれにも依らない固定値)。製品との
  差分は SQL 文形・列集合・束縛形状・
  開始パラメータ・呼出列の全てで
  存在しないことを実測で除外した。
- 未達: **FTS ヒット行の Java 側取得は
  未達**。障壁は二重だった: ゲートを
  人為的に通過させても、主経路の
  第 1 段 (作業表への要求登録とみられる
  0x2248/0x1a78) が完了せず、ノードの
  オープン (状態 2・ハンドル取得) に
  至らない。製品では DAL 経由の開始・
  接続の過程でこの第 1 段の前提
  (作業表/サーバ側登録) が整っている
  とみられるが、その前提の実体特定は
  次ラインへ送る。候補: (i) 0x1a78 が
  構築する作業表エントリの前提状態、
  (ii) DAL の attach/接続が追加で行う
  登録操作 (JNI の ctlConnect にはない
  段)、(iii) シェルがブート時に開始した
  Entier システム (NAND EDDIR) と
  JVM 側 (EDDIRB) の二重開始の相互作用。
- 環境事故の記録: 本ライン中にホスト
  再起動が 2 回あり、2 回目で
  java/clang/gdb の toolchain が消失
  (VM ロールバック)。QEMU は
  work-jvm/qemu-libs への LD_LIBRARY_PATH
  で復旧、GDB は自作のリモートプロト
  コルクライアント (pygdb*.py) で代替
  した。pristine eMMC の sha256 は
  開始・終了時とも baseline 一致
  (2987f8e9…a7cae64f)。

#### 8.11.16 FTS 主経路第 1 段の滞留同定ライン (2026-11-28)

§8.11.15 の候補 (i)(ii)(iii) を引き継ぐ。着手時
確認: pristine sha256 は baseline 一致。ストレージ
整理で dynamic/jvm/ の旧中間 SD (sd-jvm11〜90 の
失敗世代) と emmc_work71.img を削除し空き 108G。
成功構成 sd-jvm74/82/84 は保持。作業物は
work-jvm95/。ラン番号は 95 以降を使う。

**訂正 — 「主経路第 1 段 0x2248 → 0x1a78」は
アドレス桁の取り違え (決着)**: 0xed93c の主経路
呼出 (0xed9f0 の bl) の宛先 VA は 0x4195e248 で、
RVA は **0x2e248** であって 0x2248 ではない。
RVA 0x2248 は別の大きな関数の途中の 1 命令
(bl 0x1a78) にすぎず、0x1a78 は要求パケット
構築関数 (末尾の送信フック RVA 0x34c90 は
2 命令スタブで無動作) で、ノードオープン経路
とは無関係だった。run 94 の BP 対象
(0xedbc8/0xedab0/0xedbbc) 自体は正しいアドレス
であり「いずれも発火せず」の実測は有効だが、
滞留段の実体は **0x2e248** (汎用トランザク
ション関数) である。以後の記述はこれに従う。

**静的同定 1 — 0x2e248 の実読 (第 1 段の実体)**:
0x2e248 は引数 r0=UCB、r1=コマンド種別
(0xed93c からは 0xa)、r2=サブコード (同 0x57)、
r3=キー値、スタックに s16 キーと出力ポインタ対
を取る汎用トランザクション関数 (本体約
0xa80 バイト)。冒頭で RVA 0x2de68 (接続の
健全性確認/再接続) を呼び、その戻り値が
0x10 なら出力へ 0 を書いて即復帰する。
0x2de68 はグローバル状態オブジェクト
[+0x3fc] の bit 0x20、[UCB+0x998] の bit 1、
[UCB+0x1d4] を検査し、RVA 0x2818 の戻り値が
2 の場合は呼出側へ 0x10 を返して処理を
打ち切る分岐を持つ。通常経路では
sl = UCB+0x448 のテーブル構造と [sl+0x2c] に
登録されたコールバック (間接呼出) を使い、
エントリのリンクリスト ([+0x20] 次要素、
[+0x18] s16、[+0x14]、[+0x10] をキー比較)
を走査し、見つからなければ RVA 0x2dffc を
呼ぶ。0xed93c 側は戻り値 0 で応答レコード
([sp+0x14] 側) から名前 (0x40 バイト) と
所有者ブロック (0x94 バイト) をノードへ
コピーする契約であり、run 94 で主経路の
成功/失敗出口が発火しなかったことは、
0x2e248 が正常復帰も失敗復帰もせず内部で
滞留したことと整合する。

**静的同定 2 — DAL だけが行う登録操作の
候補は e_rdb_SQLOpenDBFile (任務候補 (ii)
への回答)**: EntierDal と edjdb の輸入表を
全数比較した (work-jvm95/imports_cmp.txt)。
edwecli 輸入 20 件 (DAL) と 35 件 (edjdb) の
差分で、**DAL のみが輸入するのは
e_rdb_SQLOpenDBFile / e_rdb_SQLCloseDBFile /
e_rdb_SQLCancel の 3 件のみ**。逆に edjdb のみ
の輸入は FTS/統計系 (SQLIncFetch 等) で、
開始・接続系の共通部分 (SQLStartSystem /
SQLConnect / SQLAllocConnect 等 17 件) は
両者に揃っている。DAL 内で SQLOpenDBFile
(veneer 0x5788) を呼ぶのは **RVA 0x2ddc の
1 件のみ**で、この関数は DAL のデータベース
オブジェクトに対する遅延オープンである:
[obj+0xc] バイトが 0 (未オープン) のときだけ、
r0 = [[obj]] (接続ハンドル)、r1 = [obj+4] の
s16 (DB 識別子)、r2 = 1 で
e_rdb_SQLOpenDBFile を呼ぶ。JNI 側 (edjdb) は
この関数を輸入しておらず、ctl* の呼出列の
どこでも同等操作を行えない。製品文脈で
fetch 前に DB ファイルが開かれている一方、
JVM 文脈ではこの段が欠けていることが、
ノードが未オープン (状態 1) のまま 0x2e248 の
トランザクションで滞留する状況と整合する
第一候補である。

**静的同定 3 — SQLOpenDBFile 本体の輪郭**:
本体は edwecli RVA 0x116498。タグ 0x4e の
記述子 (接続ハンドル、DB 識別子 s16、フラグ)
を構築して UCB を解決し、[UCB+0xa04] が
あればその [+0x36] バイトへ 0x59 を書き、
RVA 0x50c0 / 0x5110 の準備呼出の後、
RVA 0x118c58 を本体処理として呼んで
エントリを得る。0x59 のタグは 0x1a78 の
実読で見た「タグ 0x59 = 別種レコード」の
分岐とも対応しうる。

**静的同定 4 — SQLOpenDBFile は外部からの
明示呼出専用 (決着)**: edwecli 内で本体
(RVA 0x116498) を呼ぶのは輸出スタブ
(0x114578) の 1 件のみで、SQLConnect /
SQLStartSystem 等の内部処理からは呼ばれない。
edjdb の ctlConnect 本体 (RVA 0x55d4) が呼ぶ
edwecli veneer は SQLConnect (0x5c68) /
SQLAllocConnect (0x5c74) / SQLFreeConnect
(0x5b00) のみ (veneer↔輸入名の対応は
IAT アドレス昇順 = 輸入順で、アンカー
0x5c44 = SQLSetConnectMode で検証済み。
work-jvm95/edjdb_veneer_map.txt)。よって
JNI の ctl* 呼出列では DB オープンは
原理的に起きず、JNI 側で同等効果を得るには
e_rdb_SQLOpenDBFile を直接呼ぶ手段
(自前 JNI DLL の追加) が必要になる。

**静的同定 5 — DAL 側の呼出文脈**: DAL
0x1e40 の関数は、外側オブジェクト [obj+8]
の DB オブジェクトに対し、[dbobj+0xc] へ
モード値を書いてから 0x2e5c (クローズ
0x2da8 → 遅延オープン 0x2ddc への
tail-call) を呼ぶ。0x2ddc は [dbobj+0xc]
バイトが 0 のときだけ SQLOpenDBFile
(接続ハンドル [[dbobj]], s16 [dbobj+4],
フラグ 1) を実行する。s16 識別子が 0 の
場合、edwecli 側 (RVA 0x50c0) では
[UCB+0x6c] の既定値が使われる分岐があり、
識別子 0 は「既定 DB」を意味する。

**run 93/94 ログの再読で得た制約**: run 93
ではゲートが 417,000 回以上踏まれ、全て
サイズ書換え済み (1024) で主経路突入条件を
満たしながら、ノードは状態 1・ハンドル 0
のままだった。run 94 の出口 BP 未発火は
「主経路で滞留」と解釈されていたが、出口
以外の復帰経路と BP 自体の有効性が未検証
だった。run 95 では BP を主経路の必須通過点
(0x2e248 入口、bl 直後 0xed9f4、関数復帰点
0xedc84) に置いて検証する。

**run 95〜102 — 主経路の動的追跡 (滞留説の
撤回と真の到達点)**: pygdb で主経路を追跡した。
重要な方法論上の発見: この gdbstub では
**HW ブレークポイントは複数設定しても実質
1 個しか発火しない** (設定順に最初に当たる
有効な 1 個のみ。run 94 で出口 BP が沈黙した
のはこのためで、「主経路第 1 段で滞留」の
解釈は撤回する)。BP を 1 個に絞って順に
観測した結果 (ゲートは命令パッチ
0x41a1d988: bls→無条件分岐 で無効化):

- 0x2e248 は呼ばれるたびに **r0 = 0 (成功)**
  を返す (run 96、AFTER 22 万回超)。
- 後段も全て通過する: 送信呼出 0x30634
  (run 97)、グローバルリスト検査 [entry+0xb]
  == 0x4e (run 98)、名前比較の通過 (run 99、
  NAMED)、ハンドル取得 0xf8084 の呼出
  (run 100)。
- **0xf8084 は r0 = 8 を返す** (run 101)。
  その後も状態 2 の書込み点 (0xedbbc) には
  到達する (run 102、OPENED)。

すなわち、ゲートさえ開ければ主経路は最後まで
進むが、0xf8084 の応答検証が失敗コード 8 を
返し、実効的なオープンにならない。これは
「DB ファイルが開かれていない状態では、
主経路の応答レコードが成立しない」ことと
整合し、静的同定 2〜4 の結論 (欠けているのは
SQLOpenDBFile による DB オープン) を強く
支持する。製品では DB オープン済みのため
ノード状態が 2 になっており、ゲート検査
自体をスキップして直接読取り段へ進む
(0xed970 の分岐) とみられる。なお run 95〜102
では pygdb の介在でゲスト進行が極端に遅く、
結果ファイルは PRESLEEP 段階までしか
進まなかった (観測は BP 発火回数ベース)。

**run 103 — SQLOpenDBFile 直接呼出の実験
(実施中)**: 自前 JNI 橋渡し DLL
(entierbridge.dll、work-jvm95/bridge。
clang + 自作 PE ビルダーで構築、輸入なし、
輸出は JNI 名
Java_jp_co_hitachi_1solutions_entier_
EntierJniCall_ctlOpenDBFile) から
e_rdb_SQLOpenDBFile の輸出スタブ
(VA 0x41a44574) を直接呼ぶ。
EntierJniCall に ctlOpenDBFile(conn, dbId,
flag) の宣言を追加して再コンパイル
(ecj、major 46 へ調整)。テストは接続後に
ベースラインの FTS fetch を行い、続いて
dbId = 0..7 の順に ctlOpenDBFile(conn,
dbId, 1) を呼び、各回の後に FTS fetch
(源氏物語) を試行して結果を記録する。
SD は sd-jvm103.img (ベース sd-jvm84、
entierbridge.dll は MysaifuJVM/jre/bin へ
追加)。結果は entier_result90.txt
(RUN103 のヘッダで区別)。

**run 103 の結果**: entierbridge.dll の
ロードは成功 (LOAD_BRIDGE_OK)。ベース
ラインの FTS fetch は従来通り -4053。
しかし最初の ctlOpenDBFile(conn, 0, 1) の
呼出から結果記録が進まなくなった (JVM
自体は生存し画面も正常)。静的には呼出
引数の形式 (第 1 引数 = セルアドレス) が
正しいことを 0x45b0 の実読で確認済み
([r1] の u16 = UCB インデックスを読む)。

**run 104 — 呼出の生死の切り分け**:
ハートビート付きテストで、OPENDB_ENTER
dbId=0 の記録を最後にメインスレッドが
止まる一方、ハートビートは進み続けた
(JVM 全体は生存)。pygdb105 を呼出前から
仕掛けると、SQLOpenDBFile 本体入口
(0x41a46498) へのヒットが同一引数
(接続セル、dbId=0、flag=1、lr = 輸出
スタブ) で 10 回以上連続した。その後の
観測では本体入口・内部 (0xa918 /
0x118c58 / 0x118e98) のいずれにもヒット
しなくなり、呼出は「繰り返しの期間」を
経て待ち状態に入ったとみられる。本体
入口の直後 (0x41a464f4) には到達して
いないため、繰り返しは本体冒頭〜UCB
解決 (0xa918) の区間で発生している。

**run 105 — 呼出タイミングの差は原因
でない**: 接続直後 (文を一切実行する前)
に ctlOpenDBFile を呼ぶ順序へ変更して
再実験したが、dbId=0 の呼出で同様に
ブロックした。製品との差はタイミング
ではなく、呼出の文脈 (スレッド/開始手順)
側にある。なお静的確認として、
SQLSetConnectMode 本体 (RVA 0x116804) は
SQLOpenDBFile を内部で呼ばず、既存 JNI
(ctlSetExclusiveConnectMode) 経由の
代替も成立しない。

#### §8.11.16 の結論 (run 95〜105)

- 前任ラインの「主経路第 1 段で滞留」は
  撤回する。真因は二段構えだった:
  (1) ノードが未オープンなのは **DB
  ファイル自体が開かれていない** ためで、
  製品は DAL が輸入する e_rdb_SQLOpenDBFile
  (DAL のみの輸入 3 件の 1 つ) で接続の
  過程に DB を開く。JNI (edjdb) はこの
  関数を輸入せず、開始・接続系の他の
  差分は輸入表の全数比較で存在しない
  (任務候補 (ii) への確定回答)。
  (2) ゲートを開けて主経路を進ませても、
  DB 未オープンでは 0xf8084 の応答検証が
  コード 8 を返し、実効的なオープンに
  ならない (run 96〜102)。
- 候補 (i) (作業表エントリの前提) は、
  0x2e248 が常時成功を返すことから前提
  不足ではないと決着。候補 (iii) (二重
  開始の相互作用) は、EDDIRB 側の単独
  開始でも DB 未オープンが再現し、かつ
  輸入差分の説明で全てが説明できるため、
  障壁の主因ではないと判断する。
- **未達**: FTS ヒット行の Java 側取得は
  未達。橋渡し DLL による SQLOpenDBFile
  の直接呼出は本体到達まで実証したが、
  JVM 文脈では呼出が完遂せずメイン
  スレッドがブロックする。ブロックの
  正確な内部箇所 (UCB 解決〜本体冒頭の
  区間で例外の繰り返しの後、待ち状態) は、
  QEMU gdbstub の制限 (CE スレッドの
  レジスタ不可視、他プロセス空間の
  メモリ読み不可) により特定できて
  いない。次に試す価値があるのは、
  DAL が DB オープンを実行するスレッド
  文脈 (DAL の CreateThread で作られる
  専用スレッド) の再現、または製品
  プロセス側での SQLOpenDBFile 呼出の
  観測 (引数 dbId の実値と呼出スレッドの
  特定) である。
- 環境: pristine eMMC の sha256 は開始・
  終了とも baseline 一致。自ラインの
  ゲスト (jvm95/103/104/105) は全て
  停止済み。成果物は work-jvm95/
  (pygdb95〜109、entierbridge.dll と
  そのビルド一式、テスト/クラス/SD
  構築スクリプト、imports_cmp.txt、
  edjdb_veneer_map.txt)。成功構成の
  SD (sd-jvm105.img) は dynamic/jvm/ に
  保持した。

#### 8.11.17 SQLOpenDBFile の JVM 文脈ブロック同定ライン (2026-11-28)

§8.11.16 の残件 (ブロックの正確な内部箇所) を引き継ぐ。
着手時確認: pristine sha256 は baseline 一致。
ストレージ整理で dynamic/jvm/ の中間 SD
(sd-jvm90/103/104、ビルドスクリプトから再生成可能)
を削除。成功構成 sd-jvm74/82/84/105 は保持。
空き 107G。作業物は work-jvm95/ を引き継ぎ、
ラン番号は 106 以降を使う。

**静的再読 1 — 輸出スタブと入口再到達の意味**:
輸出スタブ 0x41a44574 は push {lr} / bl 本体 /
s16 符号拡張 / pop {pc} の通常形で、本体への
呼出は 1 回だけである。run 105 で本体入口が
同一 sp・同一 lr で 10 回観測されたことは、
呼出が本体より下層 (JNI 呼出境界) で
再開始されていることを意味する。pygdb105 は
PC 一致を検証して記録しており、他の停止
(例外停止を含む) は記録されていない。

**静的再読 2 — DAL の呼出文脈**: DB オープン
(0x2ddc) は vtable 経由で 0x1e40 から呼ばれ、
0x1e40 は呼出元スレッド上で直接実行される
(スレッドマーシャリングの形跡なし)。
一方 DAL は CreateThread (veneer 0x57d4) を
0x2eac (スレッドオブジェクト生成) でのみ
使い、[obj]=ハンドル / [obj+4]=スレッド ID
を保持する。製品のオープンが専用スレッドで
行われるという前任ラインの推測は、この範囲
では裏付けられなかった (実験としては実施する)。

**本ラインの方針**: entierbridge.dll v2 に
ベクタ例外ハンドラ (coredll 序数 2546) を
組み込み、呼出ウィンドウ中の例外を
コード・発生アドレス・文脈 PC・フォルト
アドレスのリングバッファへ記録する (gdb
不使用)。あわせて (a) 呼出前後の UCB 解決
プローブ (エンジン内部 0x45b0 の直接呼出で
UCB ポインタと状態バイトを記録)、(b) 橋渡し
DLL 内で生成した新規ネイティブスレッドから
の呼出、を行う。

(以下、実測を追記する)

**run 106 の経過 (同日)**: SD は検証済みで構築 (全差替えファイルの読み戻し一致)。
初回ブートではドライバのキー列が日付設定ページに届かずウィザードが未完了のまま
残り、JVM は RUN106_START を書いた後 GC 初期化前で止まっていた (画面は日付ページ
で凍結、ハートビート無し)。QMP を引き継いで Enter を送ると日付確定ダイアログ →
ウィザード完了 → Mysaifu JVM ウィンドウが前面に出て "Initializing GC" を表示し、
テストが進行を始めた。すなわち本構成では JVM の本格初期化はシェルのウィザード
完了を待つ (前任ラインで問題にならなかったのはウィザードが素通りしていたため)。

**run 106〜110 の切り分け結果 (同日、確定分)**:
- (訂正) 当初「プローブは entier_result106.txt が存在すると起動を
  スキップする (再実行ガード)」と記録したが、これは誤りだった。
  run 105 版テストの結果ファイルは entier_result90.txt (固定名) で、
  プローブの FILE_BEGIN は常にそれを読む。boot 2 でテストが進まなかった
  原因は結果ファイルではなく環境側 (ウィザード未完了・サスペンド・
  モジュール配置のずれ) で、下記のとおり切り分けで判明した。
- 診断クラス (ステップ毎に open/append/close で記録) で二分した結果、
  本テストの停止点は hb スレッドでも loadLibrary("edjdb") でもなく、
  **loadLibrary("entierbridge") が返らない**ことと確定した (run 108:
  E0_MAIN / E1_EDJDB_OK の後、無進展。ゲスト CPU はアイドルで、
  スピンではなく待ち)。
- entierbridge v2 の PE は静的には全検査を通過する (ヘッダ、セクション、
  輸入記述子、再配置 101 件の範囲と敷き詰め、輸出表、エントリコード)。
  輸入を全て外した v3 でも同じハングが再現した (run 109) ので、
  .idata の内容は原因ではない。v1 (36 行・輸出 2 件・DllMain は無動作・
  輸入/再配置なし) は run 105 でロードできていた。残る差分は
  エントリ/DllMain 本体、.data/.bss の実体、コード量、輸出数、
  .idata セクションの存在そのもの。run 110 でエントリを無動作スタブに
  差し替えた v5 を検証中。

- run 110〜113 の追加二分: エントリ無動作化 (v5)、輸入ディレクトリ
  ゼロ化 (v6)、再配置ディレクトリゼロ化 (v7)、輸出ディレクトリの
  4 バイト整列化 (v8) のいずれでもハングは解消しなかった。すなわち
  原因は輸入・DllMain・再配置・輸出整列のどれでもない。残る v1 との
  差分はセクション構成 (.idata セクションの存在、実体のある
  .data/.bss、SizeOfImage、コード量) に絞られたが、単一要因の特定
  には至らなかった。
- run 114: 同一ソースを pelink (SDK ラインの実績あるリンカ) で
  リンクした entierbridge10.dll は、ハングではなく即座に
  UnsatisfiedLinkError (not found) で失敗した。手製ビルダーの PE と
  pelink の PE で失敗様式が異なる。pelink 版のイメージ・ベースは
  0x10000 (EXE 前提) で、jvm.exe 自身のベースとの衝突が第一候補
  だが、ローダのエラーコードは Mysaifu 経由では得られず未確定。

**run 115 — canonical 環境でのブロック再観測 (同日、確定分)**:
実績のある v1 ブリッジ + run 105 版テスト (sd-jvm105 構成) を
元ドライバ drive_jvm.py で駆動し直すと、モジュール配置が
canonical に戻り (edwecli ベース 0x41930000 をゲートバイトで
確認)、テストは OPENDB_ENTER まで進んで SQLOpenDBFile 内で
停止した (hb は継続)。この状態で:
- 本体入口 (0x41a46498) の HW ブレークポイントを 60 秒観測し、
  **再入は 0 件**。観測時点では例外/リトライのループは回って
  いない (呼出は 1 回入ったまま待ちに入っている)。
- ゲスト CPU はアイドルで、スピンではなく待ちである。
- RAM ダンプ (QMP dump-guest-memory) と gdb の VA 読みを併用し、
  ブロック中スレッドの最も深いユーザ側戻りアドレスとして
  本体 RVA 0x116534 (veneer 呼出 0x41a46530 の直後) を回収した。
  この veneer の IAT スロット (0x41a630f4) の解決済み値は
  coredll 0x4005ab7c = **setjmp** で、輸入インデックス 61 と
  隣接スロット (59 iswctype / 60 wcscmp / 62 wcslen /
  64 wcscpy) まで全て照合一致した。本体は UCB 解決 (0xa918)
  を成功で通過し、[session+0x36] へ 0x59 を書いた後、
  session+8 を jmp_buf として setjmp を呼び、例外保護を
  確立したところまで進んでいる。
- coredll の setjmp 自体はレジスタ保存のみの 4 命令で、
  ブロックし得ない。したがって待ちはその先の本体後段
  (0xa478 / 0xa448 / 0x50c0 / 0x5110 等、実際の DB ファイル
  オープン処理) の内部にある。§8.11.16 の結論 (JNI の ctl*
  呼出列では製品の DAL 遅延オープンが行われず、エンジンが
  前提とする開局状態が作られない) と整合する形で、ブロック
  位置を「UCB 解決と setjmp 確立を通過した後のオープン処理
  内部の待ち」まで特定した。待ちの対象オブジェクト
  (イベント/ロック等) そのものの同定は、ブロック中スレッドの
  ユーザスタックページが gdbstub から読めず (停止が常に
  カーネル文脈に落ちる)、RAM ダンプ側の候補ブロックも
  単独では決め手に欠け、未達である。
- 環境知見: edwecli 等の共有 DLL 配置はブート経路 (ウィザード
  完了・サスペンドの有無) で変わり、v1 ブリッジの絶対アドレス
  前提 (0x41930000) が崩れるとテストは無言で進まなくなる。
  canonical 配置は元ドライバの駆動でのみ再現した。

**本ラインの結論と未達**:
- 任務 1 (VEH による例外観測): **未達**。橋渡し DLL v2 が
  Mysaifu の loadLibrary でハングし、観測器そのものが
  載らなかった (原因の二分結果は上記のとおり)。代替として
  gdb + RAM ダンプで「再入なし・UCB 解決通過・setjmp 確立
  通過・後段で待ち」までを証拠付きで確定した。run 105 で
  観測された本体入口の 10 回再入 (同一 sp/lr) は本ラインの
  観測窓では再現せず、その発生条件は未同定のまま残る。
- 任務 2 (DAL スレッド文脈の再現): **未達** (橋渡し v2 の
  ロードが前提だったため実施できず)。静的には §8.11.17 冒頭の
  再読のとおり、製品オープンに専用スレッドの形跡はない。
- 任務 3 (FTS ヒット行の取得): **未達** (DB オープンが
  成立しなかったため到達不能)。
- 次に試す価値のある手段: (a) v1 形状の最小ブリッジに、
  輸入を使わず観測済み固定ベースから coredll 輸出表を引く
  方式で VEH を載せる。(b) pelink に DLL 用イメージ・ベース
  (0x10000000 級) を指定して再リンクする。(c) canonical
  ブートで呼出前に BP を 0x41a46534 へ仕掛け、setjmp 通過後の
  最初の待ち入りを単歩で追う。
- 終了時確認: 自ラインのゲスト/ドライバは全停止。
  pristine sha256 は baseline 一致
  (2987f8e99f934ef82c41f4cd66399f57e3dfba4321e54f47b0d766c1a7cae64f)。
  中間 SD (106〜114) と RAM ダンプは削除し、sd-jvm115
  (ブロック再現構成) と全スクリプト・ログを保持した。

## 9. GUI (AWT) 実動ライン (2026-11-27)

任務: Mysaifu JVM 上で Java の GUI (AWT) アプリを実際に
ウィンドウとして表示し、撮影で証明する。これまでの
テスト (§5〜§8) は全て結果ファイル出力型で、AWT の実動は
未検証だった。部品は揃っている (rt.jar に java/awt が
817 クラス、ゲスト側 jre/bin に jawt.dll と wcepeer.dll
(CE 用 AWT ピア) が実在)。

計画:
- 最小 AWT デモ GuiDemo (Frame + ラベル + ボタン、
  ボタンでカウンタ表示が変わる) を書き、ecj で rt.jar を
  bootclasspath にコンパイル (版数 46 へ調整、前ラインの
  方式)、sdroot/jtest へ配置。
- プローブは jvm_probe27 (probe26 改変): GuiDemo.class を
  \JT へステージングし jvm.exe を起動、ウィンドウ列挙で
  Frame の出現と矩形をログする。JVM は終了させず滞在。
- SD は sd-jvm43.img (sd-jvm42.img から外科的編集で
  SDU 差し替え + GuiDemo クラス追加。fatadd.py は不使用)。
- 開始時 pristine sha256 = baseline 一致
  (2987f8e9…a7cae64f)。空き容量 87G、自ラインの大きな
  作業ファイルは無く整理対象なし。

(以下、実測を追記する)

### 9.1 準備 (静的・構築)

- GuiDemo.java (work-jvmgui/): Frame "GuiDemo on Brain"
  (480x320, 位置 80,60)、北に "Hello from Java on Brain"、
  中央に大きなカウンタラベル、南に "Tap me" ボタン。
  押すたびにカウンタ +1 し \\Storage Card\\gui_result.txt
  へ COUNT=n を追記。main は Frame を表示して滞在する。
  リスナは本体実装で単一クラスファイルに収めた。
  ecj で rt.jar を bootclasspath にコンパイルし版数を
  46 へ調整 (3021 バイト)。
- jvm_probe27.c (probe26 改変): GuiDemo.class のみを
  \JT へステージング、jvm.exe GuiDemo をウォッチ
  540 秒で起動。report_window に GetWindowRect の
  ログを追加 (ボタン矩形の実測用)。clang + pelink で
  ビルド (8192 バイト、coredll 輸入 20 件)。
- SDU は probe27 を entry0 に構築し検証合格 (版数 3700、
  41,193 バイト)。sd-jvm43.img = sd-jvm42.img の複写へ
  外科的編集 (SDU を既存チェーンへ上書き、GuiDemo.class
  を jtest の END スロット 23 へ LFN+SFN で追加)。
  fatcat で読み戻し、両者ともバイト一致を確認。
- ブート前確認: pristine 実サイズ 8,589,934,592 バイト。
  他ライン (Entier abort) の QEMU が並行稼働中だが
  ソケット・gdb ポートの衝突なし。

### 9.2 第 gui1 ラン: ステージングのコピー失敗で JVM が即終了

- プローブ27 は起動し SDU も受理されたが、ステージングの
  CopyFileW(\\Storage Card\\jtest\\GuiDemo.class →
  \\JT\\GuiDemo.class) が **0 (失敗)** を返し JT_GUI_EXISTS=0。
  GuiDemo が無いまま jvm.exe が起動され、Mysaifu JVM
  マネージャ窓 (txt=GuiDemo) が出ただけで 28 秒・終了
  コード 0 で終了。gui_result.txt は生成されず (GUI_SD=0)。
  AWT の Frame は表示されなかった。
- ホスト側検証では追加したディレクトリエントリは正常な
  既存エントリと同形 (LFN チェックサム 0x01 一致、FAT は
  両面とも更新済み、fatcat 読み戻しバイト一致) で、
  静的には欠陥が見当たらない。切り分けは次ランの実機
  診断で行う。
- 副次事故: 観察中にホスト (VM) の再起動があり QEMU が
  SIGTERM で終了 (qemu ログに systemd-shutdown から
  signal 15 と記録)。ドライバ側も初期化プロンプトを閉じる
  "n" 送信ロジックを私の drive_gui.py が落としていた
  (drive_jvm.py にはある) ため、プロンプトが残り続けた。

### 9.3 第 gui2 ランの準備 (診断付き)

- jvm_probe28: jtest の FindFirstFileW 列挙、Hello.class
  のコピー対照 (結果+GLE)、GuiDemo のコピー (結果+GLE)、
  ソースの open/read テスト (マジック確認)、フォール
  バック経路を追加。GUI ウォッチは 600 秒へ延長。
- sd-jvm44.img: GuiDemo.class を gui1 と同じく END
  スロット 23 へ追加するのに加え、EntierTest2 の
  スロット (容量 7168) にも GuiDemo のバイト列を
  上書き配置 (サイズ 3021)。フォールバックは
  EntierTest2.class のパスから \\JT\\GuiDemo.class へ
  コピーする。
- ドライバは初期化プロンプトを閉じる "n" 送信を復元。

### 9.4 第 gui2 ラン: AWT の Frame 表示に成功

**ステージングの切り分け (プローブ28 の診断)**:
- FindFirstFileW の列挙では GuiDemo.class が見える
  (ログの名前は先頭1文字欠落して出るが、これは
  WIN32_FIND_DATA の cFileName オフセットのずれによる
  表示上の問題)。
- しかし CopyFileW は **GLE=2 (ERROR_FILE_NOT_FOUND)**
  で失敗し、CreateFileW の open も同じく GLE=2。
  同じディレクトリの Hello.class のコピーは成功。
  切り分けの到達点: 第2クラスタに置いた新規エントリは
  列挙できるが名前での open ができない (原因の確定は
  未達。エントリ自体は既存の正常エントリと同形)。
- **フォールバックが成功**: EntierTest2 のスロットに
  上書きした GuiDemo バイト列からのコピーで
  \JT\GuiDemo.class が成立 (COPY_FALLBACK=1)。

**AWT の実動 (本題の達成)**:
- jvm.exe GuiDemo が起動し、プローブのウィンドウ列挙に
  AWT ピア窓が出現: `gnu_java_awt_peer_wce_SystemWindow`
  と **`gnu_java_awt_peer_wce_Container` (タイトル
  "GuiDemo on Brain", rect=0,0,800,480)**。CE の
  ウィンドウマネージャが Frame を全画面化するため
  setSize(480,320)/setLocation(80,60) は上書きされた。
- Java 側の状態ファイル gui_result.txt に GUI_START /
  FRAME_CREATED / FRAME_VISIBLE / WINDOW_OPENED が
  記録された。
- 画面撮影で表示を確認 (work-jvmgui/shots/gui2-wiz2.png
  ほか): "Hello from Java on Brain" のラベル、大きな
  "Count: 0"、下端に "Tap me" ボタンが描画されている。
- JVM はウォッチ 600 秒 (実測 743 秒) の間滞在し、
  プローブが終了させた (STILL_RUNNING_TERMINATE)。

**ボタン押下は未達**:
- gui_result.txt に COUNT 行は無い。試した入力は
  LRADC タップ、SX8650 タップ、QMP abs タップ、
  HMP sendkey (spc / tab+spc)、QMP キー (tab/spc)。
  いずれもカウンタは変化しなかった。
- 状況証拠: 初期化プロンプト ([Y]/[N]) がホーム到達時に
  出ており、Frame の裏に残っていた (JVM 終了後に可視化)。
  キー入力はこのプロンプト側が受けていた可能性が高い。
  タップについては、ウィザードをキー操作で通過した
  セッションではペン接触の校正が完了せずタップが
  破棄される既知の癖 (他ラインで確立) が当てはまる。
- 対話性の実証には、ウィザードをタップで通過する
  セッションで Frame を出し、プロンプトを閉じてから
  ボタンをタップするランが必要。

### 9.5 第 gui3 ランの設計 (対話性の実証)

- 障壁の整理: 初期化プロンプトは Frame の裏に残り
  キー入力を奪う。タップは「ウィザードをタップで通過
  したセッション」でのみ機能する (他ラインで確立)。
- probe29: GUI を2回起動する。GUI1 (ウォッチ 200 秒)
  で Frame を先行表示して消し、プロンプトを表に出す。
  360 秒の間にドライバがタップでウィザードを通過して
  ホームへ到達する。その後 GUI2 (ウォッチ 600 秒) の
  Frame でボタンをタップする。
- ドライバ drive_gui3.py は drive16.py の型 (QMP 単独、
  PNG サイズで画面分類、[N] は (505,293)、決定は
  (826,350)、ボタンは (400,462)) を踏襲。
- SD は sd-jvm45.img (sd-jvm44 へ SDU のみ差し替え)。

### 9.6 第 gui3 ラン: タップ通過は成功、GUI2 起動直後に QEMU が死亡

- GUI1 の Frame は表示され、ウォッチ 200 秒 (実測
  242 秒) でプローブが終了させた。
- 初期化プロンプトが表に出て、ドライバが [N] タップ →
  決定タップ×3 で **ホーム到達 (506 秒)**。タップ通過の
  セッションが成立した。
- GUI2 も起動していた (gui_result.txt に2回目の
  GUI_START / FRAME_VISIBLE / WINDOW_OPENED)。
  プローブログでは GUI2 の Frame 窓も列挙されたが、
  起動 17 秒で JVM が終了コード 0 で自己終了し、
  その直後に QEMU 自体が消失した (ドライバは QMP
  接続リセットで異常終了)。当時ホストでは他ラインの
  QEMU が3台並行稼働し load average 約 9、メモリ
  空きも逼迫していた。QEMU の終了メッセージは無く、
  資源圧迫による終了とみられる。ボタンタップには
  間に合わなかった。
- 第 gui4 ラン: gui3 のオーバーレイ (ウィザード完了
  状態が永続化) を再利用し、単一の長い GUI 起動
  (ウォッチ 900 秒) で Frame 表示直後にボタンを
  タップする。SD は sd-jvm46.img (probe30 入り)。

### 9.7 第 gui4 ラン: ボタン対話まで達成 (全目標完了)

- gui3 のオーバーレイを再利用して再ブートすると、
  ウィザードは完了済みで初期化プロンプトは出ず、
  校正も永続化されていた。probe30 が GUI を単一回
  起動 (ウォッチ 900 秒)。
- Frame 表示後にドライバが "Tap me" ボタンを
  (400,462) で3回タップし、**全て登録された**。
  撮影 work-jvmgui/shots/gui4-btn3.png には
  "Count: 3" と表示され、gui_result.txt にも
  COUNT=1 / COUNT=2 / COUNT=3 が記録された。
  AWT のイベント配送 (タップ → ActionListener →
  ラベル更新 → 再描画) が実機相当環境で完結した。

### 9.8 §9 の総括

- **達成**: Mysaifu JVM 上で Java AWT の Frame が
  実ウィンドウとして表示された (ピアは wcepeer.dll、
  窓クラス gnu_java_awt_peer_wce_Container、
  CE の WM により全画面化)。ラベルとボタンの描画、
  ボタンタップによる表示変化 (Count: 0 → 3) まで
  撮影と結果ファイルの両方で実証した。
  証拠: work-jvmgui/shots/gui2-wiz2.png (表示)、
  work-jvmgui/shots/gui4-btn3.png (対話後)、
  gui_result.txt (SD sd-jvm46.img 内)。
- 副次的な知見: ①FAT の第2クラスタに新規追加した
  ディレクトリエントリは列挙できるが名前で開けない
  (原因未同定。回避策として既存スロットへの上書き
  供給で決着)。②キー操作でウィザードを通過した
  セッションではタップが機能せず、初期化プロンプト
  が Frame の裏に残ると入力を奪う。タップ通過した
  セッション (校正が永続化) では AWT へのタップが
  正常に届く。③ホスト再起動と他ライン QEMU の
  並行による資源圧迫で QEMU が2回失われた
  (gui1/gui3)。再生成可能な中間物は整理済み。
- pristine eMMC は開始時・終了時とも baseline
  sha256 と一致。自ライン QEMU は停止済み。

## 10. 「Java であることの証明」デモ (GuiProof) ライン (2026-11-27)

任務: §9 の GuiDemo は通常の窓の見た目だけではネイティブ
アプリと区別がつかず、「Java だという証明にならない」との
指摘を受けた。そこで Java でなければ出せない情報を実行時
に取得して画面に出すデモ GuiProof を作る。

表示する証明項目 (全て実行時に API から取得した実物で、
ソースへの文字列埋め込みはしない):
1. システムプロパティ: java.version / java.vm.name /
   java.vm.version / java.vm.vendor / java.class.version /
   os.name / os.arch / os.version 等を System.getProperty
   で取得して表示。
2. 実行時クラス名: 自クラス・スーパークラス (java.awt.
   Frame)・Toolkit 実装クラス・Frame のピア実装クラス
   (リフレクションで getPeer を呼んで取得) の getClass().
   getName() 実物。
3. Java 例外のスタックトレース: ボタン押下で意図的に
   整数ゼロ除算を起こし、catch した例外オブジェクトの
   printStackTrace 出力 (java.lang.ArithmeticException と
   自クラス名・メソッド名・行番号入りのフレーム列) を
   画面に表示。
4. スレッド名、Runtime の totalMemory/freeMemory 等。

構成は §9 の確立方式を踏襲: probe31 (probe30 を2回起動
方式に改変。GUI1 でプロパティ画面を撮影 → 終了後に
ドライバがウィザードをタップ通過 → GUI2 で例外ボタン
をタップ)。SD は sd-jvm46.img を土台に外科的編集
(SDU 上書き + EntierTest2 スロットへ GuiProof バイト列
を上書きするフォールバック供給 + jtest END スロットへ
GuiProof.class 追加)。fatadd.py は使用しない。
overlay-gui3.qcow2 は整理済みで現存しないため、新規
オーバーレイを pristine から作る。
開始時 pristine sha256 = baseline 一致
(2987f8e9…a7cae64f)。空き容量 109G、自ラインの大きな
作業ファイルは無く整理対象なし。他ラインの QEMU が
2台稼働中 (jvm49 ライン、atsp2 ライン) のため、自ライン
の QEMU は1台のみ起動する。

(以下、実測を追記する)

### 10.1 準備 (静的・構築)

- GuiProof.java (work-jvmproof/): Frame "Java Proof on
  Brain"、北に題名ラベル、中央に TextArea (Monospaced
  14pt、編集不可)、南に "Throw exception (divide by
  zero)" ボタン。表示内容は全て実行時取得: 起動時に
  システムプロパティ9件・自クラス/スーパークラス/
  Toolkit 実装/ピア実装 (リフレクション) のクラス名・
  クラス名・スレッド名・Runtime メモリを TextArea へ
  設定し、同文を proof_result.txt にも記録。ボタン
  押下で boom(int) 内の実行時ゼロ除算により
  ArithmeticException を発生させ、printStackTrace の
  出力を TextArea へ表示 (再押下でプロパティ表示へ
  戻るトグル)。ecj で rt.jar を bootclasspath に
  コンパイル (版数46は ecj 出力そのまま)、単一クラス
  7,025 バイト。
- jvm_probe31.c は make_probe31.py で probe30 から生成
  (ステージング対象を GuiProof へ、GUI は2回起動方式:
  GUI1 ウォッチ240秒 → 360秒待機 → GUI2 ウォッチ
  700秒)。clang + pelink でビルド (11,264 バイト、
  coredll 輸入24件)。
- SDU は probe31 を entry0 に構築し検証合格 (版数
  3700、44,265 バイト)。
- sd-proof1.img = sd-jvm46.img の複写へ外科的編集
  (build_sd_proof.py): SDU を既存チェーンへ上書き、
  GuiProof.class を jtest END スロット26へ追加
  (LFN+SFN GUIPRO~1CLA)、EntierTest2 スロットへ
  GuiProof バイト列を上書き (フォールバック供給)。
  読み戻しで3点ともバイト一致を確認。
- 実行は自ライン専用 QEMU (タグ proof1、新規
  オーバーレイは pristine から作成) + ドライバ
  drive_proof.py (フェーズA: GUI1 のプロパティ画面
  撮影 → フェーズB: ウィザードをタップ通過 →
  フェーズC: GUI2 で例外ボタンをタップしトレース
  画面を撮影)。

(以下、実測を追記する)

### 10.2 第 proof1 ラン: プロパティ画面は達成、ボタンタップは未達

- SDU は受理され (シリアルに Found [..] Version=3700)、
  ステージングは**本命経路が成功**した (COPY_GUI=1。
  jtest END スロットへ追加した GuiProof.class が名前で
  開けた。§9.4 の「第2クラスタの新規エントリは開けない」
  は本ランでは再現しなかった)。
- GUI1 (ウォッチ240秒) と GUI2 (同700秒) の両方で
  Frame が表示され、プロパティ画面を撮影した
  (work-jvmproof/shots/proof-props.png、
  proof-props2.png)。実測値 (画面と proof_result.txt
  の両方で一致):
  java.version=1.6 / java.vm.name=Mysaifu JVM /
  java.vm.version=0.4.8.0 / java.vm.vendor=Mysaifu /
  java.class.version=50.0 / java.specification.
  version=1.6 / os.name=Windows CE / os.arch=arm /
  os.version=6.0 / this.getClass()=GuiProof /
  superclass=java.awt.Frame / toolkit impl=
  gnu.java.awt.peer.wce.WCEToolkit / frame peer=
  gnu.java.awt.peer.wce.WCEFramePeer / classloader=
  java.lang.ClassLoader$1{urls=[file:/JT/], parent=null}
  / thread=Thread-1 / totalMemory=2097152 /
  freeMemory=404628 (GUI1)・404500 (GUI2)。
- **ボタンタップは未達**: GUI2 の Frame に対して
  QMP abs タップ、HMP mouse_move タップ、Space/Enter
  キーのいずれも actionPerformed が発火しなかった
  (画面はプロパティのまま、proof_result.txt に
  EXCEPTION_TRACE なし)。本セッションは初期化
  プロンプトをタップ通過しておらず、ペン校正が
  未取得のためタップが破棄される既知の癖に該当する。
  キー入力は裏に残る初期化プロンプト側が奪った
  可能性がある。
- 副次観測: GUI1 終了後、シェル側に SDU のエラー
  ダイアログ (「SH_DIC_UPDATE_V370_AJ2.SDU データが
  破損しています」) が初期化プロンプトの上に表示
  された。ただしラン終了後に SD イメージから読み
  戻した SDU は構築物とバイト完全一致しており、
  ファイル自体の破損ではない。適用後の再スキャンで
  検証側が別経路で失敗を返すものとみられる (原因の
  特定は未達)。このダイアログがフェーズBの [N]
  タップを遮った。
- 対策 (proof2 ラン): probe32 はステージング直後に
  SD 上の SDU ファイルを削除して再スキャンの契機を
  消し、JVM 起動前に 600 秒待機する。その間に
  ドライバが初期化プロンプトをタップ通過して
  ホームへ到達し、校正済みセッションで JVM を
  起動する (gui3/gui4 で実証済みの型)。

### 10.3 第 proof2 ラン: ウィザード通過は達成、JVM が起動直後に異常終了

- probe32 (ステージング直後に SDU を削除し、JVM 起動
  前に600秒待機) を使用。**SDU 削除は成功**
  (DELETE_SDU=1) し、**エラーダイアログは出現しな
  かった** (§10.2 の再スキャン説を支持)。
- **ウィザードのタップ通過は達成**: 初期化プロンプト
  [N] (実ボタン位置 (505,293)) → 日付・時刻設定 →
  バックアップ説明 → ホーム到達を全てタップで行った。
  このセッションではタップが正常に届くことを確認。
- しかし JVM は起動直後に **Data Abort で異常終了**
  した (シリアルに jvm.exe の例外3件、PC は
  jvm.exe+0x23f4 と coredll+0x1747c、BVA=0x10a62bed)。
  proof_result.txt は PROOF_START / FRAME_CREATED
  までで、setVisible 前後の AWT 起動段で落ちた。
  直前のシリアルには電源 ON イベント (所要 10 秒) と
  SD カードの再検出があり、ゲストのサスペンド/復帰が
  JVM 起動過程 (SD 上の rt.jar 等の読込中) に重なった
  ことが最も整合的な説明。proof1 では起動完了後の
  サスペンドだったため無事だった。
- 対策 (proof3 ラン): probe33 は2回起動方式に戻し
  (GUI1 はブート早期の実証済み文脈で起動)、SDU 削除
  と組み合わせる。GUI1 終了後の待機は480秒とし、
  ドライバはポインタ移動 (ボタンなし) を周期的に
  送ってゲストのアイドルサスペンドを防ぐ。

### 10.4 第 proof3 ラン: GUI2 のプロパティ画面は再現、ボタンは不発

- probe33 (2回起動＋SDU 削除、待機480秒) を使用。
  GUI1/GUI2 ともプロパティ画面の表示に成功し、
  proof_result.txt に両セッション分が記録された
  (値は §10.2 と同一、freeMemory のみ 404,500 /
  404,884 と変動)。Data Abort は無し (キープアライブ
  のポインタ移動が効いた可能性)。
- しかし GUI2 のボタンタップは不発 (追加で位置・保持
  時間を変えた4回の試行も全て不発、EXCEPTION_TRACE
  は記録されず)。経過観察からの作業仮説: 初期化
  プロンプトが残存するセッションではペン入力が
  フレームへ届かない。根拠: §9 gui4 (プロンプト不在)
  ではタップ成功、proof1/proof3 (プロンプト残存) では
  全タップ不発、proof2 (プロンプト通過・ホーム到達)
  ではシェル側のタップは有効だった。本ランでは
  シェル再起動でプロンプトが遅れて再出現し、GUI2
  起動までに通過が間に合わなかった。
- 対策 (proof4 ラン): 待機を720秒へ延長し、ドライバ
  はサイズ分類できた画面にのみ反応する (プロンプト
  には [N] を反復可、安定したウィザード画面にのみ
  決定、ホーム到達を確認してから対話フェーズへ)。

### 10.5 第 proof4 ラン: 全目標達成 (トレース画面の撮影に成功)

- probe34 (待機720秒) と辛抱強いドライバにより、
  初期化プロンプトのタップ解消→ウィザード完了→
  ホーム到達を同一ブート内で達成した状態で GUI2 が
  起動し、**ボタンのタップが初めてフレームへ届いた**。
- **例外トレース画面の撮影に成功**:
  work-jvmproof/shots/proof4-trace.png。表示内容は
  例外オブジェクトから取得した printStackTrace の
  実物で、画面と proof_result.txt の記録が一致する:
  `java.lang.ArithmeticException: / by zero`、
  `at GuiProof.boom(GuiProof.java:111)`、
  `at GuiProof.actionPerformed(GuiProof.java:141)`、
  java.awt.Button のイベント配送チェーン
  (processActionEvent/processEvent/dispatchEventImpl)、
  java.awt.Component.dispatchEvent、
  java.awt.EventQueue.dispatchEvent、
  java.awt.EventDispatchThread.run、
  `at java.lang.VMThread.run(VMThread.java:121)`。
  行番号は -g 付きコンパイルによる実物。
- 再タップでプロパティ表示へ戻るトグルも確認
  (proof4-props3.png、結果ファイル末尾の SHOW_PROPS)。
- プロパティ画面 (proof4-props2.png) の実測値は
  §10.2 と同一 (freeMemory のみ 404,308 と変動)。
  窓クラスは gnu_java_awt_peer_wce_Container。
- 証明力の区別: 最も強いのはトレース画面で、
  java.lang.ArithmeticException と自クラス名・
  行番号入りのフレーム列は Java 実行系でなければ
  生成できない。プロパティ画面も値が実行時取得の
  実物である点が証明になる (ソースへの埋め込みは
  していない)。タイトル文言 "Java Proof on Brain"
  自体は表示ラベルであり証明ではない。
- 副次確定: フレーム表示中の PNG サイズはシェルの
  サイドバー描画状態で 16.4K〜22.6K と変動する。
  proof2 の JVM 異常終了はサスペンド跨ぎが原因と
  みられ、キープアライブ併用の proof3/proof4 では
  Data Abort は発生しなかった。
- 資産: ソース・ビルド・駆動一式は work-jvmproof/、
  最終 SD は work-jvmproof/sd-proof4.img、結果
  ファイルは proof_result_run4.txt。pristine は
  開始・終了とも baseline 一致。自ライン QEMU は
  停止済み。

## §10 の結論

「Java であることの証明」デモ GuiProof は完成。
実行時取得のシステムプロパティ・クラス名・ピア
クラス名と、実例外のスタックトレースを画面に
表示し、タップによる切替まで実証した。他人に
見せる場合は proof4-trace.png (例外トレース) が
最も証明力が高く、proof4-props2.png (プロパティ
一式) が補助になる。

---

付記 (2026-11-27): 本 JVM 上での応用実証として、純 Java の
DOOM 移植 (Mocha Doom) を実際に動作させ、タイトル画面と
E1M1 のゲーム画面の描画、デモ再生までを確認した。詳細は
reports/java-doom.md を参照。

#### 8.11.18 SQLOpenDBFile 待ち対象同定ライン (2026-11-28)

§8.11.17 の次候補 (a)(b)(c) を引き継ぐ。着手時確認:
pristine sha256 は baseline 一致
(2987f8e99f934ef82c41f4cd66399f57e3dfba4321e54f47b0d766c1a7cae64f)、
空き 111G、大きなファイルは pristine と保持 SD 5点
(sd-jvm74/82/84/105/115) のみで整理対象なし。
作業物は work-jvm95/ を引き継ぎ、ラン番号は 116 以降。

**静的再読 3 — 本体後段の呼出連鎖 (本ラインで確定)**:
本体 (RVA 0x116498) は setjmp veneer 呼出
(0x41a46530、戻り 0x41a46534) の後、順に
0xa478 (記述子検査: グローバル状態 [+0x3fc] の
bit 0x20 と [UCB+0x998] bit 1 を検査し、対象外なら
0x329f8 へ tail) → 0xa448 ( [UCB+0x9a4] が 0 なら
初期化呼出後 0x56b0 へ tail) → 0x50c0 (dbId の
解決: 0 なら [UCB+0x6c] の既定値を出力へ複写) →
0x5110 (同 0x5030 の照合) → 本体処理 0x118c58
(0x35004 / 0xd3ba0 / 0x115598 / 0x117708 等を呼ぶ)
→ 0x118e98 の順に呼ぶ (f_open_chain116.txt)。
いずれも呼出そのものは通常形で、待ちはこの
連鎖のいずれかの内部にあるはずであり、(c) では
HW ブレークポイントを呼出ごとに移送する方式
(入口 BP → 戻り BP) で「戻らない呼出」を
1 つずつ降りて同定する。

**静的再読 4 — coredll の固定ベースと輸出**:
coredll の実効ベースは 0x40010000 と確定した
(setjmp の RVA 306044 = 0x4ab7c に対し実測 VA
0x4005ab7c、WriteFile の RVA 108940 = 0x1a98c に
対し run 115 の BP 実測 0x4002a98c、の 2 点で
照合一致)。輸出序数は coredll_exports.json で
AddVectoredExceptionHandler = 2546、
CreateFileW = 168、WriteFile = 171、
CloseHandle = 553、WaitForSingleObject = 497。
(a) の VEH ブリッジは輸入を持たず、この固定
ベースの輸出表 (EAT) を序数で引いて解決する。

**静的再読 5 — (b) pelink 版の失敗様式の訂正**:
run 114 の entierbridge10.dll を再検査した。
輸出ディレクトリが存在せず (データディレクトリ
export = 0)、JNI 名の文字列もファイル内に無い。
すなわち UnsatisfiedLinkError の直接因は
イメージ・ベース 0x10000 の衝突ではなく
**輸出表の欠落**である (ベース衝突説は未検証の
推測として降格)。(b) の本質は「DLL 用ベースと
輸出表を備えた正規リンク」であり、pelink 本体は
WinCE SDK サンドボックス側にのみ存在し本
サンドボックス内からは使えないため、本ライン
では手製ビルダーで輸出表と DLL ベース
(0x10000000) を与えた構成として検証する。

(以下、実測を追記する)

**run 116 — (a) v1 形状 VEH ブリッジの検証 (同日、確定分)**:
輸入なし・輸出 2 件・セクション構成は v1 と同じ
(.text/.rdata/.data/.reloc) で、coredll 固定ベース
0x40010000 の輸出表を序数で引いて VEH
(AddVectoredExceptionHandler @2546) と ファイル
書込み (@168/171/553) を解決する entierbridge_veh.dll
(3,584 バイト、.text 0x490、再配置 15 件) を構築し、
sd-jvm105 構成の entierbridge.dll と差し替えた
(sd-jvm116、読戻し一致を検証)。結果は
**loadLibrary("entierbridge") が返らない** —
entier_result90.txt は LOAD_EDJDB_OK で止まり、
bridge_veh.txt は生成されず (VEH 登録以前)、
ハートビートは HB 81 まで継続 (JVM は生存し待ち)。
すなわち (a) は「輸入を持たない v1 形状」でも
ロードハングを再現し、輸入/.idata は原因でない
ことが再確認された。v1 (1,536 バイト、.text 0x30、
.data/.reloc の実体なし、SizeOfImage 0x4000) との
残差は .text 量、.data 実体、再配置実体、
SizeOfImage (0x5000) に絞られたままである。
なお本ランは観測途中でホスト再起動により
ドライバとゲストが SIGTERM で終了したが、
結果ファイルは SD 上に確定分まで残っていた。

**run 117 — (b) DLL ベース指定版の検証 (同日、確定分)**:
pelink 版 entierbridge10.dll には輸出表自体が
無かったため、本ラインでは v2 の内容 (輸出 7 件・
輸入 8 件) を手製ビルダーで ImageBase =
0x10000000 (DLL 用ベース) に再リンクした
entierbridge_b.dll (9,728 バイト) を sd-jvm117 で
検証した。結果は run 116 と同一様式の
**loadLibrary ハング** (LOAD_EDJDB_OK で停止、
HB 92 まで継続)。ベース指定でも解消しない。
(a)(b) を通じ、ロードハングは輸入・輸出数・
イメージ・ベースのいずれにも依らず、v1 との
残差 (.text 量、.data/.bss 実体、再配置実体、
SizeOfImage) の側にあることが強まった。
ただし本題の待ち対象同定は (c) の BP 移送で
ブリッジ拡張なしに追えるため、優先順位は
(c) に移す。

**run 118 — (c) BP 移送トレース (同日、確定分)**:
canonical 構成 (v1 ブリッジ、sd-jvm118) で呼出前に
BP を 0x41a46534 (setjmp veneer の戻り) へ仕掛け、
発火後は HW BP を 1 個ずつ移送して本体後段の
呼出連鎖を追跡した (pygdb_trace118.py / .log)。
実測 (レジスタ実値つき):
- 0x41a46534 に到達 (r0=0、sp=0x10bdfa30)。
  UCB = 0x10eda490、接続セル = 0x10edb928。
- 0xa478 は復帰 (r0=0)。0xa448 は復帰。
  0x50c0 は復帰 (r0=0、入口 r1=0 = dbId 0)。
- **0x5110 は 120 秒観測で復帰しなかった**
  (入口 r0=UCB、r1=1、r2=0x10bdfa50 (出力先)、
  r3=0x52)。**待ちは 0x5110 の内部と同定**。
0x5110 は (UCB, 1, -3, 出力先) で 0x5030 を呼ぶ
だけの薄い関数であり、0x5030 の内部は
0x4dac (キー照合とみられる第 1 呼出、戻りで
[sp] に値を得る) → 0xcfab8 (第 2 呼出) →
クリーンアップ (0xb7b1c / 0xb9a38) の 3 段。
なお 0x50c0 経由の 0x5030 呼出 (キー 0) は
正常復帰しており、キーの値で分岐する段が
容疑である。次ランで 0x5030 内部へ BP 移送を
続ける。

**run 119 — (c) 第 2 段の試行と失敗様式 (同日)**:
0x5030 内部への BP 移送を狙ったが、トレース側の
edwecli ロード検出 (停止/再開の繰返し) が遅く、
BP を 0x41a46534 へ設定した時点で呼出は既に
通過済みだった (結果ファイルは OPENDB_ENTER
まで進行しブロック中)。代替としてブロック中の
ゲストへ WriteFile BP (0x4002a98c) による
JVM 文脈捕捉＋スタック走査を試みたが、300 秒で
WriteFile 停止 432,530 回の全てが他プロセス
文脈で、主スレッドスタック (0x10bdf000) は
一度も読めなかった (run 115 の成功は再現せず)。
教訓: BP はゲスト起動直後・呼出前に先行設定
すること。run 120 でその方式により 0x5030
内部の移送を行う。

**run 120 — (c) 第 3 段: 0x5030 内部の移送 (同日、確定分)**:
BP 先行設定方式 (pygdb_trace120.py) で再追跡した。
0x41a46534 発火 → 0x5110 入口 (r0=UCB 0x10eda490、
r1=1、r2=0x10bdfa50、r3=0x52) → 0x5030 入口
(lr=0x41935124、r1=1、r2=-3、r3=0x10bdfa50) →
**0x4dac 入口 (lr=0x41935058、r0=UCB、
r1=0x10bdfa14 (5030 の局所変数アドレス)、r2=1、
r3=-3) に到達したが、その戻り (0x41935058) は
120 秒で発火しなかった。待ちは 0x4dac の内部と
同定**。0x4dac はキー (r2) が 0 でない場合に
veneer 0x41a44ce8 でキーに対応する長さを得て、
[UCB+0xc] のタグ ('M' = 0x4d なら 0x419e8c8c、
それ以外は 0x419eaa64) で振り分ける取得関数を
呼び、結果ポインタへ長さを書く関数である。
キー 0 の経路 (0x50c0 経由) では入口で即エラー
復帰するため待ちに入らないことと整合する。

**run 121 — (c) 第 4 段: 0x4dac 内部 (同日、確定分)**:
[UCB+0xc] のタグは 0x00 ('M' ではない)。
0x4dac の第 1 呼出 veneer 0x41a44ce8 の実体を
ゲスト実メモリで同定した: veneer は IAT スロット
0x41a630f8 経由で **coredll wcslen (0x4005d134)**
へ跳ぶ (隣接スロット 0x41a630f4 = setjmp
0x4005ab7c、0x41a630fc = wcscat 0x4005ce88 と
照合一致)。ところが呼出引数は r0 = 1
(5030 経由で渡る SQLOpenDBFile の第 3 引数 =
DAL も 1 を渡す値) であり、wcslen(1) は
アドレス 1 の読取りでフォルトするはずである。
戻り BP (0x41934dd8) は 120 秒で発火しなかった。
仮説: このフォルトは製品文脈では例外処理
(SEH/VEH) で捕捉される前提の探査であり、
JVM 文脈では未処理例外としてカーネルの
デバッガ応答待ち (アイドル・無復帰) になる。
検証として run 122 で、第 3 引数を有効な
ワイド文字列ポインタへ書換える介入を行う。

**run 122 — (c) 第 5 段: 引数書換え介入 (同日、確定分)**:
0x5110 入口で第 3 引数 r1 を、有効なワイド文字列
"X" (0x10bdf900 へ配置) へのポインタに書換えた
(pygdb_trace122.py、P パケットでレジスタ書換え)。
結果、連鎖全体が復帰した: 0x4dac 復帰 (r0=0) →
0x5030 復帰 → 0x5110 復帰 → 0x118c58 復帰 →
**SQLOpenDBFile 本体が復帰**。待ち対象は
0x4dac 内の wcslen(アドレス 1) のフォルトで
確定した (フォルトしなければ全段が即座に進む)。
Java 側でも呼出は完遂し OPENDB dbId=0 RC=-204
と記録された (従来は OPENDB_ENTER で永久停止)。
RC=-204 は 0x118c58 内で 0x117708 が 0x10 を
返したときに [UCB+0x8c] へ書かれる値で、
登録名 "X" に対する照合不一致とみられる。
なおテストは続いて dbId=1 の呼出で再び
(未書換えのため) 停止した。次の候補は
UCB+0x6e にある既定 DB 名文字列 (0x50c0 の
既定経路が wcscpy で読み出す名前) を指す
書換えである。

**run 123 — (c) 第 6 段: 既定名 "ENTIER" での書換え (同日)**:
UCB+0x6e の既定 DB 名は **"ENTIER"** と実読した。
0x5110 入口で第 3 引数をその文字列へのポインタに
書換えると 0x5110 は r0=0 で復帰した。ただし
本体の最終 RC は "X" の場合と同じ **-204** で、
名前の照合不一致が -204 の因ではないことが
分かった。-204 は 0x118c58 の後段で
[UCB+0x8c] へ残る値であり、0x117708 配下の
トランザクション (0x8e6c) が返す 0x10 に
対応するとみられる (意味の確定は未達)。
その後の FTS fetch は依然 -4053 だった。

**本ライン (§8.11.18) の結論と未達**:
- 待ち対象の同定: **達成**。SQLOpenDBFile の
  JVM 文脈ブロックは、呼出連鎖 本体 →
  0x5110 → 0x5030 → 0x4dac の内部で、
  第 3 引数 (DAL・JNI ともに 1) をワイド文字列
  ポインタとみなす **wcslen(1) のフォルト**が
  発生し、JVM 文脈では処理されずスレッドが
  永久に待ちに入るものと、BP 移送 (run 118〜121)
  と引数書換え介入 (run 122/123) の双方で
  実証した。製品文脈でこのフォルトがどう
  処理されるか (DAL 側 SEH 等) は未同定。
- DB オープン: **未達 (一歩前進)**。引数を
  有効な文字列 ("X" / 既定名 "ENTIER") へ
  書換えると SQLOpenDBFile は完遂するが
  RC=-204 を返し、DB が開いた状態には
  ならない。-204 の生成段 (0x117708 配下の
  トランザクション応答 0x10) の意味同定が
  次の課題である。
- FTS ヒット行の Java 側取得: **未達**
  (fetch は -4053 のまま)。
- (a) VEH ブリッジ: v1 形状 (輸入なし・輸出
  2 件) でも loadLibrary ハング (run 116)。
  VEH は載らなかった。ハングの残差は
  .text 量 / .data・.bss 実体 / 再配置実体 /
  SizeOfImage のいずれか (未分離)。
- (b) pelink 版: run 114 の失敗因は輸出表の
  欠落と訂正。DLL ベース 0x10000000 指定版
  (輸出・輸入つき) でもロードハング (run 117)。
- 次に試す価値のある手段: (i) 製品プロセス
  側で SQLOpenDBFile 呼出時の例外処理の観測
  (フォルトが SEH で捕捉されるか、そもそも
  製品では 0x4dac へ到達しないのか)。
  (ii) 0x8e6c トランザクションの応答 0x10 の
  意味同定と、応答を分ける前提条件の特定。
  (iii) ロードハングの単一要因分離
  (v1 + 単一差分の段階的追加)。
- 終了時確認: 自ラインのゲスト/ドライバは
  全停止。中間 SD (116〜121) は削除し、
  sd-jvm122/123 (介入再現構成) と全スクリプト・
  ログを保持した。

#### 8.11.19 SQLOpenDBFile 残件 (i)(ii)(iii) 継続ライン (2026-11-28)

§8.11.18 の次候補 (i)(ii)(iii) を引き継ぐ。着手時確認:
pristine sha256 は baseline 一致、空き 112G、大きな
ファイルは pristine と保持 SD 7点 (74/82/84/105/115/
122/123) のみで整理対象なし。作業物は work-jvm95/、
ラン番号は 124 以降。

**静的再読 6 — 「第3引数=フラグ 1」の再解釈 (本ラインで確定)**:
0x5110 → 0x5030 → 0x4dac は「文字列値の解決」ヘルパで
ある。0x4dac (実読 f_4dac_124.txt) は、長さ指定が
-3 のとき値引数そのものを wchar_t* とみなして
wcslen を呼び、得た長さで値セルを確保・複写する。
本体は SQLOpenDBFile の第3引数をそのまま 0x5110 の
値引数として渡す (f_open_head.txt)。すなわち第3引数は
設計上はワイド文字列ポインタである。ところが全
システムで唯一の呼出元である EntierDal 0x2ddc は
即値 1 を渡し (dal_opendb.txt 再読で確定)、edjdb/
橋渡しもそれを真似ている。したがって製品文脈では
(a) wcslen(1) のフォルトが発生し何らかの例外処理で
捕捉されている、(b) DAL の遅延オープン経路自体が
製品では実行されていない、のいずれかであり、
(i) の観測課題はこの二分に帰着する。

**静的再読 7 — -204 の生成段 (0x118c58 実読)**:
0x118c58 は前段 (0x35004 / 0xd3ba0 / 0x115598) の後、
コマンド 4 で 0x117708 を呼ぶ (呼出 0x41a48d18、
f_118c58.txt)。戻り値が 0x10 のとき [UCB+0x8c] へ
-204 を書いて終了する。戻り 0 は応答レコードの
タグ 0x59 検査へ進む成功路、0xc は別路である。
よって -204 の本体は 0x117708 の戻り 0x10 であり、
その生成箇所は 0x117708 の呼出木の中にある。
なお 0x8e6c 自体は値セルの型タグ (s16) の検証関数
(タグ 0/1/2/4 以外で [UCB+0x154]=0x66 を立てて
4 を返す、f_8e6c_124.txt) で、0x10 の直接の生成手
ではない (前ラインの「0x8e6c が 0x10 を返す」は
呼出木全体を指す表現として訂正する)。

(以下、実測を追記する)

**run 124 — (ii) 0x117708 戻り値の直接観測 (同日、確定分)**:
BP 移送 (pygdb_trace124.py/.log) で呼出 1 (dbId=0、
引数書換えあり) を 0x118c58 の内部まで追った。
- 0x118c58 入口: cell1 (DB 名) = "ENTIER"
  (len 12 バイト、[UCB+0x6c] 既定長と一致)、
  cell2 (第3引数由来) = "ENTIER" (書換え結果)。
  [UCB+0xc] タグ = 0x00、[UCB+0x154] = 0、
  [UCB+0x8c] = 0 (呼出前)。
- **0x117708 の戻り値は r0 = 0x10 で確定**
  (戻り点 0x41a48d1c で実測)。この時点では
  [UCB+0x8c] はまだ 0 で、0x118c58 が復帰する
  までに -204 (0xffffff34) へ変わる。すなわち
  -204 への変換は 0x118c58 側の役目であり、
  0x10 の生成は 0x117708 の呼出木の内部にある。
- 次段: 0x117708 内部のサブ呼出戻り点へ BP を
  移送し、0x10 の生成手を 1 段に絞る (run 125)。

**run 124 の結果ファイル (同日)**: OPENDB dbId=0
RC=-204、FTS fetch は -4053 (jvm124_entier_
result90.txt)。呼出 2 (dbId=1) は書換えなしの
ため wcslen で停止した (トレース側の待機
タイムアウト後の帰結で、観測対象ではない)。

**静的再読 8 — (i) DAL 呼出はモード条件つき (本ラインで確定)**:
DAL 0x1e40 (f_dal_1e40.txt 再読) は引数のモード
バイトを DB オブジェクト +0xc へ書き、その後
0x2e5c (クローズ→遅延オープン) を呼ぶ。
0x2ddc は [dbobj+0xc] が 0 のときだけ
SQLOpenDBFile を呼ぶ (0 以外では呼出自体を
スキップして成功を返す)。すなわち DAL 経由の
オープンはモード 0 の流れでのみ発生する。
製品がどのモードで辞書を開くかは未同定だが、
(i) の仮説は「製品ではモード≠0 で DAL オープン
自体が走らない」可能性を含む形に更新される。
少なくとも「製品でも同じ呼出が走りフォルトが
SEH で捕捉される」は唯一の説明ではなくなった。

**run 125 — (ii) 第2段トレースの失敗様式 (同日)**:
0x117708 内部のサブ呼出戻り点 (flat bin から
読んだ 0x41a47750 等) へ BP を移したが発火せず、
以後 gdbstub との同期がずれて観測は成立しなかった
(pygdb_trace125.log)。結果ファイルは run 124 と
同一 (RC=-204、fetch -4053)。教訓: この領域は
flat bin のバイト列と実メモリの対応が未検証で、
BP アドレスを静的読みだけで置くのは危うい。
run 126 では呼出直前の停止点で 0x117708 付近の
実メモリをダンプし、実バイト列から逆アセンブル
して BP を設計する。

**静的再読 9 — 0x10 の生成手の確定 (本ライン、桁の訂正つき)**:
0x118c58 の呼出先は RVA 0x118708 (VA 0x41a48708)
であり、前ライン以来の「0x117708」は 1 桁の
取り違えだった (run 126 で実メモリをダンプし
flat bin とバイト一致を確認した上で訂正)。
0x118708 (f_118708_126.txt) はコマンド 3/4 の
とき前段チェック 0x1185bc を呼び、32 バイトの
要求記述子 {+0: s16 コマンド、+4: 名前セル、
+8: 第2セル} を組み、トランザクション関数
0x8e6c を呼んでその戻りをそのまま返す
(成功で応答タグ 0x59 のときは 12 へ変換)。
0x8e6c は検証+送信準備 0x8828 を呼び、その
失敗が全て 0x10 になる: 0x8828 (f_8828_126.txt)
の出口 0x41938914 が `mov r0, #16` で、到達条件は
(a) コマンド 0、または (b) 内部呼出 0xe038 の
非ゼロ復帰である。我々のコマンド 4 では (b)。
0xe038 (f_e038_126.txt) はエンジンのグローバル
オブジェクト +0x358 を頭とするリストを走査し、
各ノードについて照合関数 0xc0c4 (f_c0c4_126.txt、
名前セル文字列とノード +0 の文字列を空白埋め
50 文字バッファで比較) を呼び、一致すれば
ノードを切り離して 0 を返す。**リストに一致が
無ければ 16 を返す**。すなわち応答 0x10 の意味は
「要求した DB 名 (ENTIER) に一致するエントリが
エンジンのレジストリリストに存在しない」ことと
確定した。残る問いは、そのリストへ製品文脈では
何が・いつエントリを登録するのかである
(run 127 で呼出時点のリスト実物をダンプする)。

**run 128 — レジストリリストの実物 (同日、確定分)**:
呼出直前の停止点でグローバルオブジェクト
(0x10be0000、その +0x358 がリスト頭、ポインタは
同オブジェクト相対) を読んだところ、**リスト頭は
0、すなわちレジストリは空**だった
(pygdb_trace128.log)。JVM 文脈では DB エントリは
1 件も登録されていない。0x10 の前提条件は
「このリストへ対象 DB のエントリが登録されている
こと」で、登録を行う操作は JVM 側の開始・接続
手順には含まれていない。リストは汎用エントリ
プール (頭 +0x358 / 尾 +0x35c / 空き +0x368) で、
挿入側の単一関数の同定は未達 (除去側は
RVA 0xce48 / 0x128xx 等を確認)。製品文脈で
何が登録するか (開始時のカタログ読込みか、
DAL の別呼出か) が次の同定対象である。

**run 129 — (iii) 単一要因 1: SizeOfImage (同日、確定分)**:
v1 とバイト差分が SizeOfImage 0x4000→0x5000 の
みである entierbridge_vsoi.dll (1,536 バイト) は
**ロード成功**した (LOAD_BRIDGE_OK、CONNECT、
OPENDB_ENTER まで進行し wcslen で停止 =
v1 と同一挙動、jvm129_entier_result90.txt)。
SizeOfImage はハング要因から除外された。
残る候補は .text 量 / .data 実体 / 再配置実体で、
run 130 以降で単一要因バリアントを順に検証する
(構築済み: entierbridge_vtext.dll = .text のみ
増量、vdata.dll = .data 128B のみ、vreloc.dll =
再配置 1 件のみ)。

**run 130 — (iii) 単一要因 2: .text 量 (同日、確定分)**:
.text を 0x30 → 0x4b4 へ増量しただけの
entierbridge_vtext.dll (2,560 バイト、.data/
再配置なし、SizeOfImage 0x4000) も **ロード成功**
した (LOAD_BRIDGE_OK → OPENDB_ENTER、
jvm130_entier_result90.txt)。.text 量も除外。
残る候補は .data 実体と再配置実体のみ
(run 131 = vdata、run 132 = vreloc を予定)。

**run 131 — (iii) 単一要因 3: .data 実体 (同日、確定分)**:
.data 128 バイトの初期化データのみを持つ
entierbridge_vdata.dll (2,048 バイト) も
**ロード成功**した (LOAD_BRIDGE_OK →
OPENDB_ENTER、jvm131_entier_result90.txt)。
なお本ランは観測中にホスト再起動で QEMU が
SIGTERM 終了したが、シリアルログに jvm.exe の
wcslen フォルト (PC=0x4005d138、RA=0x41934dd8)
が残っており、ブリッジがロードされ呼出まで
到達したことは二重に確認できる。.data 実体も
除外。残る単一要因は再配置実体のみ (run 132)。

**run 132 — (iii) 単一要因 4: 再配置実体 (同日、確定分)**:
ベース再配置 1 件のみを持つ entierbridge_
vreloc.dll (2,048 バイト) も **ロード成功**した
(LOAD_BRIDGE_OK → OPENDB_ENTER、
jvm132_entier_result90.txt)。これで単一要因は
4 件全て (SizeOfImage / .text 量 / .data 実体 /
再配置実体) が個別に除外された。ハング要因は
要因の組合せ (.data とその中への再配置の対、
.bss 末尾) か、veh/v2 の DllMain の内容そのもの
(VEH 登録コード) の側にある。run 133 で
.data+再配置の対 (veh の形状に最も近い構成、
再配置 16 件が .data を指す) を検証する。

**run 133 — (iii) .data+再配置の対 (同日、確定分)**:
.data (0x40) とその中を指す再配置 16 件を持つ
entierbridge_vdatareloc.dll (2,560 バイト、
veh の形状に最も近い構成) も **ロード成功**
した (LOAD_BRIDGE_OK → OPENDB_ENTER、
jvm133_entier_result90.txt)。PE ヘッダの
全フィールド差分 (v1 vs veh) も entry RVA と
SizeOfImage のみで、後者は run 129 で除外済み。
veh の DllMain も無動作 (return 1) で v1 と同じ。
残る未分離の候補は内容側に限られる:
(a) veh では輸出ディレクトリが .rdata 内の
奇数 RVA (0x201d) にある (v1 は 0x2000 に整列。
v2 系での整列化テスト v8 は veh には未適用)、
(b) .rdata の輸出ディレクトリ前に置かれた
文字列データ、(c) ファイルサイズそのもの。
次ラインは veh の輸出ディレクトリ整列版から
再開するのが最短である。

**本ライン (§8.11.19) の結論と未達**:
- (i) 製品文脈の観測: **部分到達**。製品でも
  同じ呼出が走りフォルトが捕捉される、という
  図式は唯一ではなくなった: DAL の遅延オープン
  0x2ddc は DB オブジェクトのモードバイト
  ([dbobj+0xc]、呼出元 0x1e40 が書く) が 0 の
  ときだけ SQLOpenDBFile を呼び、製品がどの
  モードで開くかは未同定 (静的再読 8)。
  また第3引数は設計上ワイド文字列ポインタで
  あることが確定し (静的再読 6)、DAL の即値 1
  はその前提と矛盾する。製品プロセス側の
  実観測 (呼出の有無・引数・UCB 状態) 自体は
  未実施で未達。
- (ii) 応答 0x10 の意味: **確定**。0x10 は
  「要求 DB 名に一致するエントリがエンジンの
  レジストリリスト (グローバルオブジェクト
  +0x358) に無い」ことであり、JVM 文脈では
  呼出時点でリストは空だった (run 128)。
  -204 はこの 0x10 を 0x118c58 が変換したもの。
  前提条件は「リストへの対象 DB エントリの
  登録」であり、登録操作は JVM 側の開始・接続
  手順に含まれていない。登録を行う操作の
  特定 (開始時のカタログ読込みか DAL の別呼出
  か) は未達。よって **DB オープンは未成立で、
  FTS ヒット行の Java 側取得も未達**
  (fetch は全ランで -4053 のまま)。
- (iii) ロードハング: **単一要因は全て除外**
  (run 129〜133: SizeOfImage / .text 量 /
  .data 実体 / 再配置実体 / .data+再配置の対、
  いずれもロード成功)。残候補は veh の輸出
  ディレクトリの奇数 RVA 等の内容側の差分
  (上記 (a)〜(c)) で、単一要因の最終同定は未達。
- 環境: 自ラインのゲスト/ドライバは全停止。
  中間 SD (116・124〜133) は削除し、保持 SD
  7点と全スクリプト・ログ・バリアント DLL を
  残した。pristine は終了時も baseline 一致。

#### 8.11.20 レジストリ登録操作の特定ライン (2026-11-28)

§8.11.19 の残件 (レジストリリストへの登録操作の
特定) を引き継ぐ。着手時確認: pristine sha256 は
baseline 一致 (2987f8e9…a7cae64f)、空き 113G、
大きなファイルは pristine と保持 SD 7点のみで
整理対象なし。作業物は work-jvm95/、ラン番号は
134 以降。

**静的再読 10 — +0x358 リストに対する書込みの
全数走査 (本ラインで確定)**: edwecli 全体
(flat bin 1.3MB、objdump 全数) で、グローバル
オブジェクトの +0x358 (頭) / +0x35c (尾) /
+0x368 (空き) への即値オフセット書込みを全数
走査した (edwecli_full134.txt)。書込みは以下の
4 関数に限られ、**いずれも「リストからの除去」
または「空きリストへの返却」であって、
+0x358 への挿入を行う即値オフセット書込みは
edwecli 内に存在しない**:
- RVA 0xce48 (除去+空き返却。呼出元は
  トランザクション処理 0x7814 / 0x8590 の 2 件)
- RVA 0xe038 (§8.11.19 の照合・除去。呼出元は
  0x8828 の 0x8860 のみ)
- RVA 0x1ae2c (照合・除去の別形。呼出元は
  0x10138 / 0x10c44 / 0x110d4 / 0x11a78 の 4 件)
- RVA 0x12800 (参照数 <1 のエントリを一括で
  除去し空きへ返却するパージ。呼出元は
  サイズ確保関数 0xd0f0 の 0xd148 のみ)
よって挿入は (a) レジスタオフセット経由の汎用
リスト操作、(b) 他モジュール、(c) プール管理
内部 (共有メモリ経由で他プロセス/スレッドが
書く) のいずれかである。

**静的再読 11 — エントリとレコードの構造
(本ラインで確定)**: リストのノードは全て
グローバルオブジェクト基点のオフセットで
連結される: ノード {+0 次 (off)、+4 前 (off)、
+8 値、+0xc レコード (off)、+0x10 参照数、
+0x14 別レコード (off)}。レコードは
{+0 セルA (off)、+4 セルB (off)、…、
+0x3b タグバイト} で、セルは値セル形式
{s16 バイト長; wchar 配列}。照合 0xc0c4 は
2 セル対を空白埋め 50 文字で比較する。
0x116f0c (SQL 本体近傍) は全ノードを走査し、
ノード +0x14 の配列 {(+4 型バイト、+8 件数)}
から UCB の型バイト [UCB+0xa23] に一致する
件数を参照数 +0x10 から差し引く後始末関数で、
ノードが「DB ファイル単位の資源表」である
ことと整合する。

**run 134 — グローバルリスト群の複数時点観測
(同日、確定分)**: pygdb_trace134.py で
SQLOpenDBFile 呼出の 2 時点 (0x118c58 入口 /
復帰後) でグローバルオブジェクト
(0x10be0000、基点も同値) の +0x340〜0x37c と
リスト実物をダンプした。両時点で同一:
+0x358 (アクティブ頭) = 0、+0x35c (尾) = 0、
**+0x368 (空き頭) = 0x1ea3f0 で空きノードは
24 件**、+0x374 = 0x1ea648、+0x378 = 3、
+0x37c = 0x1ea668 (別プールの頭とみられる)。
UCB 側は [UCB+0x954] = 0 (接続レジストリも
この時点では空)、[UCB+0x9b4] = 0x10dc90ec。
すなわちプール自体は初期化済みで空き 24 件が
あるのに、アクティブ側へ 1 件も登録されて
いないことが再確認できた。RC は従来どおり
-204、fetch は -4053。

**run 135 — 偽エントリ構築による介入 (同日、
実施中)**: 空きノードの stride は 0x18
(オフセット 0x1ea3f0 / 0x1ea408 / 0x1ea420…
と実測)。pygdb_trace135.py は 0x118708 呼出
直前の停止点で空きノード 6 件を取り、
ノード {+0xc=レコード、+0x14=件数0の配列
ブロック}、レコード {+0=セルA、+4=セルB、
+0x3b=0x59}、セルA/B とも値セル形式
{s16 長 12; "ENTIER"} を構築して
+0x358/+0x35c へ連結した (構築後の状態
ダンプで連結とフィールドを検証済み、
空きは 24→18 件)。この状態で 0x118708 を
実行させた結果、**0x118708 は 300 秒以内に
戻らなかった** (無登録時は数秒で 16 を
返していた)。SD 上の結果ファイルは
OPENDB_ENTER dbId=0 で止まり、
SQLOpenDBFile 自体が復帰しない。ハート
ビートは継続しており JVM プロセスは生存、
呼出スレッドだけが内部で止まっている。
すなわち「名前が一致するエントリの存在」は
0xe038 の 16 返却を回避する方向には働くが、
当方の最小構成レコード (セル 2 件と
タグのみ) では後段 (0x8828 の成功路、
0xde8c 等) が完遂しない。不足フィールドが
あるか、応答待ちの相手 (エンジンの処理
スレッド) 側で止まっているかは未分離。
run 136 で実行中 PC のサンプリングにより
停止箇所を同定する。

**run 136 — PC サンプリングは不発 (同日)**:
割込みで両コアの PC を 4 回採取したが、
gdbstub が返すのは現在スケジュール中の
カーネルスレッドの文脈 (0x80212284 /
0xa800327c、カーネル空間 SP) で、JVM
スレッドの停止箇所は得られなかった。
本 stub では対象スレッド文脈の採取は
できない、と分かった。

**run 137 — 段階 BP による切り分け (同日、
確定)**: 構築後に BP を順次移送した。
(1) 0x8828 内の 0xe038 復帰点 (0x8864) に
到達し **r0 = 0** — 偽エントリは名前照合に
一致した。-204 の直接因 (エントリ不在) が
この経路では解消することを実測で確認。
(2) 0xde8c 入口 (0x4193de8c) に到達、
引数は UCB=0x10eda490、出力先=0x10d4ac00、
rec=当方構築レコード、r3=1。
(3) しかし 0x8e6c の復帰点 (0x87e8) には
120 秒以内に到達しなかった。停止は
0xde8c 以降・0x8e6c 復帰以前にある。

**run 138 — レコード v2 でも同じ停止
(同日、確定)**: 0xde8c の静的実読で、
タグ 0x59 のレコードでは +0x14 (4 バイト
コピー元) と +0x34 (0x18 バイトコピー元)
も実在オフセットでなければならない
(0 だと memcpy のコピー元が NULL になる)
と判明したため、両フィールドへ実ブロック
を与えた v2 で再実施した。0xe038 は再び
0 を返し 0xde8c 入口にも到達したが、
0x8e6c 復帰点にはやはり到達しなかった。
0x8828 の de8c 復帰後部分は静的には
即時復帰する構造であり、残る候補は
(a) 0xde8c 内部 (memcpy 先 0x10d4ac00 の
有効性を含む)、(b) 0x8e6c の 0x8828 復帰後の
応答待ち、の 2 つ。run 139 で 0xde8c
復帰点 (0x88d8) と 0x8828 復帰路 (0x8898)
への BP で分離する。

**run 139 — 停止は 0x8e6c 内ではない
(同日、確定)**: 0xde8c 復帰点 (0x88d8) と
0x8828 復帰路 (0x8898) の双方に到達。
0x8828 は 0 で正常復帰していた。なお
本 run の「0x8e6c 復帰点」はアドレスを
取り違えていた (0x419387e8 は誤り)。

**run 140 — 0x118708 が 12 で復帰 (同日、
確定)**: 正しい復帰点 0x41a487b4 で
0x8e6c の復帰 (r0=0) を確認し、続いて
**0x118708 が r0=12 (0xc) で復帰**した
(応答レコードのタグ 0x59 が立つ成功系
コード)。ただし 0x118c58 の復帰点
(0x41a465c4) には 120 秒以内に到達せず、
停止箇所は 0x118c58 の後段 (0x1189b4 /
0xaa64 / 第 2 トランザクション 0x1187f4
のいずれか) へ移った。

**run 141 — SQLOpenDBFile が完遂し RC が
-204 から -318 へ変化 (同日、確定)**:
結果ファイル (sd-jvm141) の実測:
OPENDB dbId=0 **RC=-318** (従来 -204)。
呼出は復帰し、テストは最後まで完走した
(RUN105_DONE)。dbId=1〜7 と切断は -727
(接続レベルのエラー) で、DB オープンの
成立そのものは未達だが、**レジストリ
照合を通過すると OpenDBFile の失敗箇所が
後段へ移る**ことが確定した。-318 の生成
箇所は edwecli 内の単純な即値生成では
見つかっておらず未同定。おそらく当方の
最小レコードに欠けた情報 (実ファイルの
解決に要するカタログ情報等) を使う段で
生じている。

**本ラインの結論 (静的同定)**:
+0x358 への挿入を行う関数は edwecli 内に
存在しない (静的再読 10)。登録は
レジスタオフセット経由の汎用リスト操作、
他モジュール、またはプール管理側の
いずれかで行われる、が静的側の結論で、
「どの呼出が登録するか」の特定は未達。
一方で登録の *効果* は pygdb による
エントリ構築で再現でき、RC の変化
(-204 → -318) という形で実測できた。
次の障壁は -318 の生成段の同定と、
実レコードが持つべき追加情報
(少なくとも +0x14 / +0x34 ブロックの
中身、セルの 0x68 バイト全体) の同定で、
製品文脈の実観測 (製品プロセスで登録
される実エントリのダンプ) が最も
近道とみられる。

#### 8.11.21 実エントリ差分 (タスクA) と -318 生成段 (タスクB) ライン (2026-11-28)

§8.11.20 の次手 2 件 (A: 製品文脈の実エントリ
ダンプと差分比較、B: -318 生成段の同定) を
逐次に実施する。着手時確認: pristine sha256 は
baseline 一致、空き 112G。ストレージ整理で
保持対象外の中間 SD sd-jvm116.img (再生成可能)
を削除し、保持 SD は 74・82・84・105・115・
122・123・141 の 8 点。作業物は work-jvm95/
(静的成果は b142/)、ラン番号は 142 以降。

**静的再読 12 — §8.11.20 の訂正: 挿入関数は
edwecli 内に存在する (本ラインで確定)**:
§8.11.20 の即値オフセット書込み走査は
レジスタ基点の書込みを見落としていた。
RVA 0xce48 は「キーで検索し、無ければ新規
作成して +0x358 へ挿入する」関数である
(f_cc00_d300.txt 実読): +0x358 リストを
走査して [入力レコード+8] と [既存レコード+8]
を照合し、一致すれば参照数側の処理へ、
無ければ空きリスト (+0x368) からノードを
取り、[r2,#0x358] へ頭挿入し (0xd01c)、
ノード {+0xc=入力レコードのオフセット、
+8=第3引数、+0x10=1 (参照数)、+0x14=
0x8c8c で確保した 92 バイト級ブロック
(先頭に u16 件数 1、+4 に UCB 型バイト
[UCB+0xa23]、+8 に 1 を書く)} を構築する。
呼出元は RVA 0x7814 と 0x8590 の 2 件のみ。

**静的再読 13 — 登録は 0x118c58 の後段
トランザクション側が行う (本ラインで確定)**:
0x7814 を含む関数 RVA 0x7778 は、レコード
型 (s16) が 0/1 のときに照合 (0x6b04) →
登録準備 (0x6de4) → レコード確保 (0xd0ec)
→ 0xce48 (取得/作成) → 0xc1a0 (UCB 側へ
種別 2 で連結) を行う前処理で、呼出元は
**RVA 0x1187f4 の内部 (0x1188c8) のみ**。
0x8590 を含む関数 0x8500 の呼出元は
**RVA 0x1189b4 の内部 (0x118980)**。
すなわち 0x118c58 の第 1 トランザクション
(0x118708、コマンド 4) は照合専用で、
登録は後段の 0x1189b4 / 0x1187f4 側の
処理で発生する設計である。JVM 文脈で
リストが空だったのは、この後段へ到達
する前に第 1 トランザクションが 16 を
返して打ち切られていたためと整合する。

**静的再読 14 — 本体 (0x116498) の最終 RC
の出所 (本ラインで確定)**: 本体は 0x118c58
復帰後、その戻り値 (応答レコードポインタ)
が非ゼロなら 0x118e98 を呼び、いずれの
経路でも最終 RC は原則 **[UCB+0x8c]** を
読み取って返す (0x41a46600/0x41a4660c)。
よって -318 は 0x1189b4 / 0x1187f4 /
0x118e98 のいずれか、またはその内部の
トランザクション応答処理が [UCB+0x8c] へ
書いた値である。-318 (0xFFFFFEC2) の
リテラルおよび u32 0x13d/0x13e は
edwecli / EntierDal / edjdb のいずれにも
存在しない (合成生成と確定)。

**静的再読 15 — run 141 の BP アドレス
取り違え (本ラインで確定)**: run 141 の
段階 BP は 0x1189b4 の VA を 0x419389b4 と
置いていたが、正しくは 0x41a489b4 である
(0xaa64 も同様に 0x419eaa64 は誤りで
正しくは 0x4193aa64)。したがって
「0x1189b4 に到達しなかった」という
run 140/141 の観測は無効であり、停止箇所
が 0x118c58 後段のどこかは未分離のまま
だった。run 142 では実メモリ検証つきの
正しい VA で段階 BP をやり直す。

**run 142 — (B) 段階 BP の再実施 (同日、確定分)**:
sd-jvm142 (sd-jvm123 系、v1 ブリッジ) で
call 1 (dbId=0、引数書換え+偽エントリ構築)
を正しい VA で段階追跡した (pygdb_trace142.py、
118c58 領域の実メモリ 512 バイトは flat bin と
バイト一致を検証済み):
- 0x118708 は 12 で復帰 (従来どおり)。
- タグ検査点 (0x41a48d54) の応答レコードは
  0x10d4ac00 (トランザクション応答バッファ)、
  tag3b=0、+0xc=0、+0=0x10d4ac44、+4=0x10d4acac。
  +0xc=0 のため後段へ進んだ。
- **0x1189b4 に到達し、r0=0 で正常復帰**
  ([UCB+0x8c] は依然 0)。run 140/141 の
  「到達せず」は BP アドレス取り違えによる
  誤観測と確定した。
- 続く 0x1187f4 入口 (0x41a487f4) と復帰点
  (0x41a48de8) は 90 秒窓で発火しなかった。
  ただし SD 上の結果は本 run でも
  OPENDB dbId=0 RC=-318 で完走しており、
  単一 BP の移送間隔 (clr/set の往復) の隙間に
  フローが通過した競合の可能性が高い。
  よって「1187f4 を経由しない」とは結論しない。
- -318 の書込み手の特定は、段階 BP では
  競合を避けられないため、run 143 で
  [UCB+0x8c] (実測 UCB 0x10eda490 では
  0x10eda51c) への書込みウォッチポイント
  (gdbstub Z2) で全書込みの PC を記録する
  方式へ切り替える。

**run 143 — (B) ウォッチポイントで -318 の
書込み手を同定 (同日、確定)**:
[UCB+0x8c] (0x10eda51c) へ Z2 書込み
ウォッチポイントを掛けたところ、停止は
全て **PC = RVA 0x55f0** で、書込み直前の
r3 = 0xfffffec2 (-318) だった (24 回の
停止は同一ストアの再発火。pygdb_trace143.log)。
RVA 0x5584 の関数実読 (b142/f_5580.txt) で
生成機構が完全に判明した:
- この関数はタグ付き操作の例外着地パッドで、
  セッション ([UCB+0xa04]) の +0x36 バイトが
  0x59 のときだけ働く (本体が開始時に立てる)。
- 0x55e0 で r3 = [UCB+0x8c] を読み、**0 なら
  r3 = -159 (mvn #158) とし、続いて lsl #1
  して -318 を [UCB+0x8c] へ書く** (0x55f0)。
  [UCB+0x8c] が非ゼロなら何もしない。
- すなわち **-318 = 「特定エラーが記録されない
  まま例外 (throw) が発生した」場合の汎用
  エラーコード (-159 の 2 倍)** であり、
  -318 の生成段は RVA 0x5584 (ストアは
  0x55f0) と同定された (タスクB 到達)。
- 含意: call 1 の後段 (0x1189b4 復帰後〜
  0x1187f4 / 0x118e98 の範囲) で例外が発生し、
  その時点で [UCB+0x8c] は 0 のままだった。
  throw の発生箇所そのものは未同定。

**run 143 — (A) 呼出後の実レジストリの
ダンプと偽エントリとの差分 (同日、確定分)**:
呼出後のアクティブリストには新規ノードは
無く、当方の偽ノード (0x10dca420) が製品
コードに *採用されて* フィールドが更新
されていた (pygdb_trace143.log の realentry):
- ノード +0x10 (参照数): 0 → **1**
- ノード +0x14 の配列ブロック: 先頭から
  **u32 1 / u32 1 / u32 1** が書かれた
  (構築時は s16 0 のみ)。0xce48 が新規作成
  時に書く形 {件数1, 型, 1} と整合する。
- レコード +0x18 / +0x1c / +0x20: 0 → **1**
- [UCB+0xa38] にレコードが連結された
  (0 → 0x10dc8de8)、[UCB+0x9b4] は 0 へ変化。
すなわち登録側の処理 (0x1189b4/0x1187f4 の
前処理系) は実際に走り、偽エントリを実物と
して取り込んだ上で、後段のどこかで throw
した。製品文脈で独立に登録される実エントリ
そのもののダンプ (タスクAの本来形) は
未実施だが、差分比較に必要な「製品コードが
エントリへ書き込む実フィールド」は上記の
とおり特定できた。不足は依然として
レコードのセル実体 (0x68 バイト全体が持つ
カタログ情報) 側にあるとみられる。

**本ライン (§8.11.21) の結論と未達**:
- タスクB (-318 生成段): **到達**。
  生成段は RVA 0x5584 の例外着地パッドで、
  意味は「特定エラー未記録のままの例外」
  (値 -318 = -159×2、[UCB+0x8c]=0 のときのみ
  書かれる) と確定した。
- タスクA (実エントリ差分): **部分到達**。
  製品プロセス自体のレジストリのダンプは
  未実施だが、製品コードがエントリ/レコード/
  配列ブロックへ実際に書くフィールドは
  run 143 の採用実測で特定した。実セルの
  0x68 バイト全体 (カタログ実情報) は未取得。
- DB オープン成立: **未達** (RC=-318 のまま)。
  ただし失敗の形は「後段での throw (特定
  エラーなし)」と確定した。
- FTS ヒット行の Java 側取得: **未達**。
- 次手: (1) 着地パッド入口 RVA 0x5584 へ
  呼出前から単一 BP を置き、throw の発生
  箇所 (戻りアドレス/スタック) を特定する。
  (2) 0x1187f4 入口 (VA 0x41a487f4) へも
  同様に呼出前から単一 BP を置けば競合なく
  到達可否が分かる (run 142 の未達は移送
  競合のため)。(3) 製品ブート後の RAM ダンプ
  から実レジストリ (セル 0x68 バイト全体)
  を採取する。
- 環境: 自ラインのゲストは停止済み。
  中間 SD (142) と sd-jvm116 は削除し、
  再現構成 sd-jvm143 を保持。pristine は
  終了時も baseline 一致。

#### 8.11.22 throw 発生箇所の特定と実セル採取ライン (2026-11-28)

§8.11.21 の次手 (1)(2)(3) を引き継ぐ。着手時
確認: pristine sha256 は baseline 一致
(2987f8e9…a7cae64f)、空き 111G、大きな
再生成可能ファイルは無く整理対象なし
(保持 SD 9点と公式 SDU・証拠類のみ)。
作業物は work-jvm95/、ラン番号は 144 以降。

**run 144 の設計 (throw 特定)**: sd-jvm143 を
複製した sd-jvm144 で run 141/143 構成
(v1 ブリッジ + pygdb_trace143.py の
construct_entry) を再現し、偽エントリ構築が
終わった時点 (0x118708 呼出直前の停止点) で、
移送せず最初から単一 BP を着地パッド入口
RVA 0x5584 (VA 0x41935584、実バイト
e92d4010 = push {r4,lr} を停止点で検証) へ
置いて継続する。発火時に lr とスタック
(sp から 0x100 バイト) を記録する。続けて
同 run で 0x1187f4 入口 (VA 0x41a487f4) と
0x118e98 入口 (VA 0x41a48e98) への単一 BP を
逐次に試す。使用スクリプトは
pygdb_trace144.py (trace143 の複製改変、
末尾の NameError `ok` 未定義を修正済み)。

**run 144 — 着地パッド BP で throw の呼出元を
特定 (同日、確定)**: sd-jvm144 (sd-jvm143 の
複製) で再現し、構築完了時点から単一 BP を
0x41935584 へ置いて継続した
(pygdb_trace144.py/.log)。実測:
- パッド入口の実バイトは 10402de9
  (push {r4,lr}) で flat bin と一致。
- **パッドに発火**: pc=0x41935584、
  **lr=0x419e92ec (RVA 0xb92ec)**、sp=0x10bdf924、
  r0=UCB (当方の 0x10eda490)、r1=0x10bdf95c、
  r3=1、[UCB+0x8c]=0 (パッド入口時点)。
- スタック (sp から 0x100) に保存戻りアドレス
  が 3 段揃った: +0x5c → 0x419ea35c
  (RVA 0xba35c)、+0xc8 → 0x419eaa7c
  (RVA 0xbaa7c)、+0xdc → 0x41a48dd0
  (RVA 0x118dd0)。スタック上には abort
  メッセージ断片 "EDDABORT" / "sysawg0." /
  "Esa0002" の文字列も残っていた。
- 続けて置いた 0x1187f4 入口 BP (VA
  0x41a487f4) は 240 秒窓で **発火しなかった**。
  throw の巻戻しで 0x118c58 ごと抜けるため、
  call 1 では 0x1187f4 に到達しないことが
  競合なしで確定した (run 142 の未達とは
  別に、到達しないのが正しい帰結)。

**静的同定 16 — throw の呼出連鎖と発生条件
(本ラインで確定)**: 上記 3 段の戻りアドレスは
flat bin 実読と完全一致する:
- 0x118c58 が 0x118dcc で **RVA 0xbaa64**
  (確保+初期化ヘルパ) を呼ぶ。呼出条件は
  [UCB+0xc] タグ != 'M' (当方は 0x00) の分岐で、
  引数は r0=UCB、r1=sp+12、**r2 = 0x1189b4 の
  戻り値 (実測 0)**、r3='L' (0x4c)。
  (タグ == 'M' なら 0x118dac から RVA 0xb8c8c
  の別経路で [sp+12] を更新する。)
- 0xbaa64 は冒頭 (0xbaa78) で **RVA 0xba284**
  を呼ぶ (0xba284 の呼出元はこの 1 件のみ)。
  サイズ引数 r2 はそのまま引き継がれる。
- 0xba284 は sysawg0.c の確保関数で、
  **サイズ引数 (r9=r2) が 0 以下だとエラー
  処理 RVA 0xb9134 を呼ぶ** (0xba358、
  r0=UCB、r1=メッセージ域、r2=1)。メッセージは
  ファイル名 "sysawg0.c" とエラーコード
  (比較結果で "Esa0002" / "Esa0014" の二択、
  今回は Esa0002) で組み立てられる。
- 0xb9134 は [UCB+0x998] へ中止ビットを立て、
  各種後始末を行った後、末尾 (0xb92e8) で
  着地パッド RVA 0x5584 を呼び (パッドが
  [UCB+0x8c]=0 のため -318 を書く)、直後の
  veneer 0x41a44b7c (IAT 0x41a6317c、実体の
  同定は未達) で例外を送出する。
すなわち **throw の発生箇所は RVA 0xba284 の
エラー処理呼出 (0xba358) で、発生条件は
「[UCB+0xc] != 'M' の経路で、0x1189b4 の
戻り値 0 が確保サイズとして渡された」こと**
と同定された (タスク1 到達)。裏返せば、
製品文脈では (a) [UCB+0xc] == 'M' で別経路を
通るか、(b) 0x1189b4 が正のサイズを返すか、
のいずれかでこの abort には入らないはずである。

**run 144 の帰結 (同日)**: 結果ファイル
(jvm144_entier_result90.txt) で **OPENDB
dbId=0 RC=-318 を再現**し、テストは完走した
(dbId=1 以降は -727 で即時失敗 — call 1 の
abort でセッションに中止ビットが立ったためと
整合する)。なお逐次 BP の後段 (0x118e98 入口)
は、1187f4 窓の終了後にゲスト実行中のまま
BP 解除コマンドを送ってタイムアウトし、
トレースが終了したため未実施 (主証拠である
パッド発火とスタックは取得済み。118e98 は
本体が 0x118c58 の応答ポインタ非ゼロ時に
呼ぶ後処理で、本件の abort は 0x118c58 内で
完結するため優先度は低い)。

**静的補足 (run 144 後)**: RVA 0x1189b4 は
関数 RVA 0x118834 (push {r4-r9,sl,fp,lr}、
0x58 バイト枠) 内部の 1 命令であり、この
関数は 0x59 タグ付き構造を組み立てる
ビルダーである (0x118a4c で mov r1,#0x59、
0x118aa0 で RVA 0x1198e0 をタグ 0x59 で呼出、
0x1189b0-0x1189c0 で [r9+0xa] の半語を
生成中レコード +0x34 へ書込み)。すなわち
「0x1189b4 の戻り値 0」はこのビルダーの返す
オフセット/サイズが 0 だったことを意味し、
偽レコードのカタログ情報不足で生成サイズが
0 になる解釈と整合する。

**run 145 (2026-11-28): 製品ブートで一括検索を
実行し RAM ダンプ採取、実エントリのオフライン
探索は未同定**:
- 製品ブート: sd-jvm145 (sd-jvm143 複製から
  SDU・結果・hb を削除、work-jvm95/
  build_sd145.py) をオーバーレイ経由で起動し、
  ホーム到達 (dynamic/jvm/shots/
  jvm145-home2.png)。ドライバ (drive145.py) の
  ダイアログ消去用 "n" キーがホーム検索欄
  (英語モード) へ "nnn" と入力され、製品の
  一括検索が実際に実行されてカタカナ外来語
  辞典の見出し「NNN【Nippon News Network】…」
  が表示された (同 shots/jvm145-aftern3.png)。
  製品側で辞書 DB のオープンと検索が完遂した
  状態で QMP dump-guest-memory を実行し、
  work-jvm95/dump145.elf (134,230,731 バイト、
  物理 RAM 0x40000000-0x48000000 の 128MB) を
  採取した。タップは QMP がドライバ占有の
  ため HMP mouse_move/mouse_button 経由
  (work-jvm95/tap145h.py) で実施し動作した。
- オフライン探索 (work-jvm95/analyze145*.py):
  値セル様式 (s16 長 12 + "ENTIER") の出現は
  4 件。うち 2 件 (fileoff 0x396bfd8 /
  0x4405fd8) はゼロ領域内の孤立セル。残り
  2 件 (fileoff 0x43d47c0 / 0x43d520c) は
  構造化領域内で近傍に VA 様ポインタ
  (0x0177d538 等) を伴うが、下記逆引きには
  結びつかなかった。
  レコード逆引き: +0x3b に 0x59 タグを持ち
  +0/+4 オフセットが上記セル群を同一基点
  F0 で参照するレコードは全走査で **0 件**。
  プールページが物理ダンプ内で非連続である
  可能性と、実レコードの第 2 セルが "ENTIER"
  でない可能性の双方が残る。
  グローバルオブジェクト探索: JVM 文脈の
  +0x340 窓の署名 (+0x24=0xffffffff、
  +0x38=3) と完全フィールド配置の双方で
  走査したが製品文脈の該当オブジェクトは
  **未同定** (偽陽性のみ)。製品の辞書
  オープンが DAL のモードバイト経路
  ([dbobj+0xc]!=0 で SQLOpenDBFile 自体を
  踏まない) を使う可能性もあり、製品
  プロセス内に登録済みエントリが存在する
  保証自体が未確認である。
- 結論 (本ライン §8.11.22 の到達点):
  タスク1 (throw 発生箇所) は **到達**
  (発生箇所 RVA 0xb92ec / 呼出連鎖 / 発生条件
  まで特定)。タスク2 (実セル採取) はダンプ
  採取まで到達したが実エントリ同定は
  **未達**。偽エントリ v3 の構築・RC 測定と
  タスク3 (FTS fetch) は **未達**。DB
  オープンは未成立 (RC=-318 のまま)。
- 次手の推奨 (原文どおり投入できる形):
  (a) 静的先行: 関数 0x118834 (レコード/
  スキーマ・ビルダー) と 0x118c58 を全読し、
  ビルダーの返値 (0x118dcc の第 3 引数) が
  どのレコード/セルフィールドから計算
  されるかを特定する。特に [sp+0x20]
  (生成中レコード基底) への書込み列と
  0x1182cc / 0x1183b0 / 0x119758 /
  0x1198e0 の役割を確定する。サイズ 0 の
  条件が分かれば v3 はダンプなしで設計
  できる。
  (b) ダンプ解析の継続: dump145.elf は
  保存済み。(i) 0x59 タグ付きレコード候補の
  総列挙と +0x14/+0x18/+0x1c/+0x20 の値分布、
  (ii) ENTIER セル 2 件 (fileoff 0x43d47c0 /
  0x43d520c) の前後 4KB の構造同定を行う。
  重くなれば brain-actions へオフロード可。
  (c) 製品文脈の動的採取 (別法): 製品ブートに
  gdbstub を付け、SQLOpenDBFile (RVA
  0x118708) と挿入関数 0xce48 に BP を置いて
  ホーム検索の実行を待つ。製品が
  SQLOpenDBFile を踏まない場合は DAL 遅延
  オープン 0x2ddc と [dbobj+0xc] の値を先に
  確認する。BP は実メモリ検証つき・実質
  1 個ずつの規律を守ること。
  (d) v3 測定: (a) で判明した不足フィールドを
  補った偽エントリで run 141/143 構成を
  再現し、RC が -318 から変化するか測る。
  成立すれば FTS fetch (属性 -100 パック
  モード含む) へ進む。

#### 8.11.23 サイズ 0 の条件同定と v3 測定ライン (2026-11-29)

§8.11.22 の推奨 (a)(b)(c)(d) を引き継ぐ。着手時
確認: pristine sha256 は baseline 一致
(2987f8e9…a7cae64f)、空き 110G。保持 SD は
74・82・84・105・115・122・123・141・143・144
の 10 点 (一覧に sd-jvm116 が混入していたが
build_sd116 の import 副作用で再生成された
中間物で、保持対象ではない)。作業物は
work-jvm95/、ラン番号は 146 以降。

**静的同定 17 — サイズ関数の完全式 (タスク (a)、
本ラインで確定)**: RVA 0x1189b4 は独立した
小関数 (push {lr} のみ) で、引数レコード
(r1) の 4 つの s16 カウントから
**size = 208×s16[rec+0x40] + 160×s16[rec+0x10]
+ 24×s16[rec+0x38] + 496×s16[rec+0x1a]**
を返す (f_118834_146.txt 末尾で全命令実読)。
呼出は 2 箇所: 0x118c58 内 0x118d8c (引数は
第 1 トランザクションの応答レコード) と、
応答処理関数 (下記) 内 0x11842c。
**サイズが 0 になる条件は 4 カウントが
全て 0 のときに限る** (係数は全て正)。
当方の偽レコードはこの 4 フィールドを
全て 0 で構築していたため、サイズ 0 →
0xbaa64 の abort → -318 となったことが
フィールド単位で確定した。

**静的同定 18 — 応答レコードへのコピー経路
(本ラインで確定)**: 応答レコードの先頭
0x44 バイトは、トランザクション処理
0xde8c が登録レコードの先頭 0x44 バイトを
そのまま memcpy したものである
(f_de8c_146.txt: 0x44 コピーの後、セルA
(+0) を +0x44 へ 0x68、セルB (+4) を
+0x44+0x68 へ 0x68、[+0x14] を +0xd0 へ
4 バイト、[+0x34] を +0xd4 へ 0x18 バイト
コピー)。よって 4 カウントは登録レコード
側の同オフセット (+0x40/+0x10/+0x38/+0x1a)
を補えば応答側へそのまま伝わる。

**静的同定 19 — 関係関数の役割 (タスク (a)
の残り、本ラインで確定)**:
- RVA 0x1187f4 (第 2 トランザクション関数):
  内部アドレス 0x118834 はその中程で、
  応答レコードの 4 カウントから記述子基底
  オフセット (208a+160b+24c) を計算し、
  記述子 1 を RVA 0x7778 (登録前処理系) へ、
  [rec+0x1a] != 0 のときは基底+496d の
  記述子 2 を RVA 0x8500 へ渡す。すなわち
  4 カウントは「生成レコード内の 4 区画
  (要素サイズ 208/160/24/496) の要素数」
  で、生成レコードの総サイズ = サイズ関数
  の返値と一致する。
- RVA 0x1182cc / 0x1183b0: いずれも独立
  関数ではなく、応答処理関数 (枠 0xf8、
  0x11842c でサイズ関数を呼び 0xbaa64 で
  確保して 0x1187f4 を呼ぶ大きな関数) の
  内部アドレス。0x1182cc は戻りコード
  12/16/300 の分岐処理部、0x1183b0 は
  コード 16 のときにコマンド 0x1771 の
  追加トランザクション記述子を組む箇所。
- RVA 0x119758: 後処理関数 0x118e98 の
  内部ループ末尾 ([rec+0x40] 件の配列を
  走査する検証ループの一部)。
- RVA 0x1198e0: 同じく 0x118e98 の内部
  アドレスではなく、その直後の通信関数
  (0x11989c、本体は送受信チャネル
  0x17fb0 を使う) の中程。0x1182cc 部の
  呼出 0x11988c はこの通信関数への
  トランポリンである。
- 0x118c58 の [sp+0x20] 相当: 0x118c58
  自体の枠は 16 バイトで該当書込みはない。
  生成中レコード基底への書込みは
  0x1187f4 側の記述子 [sp+20] (= 確保
  バッファ + 208a+160b+24c) が該当する。

**ダンプ解析 (タスク (b)、本ラインで実施)**:
analyze146*.py / analyze146*_out.txt。
(i) 0x59 タグ付きレコード候補の総列挙:
タグ位置 (+0x3b=0x59) と 4 カウントの
妥当範囲で全走査し候補 15 件を得たが、
全て非整列の偽陽性で、+0x14/+0x18/
+0x1c/+0x20 の値分布にも実レコードと
断定できる形は無かった (未同定)。
(ii) ENTIER セル 2 件 (fileoff 0x43d47c0 /
0x43d520c、間隔 0xa4c) の前後構造:
両者は完全に同形で、直前に「* ZUCB *L\n」
を含む 0x59 タグ付き・空白埋めフィールド
付きのバッファ (トランザクション作業域と
みられる) があり、セル直後 (+0x24〜) には
ポインタ 0x0177d538 等と 'AHIB'
(0x42494841)、+0x5a に u16 0x10、
+0x5e に 1、+0x64 に 'N' を含む記述子様
構造が続く。ただしこのセル群が登録
レコードのセルである確証は得られず、
レコード逆引きは本ラインでも不発。
実カウント値の採取は未達のままである。

**run 146 — (d) v3 測定: throw は消えたが
call 1 が新たな待ちに入る (同日、確定分)**:
sd-jvm146 (sd-jvm143 複製) + v1 ブリッジ +
pygdb_trace146.py (trace143 の construct_entry
に 4 カウント = 各 1 を追加した v3) で測定:
- サイズ関数入口 (0x41a489b4) で応答レコード
  (0x10d4ac00) の 4 カウントが全て 1 で
  あることを実測し、**返値は予測どおり
  888** (208+160+24+496) だった。
- 着地パッド 0x5584 は 240 秒窓で **不発**
  — サイズ 0 による throw は解消した。
- しかし結果ファイルは OPENDB_ENTER
  dbId=0 のままで、**call 1 は観測範囲で
  復帰しなかった** (HB は 39 まで進行し
  JVM は生存)。復旧セッション
  (pygdb_recover146.py) で BP を外して
  継続させた後も復帰せず、追加プローブ
  (pygdb_probe146.py) では 0x1187f4 復帰点
  (0x41a48de8)・着地パッド・0x118c58 復帰点
  (0x41a465c4) のいずれも 150 秒窓で不発。
  すなわち待ちは 0xbaa64 復帰後〜0x1187f4
  復帰前の内部 (記述子処理 0x7778 / 0x8500
  系とみられる) にある。RC の測定値は
  得られず (呼出が完遂しない)、**DB
  オープン成立は未達、FTS fetch も未達**。
- 環境事故: トレース側の gdbstub 同期ずれで
  pygdb_trace146.py が clr_bp でタイムアウト
  終了し、復旧セッションで detach して
  ゲストを継続させた (BP の残存は E22 で
  無いことを確認)。プローブ側も最後の
  clr_bp で同様にタイムアウトしたが、
  3 点の不発は記録済みで結論に影響しない。

**タスク (c) 製品文脈の動的採取: 未実施**:
(d) の復旧とプローブに時間を費やし、本
ラインでは実施できなかった。次手に残す。

**本ライン (§8.11.23) の結論と未達**:
- (a) 静的先行: **到達**。サイズ 0 の条件は
  「応答レコード (= 登録レコードから
  0xde8c が先頭 0x44 バイトを複写) の
  4 カウント s16[+0x40]/[+0x10]/[+0x38]/
  [+0x1a] が全て 0」とフィールド単位で
  確定し、サイズ式と関係関数の役割も
  全て同定した (静的同定 17〜19)。
- (b) ダンプ解析: **部分到達**。候補総列挙は
  偽陽性のみ、セル前後構造は同形の記述子様
  構造まで同定したが、実カウント値の採取は
  未達。
- (d) v3 測定: **部分到達**。カウント各 1 で
  サイズ 888 となり throw は解消したが、
  call 1 は 0x1187f4 内部で新たな待ちに
  入り RC は測定不能。DB オープン・FTS
  取得は未達。
- (c): **未実施**。
- 次手の推奨 (原文どおり投入できる形):
  (1) 0x1187f4 内部の待ちの同定: run 146
  構成 (sd-jvm146 保持) で、呼出前に BP を
  0x7778 入口 (VA 0x41937778)・0x8500 入口
  (VA 0x41938500)・0xce48 入口
  (VA 0x4193ce48)・0x1187f4 内の
  トランザクション呼出 0x8e6c の復帰点
  (VA 0x41a487b4) へ 1 個ずつ先行設定して
  移送し、「戻らない呼出」を特定する。
  記述子のセルポインタは応答レコード
  +0/+4 の絶対ポインタ (0x10d4ac44 /
  0x10d4acac) で、タグ 0 のため基底調整は
  入らない点に注意。
  (2) 実カウント値の採取: 製品文脈の動的
  採取 (前ライン (c) のまま): 製品ブートに
  gdbstub を付け、0x118708 と 0xce48 に
  BP (実メモリ検証つき・1 個ずつ) を置いて
  ホーム検索の実行を待つ。製品が踏まない
  場合は DAL 0x2ddc と [dbobj+0xc] を先に
  確認する。実カウント (a,b,c,d) が分かれば
  v3 のカウントを実値に差し替えて run 146
  構成で再測定する。
  (3) gdbstub セッションの堅牢化: clr_bp の
  タイムアウトでセッションが死ぬ事故が
  2 回起きたため、BP 解除は detach 前に
  まとめて行うか、解除失敗時は即 detach
  する形にトレーススクリプトを改修する。
- 環境: 自ラインのゲストは pidfile 経由で
  停止済み。中間 SD (116) とオーバーレイは
  削除し、v3 再現構成 sd-jvm146 を保持
  (保持 SD は 74・82・84・105・115・122・
  123・141・143・144・146 の 11 点)。
  pristine は終了時も baseline 一致
  (2987f8e9…a7cae64f、追記後に実測)。

#### 8.11.24 0x1187f4 内部の待ち同定と実カウント採取ライン (2026-11-29)

§8.11.23 の次手 (1)(2)(3) を引き継ぐ。着手時確認:
pristine sha256 は baseline 一致
(2987f8e99f934ef82c41f4cd66399f57e3dfba4321e54f47b0d766c1a7cae64f)、
空き 110G、大きな再生成可能ファイルは無く整理対象
なし (保持 SD 11点と dump145.elf のみ)。作業物は
work-jvm95/、ラン番号は 147 以降。

**実施順序**: (3) トレーススクリプトの堅牢化を
先行実装した。pygdb_trace147.py では clr_bp に
5 秒の短いタイムアウトを付け、失敗時は即 detach
してセッションを終了する (run 146 の clr_bp
タイムアウトによるセッション死亡事故の対策)。
BP 解除は detach 直前にアクティブ BP を 1 回だけ
まとめて行う形 (detach_all) に変更した。
(1) は run 146 構成 (v3、カウント各1) を
sd-jvm147 へ複製し、サイズ関数復帰後に BP を
0x7778 入口 → 0xce48 入口 → その復帰点 →
0x8500 入口 → その復帰点 → 0x8e6c 復帰点
0x41a487b4 → 0x1187f4 復帰点 0x41a48de8 の順に
1 個ずつ移送する状態機械で観測する。対象 VA の
実バイトは flat bin 期待値 (7778/8500 入口 =
70402de9、ce48 入口 = f04f2de9、87b4 = 0040b0e1)
と停止点で照合する。

(以下、実測を追記する)

**run 147 — (1) 0x1187f4 内部の BP 移送 (同日、確定分)**:
sd-jvm147 (sd-jvm146 複製、v3 カウント各1) +
pygdb_trace147.py ((3) の堅牢化適用版) で測定
(pygdb_trace147.log):
- 段階部は従来どおり完遂: サイズ関数返値 888、
  対象 VA の実バイトは全て flat bin 期待値と一致
  (7778/8500 入口 70402de9、ce48 入口 f04f2de9、
  87b4 = 0040b0e1)。
- **0x7778 入口に発火** (r0=UCB 0x10eda490、
  r1=0x10bdf9c8 記述子、r3=0x10d4aed0、
  lr=0x41a488cc = 0x1187f4 内 0x1188c8 の復帰点)。
  すなわち 0x1187f4 は記述子 1 の前処理 0x7778
  まで到達している。
- **0xce48 入口は 240 秒窓で発火しなかった**。
  その後の probe (pygdb_probe147.py) で追加
  90 秒観測しても ce48・0x7778 復帰点
  (0x41a488cc) のいずれも発火せず、**待ちは
  0x7778 の内部で、ce48 呼出 (0x7814) より前の
  段 (照合 0x6b04 / 登録準備 0x6de4 / レコード
  確保 0xd0ec のいずれか、またはその内部)** に
  あると絞られた。
- 環境事故と (3) の知見: ce48 未発火後の clr_bp
  がタイムアウトし、堅牢化どおり即 detach を
  試みてセッションは終了した (証拠は保全)。
  原因は、この gdbstub が**ゲスト実行中は z1
  (BP 解除) を処理しない**ことと判明した
  (停止中の clr は全て成功、実行中の clr は
  trace146/147・probe147 で全てタイムアウト)。
  対策: 移送時は実行中に clr せず、新 BP を
  追加設定して停止した瞬間に旧 BP をバッチ
  解除する方式へ改める (run 148 で適用)。
  なお probe 接続時の停止 PC はカーネル文脈
  (0x80212284) で、ユーザスタックは読めなかった
  (従来どおりの制限)。自ラインのゲストは
  pidfile 経由で停止済み。

**run 148 — (1) 0x7778 内部の移送 (同日、確定分)**:
sd-jvm148 + pygdb_trace148.py (BP 規律 v2:
実行中に clr せず、停止時にバッチ解除。今ランは
全 clr が成功し、cleanup の停止→解除→detach が
正常完了した) で測定 (pygdb_trace148.log):
- **0x6b04 (照合) は入口・復帰とも発火し、
  r0=0 で正常復帰**した。
- **0x6de4 入口は 240 秒で発火しなかった**。
  ただし静的実読でこれは待ちではないと判明:
  0x7778 は 0x6b04 の返値が **16 のときだけ**
  0x6de4 を呼ぶ分岐 (0x777a8 cmp #16 / 0x777ac
  bne 0x7844) で、当方の返値 0 では 0x7844 へ
  分岐し、r5=0 のまま **0x7778 は即座に 0 を
  返して復帰する**のが正しい経路だった。
  すなわち run 147 の「ce48 より前で待ち」の
  解釈は「7778 は正常復帰し、待ちはその後段」
  へ更新される。
- 後段の静的地図 (本ラインで確定): 0x1187f4 は
  0x7778 の返値 0 を受け、[sp+3] タグと
  s16[rec+0x1a] (=カウント d、当方 1) を見て、
  d != 0 のため記述子 2 をスタック上に構築し
  **RVA 0x8500** (記述子 2 の前処理、0x8980)
  を呼び、その後 **RVA 0xe92c** (0x8994、
  r1=14, r2=0) を呼んでから復帰する (0x89ac
  pop)。待ちの残候補は 0x8500 の内部、
  0xe92c、またはその間のいずれか。

**run 149 — (1) 0x1187f4 後段の移送 (同日、確定分)**:
sd-jvm149 + pygdb_trace149.py (pygdb_trace149.log):
- **0x7778 復帰点に発火し、返値 r0=0** を実測
  (run 148 の静的予測と一致)。
- **0x8500 入口に発火** (r0=UCB、r1=0x10bdf9c8
  記述子 2、r3=0x10d4b0c0、lr=0x41a48984)。
  カウント d=1 のため記述子 2 の前処理が実際に
  呼ばれることを確認。
- **0x8500 復帰点は 240 秒で発火せず、待ちは
  0x8500 の内部と確定**した。
- 0x8500 の内部構造 (実読): 型検査の後、
  RVA 0x785c (レジストリ走査) を呼び、返値が
  16 のときだけ RVA 0x7c58 へ進み、次いで
  0xd0ec → 0xce48 → 0xc1a0 の順に呼ぶ
  (7778 と同型の前処理)。次ランでこの内部を
  移送する。自ラインのゲストは停止済み。

**run 150 — (1) 0x8500 内部の移送 (同日、確定分)**:
sd-jvm150 + pygdb_trace150.py (pygdb_trace150.log):
- **RVA 0x785c (レジストリ走査) 入口に発火**
  (r0=UCB、r1=記述子 2、r2=グローバル基底、
  lr=0x4193852c)。
- **0x785c 復帰点は 240 秒で発火せず、待ちは
  0x785c の内部と確定**した。
- 0x785c の実読: ループではなく単一レコード
  検査関数である。グローバル +0x370 の先頭
  レコードについてタグ検査 → **RVA 0xc0c4
  (空白埋め 50 文字の名前照合)** → 範囲検査 →
  **RVA 0xd6ac** の順に呼び、いずれかが
  非ゼロなら即復帰する。すなわち待ちは
  0xc0c4 か 0xd6ac の内部にある (次ランで移送)。
  なお検証期待値 0x4193852c のタイポ (実バイト
  0050a0e1 が正) は BP アドレス自体に影響なし。
  自ラインのゲストは停止済み。

**run 151 — (1) 0x785c 内部の移送 (同日、部分確定)**:
sd-jvm151 + pygdb_trace151.py (pygdb_trace151.log)。
ホスト再起動で全プロセスが SIGTERM 終了したが、
中断前の実測で以下が確定した:
- **RVA 0xc0c4 (名前照合) は 0x785c 文脈でも
  復帰し、返値 0 (一致)**。照合入力は応答
  レコードのセルA/B (0x10d4ac44 / 0x10d4acac、
  ともに "ENTIER") と当方の偽セルで、内容も
  実測で確認した。なお 0xc0c4 の最初の発火は
  0x6b04 経由 (lr=0x41936b9c) だった。
- **RVA 0xd6ac 入口に発火** (r0=UCB、
  r2=0x10dca438 = 当方の偽レコード、
  lr=0x41937938)。
- 0xd6ac 復帰点の観測窓の途中でホスト再起動が
  発生し、復帰の有無は未確定。残候補は実質
  0xd6ac の内部のみ (run 152 で直接確認する)。
  pristine は再起動後も baseline 一致。

**run 152 — (1) 待ちは RVA 0xd6ac の内部で確定 (同日)**:
sd-jvm152 + pygdb_trace152.py (pygdb_trace152.log):
- **0xd6ac 入口に発火** (r0=UCB、r1=0x10d4aed0、
  r2=0x10dca438 = 当方の偽レコード、[sp]=1)。
- **0xd6ac 復帰点は 300 秒で発火せず、待ちは
  0xd6ac の内部と確定**した。移送の全経路は
  0x1187f4 → 0x8500 → 0x785c → 0xc0c4 (復帰・
  一致) → 0xd6ac (不復帰) で確定した。
- 0xd6ac の実読: 本体内に bl 呼出は皆無。
  したがって待ちは呼出先ではなく、(a) リスト
  走査ループ (0xd994-0xd9cc、[node+4] を辿る)
  の無限化か、(b) 野ポインタ読取りによる
  フォルト待ちのいずれかである。入口では
  [rec+0x1c] が指す副レコードを処理対象に
  取り、副レコード +0xe のカウントで外側
  ループ (0xd928) を回す構造である。
  自ラインのゲストは停止済み。

**run 153 — (1) 0xd6ac 入口のレコード実測 (同日、部分)**:
sd-jvm153 + pygdb_trace153.py (pygdb_trace153.log)。
トレースが struct 未 import の NameError で入口
ダンプ途中に落ちたが、ログに実バイトが残った:
- 0xd6ac 入口で r2 = 偽レコード (0x10dda438)、
  その内容は構築時の登録レコードと一致するが、
  **[rec+0x1c] は構築時の 0 から 1 へ変化**
  していた (+0x18/+0x1a の 1 と並ぶ書込み)。
  0xd6ac は [rec+0x1c] を副レコードへの
  オフセットとして扱うため、値 1 は基底+1 の
  野ポインタとなり、そこから読むタグ/カウントで
  ループが暴走またはフォルト待ちになる筋が
  濃厚である (数値パースの確定は run 154)。
  自ラインのゲストは停止済み。

**run 154 — (1) 0xd6ac の待ちはフォルト待ちで確定 (同日)**:
sd-jvm154 + pygdb_trace154.py (pygdb_trace154.log):
- **[rec+0x1c] = 0x1 を数値で確定**。基底+1 の
  副レコード候補領域は文字列領域のゴミ
  (" RMB *" 等) で、レコードとして無効。
- ループ先頭 2 点 (0xd994 内側リスト走査、
  0xd928 外側) は 30 秒/20 秒で **発火 0 回**。
  よって 0xd6ac はスピンしておらず、野ポインタ
  読取りによる **フォルト待ち**と確定した。
- 根本原因の連鎖が全確定した: 呼出の途中で
  製品コードが [rec+0x18/+0x1c/+0x20] へ 1 を
  書く (run 143 で観測した「採用」書込み) が、
  0xd6ac は [rec+0x1c] を副レコードへの
  オフセットとして解釈する。実製品では登録
  レコードの +0x1c に正規の副レコード
  オフセットが入っているはずで、当方の偽
  レコードにはそれが無い。
- 次手: 0xd6ac 入口で [rec+0x1c] を 0 へ
  書き換える介入 (0 なら 0xd6ac は即 0 を
  返す静的経路がある) で呼出 1 の完遂と
  RC 測定を狙う (run 155)。
  自ラインのゲストは停止済み。

**run 155 — (1) [rec+0x1c]=0 介入で 0x1187f4 が初完遂 (同日)**:
sd-jvm155 + pygdb_trace155.py (pygdb_trace155.log):
- 0xd6ac 入口で [rec+0x1c] を 1 → 0 へ書換え
  (書込み・再読とも確認)。その後 **0xd6ac は
  返値 0 で復帰、0x785c 復帰 (0)、0x8500 復帰
  (0)、0xbe92c 呼出 (r1=14) も復帰し、
  0x1187f4 が返値 0 で初めて完遂**した。
  待ちの根本原因と回避策が実測で確定した。
- しかし後段: call 2 の 0x5110 入口は 600 秒で
  発火せず、その後の clr_bp (実行中) が
  タイムアウトしてセッションが死んだ (堅牢化
  v2 は移送部のみ適用で、本流の patch_call は
  旧実装のままだった)。すなわち新たな詰まりは
  **0x1187f4 復帰後〜SQLOpenDBFile 本体復帰
  (0x41a465c4) の間**にある (run 156 で移送)。
  自ラインのゲストは停止済み。

**run 156 — (1) SQLOpenDBFile 本体が復帰 (同日)**:
sd-jvm156 + pygdb_trace156.py (pygdb_trace156.log):
- [rec+0x1c]=0 介入のもとで **0x118c58
  (SQLOpenDBFile 本体) の復帰点 0x41a465c4 に
  発火、r0 = 応答レコードポインタ**。
  SQLOpenDBFile の完遂が実測で確定した。
- それでも call 2 の 0x5110 入口は 600 秒で
  発火せず、旧 clr_bp の事故が再発した。
  残る詰まりは SQLOpenDBFile 復帰後の本体
  (edjdb 側 0x1165c4 以降) か Java 側の後段に
  ある。SD 上に新規結果ファイルはまだ無い。
  自ラインのゲストは停止済み。

**run 157 — (1) オープン後の行き先観測 (同日、部分)**:
sd-jvm157 + pygdb_trace157.py (pygdb_trace157.log):
- SQLOpenDBFile 復帰時点で **[UCB+0x8c] = 0**
  (エラー未記録 = 成功状態) を確認。
  resp+0x1c には 0x10d4aed0 が入っていた。
- 0x5030 (prepare) 入口は 240 秒で発火せず。
  その後の 0x5110 観測中にトレース側の
  TimeoutError でセッションが落ちた (未達)。
- 静的には、本体 (RVA 0x1165c4 以降) は
  0x118e98 → 0x118e24 → 0x5ddc → 0x581c →
  0x114c60 を順に呼んで復帰する構造と判明
  (run 158 で移送)。自ラインのゲストは停止。

**run 158 — (1) オープン後の待ちは RVA 0x118e98 の内部 (同日)**:
sd-jvm158 + pygdb_trace158.py (pygdb_trace158.log):
- 本体呼出列の最初 **RVA 0x118e98 入口に発火**
  (r0=UCB、r1=応答レコード、lr=0x41a465dc)。
- **0x118e98 復帰点は 240 秒で発火せず、待ちは
  0x118e98 の内部と確定**した。
- 0x118e98 の実読: 応答レコードのカウント
  (s16[resp+0x40] 等) に基づき確保と構築を
  行う関数で、呼出は 0xb8c8c / 0xbaa64
  (UCB+0xc タグで分岐)、0xbe424、0x1e6f4、
  0xc6f5c (カウント回ループ) 等。
  自ラインのゲストは停止済み。

**run 159 — (1) 0x118e98 内部の移送 (同日)**:
sd-jvm159 + pygdb_trace159.py (pygdb_trace159.log):
- 確保関数 0xbaa64 は復帰、0xbe424 も復帰
  (r0=0x31c7)。
- **RVA 0x1e6f4 入口に発火 (r0=UCB、
  r2=応答レコード) し、復帰点は 240 秒で
  発火せず、待ちは 0x1e6f4 の内部と確定**。
- 0x1e6f4 の実読: 冒頭で局所リスト (タグ
  'C'/'D' のノード) を走査し、比較ヘルパ
  0x1e62c を呼び、s16[resp+0x38]≠0 のとき
  **[resp+0xc] から始まるリストを [node+4] で
  辿るループ (0xe7b0-0xe7e8)** に入る。
  resp+0xc は生成側の記述子領域を指しており、
  この走査が野に進んでフォルト待ちになる
  筋が濃厚 (run 160 で最終確認)。
  自ラインのゲストは停止済み。

**run 160 — (1) 0x1e6f4 内リスト走査の自己循環スピン (同日)**:
sd-jvm160 + pygdb_trace160.py (pygdb_trace160.log):
- 比較ヘルパ 0x1e62c は復帰 (返値 0)。
- **[resp+0xc] リスト走査ループ先頭 0x4194e7b0 が
  30 秒で 23,975 回発火し、ノードは常に
  r2=0x10d4ad48 (応答レコード記述子領域内の
  同一ノード)**。すなわち [node+4] が自分自身を
  指す自己循環で無限スピンしている (BP の
  往復で律速された回数であり、実速度では
  完全な無限ループ)。
- ループ BP 解除後に 0x4194e828 (ループ後段)
  への到達が 1 回観測されたが (並行呼出か
  循環の解けかは未確定)、**0x1e6f4 復帰点は
  その後 240 秒でも発火せず、0x1e6f4 内には
  後段にも別の滞留がある**。
  自ラインのゲストは停止済み。

#### §8.11.24 の結論 (run 147〜160) と未達

**タスク (1) 0x1187f4 内部の待ち同定 — 完遂**:
移送を一段ずつ進め、待ちの全経路を実測で確定した。
0x1187f4 → 記述子1 の 0x7778 は正常復帰 (照合
0x6b04 が 0 を返し、0x6de4 は返値 16 のときだけ
呼ばれる設計) → 記述子2 の 0x8500 → 0x785c →
0xc0c4 (復帰・一致) → **0xd6ac が不復帰**。
0xd6ac 本体に呼出は無く、ループ先頭も不発火で
**フォルト待ち**と確定。根本原因は **[rec+0x1c] が
呼出途中で製品コードに 1 へ書換えられるのに、
0xd6ac はそれを副レコードへのオフセットとして
解釈する**こと (基底+1 のゴミ領域から野ポインタを
計算)。実製品の登録レコードでは +0x1c に正規の
副レコードオフセットが入るはずで、当方の偽
レコードには無い。
**回避策を実証**: 0xd6ac 入口で [rec+0x1c]=0 へ
書換えると 0xd6ac は即 0 を返し、0x785c・0x8500・
0xbe92c が全て復帰、**0x1187f4 が返値 0 で初完遂、
続いて SQLOpenDBFile 本体 (0x118c58) も復帰**
(r0=応答レコード、[UCB+0x8c]=0 の成功状態)。
すなわち「DB オープン」はこの介入で成立した。

**オープン後の残件 (新規同定)**:
本体 (RVA 0x1165c4〜) の後段呼出 0x118e98 の内部
0x1e6f4 で新たな滞留がある。0x1e6f4 では
s16[resp+0x38]=c≠0 のため [resp+0xc] リストを
走査するが、応答側の生成記述子は [node+4] が
自己参照になっており **自己循環スピン**する
(run 160 実測)。さらにその後段にも滞留がある。
実製品では resp+0xc のリストは正規の索引記述子
リストのはずで、これも偽レコード側の不足
(カウント c に対応する実リストが無い) に
起因するとみられる。

**タスク (3) gdbstub 堅牢化 — 原因確定と対策実証**:
事故の真因は「この gdbstub はゲスト実行中は
z1 (BP 解除) を処理しない」こと。対策 **BP 規律
v2** (実行中は解除せず BP を追加し、停止した
瞬間に旧 BP をバッチ解除) を run 148 以降の
移送部に適用し、全ランで解除成功・正常 detach
を確認した。ただしトレース本流の patch_call は
旧実装のままで、run 155/156 で同じ事故が再発
した。本流への v2 適用が残件。

**タスク (2) 実カウント採取 — 未実施**:
製品ブートへの gdbstub 接続と SQLOpenDBFile /
0xce48 / サイズ関数入口での実カウント採取は
本ラインでは実施できなかった。(1) の移送が
14 ランを要したため。次ラインの最優先事項。

**FTS fetch — 未達**: DB オープンは介入で成立
したが、オープン後処理 (0x1e6f4) の滞留で
Java 側の呼出が完了せず、FTS fetch (属性 -100
パックモード含む) の確認には至らなかった。
結果ファイルの新規生成も無かった。

**次手の推奨 (完全形)**:
(a) タスク (2) を最優先で実施する: 製品ブート
    (run 145 方式、SDU を除いた SD、drive145.py で
    ホーム検索を実走) に gdbstub を付け、BP は
    実メモリ検証つき・1 個ずつ逐次で、まず
    SQLOpenDBFile (RVA 0x118708、VA 0x41a48708)
    と挿入関数 0xce48 (VA 0x4193ce48) に置く。
    製品が SQLOpenDBFile を踏まない場合は DAL
    遅延オープン 0x2ddc と [dbobj+0xc] を先に
    確認する。実カウント (a,b,c,d) の採取には
    サイズ関数 0x1189b4 入口 (VA 0x41a489b4、
    r1=応答レコード、s16[+0x40/+0x10/+0x38/+0x1a]
    を読む) が直接有効。実カウントが分かれば
    v3 のカウント (construct_entry 内、rec
    +0x10/+0x1a/+0x38/+0x40 への s16 書込み) を
    実値に差し替えて run 146 構成で再測定する。
    実カウント次第では [rec+0x1c] の正規値
    (副レコードオフセット) と resp+0xc リストの
    実体も製品側で観測できるはずで、それが
    介入なしの完遂への鍵になる。
(b) 介入の恒常化: pygdb の construct_entry /
    staged 流程に「0xd6ac 入口で [rec+0x1c]=0
    書換え」を組み込み、毎回自動でオープンまで
    到達できるようにする。その上で 0x1e6f4 の
    後段滞留 (0x4194e828 以降) を同型の移送で
    細分し、オープン後処理を完遂させる。
    resp+0xc リストについては、カウント c を
    0 にする変種 (サイズ式の第3項が消えるが
    888→864) と、[resp+0xc]=0 を 0x1e6f4 入口で
    書換える介入の 2 案を比較する。
(c) トレース本流 patch_call へ BP 規律 v2 を
    適用する (clr_bp は停止中のみ、失敗時は
    即 detach)。run 157 では wait_expect の
    TimeoutError 伝播でもセッションが落ちた
    ため、例外捕捉も併せて広げる。
(d) オープン後処理が完遂したら FTS fetch
    (属性 -100 のパックモード含む、EntierTest 系)
    で FTS ヒット行が Java 側へ取得できるか
    確認し、結果ファイルの実物を証拠に報告する。

#### 8.11.25 介入恒常化・製品実カウント採取ライン (2026-11-29)

§8.11.24 の次手 (a)(b)(c)(d) を引き継ぐ。着手時確認:
pristine sha256 は baseline 一致
(2987f8e99f934ef82c41f4cd66399f57e3dfba4321e54f47b0d766c1a7cae64f)、
空き 110G、大きな再生成可能ファイルは無く整理対象なし
(保持 SD 11点と dump145.elf のみ)。作業物は
work-jvm95/、ラン番号は 161 以降。

**実施順序**: (c) 本流 patch_call への BP 規律 v2
適用と (b) staged 流程への [rec+0x1c]=0 介入の
恒常化をトレース基盤として先行し、run 161 で
(b) の resp+0xc 変種 A (0x1e6f4 入口で
[resp+0xc]=0 書換え) を測定する。変種 B
(カウント c=0) は A の結果で要否を判断する。
(a) 製品実カウント採取は run 162 以降で実施する。

(以下、実測を追記する)

**run 161 — (b) 変種 A ([resp+0xc]=0) と (c) 本流 v2
適用 (同日、確定分)**: pygdb_trace161.py は
trace160 から (c) を本流 patch_call へ適用した版
(clr は停止中のみ: タイムアウト時は 0x03 で
停止させてからバッチ解除する stop_and_clr を
5 箇所のタイムアウト分岐へ、wait_stop /
wait_expect の例外捕捉を Exception 全体へ拡大)。
事故なく全移送が完了し detach まで正常終了した
((c) 到達)。staged 流程は恒常化された
[rec+0x1c]=0 介入で従来どおり完遂した:
サイズ 888、0xd6ac 復帰 → 0x1187f4 返値 0 →
0x118c58 復帰 ([UCB+0x8c]=0)。
0x1e6f4 入口で resp=0x10d4ac00、
[resp+0xc]=0x10d4ad48、s16[resp+0x38]=1 を
実測し、**[resp+0xc]=0 へ書換えた (変種 A)**。
結果: 比較ヘルパ 0x1e62c は復帰したが、
[resp+0xc] リスト走査ループ先頭 (0x4194e7b0)
は 30 秒で **0 回**、ループ後段 0x4194e828 も
120 秒で **未到達**。すなわち変種 A では
1e6f4 は走査入口で [resp+0xc]=0 を最初の
ノードとして参照しフォルト待ちに入ったと
みられ、**変種 A は不成立**。次は変種 B
(カウント c=s16[rec+0x38] を 0 にして走査
自体をスキップさせる) を run 162 で測る。
自ラインのゲストは pidfile 経由で停止済み。

**run 162 — (b) 変種 B (カウント c=0) と計測
レースの判明 (同日、確定分)**: 初回投入は
トレースの gdb 接続レース (ConnectionRefused)
で失敗し、ポート待ちを入れて再投入した。
pygdb_trace162.py (変種 B: construct_entry の
カウントは a/b/d=1、c=[rec+0x38]=0) で測定:
- サイズ関数は **864** を返した (c=0 の予測どおり)。
- 0x1e6f4 入口で s16[resp+0x38]=0 を実測。
  ループ先頭 0x4194e7b0 は 30 秒で 0 回。
- しかしループ後段 0x4194e828 への BP は
  「カウント観測の 30 秒の後に」張ったため、
  c=0 の分岐 (0x4194e794 beq → e828) をゲストが
  先に通過した可能性を排除できない
  (0x4194e788 = 1e62c 復帰点で ldrsh
  [r5+0x38] を読み、0 なら即 e828 へ跳ぶ構造を
  f_1e6f4_162.txt で実読確認)。結果ファイルは
  OPENDB_ENTER dbId=0 のみで、呼出 1 は
  Java へ復帰していない。すなわち変種 B の
  帰結は「1e62c 復帰後〜e828 の間」ではなく
  **e828 以後の 1e6f4 後段のどこかで滞留**
  している可能性が高く、run 164 で e828 への
  BP を 1e62c 復帰直後に先行設定して細分する。
  自ラインのゲストは停止済み。

**run 164 — (b) 変種 B の e828 先行設定と
trace クラッシュによる汚染 (同日、確定分)**:
pygdb_trace164.py (変種 B、e828 を 1e62c
復帰直後に先行設定する版) で測定:
- **0x4194e828 (past-cloop) に発火**した
  (lr=0x4194e788)。c=0 の分岐で 1e6f4 が
  ループ後段へ到達したことが実測で確定し、
  run 162 の「フォルト待ち」表示は計測
  レースによる誤ラベルと訂正する。
- しかし 0x1e6f4 復帰点 (0x41a48f9c) は
  240 秒で未発火。その後の tail 細分で
  stage2 の set2 がゲスト実行中に Z1 を送り
  タイムアウトし、**トレースが例外終了**
  した (BP 規律 v2 は stage2 の set2 には
  未適用だった — (c) の残件として明確化)。
  BP 0x41a48f9c が残留したままゲストは
  継続した。
- 復旧プローブ (pygdb_probe164.py /
  probe164b.py、停止→バッチ解除→逐次設定):
  残留 BP の解除には成功したが、その後の
  逐次観測で e874 (aループ先頭)・e8f4
  (第2ループ先頭)・e960 (復帰 pop)・
  48f9c (復帰点)・1e62c 入口・e89c/e92c
  (1e62c 復帰点)・e7b0 (c走査先頭) の
  **全てが 45〜60 秒窓で不発**だった。
  結果ファイルも OPENDB_ENTER dbId=0 の
  ままで、呼出スレッドは 1e6f4 後段の
  いずれの観測点も実行していない。
  最も整合的な説明は、trace のクラッシュ
  (実行中 Z1 + BP 残留) で呼出スレッドが
  デバッガ側の停止/フォルト待ち状態に
  残留したことであり、**run 164 の後段の
  帰結は汚染されていて変種 B の成否判定
  には使えない**。変種 B 自体は e828 到達
  まで実測できており、set2 を堅牢化した
  クリーンな再測定が次手である。
  自ラインのゲストは停止済み。

**run 163 — (a) 製品文脈での実カウント採取の
試行と結果 (同日、確定分)**:
製品ブート (SDU を除いた SD、drive145.py で
ホーム検索を実走) に gdbstub を付け、
0x41a48708 (118708) → 0x41a489b4 (サイズ関数)
→ 0x4193ce48 (ce48) の順に実メモリ検証つき・
1個ずつ BP を置いて観測した (pygdb_prod163.py)。
なお初回投入はホスト再起動で一式が落ち、
同一構成で再投入した (attempt1 のログは
pygdb_prod163_attempt1.log / drive163_attempt1.out)。
- 製品の一括検索は実際に完遂した:
  画面 (shots/jvm163-aftern3.png) で
  「NNN【Nippon News Network】」が
  カタカナ外来語辞典から表示された。
- しかし phase1 の 1,198 秒間、**118708 は
  0 回発火**し、サイズ関数・ce48 への追跡も
  始まらなかった。phase2 の ce48 単独観測
  でも発火は無かった (トレースは phase2 の
  途中で後段確認のため終了させた)。
- BP アドレスの正しさは決着した: 観測後に
  製品文脈のまま実メモリを読むと
  0x41a48708 / 0x41a489b4 / 0x4193ce48 /
  0x4193d6ac の実バイトは flat bin と
  完全一致した (pygdb_check163.py)。
  すなわち edwecli は製品でも
  0x41930000 にロードされている。
- 残る caveat: phase1 の BP は DLL ロード前に
  設定されており、未マップ VA への Z1 が
  ロード後に効くかは未検証。ロード後に
  BP を張り直して HMP sendkey で再検索させる
  追試 (pygdb_check163c.py) は、キー入力が
  検索欄へ届かず (最終画面はホーム・空欄、
  shots/jvm163-final.png) **判定材料に
  ならない**。118708 はその追試でも 240 秒
  不発だったが、検索自体が実行されていない
  可能性が高い。
- 現時点の結論: 「製品は一括検索の完遂に
  SQLOpenDBFile を使わない」という
  §8.11.22 の疑いは強まったが、未だ確定では
  ない。決着には「ロード後 (実バイト検証済み)
  に BP を張り、QMP 入力 (run 145/163 で
  実証済みの駆動方式) で未オープンの辞書を
  開く操作を実行する」測定が要る。
  実カウント (a,b,c,d)・[rec+0x1c] 正規値・
  resp+0xc 実体は**未採取のまま**残る。

**§8.11.25 の到達点と未達 (同日確定)**:
- (c) 本流 patch_call への BP 規律 v2 適用は
  run 161 で到達し事故なく完遂した。
  ただし stage2 の set2 は未適用で run 164 の
  クラッシュ原因になった — **使う箇所は
  全て「停止中のみ設定」へ直すことが残件**。
- (b) [rec+0x1c]=0 介入の恒常化は run 161 で
  実証 (オープン到達の再現性を確認)。
  resp+0xc 対策は変種 A ([resp+0xc]=0) が
  不成立、変種 B (c=0) は e828 到達まで実測
  できたが、その後の帰結は run 164 の trace
  クラッシュで汚染され**判定不能**。
  クリーンな再測定 (set2 堅牢化版 trace で
  変種 B を最初から最後まで) が必要。
- (a) 製品実カウントは未採取 (上記 run 163)。
- (d) FTS fetch は未達のまま (オープン後処理
  の完遂が前提)。
- 自ラインのゲストは全て停止済み。
  pristine sha256 は開始時・終了時とも
  baseline (2987f8e9…) と一致。
  保持 SD は従来11点 + sd-jvm164
  (変種 B の再現構成) の12点とし、
  sd-jvm161 (上書きされた新品)・162・163・
  116 (import 副作用の再生成) は削除した。

#### 8.11.26 変種 B クリーン再測定と製品実カウント決着ライン (2026-11-29)

§8.11.25 の次手 1〜3 を引き継ぐ。着手時確認:
pristine sha256 は baseline 一致
(2987f8e99f934ef82c41f4cd66399f57e3dfba4321e54f47b0d766c1a7cae64f)、
空き 109G、大きな再生成可能ファイルは無く整理対象なし
(保持 SD 12点と dump145.elf のみ)。作業物は
work-jvm95/、ラン番号は 165 以降。

**実施順序**: 1. 変種 B のクリーンな再測定を最優先
(pygdb_trace165.py = trace164 を雛形に、全ての
stage2 BP 設定/解除を堅牢化: set2 はゲスト実行中なら
0x03 で停止させてからバッチ解除→設定、wait_expect は
タイムアウト時に停止+バッチ解除してから戻る、
clr 失敗時は即 detach)。e828 通過後の滞留が再現
するなら e83c/e848/e874/e8dc/e8f4/e960 を逐次細分
(期待バイトは flat bin で事前検証済み: e828
000058e3 / e83c db33d5e1 / e848 0c3095e5 / e874
f034d5e1 / e8dc db33d5e1 / e8f4 d234d4e1 / e960
f083bde8)。2. (a) の決着測定 (ロード後 BP + QMP
駆動で未オープン辞書を開く)。3. オープン後処理が
完遂したら (d) FTS fetch。

(以下、実測を追記する)

**run 165 — 変種 B 再測定の初回試行は計測窓の
期限切れで不発 (同日、確定分)**: pygdb_trace165.py
(堅牢化版) は BP 0x41a46534 を張って call 1 を
待ったが、1500 秒窓で不発のまま終了した。原因は
投入手順の遅延: 初回投入でドライバ/トレースの
子プロセスがセッション終了時に消えたため再投入
までに QEMU 起動から約6分遅れ、Java アプリの
OPENDB 呼出が窓の終了 (19:49:29 UTC) 直後に
来たことと整合する (SD コピーの結果ファイルには
OPENDB_ENTER dbId=0 と HB 29 まで記録され、
アプリ自体は呼出内の無介入ハング状態に入った)。
堅牢化そのものの検証はこのランでは未達。
対策: 初期窓を 2700 秒へ拡大し、QEMU/ドライバ/
トレースを同時投入して run 166 で再測定する。
sd-jvm165 は削除した。

**run 166 — 変種 B のクリーンな再測定が完遂
(同日、確定分)**: pygdb_trace166.py (trace165 の
堅牢化を継承、初期窓 2700 秒、3プロセス同時投入)
で全移送が汚染なく完遂し正常 detach した。
実測: サイズ関数 864 (c=0 の予測どおり)、
[rec+0x1c]=0 介入で 0x1187f4 返値 0、
SQLOpenDBFile 本体復帰 (resp=0x10d4ac00、
[UCB+0x8c]=0)、後段も alloc/be424 復帰 →
0x1e6f4 入口 → 0x1e62c 復帰 → **e828 到達 →
e83c 到達 → e848 は 90 秒で未到達**。ただし
静的実読により e83c→e848 間は cmp r3,#0x59 と
bne のみで、応答レコードのタグ (実測 0) が
0x59 でない場合は e848 を正規にスキップして
e868→e8d4 へ進む設計と判明した。すなわち
run 166 の細分は「スキップされた点」で止まって
おり、真の滞留はさらに下流 (aループ e874 /
bループ e8f4 / その内側の 0x1e62c 呼出のいずれか)
にある。滞留時の sample PC はカーネル待ち
(0xa800327c で不変) で、呼出スレッドはブロック
状態とみられる (スピンではない)。なお run 166
ゲストへの事後プローブ (run 167 採取試行) は
CPU がカーネル文脈で停止しプロセススロットの
アドレスが読めず不発 — 応答レコードの実データは
BP 停止の文脈内でしか読めないことが確定した。
対策は run 167: 1e6f4 入口で resp/記述子/
bチェーン先頭をダンプし、後段は e960 先行の
長い窓 + ループ先頭のヒット数計測 (スピン判定)
で細分する。sd-jvm166 は変種 B の到達構成として
保持する。

**run 167 — 1e6f4 後段の真の滞留点を同定
(同日、確定分)**: trace167 (1e6f4 入口で実データ
ダンプ + e960 先行細分) で全移送が汚染なく完遂。
taildump 実測: resp タグ(+0x3b)=0、[resp+0xc]=
0x10d4ad48、その記述子ノードは +0=0/+4=0/
+0x21=0/+0x27=0 (変種 B では自己参照ではない)、
[resp+0x1c]=0x10d4aeb8、その先頭ノードは
+0=0/+0x10=0/+0x42=0 の全ゼロ。細分実測:
e828 到達、e960 は 240 秒で未到達、aループ
(e874)・bループ (e8f4) のヒット数は各 0
(スピンではない)、e8dc も事後の窓では未到達。
静的実読との照合で滞留点を確定した: e8dc で
タグ≠0x59 のため r4=[resp+0x1c] を取り bループ
へ入るが、初回反復 e8f4 でタグ (+0x42) ≠0x59
→ e918 で r3=[r4+0x10]=0 → **e920 の
ldrsh r0,[r3,#2] がアドレス 2 を読みフォルト**、
呼出スレッドは未処理フォルト待ちに入る
(wcslen(1) と同型)。aループ側は記述子 +4=0
のため1反復で正常に抜けることも静的に確認。
すなわち 1e6f4 後段の滞留は「[resp+0x1c] が
全ゼロのバッファ領域を指し、その +0x10 が
ヌル参照される」ことが原因で、実製品では
[resp+0x1c] は実記述子チェーン (または 0) が
入る場所である。次手 (run 168): 1e6f4 入口で
[resp+0x1c]=0 へ書換える介入を追加する
(e8dc で r4=0 となり e958→e960 へ正規に抜ける)。
sd-jvm167 は削除する (再現構成は sd-jvm166)。

**run 168 — [resp+0x1c]=0 介入で 0x1e6f4 が
完遂 (同日、確定分)**: trace168 (trace167 +
1e6f4 入口で [resp+0x1c]=0 書換え) で測定。
書換えは OK (0x10d4aeb8→0)、e828・e960 (pop)
到達、**0x1e6f4 が返値 0 で復帰**した。ただし
118e98 復帰点 (0x41a465dc) は 240 秒で未到達で、
0x118e98 の 1e6f4 復帰後にも別の滞留がある
(§8.11.24 の「後段にも別の滞留」と一致)。
静的実読: 1e6f4 復帰後 (0x118f9c〜) は
ループ1 (u16[sp+8] 件の配列を走査し各要素で
RVA 0xc6f5c を呼出) → RVA 0x3ccf4 呼出
(s16[resp+0x40]>0 のとき) → ループ3
([resp+0x1c] チェーン走査、介入で r4=0 となり
スキップされる) → ループ4 (同じ配列で
RVA 0xc4704 を呼出) → 0x11914c 以降の処理、
という構造。run 169 では 1e6f4 復帰点の停止
状態から各呼出の入口/復帰を順に移送して
滞留呼出を特定する。sd-jvm168 は削除した
(SD 内容は sd-jvm166 と同一構成)。

**run 169 — 118e98 後段の切り分け (同日、
確定分)**: trace169 で 1e6f4 復帰点のスタックを
実測: **u16[sp+8]=0** (ループ1/4 の要素数 0、
arr=0x10d4b0c0)。すなわちループ1 (0xc6f5c 群)
とループ4 (0xc4704 群) は丸ごとスキップされる
設計で、c6f5c-entry の未到達は滞留ではなく
スキップだった (細分は初回ミスで打ち切ったため
後段は未測定)。残る候補は静的実読から:
0x3ccf4 呼出 (s16[resp+0x40]=1>0 で必ず呼ばれる)
→ ループ3 ([resp+0x1c]=0 介入でスキップ) →
最終区間 0x11914c〜 (ループ5 の 0xc4704、
0xbe92c (cmd 19)、タグ≠'M' 分岐の 0xba38、
0x11c60、復帰)。run 170 では入口/復帰ペア方式
(入口ミスはスキップとして読み、入口到達+
復帰ミスのみを「呼出内ブロック」と判定) で
移送する。sd-jvm169 は削除した。

**run 170 — 118e98 後段の滞留は 0x3ccf4 の
内部と確定 (同日、確定分)**: trace170
(入口/復帰ペア方式) で測定。u16[sp+0x14]=0
(ループ5 もスキップ) も実測。0x3ccf4 は入口
到達 (r0=UCB、r1=resp、r3=1) の後 180 秒で
復帰せず、**BLOCKED INSIDE ccf4** と判定した。
静的実読: 0x3ccf4 は [resp+0xc] 記述子チェーンを
辿り、ノードの [node+0x2c]≠0 のとき
be424 (cmd27) → RVA 0x64794 → ([r9+4]==-1
なら) RVA 0x6453c → RVA 0x3ca98 → be92c
(cmd27) を呼ぶ。run 171 で ccf4 入口で記述子
ノード (+0x2c 含む) をダンプし、その内部呼出を
ペア移送する。なお run 170 の最終 state では
[UCB+0xa38]=0x10dc8de8 にレコードが連結され、
オープン後処理が従来より先まで進んだ形跡が
ある。sd-jvm170 は削除した。

**run 171 — ccf4 内部の滞留機序を確定
(同日、確定分。なお本ランはホスト再起動で
ゲスト/トレースが途中で終了したが、実測は
回収できた)**: ccf4 入口で記述子ノード
@0x10d4ad48 をダンプ: **全フィールド 0
(+0x2c=0 を含む)**。よって be424/64794/
6453c はいずれも未到達 (入口ミスを実測) で、
滞留はループ前進側と確定した。静的実読との
照合: [node+0x2c]=0 の経路では反復カウンタ
r8 が増えず (増加は +0x2c≠0 経路の cddc のみ)、
r4 は [node+4]=0 へ進み、次反復の cd48 で
**アドレス 0x2c を読んでフォルト**し未処理
フォルト待ちに入る。実製品では先頭ノードの
+0x2c は非ゼロ (実記述子) で r8 が進む設計。
根本原因は従来どおり偽セルのカタログ実情報
(0x68 バイト) の欠落で、生成記述子が全ゼロに
なること。対策 (run 172): ccf4 入口で
s16[resp+0x40]=0 へ書換え、cd38 の ble で
ccf4 を即座に正常復帰 (r0=0) させる。
sd-jvm171 は削除した。

**run 172 — fixA で ccf4 復帰、次の滞留は
be92c(cmd19) 内部の 0xc4704 付近 (同日、
確定分)**: ccf4 入口で s16[resp+0x40]=0 を
書換え (fixA)、**ccf4 は返値 0 で復帰**し
post-loop3 (0x41a490e8) まで到達した。
ループ4/5 は要素数 0 でスキップされ、最終区間
(0x1191c8〜) へ進んだ形跡がある。次の観測:
RVA 0xc4704 が入口到達したが、その呼出元は
118e98 のループ4 ではなく **lr=0x419ef524
(be92c の内部)** で、引数は r0=UCB、
r1=0x40000000、r2=2、r3=0x10dcd680 だった。
ループ4 用の復帰点 0x41a49114 は 180 秒で
未到達。すなわち呼出スレッドは be92c (cmd 19)
の処理内部で、その内部から呼ばれる 0xc4704
以降でブロックしている (0xc4704 の当該呼出
からの復帰そのものは未観測 — 次ランでは
復帰点 0x419ef524 に BP を張ること)。
call 1 は依然として Java 側へ復帰しておらず、
**FTS fetch は未達**。

**§8.11.26 の到達点と未達 (同日確定)**:
- タスク1 (変種 B クリーン再測定): **到達**。
  BP 規律の完全堅牢化 (set2 は停止中のみ、
  タイムアウト時は停止+バッチ解除、clr 失敗時
  即 detach) を pygdb_trace165.py 以降に実装し、
  run 166〜172 の全ランが汚染なく完遂・正常
  detach した (run 164 の汚染は再発せず)。
  変種 B (カウント a/b/d=1, c=0) はサイズ 864、
  [rec+0x1c]=0 介入で SQLOpenDBFile 本体復帰
  まで再現性を確認した。
- オープン後処理の滞留は順に全て同定・回避
  した: 0x1e6f4 の bループは [resp+0x1c] の
  先頭ノード (+0x10=0) のヌル参照フォルト
  (e920) → [resp+0x1c]=0 介入で 0x1e6f4 完遂
  (run 167/168)。0x118e98 後段はループ1/4/5 が
  要素数 0 でスキップされることを実測し、
  0x3ccf4 の内部で全ゼロ記述子による
  アドレス 0x2c 読取りフォルト → s16[resp+0x40]=0
  介入 (fixA) で ccf4 復帰 (run 169〜172)。
  残る滞留は be92c (cmd 19) 内部の 0xc4704
  呼出 (呼出元 0x419ef524) 付近 1 箇所のみ。
- タスク2 (製品実カウント採取): **未実施**。
  本ラインはタスク1 の後段細分にランを要した。
  準備済みの資産: DAL は EntierDal.dll と特定
  (遅延オープン RVA 0x2ddc はその内部)、
  製品 SD は build_sd145.py 方式 (sd-jvm143
  複製から SDU 削除)、操作は QMP タッチ
  (tap145.py)、ホーム画面の「一覧から選ぶ」
  (約 (545,322)) から未オープンの辞書を開く
  経路、製品トレースの雛形は pygdb_prod163.py
  (ロード後ポーリングで verify が通ってから
  BP を張る形に改修すること)。
- タスク3 (FTS fetch): **未達** (前提の
  オープン後処理完遂が未達のため)。
- 保持 SD は従来12点 + sd-jvm166 (変種 B の
  到達構成) の13点。sd-jvm165・167〜172 と
  sd-jvm116 (build 副作用の再生成) は削除した。
  pristine sha256 は開始時・終了時とも
  baseline (2987f8e9…) と一致。

**次手の推奨 (§8.11.27 へ原文どおり投入
できる形)**: 前提・規律は従来どおり
(Brain サンドボックス内のみ、pristine は
snapshot 経由・開始/終了 sha256 確認
baseline = 2987f8e99f934ef82c41f4cd66399f57e3dfba4321e54f47b0d766c1a7cae64f、
保持 SD は sd-jvm74・82・84・105・115・122・
123・141・143・144・146・164・166 の13点、
作業物は work-jvm95/、dump145.elf は消さない、
ラン番号は 173 以降、記録は jvm-feasibility.md
§8.11.27 以降、BP は実メモリ検証つき・
HW BP は実質1個のみ・停止中のみ設定/解除
(BP 規律 v2 の完全形は pygdb_trace165.py 以降)、
結果ファイルのポーリング方式、プロセス停止は
pidfile 経由、他ラインのゲストに触れない、
省出力・詳細は報告書側)。
(1) JVM 側の続き (最優先): pygdb_trace172.py
(変種 B + [rec+0x1c]=0 + fixA の3介入が
恒常化済み) を雛形に、最終区間の移送を行う:
be92c 入口 (0x419ee92c) → その内部の
0xc4704 呼出の復帰点 **0x419ef524** →
be92c 復帰点 0x41a491e4 → 0xba38 入口
(0x419e9a38) と復帰点 0x41a49220 → 0x11c60
入口 (0x41a44c60) → 118e98 復帰点
0x41a465dc。0xc4704 がブロックする場合は
その内部 (r1=0x40000000、r2=2、
r3=0x10dcd680 の引数で呼ばれる通知系関数)
を静的実読してから細分する。118e98 が復帰
すれば SQLOpenDBFile の呼出全体が完遂する
はずで、そのまま EntierTest の後続処理
(FTS fetch、属性 -100 のパックモード含む) が
Java 側結果ファイル (entier_result90.txt) に
どう出るかを実物で確認する。
(2) 製品実カウント採取 (§8.11.26 タスク2、
未実施分): 製品ブート (build_sd145.py 方式で
SDU を除いた SD、drive145.py でホーム到達) に
gdbstub を付け、edwecli ロード完了を実バイト
verify のポーリングで確認してから BP を
0x41a48708 (SQLOpenDBFile) と 0x4193ce48
(挿入関数) に張り (実メモリ検証つき・1個ずつ
逐次)、QMP タッチ (tap145.py) でホームの
「一覧から選ぶ」から、まだ開いていない辞書を
開く操作を実行する。発火すればサイズ関数入口
(0x41a489b4) で実カウント (a,b,c,d)・
[rec+0x1c] 正規値・resp+0xc リスト実体を採取し、
v3 のカウントを実値へ差し替えて run 146/166
構成で再測定する。不発なら EntierDal.dll の
遅延オープン 0x2ddc と [dbobj+0xc] を製品文脈で
確認し、「製品は SQLOpenDBFile を踏まない」を
確定させる (EntierDal のロードベースは実メモリ
走査か IAT 経由で特定すること)。
(3) 上記 (1) で呼出全体が完遂したら、FTS fetch
(属性 -100 パックモード含む、EntierTest 系) で
FTS ヒット行の Java 側取得を結果ファイル実物で
確認する。

#### 8.11.27 最終区間の移送と製品実カウント決着ライン (2026-11-29)

§8.11.26 の次手 (1)(2)(3) を引き継ぐ。着手時確認:
pristine sha256 は baseline 一致
(2987f8e99f934ef82c41f4cd66399f57e3dfba4321e54f47b0d766c1a7cae64f)、
空き 109G、整理対象の大きな再生成可能ファイルなし
(保持 SD 13点と dump145.elf のみ)。作業物は
work-jvm95/、ラン番号は 173 以降。

**静的先行 (run 173 投入前に確定)**: RVA 0xc4704 を
flat bin (extract-meta/tranche3/xip/edwecli.dll.flat.bin)
と逆アセンブル (edwecli_full134.txt) で全読した。
0xc4704 はリーフのカウンタ原語で、r1 の上位ビットで
分岐する: r2 = r3 + (r2<<4) をエントリとし、
r1=0x40000000 の経路は [entry+4] を 1 減らして
即座に pop {pc} で復帰する (r0=0)。他経路
(0x04000000/0x08000000/0x10000000/0x20000000/
0x80000000) も全てメモリ上のカウンタ増減のみで
ブロックし得ない。すなわち **0xc4704 自体は
ブロックしない**。run 172 の「BLOCKED INSIDE
c4704」は復帰点に 0x41a49114 (118e98 のループ4
復帰点) を使った測定誤りで、be92c 内部呼出の
真の復帰点は 0x419ef524 (呼出命令 0x419ef520 の
bl の次)。be92c (0x419ee92c) は ef50c〜ef548 の
ループで要素ごとに 0xc4704 を呼び、リストを
辿った後 ef57c で自分自身を cmd 19 で再帰呼出
して復帰する構造と実読した。
併せて trace172 の EXPECT 辞書の誤り 2 件を
訂正する: 0x419e9a38 の実バイトは 'f04f2de9'
(EXPECT は 'da2404eb' で run 172 の実メモリ
verify でも MISMATCH)、0x41a44c60 の実バイトは
'44c09fe5' (同 '0e1286e0')。いずれも flat bin・
逆アセンブル・ゲスト実メモリの 3 系統で一致。
新規 BP 点 0x419ef524 の実バイトは '000050e3'、
0x41a491e4 は 'dc30d5e1'、0x41a49220 は
'd0009de5'、0x41a465dc は '000050e3' (全て
flat bin で確認)。

**run 173 の計画**: pygdb_trace173.py
(trace172 から最終区間を差し替え: post-loop3 →
be92c19 入口 0x419ee92c → 0xc4704 復帰点
0x419ef524 → be92c 復帰点 0x41a491e4 → ba38
ペア (入口 0x419e9a38/復帰 0x41a49220) →
11c60 ペア (入口 0x41a44c60/復帰 0x41a465dc =
118e98 復帰点))。3 介入 (変種 B カウント・
[rec+0x1c]=0・fixA) は trace172 から継承。
118e98 が復帰すれば呼出全体が完遂するはずで、
そのまま EntierTest の後続処理 (FTS fetch) が
結果ファイル entier_result90.txt にどう出るかを
実物で確認する。

(以下、実測を追記する)

**run 173 — 0xc4704 の復帰を実測、滞留は be92c
内部の後段へ移動 (同日、確定分)**:
pygdb_trace173.py (最終区間差し替え版) で測定。
全移送が汚染なく完遂し正常 detach。実測:
サイズ関数 864、[rec+0x1c]=0 介入で 0x1187f4
復帰、SQLOpenDBFile 本体復帰、0x1e6f4 完遂
([resp+0x1c]=0 介入)、ccf4 は fixA で復帰、
post-loop3 到達、**be92c19 入口到達
(r1=0x13=19、lr=0x41a491e4)**、**0xc4704 の
復帰点 0x419ef524 に到達 (r0=0、r2=0x10dcd6a0
= 静的実読どおりのエントリポインタ)**。すなわち
run 172 の「c4704 内ブロック」は復帰点の選択
誤りであり、0xc4704 は即座に復帰していたことが
実測でも確定した。ただし **be92c 復帰点
0x41a491e4 は 240 秒で未到達**で、呼出スレッドは
be92c 内部 (最初の 0xc4704 復帰より後) で
ブロックしている。滞留時の sample PC は
カーネル文脈 (0x80212284、r2 は増加する
カウンタ) で呼出スレッドの位置は示さない
(従来どおり、この stub のサンプルはスレッド
同定には使えない)。call 1 は依然 Java 側へ
復帰しておらず、**FTS fetch は未達**。
sd-jvm173 は削除する (再現構成は sd-jvm166 +
trace173)。
be92c の静的構造 (追加実読): 0x419ee92c〜
0x419ef594+ の大きな関数で、内部呼出は
0x41a44b70/0x41a44d68/0x41a44db8/0x41a44da8/
0x419e6fd8/0x419e9134/0x419f4704 と自己再帰
(ef57c、cmd 19) を含む。ef4a8 がチェーン
次要素への前進点 ([r5+8] を辿る)、ef50c が
要素ループ先頭。run 174 では run 173 の
ゲストを生かしたまま BP プローブ
(ef4a8/ef50c/ef580/be92c 入口、各 60 秒) で
「ループ回転 (スピン) か待ちか」を切り分ける。

**run 174 — プローブ: be92c 内はスピンではなく
待ち (同日、確定分)**: run 173 のゲストを
生かしたまま pygdb_probe174.py で BP プローブ
(停止中のみ設定/解除)。ef4a8 (チェーン前進点)・
ef50c (要素ループ先頭)・ef580 (再帰呼出復帰点)・
be92c 入口 (再帰) の 4 点とも 60 秒で不発。
すなわち呼出スレッドは be92c 自身のループでは
回転しておらず、**be92c の内部呼出先の中で
待ちに入っている**。静的には、最初の 0xc4704
復帰 (ef524) の後の経路は「要素ループ残り →
チェーン前進 (ef4a8) → 尽きたら ef57c で
be92c を cmd 19 で自己再帰 → その内側フレームの
処理」のいずれかで、内側フレームは入口前文で
輸入ベニア (0x41a44b70/0x41a44d68/0x41a44db8/
0x41a44da8 = IAT 経由の他 DLL 関数) や
0x419e6fd8/0x419e9134 を呼ぶ。run 175 では
新鮮な staged ランで ef524 停止時に記述子
(u16 件数・[r5+8] チェーン・種別バイト) を
読み、再帰入口を武装してから内側フレームの
前文復帰点 (e9c0/e9e8/e9f8/ea0c/ea20/ea30/
eb24) を順に移送してブロック呼出を特定する。
sd-jvm174 は作らない (プローブのみ)。

**run 175 — 再帰呼出の実測と内側フレーム前文への
到達 (同日、確定分。ただし blocked_in のラベルは
下記のとおり訂正する)**: pygdb_trace175.py で
測定。全移送が汚染なく完遂し正常 detach。
ef524 停止時の記述子実測: r5=0x10dc8de8
([UCB+0xa38] に連結されたレコードそのもの)、
u16 件数=1、種別バイト +2=0x53 ('S')・+3=0x44
('D')、チェーン [+8]=0。すなわち対象記述子は
1 要素のみでチェーンは無く、要素処理の後は
ef57c の再帰呼出へ進む設計と実測が一致した。
**再帰 be92c 入口への到達を実測** (lr=0x419ef580、
r1=0x13、r2=0、r3=0)。内側フレームの入口で
IAT スロットを読んだ: ベニア 0x41a44b70 →
0x41ac3d34 (別 DLL)、0x41a44d68 → coredll
0x40059dc0、0x41a44db8 → coredll 0x4005b408、
0x41a44da8 → coredll 0x40054768。
内側前文では pre-b70-ret (0x419ee9c0) が
r0=0 で到達した。
**訂正**: トレースは次の staged 点 pre-d68-ret
(0x419ee9e8) の不発をもって blocked_in=
inner-be92c-pre-d68-ret と記録したが、静的
実読との照合でこれは誤ラベルである。e9c0 で
r0=0 の場合、経路は e9c8〜e9e8 を通らず
**ea30 へ直接分岐**する (beq)。真の滞留は
内側フレームの ea30 以降 (ea9c の 0x419f2018
呼出、eaa0〜eac8 のベニア 0x41a44b64
ポーリングループ、ead8/eae8/eafc の coredll
ベニア呼出、eb10 の 0x419e6fd8、eb20 の
0x419e9134 のいずれか) にある。また構造の
訂正: be92c 本体は 0x419ee92c〜0x419eeb30 で、
ef460〜ef588 は別関数 F2 (入口で be424 を
cmd 19 で呼び、記述子チェーンを辿って要素
ごとに 0xc4704 を呼び、最後に be92c を
再帰呼出する)。118e98 の尾部から be92c が
呼ばれ、その内部処理の過程で F2 経由の
0xc4704 処理と再帰 be92c が起きる、という
呼出関係が実測列 (入口 lr=0x41a491e4 →
ef524 → 再帰入口 lr=0x419ef580) で確定した。
call 1 は依然 Java 側へ復帰しておらず
**FTS fetch は未達**。sd-jvm175 は削除する
(再現構成は sd-jvm166 + trace175)。
run 176 では run 175 のゲストを生かして
eaa0/eab8/eb24/ef580 をプローブし、内側
フレームが eaa0 ループで回転しているか
呼出内で待っているかを切り分ける。

**run 176 — プローブ: 滞留は ea30〜eaa0 の間
(同日、確定分)**: run 175 のゲストを生かして
pygdb_probe176.py でプローブ。eaa0 (b64
ループ先頭)・eab8 (b64 復帰点)・eb24 (前文
出口)・ef580 (F2 尾部呼出の復帰点) の 4 点とも
60 秒で不発。内側フレームは eaa0 のポーリング
ループでは回転しておらず、eb24 にも達して
いない。run 175 の実測 (b70 復帰 r0=0 → ea30
分岐) と合わせると、滞留は **ea30〜eaa0 の
区間**に確定する。この区間の呼出は ea9c の
0x419f2018 のみで、残る候補は (i) ea44〜ea78
のリスト走査 ([r2+0xa24] チェーン) での
フォルト、(ii) 0x419f2018 の内部での待ち、
の 2 つ。run 177 では分岐を意識した移送
(b70 復帰時の r0 で経路を分け、ea30 経路では
ea78 → eaa0 → eab8 → eadc → eaec → eb00 →
eb14 → eb24 の順) でどちらかを特定する。
sd-jvm176 は作らない (プローブのみ)。

**run 177 — 内側フレームの経路確定: 滞留は
eaa0 以降 (同日、確定分)**: pygdb_trace177.py
(分岐対応版) で測定。全移送が汚染なく完遂。
b70 復帰点の実測: r0=0、**r4=0x10be04fc、
[r4]=0x002fa490、[r4+4]=0**。よって内側
フレームでは ea30 で r3=[r4+4]=0 となり、
ea3c の beq で **eaa0 へ直接進む** (リスト
走査 ea44〜ea78 はスキップ)。walk-end-ea78 の
不発はこのためで、滞留は eaa0 以降にある。
**輸入表の同定 (flat bin の輸入ディレクトリ
解析、同日確定)**: ベニア 0x41a44b70 =
edwopt.dll の **e_f_opt_wai_thread_lock**
(スレッドロック取得)、0x41a44b64 = edwopt.dll
の **e_f_opt_rel_thread_lock** (同解放)、
0x41a44d68 = COREDLL 序数 1047 = **memset**
(r1=32 は空白埋めバイト 0x20)、0x41a44db8 =
序数 1071 = **strncpy**、0x41a44da8 = 序数
719 = **sprintf** (coredll_exports.json で
照合)。memset/strncpy/sprintf はリーフの
ユーティリティでブロックし得ないため候補から
除外する。残る候補は eaa0 以降の: b64
(rel_thread_lock 自体)、eb10 の 0x419e6fd8、
eb20 の 0x419e9134、eb28 の c60 ラッパ
(0x41a44c60 → ベニア 0x41a44f78 経由の
ディスパッチ) の 4 つ。なお be92c は約150
箇所から呼ばれる汎用ディスパッチャで、
F2 (0x419ef460) の呼出元は 8 箇所 (うち
0x419eb6bc 等は be92c 直後の関数 F1 内)。
run 178 では [r4+4]=0 を前提に eaa0 →
eab8 (b64 復帰時の r0 で分岐) → (r0≠0 の
ときのみ eadc/eaec/eb00/eb14) → eb24 →
ef580 の順で移送し、ブロック呼出を特定する。
併せて再帰入口で IAT スロット 0x41a63184
(b64 の実体) と 0x41a63038 (44f78 の実体)、
c60 のポインタスロット 0x41a63220 を読む。
call 1 は依然 Java 側へ復帰しておらず
**FTS fetch は未達**。sd-jvm177 は削除する
(再現構成は sd-jvm166 + trace177)。

**run 178 — 内側 be92c が完遂、滞留は F2 の
呼出元 F4 の継続部へ (同日、確定分)**:
pygdb_trace178.py で測定。全移送が汚染なく
完遂。実測: seg-eaa0 到達、**b64
(e_f_opt_rel_thread_lock、実体 edwopt
0x41ac3be0) が r0=0 で復帰**、pre-exit-eb24
到達、**ef580 到達 = 内側 (再帰) be92c が
返値 0x4c30 で完遂し F2 へ復帰**。IAT 追加
実測: [0x41a63184]=0x41ac3be0 (b64)、
[0x41a63038]=0x40050d98 (ベニア 0x41a44f78
の先、coredll)、[0x41a63220]=0x4c30 (c60
ラッパが照合するセッション値で、be92c の
返値 0x4c30 と一致)。しかし **be92c19 復帰点
0x41a491e4 は 240 秒で未到達**で、呼出
スレッドは F2 の呼出元 F4 (0x419eb634/
0x419ebb20/0x419ebbe8 の 3 変種はいずれも
F2 → 0x419e7b1c → ba38 → 復帰という同形)
の継続部か、その先のディスパッチ経路で
ブロックしている。call 1 は依然 Java 側へ
復帰しておらず **FTS fetch は未達**。
sd-jvm178 は削除する (再現構成は sd-jvm166
+ trace178)。run 179 では ef580 停止時に
F2 の保存 lr をスタックから読み、実際に
使われた F4 変種を特定した上で、その継続点
(F5 復帰点・ba38 復帰点・関数復帰点) と
be92c#1 の c60 復帰点 eb2c を移送する。

**run 179 — F2 の呼出元は F4b、滞留は F5=
0x419e7b1c の内部 (同日、確定分)**:
pygdb_trace179.py で測定。ef580 停止時に
F2 の保存 lr をスタック [sp+0x24] から読み、
**呼出元は F4b (0x419ebb20、F2 呼出は
ebb88) と特定**した (候補ワード列にも
0x419ebb8c が先頭に出現)。F2 復帰後の
継続点 f4-f5-ret (0x419ebbbc = F5 呼出の
復帰点) は 120 秒で未到達で、呼出スレッドは
**F5 (RVA 0xb7b1c、0x419e7b1c〜0x419e83d4)
の内部でブロック**している。F5 は静的実読で
診断/エラー記録系の大きな関数 (memset/
sprintf/strncpy でメッセージを整形し、
0x419e6fd8・0x419e9134 でエラー登録し、
be424 (cmd 13) や be92c 自身も呼ぶ)。
滞留時の sample にはカーネル待ち文脈
(0xa800327c、lr=0xa8003114) も観測された。
call 1 は依然 Java 側へ復帰しておらず
**FTS fetch は未達**。sd-jvm179 は削除する
(再現構成は sd-jvm166 + trace179)。run 180
では F5 入口を武装してから内部ランドマーク
(7c14/7cc0/7cd4/7d08/7ef0/83d4) を順に
移送し、最後に到達した点の直後区間へ
滞留を絞る (中間点の不発は分岐スキップの
可能性として記録し、83d4 の不発でのみ
ブロックと判定する)。

**run 180 — F5 は経路外と判明、真の継続は
ba38 (同日、確定分)**: pygdb_trace180.py で
測定。ef580 到達・保存 lr=0x419ebb8c は
run 179 と再現したが、**F5 入口は 120 秒で
未到達**。F4b の ebb8c 以降を静的実読して
理由が確定した: この区間は [UCB+0xa38]
レコードリストのループで、[UCB+0xc] の
モードバイトが 'M' (0x4d) のときだけ F5 を
呼び、それ以外は **ba38 (0x419e9a38) を
レコードごとに呼ぶ**。JVM 文脈のモード
バイトは 0 (初期の深掘りで実測済み) なので
F5 は呼ばれず、run 179 の f4-f5-ret
(ebbbc、F5 経路専用の合流点) の不発も
これで説明できる。真の滞留は ba38 の内部か、
その後の F4b 復帰〜ディスパッチ経路にある。
call 1 は依然 Java 側へ復帰しておらず
**FTS fetch は未達**。sd-jvm180 は削除する
(再現構成は sd-jvm166 + trace180)。run 181
では ef580 の直後に ba38 入口を武装し、
F4b 内の ba38 復帰点 (ebbc4) → F4b 復帰点
(ebbdc) → eb2c → be92c19 復帰点の順で
移送する。

**run 181 + probe182 — ba38・F4b・be92c#1 の
ディスパッチは完走、しかし be92c 復帰点は
不発 (同日、確定分)**: pygdb_trace181.py で
測定し、開通後の最終区間が大きく前進した。
F2 復帰後、F4b のリストループから **ba38 が
呼ばれて復帰し (r0=0x748a)、F4b が復帰し、
be92c#1 の c60 呼出復帰点 eb2c に到達**した。
ところが **be92c 復帰点 0x41a491e4 は
240 秒で未到達**だった。eb2c の直後は
add sp,#52 と pop {r4-r9,pc} の 2 命令しか
なく、静的には保存 lr (=0x41a491e4) へ
戻るはずである。切り離し後の live ゲストへ
pygdb_probe182.py で 0x41a491e4 と
0x41a49220 を各 60 秒張ったがどちらも
不発で、呼出スレッドは 118e98 のこの
復帰点を踏んでいない (サービス再起動で
ゲストが落ちたためプローブは 2 点で中断)。
考えられるのは、pop が実際に読み込む
復帰アドレスが 0x41a491e4 ではない
(フレームの保存 lr がディスパッチ過程で
書き換えられた等) ことである。call 1 は
依然 Java 側へ復帰しておらず **FTS fetch は
未達**。sd-jvm181 は削除した (再現構成は
sd-jvm166 + trace181)。run 182 では eb2c
停止時に pop が pc へ読み込むスタック
スロット (sp+52+24) を実読して真の復帰先を
確定し、pop 命令自体 (eb30) とその復帰先を
移送する。

**run 182 — be92c の真の復帰先は 0x419ed858、
追跡した連鎖は完走していた (同日、確定分)**:
pygdb_trace182.py で eb2c 停止時に pop が
pc へ読み込むスタックスロット (sp+52+24) を
実読したところ、値は **0x419ed858** で、
0x41a491e4 ではなかった。そのアドレスを
移送すると実際に到達した。0x419ed858 は
[UCB+0x9b0] リストを処理する関数の内部で
be92c を呼ぶ呼出 (0x419ed854、引数は
r0=UCB・r1=1・r2=0) の復帰点であり、
run 173〜182 で追跡した ef524→再帰 be92c→
F4b→ba38→eb2c の連鎖は、この cmd=1 の
be92c 呼出のディスパッチだったと判明した。
この連鎖は最後まで完走している。一方、
118e98 から呼ばれた cmd=19 の be92c
(入口で lr=0x41a491e4・r1=0x13 を実測) は
別の呼出であり、その内部のどこで止まって
いるかは未測定のままである (移送の各点は
cmd=1 側の連鎖が消費した)。call 1 は依然
Java 側へ復帰しておらず **FTS fetch は
未達**。sd-jvm182 は削除した (再現構成は
sd-jvm166 + trace182)。

**§8.11.27 結論 (2026-11-29)**: タスク (1) は
最終区間を大きく前進させた。静的側では
be92c 本体 (0x419ee92c〜0x419eeb30)、
F2 (0x419ef460)、F4a/b/c、F5 (0x419e7b1c)、
ba38 の構造と、ベニアの実体 (edwopt の
e_f_opt_wai_thread_lock / e_f_opt_rel_thread_
lock、coredll の memset/strncpy/sprintf) を
確定した。動的側では c4704 がブロックしない
こと (葉のカウンタ原語、復帰点 0x419ef524
到達で実証)、再帰 be92c の完走、F4b の
[UCB+0xa38] リストループ (モードバイト
[UCB+0xc]='M' のときだけ F5、それ以外は
ba38) の実経路、ba38・F4b・c60 ディスパッチ
の完走を実測した。しかし呼出 1 本体
(118e98 からの cmd=19 be92c) の滞留点は
未同定で、呼出全体の完遂には至らなかった。
タスク (2) 製品実カウント採取は本ラインでも
未実施 (準備は §8.11.26 のまま)。タスク (3)
FTS fetch は未達。pristine eMMC の sha256 は
開始時・終了時とも baseline
(2987f8e99f934ef82c41f4cd66399f57e3dfba4321
e54f47b0d766c1a7cae64f) と一致。保持 SD は
従来の 13 点のまま (本ラインの中間 SD は
全て削除、再現構成は sd-jvm166 + trace173〜
182 のスクリプト群)。なお保持対象外の
sd-jvm116.img が残存しているのを観測した
(本ラインの生成物ではないため未削除)。

**次手の推奨 (§8.11.28 として実施すること、
完全形)**: 前提・規律は従来どおり (Brain
サンドボックス内のみ、pristine は snapshot
経由・開始/終了 sha256 確認 baseline =
2987f8e99f934ef82c41f4cd66399f57e3dfba4321
e54f47b0d766c1a7cae64f、保持 SD は sd-jvm74・
82・84・105・115・122・123・141・143・144・
146・164・166 の13点、作業物は work-jvm95/、
dump145.elf は消さない、ラン番号は 183 以降、
記録は jvm-feasibility.md §8.11.28 以降、
BP は実メモリ検証つき・HW BP は実質1個のみ・
停止中のみ設定/解除 (BP 規律 v2)、結果
ファイルのポーリング方式、プロセス停止は
pidfile 経由、他ラインのゲストに触れない、
省出力・詳細は報告書側)。着手前にサンド
ボックス内 MEMORY.md と §8.11.15〜27 を読む
こと。作業開始前にストレージ整理 (再生成
可能な大きな作業ファイルのみ削除、
dump145.elf は対象外)。
(1) JVM 側の続き (最優先): 今度は cmd=19 の
be92c 呼出 (118e98 内、呼出点 0x41a491e0、
復帰点 0x41a491e4) だけを確実に追うこと。
pygdb_trace182.py を雛形に、be92c 入口の
停止で r1 と lr を検査し、r1=0x13 かつ
lr=0x41a491e4 の呼出でなければ即座に継続
して対象呼出まで待ち直す条件付き移送に
改める (run 173〜182 の移送点は cmd=1 側
連鎖に消費されたため)。対象呼出について
入口→前文 (b70 ループ)→ea30→eaa0→eb24→
eb28 の c60 呼出→ eb2c の順で移送し、
eb2c では run 182 と同じく pop の読み込む
スロット (sp+52+24) を実読して真の復帰先を
確認する。c60 ディスパッチ先が F4 系に
入る場合は、呼出スレッドのスタックに
0x41a491e4 が残っていることを各停止で
確認しながら進める。118e98 が復帰すれば
SQLOpenDBFile の呼出全体が完遂するはずで、
そのまま EntierTest の後続処理 (FTS fetch、
属性 -100 のパックモード含む) が Java 側
結果ファイル (entier_result90.txt) にどう
出るかを実物で確認する。
(2) 製品実カウント採取 (§8.11.26 タスク2、
未実施分): 製品ブート (build_sd145.py 方式で
SDU を除いた SD、drive145.py でホーム到達) に
gdbstub を付け、edwecli ロード完了を実バイト
verify のポーリングで確認してから BP を
0x41a48708 (SQLOpenDBFile) と 0x4193ce48
(挿入関数) に張り (実メモリ検証つき・1個ずつ
逐次)、QMP タッチ (tap145.py) でホームの
「一覧から選ぶ」から、まだ開いていない辞書を
開く操作を実行する。発火すればサイズ関数
入口 (0x41a489b4) で実カウント (a,b,c,d)・
[rec+0x1c] 正規値・resp+0xc リスト実体を
採取し、v3 のカウントを実値へ差し替えて
run 146/166 構成で再測定する。不発なら
EntierDal.dll の遅延オープン 0x2ddc と
[dbobj+0xc] を製品文脈で確認し、「製品は
SQLOpenDBFile を踏まない」を確定させる
(EntierDal のロードベースは実メモリ走査か
IAT 経由で特定すること)。
(3) 上記 (1) で呼出全体が完遂したら、FTS
fetch (属性 -100 パックモード含む、
EntierTest 系) で FTS ヒット行の Java 側
取得を結果ファイル実物で確認する。
区切り手順: 報告書 §8.11.28 へ追記、サンド
ボックス内 MEMORY.md へ1行追記、pristine
終了時 sha256 確認、自ラインゲスト停止、
中間 SD 削除 (保持は従来分 + 新規の再現
構成のみ追加)。wince-imgs への push は
統括側で実施するため行わなくてよい。
最終報告では次手の推奨を完全形で残すこと。
Jazelle / Avian 残件 / DOOM FPS には着手
しない。

#### 8.11.28 cmd=19 条件付き移送と製品実カウント決着ライン (2026-11-29)

§8.11.27 の次手 (1)(2)(3) を引き継ぐ。着手時確認:
pristine sha256 は baseline 一致
(2987f8e99f934ef82c41f4cd66399f57e3dfba4321e54f47b0d766c1a7cae64f)、
空き 108G、整理対象の大きな再生成可能ファイルなし
(保持 SD 13点と dump145.elf のみ)。作業物は
work-jvm95/、ラン番号は 183 以降。

**run 183 の計画**: pygdb_trace183.py
(trace182 の最終区間を条件付き移送へ差し替え)。
be92c 入口の停止で r1 と lr を検査し、
r1=0x13 かつ lr=0x41a491e4 の呼出でのみ移送を
開始する (それ以外は即継続して待ち直す)。
対象呼出は 入口→前文 (b70 復帰 e9c0、r0 で
分岐)→ea30 ([r4+4] で walk 判定)→eaa0→
eab8 (b64 復帰、r0 で分岐)→eb24→eb28 の
c60 呼出 (入口 0x41a44c60 はスタックに
0x41a491e4 が残る停止だけを自呼出と判定)→
eb2c の順で追い、eb2c では pop スロット
(sp+52+24) を実読して真の復帰先を確認する
(ネストした別フレームの eb2c は poppc へ
移送してから eb2c を張り直す)。3 介入
(変種 B カウント・[rec+0x1c]=0・fixA) と
[resp+0x1c]=0 介入は trace182 から継承。
118e98 が復帰すれば呼出全体が完遂するはずで、
EntierTest の後続処理 (FTS fetch) が結果
ファイル entier_result90.txt にどう出るかを
実物で確認する。

(以下、実測を追記する)

**run 183 — cmd=19 の be92c が復帰し、SQLOpenDBFile
の呼出全体が初完遂。OPENDB RC=0 を結果ファイルで
実証 (同日、確定分)**: pygdb_trace183.py で測定。
全移送が汚染なく完遂し正常 detach。条件付き移送は
設計どおり機能した: be92c 入口の停止は対象外呼出
(先行する cmd=14 の be92c 等) を即継続で読み飛ばし、
**r1=0x13 かつ lr=0x41a491e4 の停止で対象呼出を
捕捉**した。対象呼出の実測経路: 前文 b70 復帰
r0=0 (スタックに 0x41a491e4 残存を確認)→ ea30
([r4+4]=0、run 177 と同じ r4=0x10be04fc で walk
スキップ)→ eaa0 → b64 復帰 r0=0 → eb24 →
c60 呼出 (自呼出と判定)→ **eb2c で pop スロット
(sp+52+24) 実読 = 0x41a491e4** (run 182 の
cmd=1 側フレームとは異なり、このフレームの保存
lr は正しく 118e98 の復帰点だった)→ eb30 →
**0x41a491e4 到達 = cmd=19 の be92c が復帰**。
続いて ba38 入口/復帰、c60 (0x41a44c60) 入口/
復帰を経て **118e98 が復帰し、post-open tail が
完遂**した (migE RESULT に明記)。これにより
patch_call(1) が初めて True で完了し本流へ進んだ
(call 2 の 5110 入口は 600 秒で不発。後述のとおり
dbId=1 のオープンはトレース detach 後に進行した
とみられる)。
介入は従来の 4 点 (変種 B カウント a/b/d=1・c=0、
[rec+0x1c]=0、[resp+0x1c]=0、fixA =
s16[resp+0x40]=0) のみで、cmd=19 区間への新規
介入は不要だった。すなわち run 173〜182 で
「滞留」と見えたのは cmd=19 側ではなく、移送点が
cmd=1 側連鎖に消費されていた測定上の問題で、
cmd=19 の be92c 本体は介入なしで完走する。

**タスク (3) の判定 — DB オープンは成立、
FTS fetch は依然 -4053 (同日、確定分)**:
トレース detach 後もゲストを継続させ、結果
ファイル entier_result90.txt を SD イメージ
から抽出して実物を確認した (work-jvm95/
jvm183_entier_result90.txt に保存、全 269
バイト):
RUN105_START / LOAD_EDJDB_OK / LOAD_BRIDGE_OK /
START_RC=0 / CONNECT handle=0x10edb928 /
OPENDB_ENTER dbId=0 / **OPENDB dbId=0 RC=0** /
AUX_DB0_RC=0 / **FETCH_DB0_0_EXC SQLException
code=-4053 state=R3002** / OPENDB_ENTER dbId=1
(ここでファイル終了)。
すなわち自作ブリッジ経由の SQLOpenDBFile は
RC=0 で DB を開けたが、その直後の FTS fetch は
従来どおり -4053 を返した。§8.11.15 で同定した
-4053 の生成条件 (ノード未開局: 状態バイト 1・
ハンドル 0、かつサイズ値 28304 > 0x400) が、
オープン済みのこの文脈でもなお成立している
ことになる。開かれたノードと fetch が参照する
ノードの同一性、fetch 側ノードの状態バイト/
ハンドルの実測が次の同定対象である。
dbId=1 のオープンは ENTER までで RC 行が無く、
ゲスト停止 (統括判断で pidfile 経由) 時点で
未完。detach 後のため 5110 パッチ無しで進行し
wcslen フォルト待ちに入った可能性が高いが
未実測と明記する。
sd-jvm183 は OPENDB RC=0 の再現構成として
保持する (従来 13 点 + sd-jvm183)。

**タスク (2) 製品実カウント採取 — 本ラインでも
未実施 (正直に明記)**: タスク (1)(3) で
オープン成立と fetch 残件の切り分けまで到達
したため、製品文脈の採取より fetch 側ノードの
同定が優先度を上回ったと判断し、本ラインは
ここで区切る。準備物 (build_sd145.py /
drive145.py / tap145.py、DAL = EntierDal.dll)
は従来どおり残置。

**§8.11.28 の到達点と未達 (同日確定)**:
到達: (i) cmd=19 条件付き移送の実装と実証、
(ii) SQLOpenDBFile 呼出全体の初完遂
(118e98 復帰)、(iii) Java 側結果ファイルで
OPENDB dbId=0 RC=0 を実証、(iv) FTS fetch の
-4053 がオープン後も残ることの切り分け。
未達: FTS ヒット行の Java 側取得 (fetch が
-4053)、製品実カウント採取 (タスク2)、
dbId=1 オープンの成否。

**次手の推奨 (§8.11.29 として実施すること、
完全形)**: 前提・規律は従来どおり (Brain
サンドボックス内のみ、pristine は snapshot
経由・開始/終了 sha256 確認 baseline =
2987f8e99f934ef82c41f4cd66399f57e3dfba4321
e54f47b0d766c1a7cae64f、保持 SD は sd-jvm74・
82・84・105・115・122・123・141・143・144・
146・164・166・183 の14点、作業物は
work-jvm95/、dump145.elf は消さない、ラン
番号は 184 以降、記録は jvm-feasibility.md
§8.11.29 以降、BP は実メモリ検証つき・HW BP
は実質1個のみ・停止中のみ設定/解除 (BP 規律
v2 の完全形は pygdb_trace165.py 以降)、結果
ファイルのポーリング方式、プロセス停止は
pidfile 経由、他ラインのゲストに触れない、
省出力・詳細は報告書側)。着手前にサンド
ボックス内 MEMORY.md と §8.11.15〜28 を読む
こと。作業開始前にストレージ整理 (再生成
可能な大きな作業ファイルのみ削除、
dump145.elf は対象外)。
(1) fetch 側ノードの同定 (最優先): run 183
構成 (sd-jvm183 + pygdb_trace183.py、OPENDB
RC=0 が再現する構成) で、オープン完遂後に
続く FTS fetch の呼出を追う。-4053 の生成点
は edwecli RVA 0xed98c (§8.11.15 で同定済み、
VA は実メモリで再検証すること)。fetch 呼出の
入口と 0xed98c の手前で、fetch が参照する
ノードの状態バイトとハンドル、サイズ値
28304 の出所を実読し、オープンしたノード
(OPENDB dbId=0 の応答レコード/UCB フィールド
[UCB+0x8c]・[UCB+0xa38] 等) と同一かどうかを
突き合わせる。ノードが別物なら、そのノードを
開くために不足している手順 (製品の DAL が
接続時に行う追加の呼出) を静的・動的に特定
する。サイズ値 28304 が固定である点
(§8.11.15) も併せて再検証する。
(2) 上記 (1) で fetch 側ノードを開く方法が
分かったら、同じ構成で介入/手順を追加して
再測定し、FETCH_DB0_0 の結果が entier_
result90.txt にどう出るかを実物で確認する
(FTS ヒット行が Java 側へ取得できれば
結果ファイルの行そのものを証拠として
報告する。属性 -100 のパックモード含む)。
(3) 製品実カウント採取 (§8.11.26 タスク2、
未実施分): 製品ブート (build_sd145.py 方式で
SDU を除いた SD、drive145.py でホーム到達) に
gdbstub を付け、edwecli ロード完了を実バイト
verify のポーリングで確認してから BP を
0x41a48708 (SQLOpenDBFile) と 0x4193ce48
(挿入関数) に張り (実メモリ検証つき・1個ずつ
逐次)、QMP タッチ (tap145.py) でホームの
「一覧から選ぶ」から、まだ開いていない辞書を
開く操作を実行する。発火すればサイズ関数
入口 (0x41a489b4) で実カウント (a,b,c,d)・
[rec+0x1c] 正規値・resp+0xc リスト実体を
採取する。不発なら EntierDal.dll の遅延
オープン 0x2ddc と [dbobj+0xc] を製品文脈で
確認し、「製品は SQLOpenDBFile を踏まない」を
確定させる (EntierDal のロードベースは
実メモリ走査か IAT 経由で特定すること)。
区切り手順: 報告書 §8.11.29 へ追記、サンド
ボックス内 MEMORY.md へ1行追記、pristine
終了時 sha256 確認、自ラインゲスト停止、
中間 SD 削除 (保持は従来分 + 新規の再現
構成のみ追加)。wince-imgs への push は
統括側で実施するため行わなくてよい。
最終報告では次手の推奨を完全形で残すこと。
Jazelle / Avian 残件 / DOOM FPS には着手
しない。

#### 8.11.29 fetch 側ノード同定ライン (2026-11-29)

§8.11.28 の次手 (1)(2)(3) を引き継ぐ。着手時確認:
pristine sha256 は baseline 一致
(2987f8e99f934ef82c41f4cd66399f57e3dfba4321e54f47b0d766c1a7cae64f)、
空き 108G、整理対象の大きな再生成可能ファイルなし
(保持 SD 14 点と dump145.elf のみ)。作業物は
work-jvm95/、ラン番号は 184 以降。

**run 184 の計画**: sd-jvm184 (build_sd184.py、
sd-jvm146 複製 + stale 結果削除 = run 183 と同一
構成) + pygdb_trace184.py (trace183 の本流末尾を
fetch_watch へ差し替え)。patch_call(1) が完遂
した時点 (ゲスト停止中) で、開かれた側の状態を
実読する: [UCB+0x8c]・[UCB+0x954]・[UCB+0x9b4]・
[UCB+0xa38] と +0x954/+0x9b4 リストの全ノード
(+0x18 ハンドル、+0x80 状態バイト、+0x20 名前、
+0x24 所有者)。続いてゲート入口 0xed93c
(VA 0x41a1d93c) と書込点 0xed98c (VA 0x41a1d98c)
の実バイトを flat bin と照合してから BP を張る。
Phase A: 0xed93c 入口ヒットで r1=ノード・
[r2]=サイズ値・ノード全フィールドを実読し、
開かれた側と突き合わせる。Phase B: 0xed98c
ヒットで -4053 生成の継続有無と r3・[UCB+0x8c]
を確認。Phase C: 150 秒フリーラン後に停止して
fetch ノードの最終状態を再読する。BP は停止中
のみ設定/解除 (規律 v2)、HW BP は 1 個のみ。

(以下、実測を追記する)

**run 184 — fetch 側ノードの同定に到達: 開かれた
ノードとは別物と実測で確定 (同日、確定分)**:
pygdb_trace184.py で測定。全移送が汚染なく完遂し
正常 detach、migE RESULT は run 183 と同一
(post-open tail 完遂)。結果ファイル実物
(work-jvm95/jvm184_entier_result90.txt、269 バイト)
も run 183 と同一形: OPENDB dbId=0 RC=0 /
FETCH_DB0_0_EXC -4053。
fetch_watch の実測 (UCB=0x10eda490、run 183 と同一):
- 開かれた側: [UCB+0x8c]=0 (成功)、[UCB+0x954]=0
  (リストヘッド NULL = 空)、[UCB+0x9b4]=0x10dc90ec
  (ノード 1 件のみで全フィールド 0・状態バイト 0)、
  [UCB+0xa38]=0x10dc8de8 (応答レコード)、グローバル
  レジストリのアクティブノードは 0x10dca420
  (偽 ENTIER エントリ、rec は base+0x1ea438)。
- ゲート入口 0xed93c (VA 0x41a1d93c) と書込点
  0xed98c (VA 0x41a1d98c) の実バイトは flat bin と
  完全一致 (照合 OK)。
- Phase A (入口ヒット 10 回、全て同一): ノード =
  **0x10d4b980** (run 90/92 の旧レジームと同一
  アドレス)、サイズ = **28304 で固定** (RC=0
  レジームでも再検証)、状態バイト (+0x80) = 1、
  ハンドル (+0x18) = 0、r0 = UCB、lr = 0x41a17604。
  ノードの +0x20 名前ポインタ = 0x10d4ba30
  (バッファは空 = 主経路が名前を埋めた形跡なし)、
  +0x24 所有者 = 0x10d4ba70、+8 = 0x10000。
- Phase B (書込点ヒット 5 回): 0xed98c の到達を
  本レジームでも実測。ヒット時 r3 = 0x6e90
  (28304、-4053 化合物生成の直前)、[UCB+0x8c]
  は書込前で 0。
- **結論: fetch が参照するノード 0x10d4b980 は、
  SQLOpenDBFile が開いた対象 (グローバルレジストリ
  ノード 0x10dca420 / 応答レコード 0x10dc8de8) とは
  別物**であり、[UCB+0x954] リスト (空) にも
  [UCB+0x9b4] リスト (別ノード 1 件) にも属さない。
  アドレスが旧レジーム (ブリッジのオープンが存在
  しなかった run 90/92) と同一であることから、この
  ノードは edjdb の接続/prepare 経路が独立に作る
  オブジェクトで、SQLOpenDBFile の成否に影響
  されない。どのコンテナから F_e74bc が検索する
  かは未同定 (所有者 0x10d4ba70 側の可能性)。
- Phase C の留保: 150 秒フリーラン後の再読では
  [UCB+0x8c]・ノードとも読取り不能だった (JVM
  プロセスが dbId=1 オープンの未処理フォルトで
  終了処理に入った可能性)。最終状態の確認は
  不成立で、Phase A/B の実測が本ランの証拠である。

(以下、run 185 の介入測定を追記する)

**run 185 — サイズ書換え介入で fetch のエラーが
-4053 から -4054 へ変化 (同日、確定分)**:
pygdb_trace185.py (sd-jvm185、run 184 と同一構成)。
patch_call(1) は run 184 と同一に完遂。続いて
0xed93c 入口ヒットごとに [r2] のサイズ値を
0x400 へ書換えた (60 ヒット全てで書換え実施、
readback で確認。2 回目以降のヒットでは入口時点
ですでに 1024 が読めた = サイズ格納スロットは
呼出間で持続する)。
- ノード (0x10d4b980) は 60 ヒットを通じて
  状態バイト 1・ハンドル 0 のままで、ゲート通過
  だけでは開かれなかった。所有者 0x10d4ba70 は
  入口時点で全ゼロ ([+0x6c]=0)。
- しかし結果ファイル実物 (work-jvm95/
  jvm185_entier_result90.txt) では
  **FETCH_DB0_0_EXC のコードが -4054** に
  変わった (OPENDB RC=0 は同一)。すなわち
  ゲート通過後の呼出は主経路へ入り、主経路内の
  検証段で失敗するようになった。-4054 の生成は
  edwecli 内では 0xf8084 のみ (§8.11.15 の走査 +
  本ラインの静的実読で再確認): 0xf8084 は
  0xed93c 主経路の 0xedb64 から呼ばれ
  (r0=UCB、r2=ノード+0x1c、r3=out)、割当てた
  応答バッファ buf へ 0xf7be0 のトランザクション
  で応答を取り、**s16[buf+8] が -1 でも 0x28
  でもないと 0x41a28134 で -4054 を [UCB+0x8c]
  へ書く**。0x28 の場合は第 2 段 (0xf7be0 再呼出
  + 0xf7e1c) で s16[buf+8]=0x29 を要求し、
  それ以外では r7=-4054 が [UCB+0x8c] へ入る。
- run 93/94 (旧レジーム) との差: 当時はサイズ
  書換えで主経路第 1 段 (作業表登録) に滞留した
  が、本レジーム (DB オープン成立後) では第 1 段
  を通過し 0xf8084 の応答検証まで進んだ。
- 残る問題は「0xf7be0 のトランザクションが返す
  応答レコードの s16[buf+8] が期待値 (-1/0x28)
  でない」ことに移った。run 186 でこの値を実測
  する。
- Phase 終端の再読不能 (フリーラン後に UCB/
  ノードが読めない) は run 184 と同一現象で、
  dbId=1 オープンの未処理フォルトによる JVM
  プロセス終了処理とみられる (未確定)。

(以下、run 186 の実測を追記する)

**run 186 — -4054 の書込みは 0xf8084 の検証段より
前段で起きている (同日、確定分)**:
pygdb_trace186.py (sd-jvm186)。patch_call(1) は
同一に完遂。0xed93c 入口ヒット 1 回目でサイズを
0x400 へ書換え (スロット持続)、単一 BP を移送:
- 0xf8084 入口 (VA 0x41a28084) を捕捉: r0=UCB、
  r2=0x10d4b99c (= ノード 0x10d4b980 + 0x1c)、
  lr=0x41a1db68 (0xed93c 主経路の呼出点)、
  [UCB+0xc]=0 (モード 0)。
- 第 1 回 0xf7be0 トランザクション復帰点
  (0x41a2811c) で実読: buf=0x10d4b148、
  **s16[buf+8] = -1** (検証の許容値の一つ)、
  s16[buf+0]=7366、buf+0x80 = ノード+0x1c
  (正しく設定)、buf 内に名前断片 'USEL'。
  ところが **[UCB+0x8c] はこの時点で既に
  0xfffff02a (-4054)** だった。
- -4054 生成点 0x41a28134 へ BP を移したが
  300 秒で不発 = 観測した呼出は 0xf8084 自身の
  -4054 分岐を通っていない。続く 300 秒でも
  次の 0xf8084 復帰はなく、生産はこの呼出で
  終了した (結果ファイル実物 work-jvm95/
  jvm186_entier_result90.txt: FETCH_DB0_0_EXC
  **-4054**、続いて OPENDB_ENTER dbId=1)。
- **結論: 本レジームの -4054 は、観測した呼出に
  ついては 0xf7be0 トランザクションの内部か、
  同じ呼出の主経路前段 (第 1 段 0x25e48 /
  リスト検索段) で [UCB+0x8c] へ書かれたもの**
  で、0xf8084 の応答検証は s16[buf+8]=-1 で
  通過していた。書込み箇所の単一同定は次手
  (同一呼出内で 0xf8084 入口・0xf7be0 入口・
  0xf7be0 復帰の各点で [UCB+0x8c] を読む移送)。
- 環境事故の記録: 終端の FRET タイムアウト後に
  実行中ゲストへ clr_bp を発行してセッションが
  死に、detach もタイムアウトした (fetch_deep の
  タイムアウト経路が規律 v2 の「停止中のみ解除」
  に違反)。測定済み結果に影響なし。ゲストは
  pidfile 経由で停止済み。次ラインでは
  wait_pc のタイムアウト時に先に 0x03 で停止
  させてから解除する形へ直すこと。

**§8.11.29 の到達点と未達 (同日確定)**:
到達: (i) fetch 側ノードの同定 — ノード
0x10d4b980 は SQLOpenDBFile が開いた対象
(グローバルレジストリノード/応答レコード)
とは別物で、edjdb の接続/prepare 経路が独立に
作るオブジェクトと実測で確定。サイズ 28304 の
固定も RC=0 レジームで再検証 (run 184)。
(ii) サイズ書換え介入で主経路へ入れることを
実証し、fetch のエラーが -4053 → -4054 へ
変化 (run 185)。(iii) -4054 の発生段を
0xf8084 の検証そのものではなく、その前段
(0xf7be0 トランザクション内部か主経路前段)
まで絞った (run 186)。
未達: **FTS ヒット行の Java 側取得は未達**
(fetch は -4054)。-4054 の書込み箇所の単一
同定、製品実カウント採取 (タスク (3)、
本ラインでも未実施 — fetch 側の同定が連続して
優先されたため、正直に明記する)。
保持 SD は 15 点 (従来 14 + sd-jvm186 =
-4054 レジームの再現構成、pygdb_trace184〜186)。
sd-jvm184・185 は削除 (183/186 で代替可能)。

**次手の推奨 (§8.11.30 として実施すること、
完全形)**: 前提・規律は従来どおり (Brain
サンドボックス内のみ、pristine は snapshot
経由・開始/終了 sha256 確認 baseline =
2987f8e99f934ef82c41f4cd66399f57e3dfba4321
e54f47b0d766c1a7cae64f、保持 SD は sd-jvm74・
82・84・105・115・122・123・141・143・144・
146・164・166・183・186 の15点、作業物は
work-jvm95/、dump145.elf は消さない、ラン
番号は 187 以降、記録は jvm-feasibility.md
§8.11.30 以降、BP は実メモリ検証つき・HW BP
は実質1個のみ・停止中のみ設定/解除 (BP 規律
v2。wait 系がタイムアウトした場合は解除前に
必ず 0x03 でゲストを停止させる — run 186 の
事故の再発防止)、結果ファイルのポーリング
方式、プロセス停止は pidfile 経由、他ラインの
ゲストに触れない、省出力・詳細は報告書側)。
着手前にサンドボックス内 MEMORY.md と
§8.11.15〜29 を読むこと。作業開始前に
ストレージ整理 (再生成可能な大きな作業
ファイルのみ削除、dump145.elf は対象外)。
(1) -4054 書込み箇所の単一同定 (最優先):
run 186 構成 (sd-jvm186 + pygdb_trace186.py)
を雛形に、サイズ書換え併用で、単一の主経路
呼出の中で [UCB+0x8c] を逐次実読する移送を
行う: 0xed93c 入口 → 第 1 段 0x25e48 の
復帰点 (0x41a1d9f4) → リスト検索後
(0x41a1db30) → 0xf8084 入口 (0x41a28084) →
0xf7be0 入口 (0x41a27be0) → 0xf7be0 復帰点
(0x41a2811c)。[UCB+0x8c] が 0 から -4054 へ
変わる区間を特定し、その区間の関数を静的
実読して書込み命令を単一同定する。0xf7be0
内部が書いている場合は、その内部の呼出
(トランザクション送受信と応答検証) を
さらに移送で細分する。
(2) 書込み箇所と条件が分かったら、その前提
(応答レコードの状態フィールド等) を製品
文脈の実値に寄せる介入を設計・測定し、
FETCH_DB0_0 の結果が entier_result90.txt に
どう出るかを実物で確認する (FTS ヒット行が
Java 側へ取得できれば結果ファイルの行その
ものを証拠として報告する。属性 -100 の
パックモード含む)。
(3) 製品実カウント採取 (§8.11.26 タスク2、
未実施分): 製品ブート (build_sd145.py 方式で
SDU を除いた SD、drive145.py でホーム到達) に
gdbstub を付け、edwecli ロード完了を実バイト
verify のポーリングで確認してから BP を
0x41a48708 (SQLOpenDBFile) と 0x4193ce48
(挿入関数) に張り (実メモリ検証つき・1個ずつ
逐次)、QMP タッチ (tap145.py) でホームの
「一覧から選ぶ」から、まだ開いていない辞書を
開く操作を実行する。発火すればサイズ関数
入口 (0x41a489b4) で実カウント (a,b,c,d)・
[rec+0x1c] 正規値・resp+0xc リスト実体を
採取する。不発なら EntierDal.dll の遅延
オープン 0x2ddc と [dbobj+0xc] を製品文脈で
確認し、「製品は SQLOpenDBFile を踏まない」を
確定させる (EntierDal のロードベースは
実メモリ走査か IAT 経由で特定すること)。
区切り手順: 報告書 §8.11.30 へ追記、サンド
ボックス内 MEMORY.md へ1行追記、pristine
終了時 sha256 確認、自ラインゲスト停止、
中間 SD 削除 (保持は従来分 + 新規の再現
構成のみ追加)。wince-imgs への push は
統括側で実施するため行わなくてよい。
最終報告では次手の推奨を完全形で残すこと。
Jazelle / Avian 残件 / DOOM FPS には着手
しない。

#### 8.11.30 -4054 書込み箇所の単一同定ライン (2026-11-29)

§8.11.29 の次手 (1)(2)(3) を引き継ぐ。着手時確認:
pristine sha256 は baseline 一致
(2987f8e99f934ef82c41f4cd66399f57e3dfba4321e54f47b0d766c1a7cae64f)、
空き 107G、保持 SD 15 点 + dump145.elf、作業物は
work-jvm95/、ラン番号は 187 以降。

**run 187 — [UCB+0x8c] が変わる区間を第 1 回
0xf7be0 トランザクション内部と特定 (同日、確定分)**:
pygdb_trace187.py (sd-jvm187、run 186 構成の雛形。
wait 系タイムアウト時は 0x03 で停止してから解除
する規律 v2 の完全形へ fetch_deep を改修)。
サイズ書換え併用で単一の主経路呼出を移送し、
各点で [UCB+0x8c] を実読 (全点で実バイト照合 OK):
0xed93c 入口 = 0 → 第 1 段 0x25e48 復帰点
0x41a1d9f4 = 0 → リスト検索後 0x41a1db30 = 0 →
0xf8084 入口 0x41a28084 = 0 → 0xf7be0 入口
0x41a27be0 = 0 → **0xf7be0 復帰点 0x41a2811c で
-4054 へ変化**。すなわち書込みは第 1 回 0xf7be0
呼出の内部。f7ret の lr = 0x41a279d0 (関数
0x41a27740 の内部) が傍証。生成点 0x41a28134
(site1) は本ランでも不発 (300 秒)。結果ファイル
実物 (work-jvm95/jvm187_entier_result90.txt) は
run 186 と同一形 (OPENDB RC=0 / FETCH -4054)。
留保: 終端の fret 照合で実バイトが flat bin と
不一致 (0730a0e1) だったが、これは停止応答が
タイムアウトした後の実行中読みで、JVM プロセス
終了処理に伴うものとみられ、主要実測 (6 点の
逐次実読) には影響しない。

**静的実読 (run 187 と並行、同日確定分)**:
-4054 の生成は mvn r3, #0xf00 → eor r3, #0xd5
(0xFFFFF0FF XOR 0xD5 = 0xFFFFF02A)。
[UCB+0x8c] への -4054 ストア候補は 3 件:
(a) 0x41a27cc0 (strne、0xf7be0 の応答レコード
走査ループ。レコード先頭 u16 が 0x22/0x28/0x29
以外で書く)、(b) **0x41a279bc (streq、関数
0x41a27740 の末尾。s16[buf+8] == 0xc0 のとき
書く)**、(c) 0x41a28134 (0xf8084 自身、run 186/
187 とも不発で除外済み)。主経路前段 (ret25〜
list 区間) のストアは -4011 (eor #0xaa、共有
ストア 0x41a1d994 経由) で -4054 ではない。
関数 0x41a27740 は要求テキストの字句解析器:
0x419e42d8 でトークンを切り、先頭文字を
A/a (コード 0x181、長さ 6)・E/e (0x12b、12)・
O/o (0x182、4) に分類し、**どれにも当たらない
場合はコード 0xc0 (192) を s16[buf+8] へ書く**。
0xc0 が残ったまま末尾 (0x41a279ac) へ来ると
-4054 が [UCB+0x8c] へ書かれる。

**run 188 — ウォッチポイントで書込み命令を
単一同定 (同日、確定分)**: pygdb_trace188.py
(sd-jvm188)。0xf7be0 入口の停止中に Z2 書込み
ウォッチポイントを [UCB+0x8c] (0x10eda51c) へ
設定 (run 143 の実績イディオム)。ヒット 12 回
全てが **pc = 0x41a279bc (RVA 0xf79bc)** で、
レジスタも完全同一 (r3 = 0xfffff02a = -4054
準備済み、s16[buf+8] = 192 = 0xc0、lr =
0x41a27798 = 関数 0x41a27740 の内部)。この
gdbstub のウォッチポイントはストア命令の
実行直前で停止する (停止時点で [UCB+0x8c] は
未書換えの 0) ため、同一箇所で繰り返し停止
したが、書込み箇所は一意に決まる:
**-4054 の書込み命令は RVA 0xf79bc
(streq r3, [r9, #0x8c]、関数 0x41a27740 内)、
条件は s16[buf+8] == 0xc0、値は 0x41a279b4/
0x41a279b8 で生成される -4054**。候補 (a)
0x41a27cc0 はウォッチポイントが一度も反応
せず除外。Z2 解除後にゲストを継続させ、
結果ファイル実物 (work-jvm95/
jvm188_entier_result90.txt) でも FETCH -4054
を確認 (ストアが実行されエラーが伝播した)。
**タスク (1) 到達。**

(以下、タスク (2) の介入測定を追記する)

**run 189 — 検証対象は式テキストではなく
バイナリブロックだった (同日、確定分)**:
pygdb_trace189.py (sd-jvm189。初回投入は
サービス再起動でゲスト/トレースとも喪失し
同一構成で再投入して完走)。0x41a27740 入口で
実読: 検証対象領域は [buf] = 0xc1cc6 〜
[buf+4] = 0xc20c6 の **1024 バイトのバイナリ
ブロック** (プール内ポインタ 0x10beXXXX 等を
含む) で、先頭 u16 は **0x6c0f (「氏」)**。
検索語は EntierTest39 の genji = 「源氏物語」
(U+6e90 U+6c0f U+7269 U+8a9e) で、ブロックは
その2文字目から始まっていた。第1トークン
先頭文字 = 0x6c0f は A/E/O のいずれでもなく、
分類器はコード 0xc0 を立て、終端判定
(0x41a2798c) を経て 0x41a279bc のストアが
発火 (本ランでも BP で r3 = -4054・
s16[buf+8] = 192 を実測)、f7ret で
[UCB+0x8c] = -4054・s16[buf+8] = -1 (書込み側
が -1 へ戻すことも実測で一致) を確認。
結果ファイル実物 (work-jvm95/
jvm189_entier_result90.txt) も FETCH -4054。
静的補足: キーワード表 (VA 0x41a5d9e8) の
実体は "OR" / "AND" / "EXCEPT" で、27740 は
全文検索のブール式パーサ。ただし本レジームで
パーサへ渡るのは式テキストではなくバイナリ
ブロックであり、**パーサが想定する入力
(式テキスト、または先頭が型コード 0x22/
0x28/0x29 のレコード列) と異なるデータが
作業領域に入っている**ことが -4054 の前提
条件と確定した。なぜ製品文脈と異なるデータ
が入るか (fetch ノード 0x10d4b980 が未開局の
まま edjdb 経路で作られ、その作業領域が
プールの残存バイナリで満たされるためと
みられる) の確定は、製品側の同一点実測
(タスク (3)) に残る。

(以下、run 190 の介入測定を追記する)

**run 190 — 介入点の取り違え (同日、確定分)**:
終端判定を 0x41a2798c と想定して BP を張ったが
300 秒不発。静的実読で訂正: 先頭トークンの
分類失敗時は r6 = 0 のままで、0x41a27858 の
分岐が **0x41a279ac へ直接跳ぶ** (0x41a2798c は
トークン処理ループ側の経路でのみ通る)。正しい
介入点は最終判定 0x41a279ac (ldrsh r3, [r5, #8]
= s16[buf+8] の再読点)。介入なしで完走した
本ランの結果ファイル実物 (work-jvm95/
jvm190_entier_result90.txt) は従来どおり
FETCH -4054。

(以下、run 191 の介入測定を追記する)

**run 191 — 介入点には到達したがトレース側
バグで介入未発動 (同日、確定分)**:
pygdb_trace191.py (sd-jvm191)。0x41a279ac の
BP は発火し [UCB+0x8c] = 0 を実測したが、
レジスタ r5 の読出しオフセット誤り (バイト
オフセット 5、正しくは 20) で s16[buf+8] が
読めず介入しなかった。fetch はそのまま
-4054 で終了 (f7ret で [UCB+0x8c] = -4054、
結果ファイル実物 work-jvm95/
jvm191_entier_result90.txt も FETCH -4054)。
run 192 でオフセットを修正し、r5 と buf の
一致も検証して再測定する。

(以下、run 192 の介入測定を追記する)

**run 192 — 介入が発動し、FTS ヒット行が
初めて Java 側へ取得できた (同日、確定分)**:
pygdb_trace192.py (sd-jvm192、r5 読出しを
オフセット 20 へ修正し buf との一致も検証)。
0x41a279ac の停止で r5 = buf = 0x10d4b148、
s16[buf+8] = 192 (0xc0)、[UCB+0x8c] = 0 を
実測し、**s16[buf+8] を -1 へ書換えた**。
結果: 0x41a279bc のストアは発火せず、
**f7ret で [UCB+0x8c] = 0 のまま** (f8084 は
コード -1 を許容して通過)。フリーラン後に
結果ファイル実物 (work-jvm95/
jvm192_entier_result90.txt、299 バイト) を
回収すると、従来の FETCH_DB0_0_EXC -4054
ではなく:
- **FETCH_DB0_0_RC=0 WN=280888400**
  (FTS ヒット行が Java 側へ初めて取得できた。
  行そのものが証拠)
- 続く FETCH_DB0_1 は新規エラー **-1310** で
  失敗 (2 行目の取得は未達。新規同定対象)。
WN = 280888400 (0x10BE0770) が TBL_APL_
DAIJIRIN の正規の WORD_NUMBER かは未検証
(プール領域を指す値に見える点は留保する)。
介入は「前提を製品文脈の実値に寄せる」もの
ではなく、パーサのエラーコードを正常系
コードへ書き換える対症的なもので、なぜ
製品文脈ではバイナリブロックがパーサへ
渡らない (または渡っても通る) かは
タスク (3) の製品実測に残る。**タスク (2)
は FETCH_DB0_0 の実物確認まで到達。**


**run 193 — 製品実カウント採取に成功。
「製品は SQLOpenDBFile を踏まない」は
否定された (同日、確定分)**:
製品ブート (sd-jvm193 = sd-jvm143 コピー
から SDU 除去、drive145.py でホーム到達)
+ pygdb_prod193.py。run 163 の教訓
(BP をロード前に張った疑い) を踏まえ、
edwecli のロード完了を実バイトポーリング
(stop→read→continue の反復) で確認して
から BP を張った。ホーム到達時点で
edwecli は既にロード済みだった
(0x41a489b4 / 0x4193ce48 の verify OK、
0x41a48708 は一過性に読取失敗したが
ポーリングでは一致を確認)。
操作経路 (画面実物で確認): ホーム→
「一覧から選ぶ」(545,322) →「三省堂
スーパー大辞林3.0」を開く→「全文検索
する」→ 検索語を入力し決定して **FTS
検索を実行**。測定結果:
- 辞書画面を開いただけでは 0x41a48708
  (SQLOpenDBFile トランザクション) は
  **発火しない**。**検索の実行時に
  初めて発火**した (HIT #1、lr=0x41a48d1c)。
  run 163 で不発だったのは、ロード前に
  BP を張ったことに加え、観測窓内で
  検索実行まで至らなかったためと整合。
- サイズ関数入口 (0x41a489b4、記録
  0x167ff88) の実カウント:
  **a(+0x40)=0, b(+0x10)=2, c(+0x38)=0,
  d(+0x1a)=1 → サイズ = 160×2 + 496×1
  = 816**。[rec+0x1c] = **0** (JVM 側の
  [rec+0x1c]=0 介入は製品の正規値と一致)。
  resp の [+0xc] はサイズ関数時点で
  **0** (リストは後段で構築されるか
  本辞書では空)。セルポインタ [+0x14]=
  0x168009c、[+0x34]=0x16800a0。
- 挿入関数 0x4193ce48 はオープン後
  60 秒以内に発火しなかった (製品文脈
  ではレジストリエントリが事前に存在
  するため。JVM 文脈でのみレジストリが
  空だったことと対照的)。
- 製品の FTS は正常動作した: クエリ
  【つ】でヒット見出し一覧 (010、
  02 娘 01、090 金融、090 クリーニング
  等、ヒット数付き) と本文が画面表示
  された (shots/jvm193-exec1.png)。
**タスク (3) 到達。** 製品との差分として
残るのは、JVM 側の偽エントリのカウント
配分 (変種 B は a,b,c,d = 1,1,0,1 →
864、製品は 0,2,0,1 → 816) と、fetch
ノード (0x10d4b980) が製品のどの
オブジェクトに対応するかである。

### §8.11.30 の結論

- タスク (1) **到達**: -4054 の書込みは
  RVA **0xf79bc** の `streq r3,[r9,#0x8c]`
  (関数 0x41a27740 内) に単一同定。
  発火条件は応答 buf の s16[buf+8] が
  未分類コード 0xc0 のまま残ること。
  値 -4054 は 0x41a279b4/b8 で生成。
- タスク (2) **到達 (FETCH_DB0_0 まで)**:
  0x41a279ac で s16[buf+8] を -1 へ
  書き換える介入により -4054 を回避し、
  **FETCH_DB0_0_RC=0 WN=280888400** が
  結果ファイル実物に出た (run 192、
  sd-jvm192 を再現構成として保持)。
  2 行目以降は新規エラー -1310 で失敗。
  WN 値の正規性は未検証。介入は対症的
  で、根本原因 (未オープンな edjdb 製
  ノード 0x10d4b980 の作業領域に、
  パーサが期待する式テキストでなく
  バイナリブロックが入っている) は
  未解消。
- タスク (3) **到達**: 製品は検索実行
  時に SQLOpenDBFile を踏む。実カウント
  (0,2,0,1) → 816、[rec+0x1c]=0、
  resp+0xc はサイズ関数時点で 0。

### 次手の推奨 (§8.11.31 として投入可能な完全形)

前提・規律は §8.11.30 と同一 (Brain
サンドボックス内のみ、pristine は
snapshot 経由・開始/終了 sha256 確認
baseline = 2987f8e99f934ef82c41f4cd663
99f57e3dfba4321e54f47b0d766c1a7cae64f、
保持 SD は従来 15 点 + sd-jvm192、
作業物は work-jvm95/、dump145.elf は
消さない、ラン番号は 194 以降、記録は
jvm-feasibility.md §8.11.31 以降、
BP 規律 v2 (実メモリ検証つき・HW BP
実質 1 個・停止中のみ設定/解除・
タイムアウト後は 0x03 で停止してから
解除)、結果ファイルのポーリング方式、
プロセス停止は pidfile 経由、他ライン
のゲストに触れない、省出力・詳細は
報告書側)。着手前にサンドボックス内
MEMORY.md と §8.11.15〜30 を読むこと。
作業開始前にストレージ整理 (再生成
可能な大きな作業ファイルのみ削除、
dump145.elf は対象外)。
(1) -1310 の同定: run 192 構成
(sd-jvm192 + pygdb_trace192.py、介入
込み) を雛形に、FETCH_DB0_1 の経路で
[UCB+0x8c] が -1310 へ変わる区間を
移送で特定し、書込み命令を単一同定
する。-1310 は 2 回目の ctlFetch の
どこで生じるか (再入したゲート/
パーサか、行イテレーション状態か) を
切り分けること。
(2) WN=280888400 の正規性検証:
大辞林の実データ側から WORD_NUMBER
280888400 に対応する見出しが実在
するか、抽出済み辞書データと突き
合わせる。実在しない場合、fetch が
返した 4 バイトは応答レコードの
別フィールドの誤読であり、バインド
位置 (属性 -100 のパックモード含む)
を再検討する。
(3) 製品 fetch 側の実値採取: run 193
の製品ブート構成で、FTS 検索実行に
合わせて 0x41a27be0 (0xf7be0 入口) に
BP を張り (ロード後ポーリング確認の
うえ)、製品文脈でパーサへ渡る buf の
[buf]..[buf+4] 範囲と先頭 u16、応答
レコードの実体を採取し、JVM 文脈の
バイナリブロック (run 189) と何が
違うかを確定させる。これが (2) の
根本原因への最短路である。
(4) 余力で: JVM 側の偽エントリの
カウント配分を製品実測 (0,2,0,1) へ
寄せた変種で開錠し直し、fetch ノード
生成への影響を測る。
区切り手順: 報告書 §8.11.31 へ追記、
サンドボックス内 MEMORY.md へ 1 行
追記、pristine 終了時 sha256 確認、
自ラインゲスト停止、中間 SD 削除
(保持は従来分 + 新規の再現構成のみ)。
wince-imgs への push は統括側で実施
するため行わなくてよい。最終報告では
次手の推奨を完全形で残すこと。
Jazelle / Avian 残件 / DOOM FPS には
着手しない。

#### 8.11.31 -1310 同定・WN 正規性検証・製品 fetch 実値採取ライン (2026-11-29)

§8.11.30 の次手 (1)(2)(3)(4) を引き継ぐ。着手時確認:
pristine sha256 は baseline 一致
(2987f8e99f934ef82c41f4cd66399f57e3dfba4321e54f47b0d766c1a7cae64f)、
空き 107G、保持 SD は従来 15 点 + sd-jvm192、作業物は
work-jvm95/、ラン番号は 194 以降。

**静的先行 — -1310 の [UCB+0x8c] 書込み候補は
2 箇所 (同日、確定分)**: -1310 = 0xFFFFFAE2 は
mvn #0x500 (0xFFFFFAFF) → eor #29 (0x1D) の
生成パターン (-4054 と同型) で、edwecli 全域の
該当ペアは 3 件。そのうち [*, #0x8c] への
ストアを伴うのは 2 件:
(A) **0x4193eaf0 (RVA 0xeaf0)**: `str r3,[r5,#0x8c]`。
関数 0x4193e908 (RVA 0xe908、呼出元は
0x4193ecfc とディスパッチ表 0x41a67588) の末尾
共有ストア。r3 には (i) 先頭でリストポインタ
([UCB+0x148] 経由) が NULL の場合に 0x4193eae4
経由で -1306 (mvn #0x28c を lsl #1)、(ii) 型
バイト [r7+0x10] (r7 = [[r9+0x50]+0xc]) が
{0,1,2,3} のどれでもない場合に 0x4193e964/
0x4193e968 で生成した **-1310** が入る。
(B) **0x41947c28 (RVA 0x17c28)**: `str r3,[r5,#0x8c]`、
r3 = -1310 を無条件に書くヘルパブロック
(0x41947b9c の bne から入る。前段は
0x419edf8c の戻り値による分岐)。
第 3 のペア (0x41988e90) は mvn #0x700 →
eor #29 で -1822 を生成し [r0,#0x8c] へ書く
別エラー用スタブで、-1310 ではないため除外。
動的同定は run 194 で行う。

**タスク (2) — WN=280888400 は大辞林の正規の
WORD_NUMBER ではない (同日、確定分)**:
実データ側との突き合わせによる検証:
- WORD_NUMBER は素の序数列である (§8.11.13
  実測: `WHERE WORD_NUMBER=100` の PLAIN
  照会で 行データ `64 00 00 00` = 100 が返った)。
- TBL_APL_DAIJIRIN の実ストレージは
  EDDIRB/FILE0125 = **4,337,664 バイト**。
  行番号 280,888,400 が実在するには少なくとも
  280,888,400 行が必要で、WORD_NUMBER 列
  (4 バイト/行) だけでも 1,123,553,600 バイト
  = テーブルファイル全体の **259 倍**を要する。
  実在は不可能。
- 大辞林 (stem 0125) の EDSYS 本文
  01250000.0X0 は 77,938,688 バイトで、
  見出し規模 (~26.5 万件級) と整合し、
  2.8 億件とは 3 桁ずれる。
- 280888400 = **0x10BE0770** はゲストの
  プールアドレス域の値である (run 189 の
  バイナリブロック内にも 0x10beXXXX 台の
  ポインタが含まれ、buf 0x10d4b148・ノード
  0x10d4b980・応答レコード 0x10dc8de8 等の
  実物アドレスと同族)。
- **結論: fetch が返した 4 バイトは応答
  レコードのポインタフィールドの誤読**である。
  FETCH_DB0_0 の RC=0 は呼出レベルでは実在
  するが、バインド列 (型 4、dataBuf) へ
  コピーされた payload は正規の WORD_NUMBER
  ではない。本レジームの応答レコードでは、
  製品/通常経路で WN が入るはずのオフセットに
  プールポインタが入っている (レコード
  レイアウト自体が合成経路由来で異なる)
  ことになる。バインド位置の再検討と、
  製品文脈の応答レコード実体との突き合わせは
  タスク (3) で行う。**タスク (2) 到達
  (WN は実在しない、誤読と確定)。**

(以下、run 194 以降の実測を追記する)

**run 194 — run 192 の完全再現と、-1310 候補
ストアの観測失敗 (同日、確定分)**:
pygdb_trace194.py (sd-jvm194)。phase 1 は
run 192 と同一に完遂 (介入で f7ret 時
[UCB+0x8c]=0)。結果ファイル実物
(work-jvm95/jvm194_entier_result90.txt) も
run 192 とバイト同一形: FETCH_DB0_0_RC=0
WN=280888400 / FETCH_DB0_1_EXC **-1310**。
ただし phase 2 の候補ストア BP は、verify
期待値のバイト順ミス (命令ワード表記
'e585308c' を渡したが実メモリは LE バイト列
'8c3085e5') で両候補とも MISMATCH となり
移送できなかった。実バイトは flat bin
(RVA 0xeaf0 / 0x17c28 とも 8c3085e5) と
一致しており、候補自体は正しい。
phase 3 のウォッチポイントは [UCB+0x8c]=0
クリアのストア (0x4193a964、str r3,[r2,#0x8c]、
r2=UCB、呼出元 lr=0x41ac3be8 = edjdb 側) で
16 回連続停止し前進できなかった (この
gdbstub の Z2 はストア実行前に停止し、
再開すると同じストアで再停止する。run 188
でも同じ挙動だった)。run 195 で期待値を
修正し、ウォッチポイントにはストア踏み越し
(BP を pc+4 へ移してから Z2 再装填) を
組み込んで再測定する。

**run 195 — 候補 A (0xeaf0) は fetch #2 の
経路ではないと除外 (同日、確定分)**:
pygdb_trace195.py (sd-jvm195、期待値を
8c3085e5 へ修正)。phase 1 は run 192 と
同一完遂。f7ret 直後に候補 A
(0x4193eaf0、verify OK) へ BP を張り
420 秒待ったが **不発** — fetch #2 は
その窓内で完了しており (結果ファイル
実物 work-jvm95/jvm195_entier_result90.txt
は run 192 と同一形: FETCH_DB0_0 RC=0 /
FETCH_DB0_1 -1310)、関数 0xe908 の型バイト
分岐は -1310 の発生箇所ではないと除外した。
候補 B (0x41947c28) の verify は、420 秒
経過後の停止スレッド文脈が JVM と異なり
実バイト不一致 (05fec385) で移送できず
(アドレス自体は run 194 で f7ret 直後の
文脈では 8c3085e5 一致を確認済み)。
phase 3 のウォッチポイントは装填が
fetch #2 完了後になったため停止なし。
静的再走査で -1310 の生成 (mvn #0x500 →
eor #29) は edwecli 内に 2 箇所のみ、
リテラルプール経由の生成はないことを
再確認した。run 196 では f7ret 直後に
ウォッチポイントを先行装填し (踏み越し
付き)、書込み命令を直接捕捉する。

**run 196 — -1310 の書込み命令を単一同定
(同日、確定分)。タスク (1) 到達**:
pygdb_trace196.py (sd-jvm196)。f7ret 直後に
Z2 ウォッチポイントを [UCB+0x8c] へ先行
装填し、踏み越し (停止中 clr → BP を pc+4
へ → 再装填) で前進する方式が機能した。
停止列は 3 件のみ:
- hit 1: 0x4193a964 のクリアストア
  (str r3,[r2,#0x8c]、r3=0、呼出元
  lr=0x41ac3be8 = edjdb 側)。踏み越し。
- hit 2: 0x4193a584 のクリアストア
  (str r3,[r4,#0x8c]、r3=0、r4=UCB)。
  踏み越し。
- hit 3: **pc=0x41947c28 (RVA 0x17c28)**、
  命令実バイト 8c3085e5 = `str r3,[r5,#0x8c]`、
  直前 0x41947c24 = eor r3,r3,#29、
  **r3 = 0xfffffae2 = -1310**、r5 = UCB。
  **-1310 の書込み命令は RVA 0x17c28 と
  単一同定した** (静的候補 B)。
呼出経路 (実測レジスタ/スタック + 静的実読):
関数 **0x4193eafc (RVA 0xeafc、リスト処理、
対象リスト 0x10d4ac28)** が 0x4193eba4 で
関数 **0x41947b74 (RVA 0x17b74)** を呼び、
17b74 は r3 = [[[UCB+0x118]+0xc]+0x50] を
辿って先頭値 [r4] を読み、**0 でも 16
(0x10) でもない場合に 0x41947c20 へ分岐**
して -1310 を書く (0 の場合は 0x41947be8
側、16 の場合は [r4+0x14] バイトの検査へ
進む)。17b74 の呼出元方向のスタックには
0x4193aef8 (RVA 0xaef8)・0x41933eb8
(RVA 0x3eb8) が残っていた。
**切り分け結論**: -1310 は再入したゲート
(0xed93c) でもパーサ (0x27740) でも
0xf7be0 トランザクション内部でもなく、
**2 回目の fetch の行イテレーション側 —
文レイヤの記述子リスト処理 (0xeafc →
0x17b74) で、記述子ヘッド値が期待値
{0, 16} のどちらでもないこと**を条件に
発生する。1 回目の fetch が合成行を消費
した後の記述子状態が製品の実状態と
異なることと整合する。結果ファイル実物
(work-jvm95/jvm196_entier_result90.txt) は
従来と同一形 (FETCH_DB0_0 RC=0 /
FETCH_DB0_1 -1310) で再現も確認した。
sd-jvm196 は -1310 同定の再現構成として
保持する。

(以下、タスク (3) の製品実測を追記する)

**run 197 (製品) — タスク (3): 製品 fetch 側の
実値を採取し、JVM 文脈との差を確定した**:
製品ブート (sd-jvm197、pygdb_prod202.py、
途中ホスト再起動とトレース側の不具合
(prod193 由来のモジュールレベル変数 `buf`
と RSP 受信バッファの衝突、および
dump_buf 引数名の取り違え) を乗り越えて
採取)。FTS 検索「げんじ」の実行で
0x41a27be0 (0xf7be0) が 2 回発火し、
レジスタは完全一致 (再現性あり):
UCB=0x185a490、buf=0x1680528。
入口時点の buf 実体:
- [buf] (cur) = 0xc82e3a、[buf+4] (end) =
  0xc82e48 — テキスト範囲は 14 バイト
- s16[buf+8] = 0
- [buf+0x74] = 0、[buf+0x80] = 0x1680d24
- ヘッダ raw は先頭 8 バイト (cur/end)
  以外ほぼゼロ
- **テキスト領域の実体は UTF-16LE の
  式テキスト `("げんじ")`** (生バイト
  2800220052309330583022002900、
  先頭 u16 = 0x0028 = '(')。製品は検索語を
  ("...") 形式のブール式テキストとして
  パーサ/f7be0 へ渡している。
**JVM 文脈 (run 189/192) との差 (確定)**:
JVM 側では同じ buf のテキスト領域が
1024 バイトのバイナリブロック (先頭
u16 = 0x6c0f、プールポインタ群、
s16[buf+8] = 0xc0 = 192) であり、式
テキストが一切存在しなかった。すなわち
-4054 の根本原因は、**edjdb 製 fetch
ノードの作業領域に、製品では用意される
式テキストバッファが構築されず、別用途の
バイナリデータが残っていること**にある
ことが製品実値との直接比較で確定した。
副次観測: 製品では 0x41a27740 (パーサ) は
f7be0 入口後 60 秒以内には呼ばれず
(2 回とも)、結果閲覧+検索再実行の全区間に
パーサ BP を装填しても発火しなかった —
製品の検索実行経路では式はテキスト形で
既に用意され、パーサは f7be0 の内側では
使われていない (JVM 経路では fetch の
内側でパーサが呼ばれていたのと対照的)。
結果行の詳細表示は f7be0 を経由しない
ことも確認した。未採取の副項目:
製品文脈の f7be0 復帰時 [UCB+0x8c] は
追跡スクリプトの異常終了 (prod202 の
タイムアウト例外、prod203 の NameError)
により採取できていない。製品 FTS の
正常完了自体は画面実物で確認済み。
sd-jvm197 は製品採取の再現構成として
保持する。

(以下、タスク (4) の結果を追記する)

**run 205/206 — タスク (4): カウント配分を
製品実測 (0,2,0,1) へ寄せた変種での再開錠**:
偽エントリのカウントを (a,b,c,d)=(0,2,0,1)
(サイズ 816、run 193 の製品実測) へ変更し、
run 192 構成で再実行した (sd-jvm205/206、
pygdb_trace205/206.py)。2 回とも一致した
測定結果:
- **SQLOpenDBFile は RC=0 で完了する**
  (結果ファイル実物 work-jvm95/
  jvm205_entier_result90.txt・
  jvm206_entier_result90.txt とも
  OPENDB dbId=0 RC=0)。ただし完了経路が
  変種 B (1,1,0,1) と異なり、**0x3ccf4
  入口と post-loop3 を経由しない短い
  経路**で戻る (mig チェックポイントが
  2 回とも未達、fixA は不要だった)。
  a=0 (208 型記述子なし) のため末尾の
  記述子処理ループが空になることと整合。
- **fetch ノード生成への影響は分離
  できなかった**: run 205 ではトレースの
  チェックポイント logic が fetch 介入を
  スキップし、run 206 では fetch が mig の
  チェックポイント待ち (各 120 秒) の間に
  実行されゲート BP の装填が間に合わず、
  2 回とも無介入の fetch はゲートで
  -4053 になった。これは変種 B の無介入時
  と同一であり、**少なくともゲート判定
  (ノードのサイズ欄 28304 固定等) は
  カウント配分では変わらない**こと、
  および fetch ノードがレジストリエントリの
  配分とは独立に edjdb の connect/prepare
  経路で生成されるという §8.11.29 の
  結論と整合する。介入込み fetch を
  (0,2,0,1) で測ることはできていない
  (タイミング要因) ため、ゲートより先の
  差異は未検証として残す。

**§8.11.31 の結論**:
- (1) **-1310 の書込み命令は RVA 0x17c28
  (`str r3,[r5,#0x8c]`) と単一同定した**。
  発生箇所は再入ゲート/パーサではなく
  2 回目 fetch の行イテレーション側で、
  関数 0xeafc → 0x17b74 が記述子ヘッド値
  (≠0, ≠16) を検出したとき。
- (2) **WN=280888400 は大辞林の正規の
  WORD_NUMBER ではない**ことを実データ
  側から確定した。run 192 の「初行取得」は
  応答レコードのポインタ欄の誤読であり、
  バインド位置 (属性 -100 パックモード) の
  再検討が次手の前提になる。
- (3) **-4054 の根本原因を製品実値との
  直接比較で確定した**: 製品の f7be0 buf は
  式テキスト `("げんじ")` を含む正常な
  テキストバッファ (s16[+8]=0) であり、
  JVM 側のバイナリブロックは edjdb 製
  ノードで式テキストバッファが構築されて
  いないことの帰結である。
- (4) カウント配分 (0,2,0,1) では open は
  短い経路で完了するが、fetch ノードの
  ゲート判定は変わらない (上記のとおり
  介入込み fetch の測定は未達)。

**次手の推奨 (§8.11.32 へ、完全形)**:
(i) バインド位置の再検討を主軸とする:
EntierTest39 のバインド (属性 -100
パックモード、列型 4) が応答レコードの
どのオフセットを読むかを、run 197 で
採取した製品文脈の応答レコード実体と
JVM 側 fetch 成功時 (run 192) のレコード
実体を突き合わせて特定し、正しい
WORD_NUMBER が返るバインド/取得方法
(getInt の列位置・型) を確定させる。
(ii) 式テキストバッファの構築経路:
製品では prepare 時点で式テキストが
用意されるのに対し、edjdb 経路では
fetch 内で初めてパーサが呼ばれる差異を
手がかりに、edjdb の prepare (0x50c0/
0x5110 系) が式テキストを構築する条件を
静的解析で特定し、構築されない場合は
ブリッジ側で式テキスト (("...") 形式、
run 197 実測形式) を作業領域へ供給する
介入を試す。これが成功すれば s16[buf+8]
書き換えのような対症介入なしに fetch が
通るはずである。
(iii) (0,2,0,1) 配分 + 介入込み fetch の
再測: mig のチェックポイント待ちを
短縮 (ccf4/post-loop3 を任意化) した
トレースで、ゲート介入を fetch 前に
装填し、(0,2,0,1) での fetch ノードと
buf の実体を採取する。
(iv) 製品文脈の f7be0 復帰時 [UCB+0x8c]
の未採取分は (ii) の過程で併せて採取
する (追跡スクリプトは dump_buf の
定義位置と変数名衝突を修正した
pygdb_prod202.py 系を使うこと)。
保持 SD: 従来分 + sd-jvm192 (run 192
再現) + sd-jvm196 (-1310 同定再現) +
sd-jvm197 (製品採取再現)。
中間 SD (sd-jvm194/195/205/206) は削除。

#### 8.11.32 バインド再検討・式テキスト供給・(0,2,0,1) 介入込み fetch ライン (2026-11-29)

§8.11.31 の次手 (i)(ii)(iii)(iv) を引き継ぐ。着手時確認:
pristine sha256 は baseline 一致
(2987f8e99f934ef82c41f4cd66399f57e3dfba4321e54f47b0d766c1a7cae64f)、
空き 106G、保持 SD は 19 点、作業物は work-jvm95/、
ラン番号は 207 以降。

**静的先行 — f7be0 の実体は再帰式評価器で、入口は
トークナイザ (同日、確定分)**: RVA 0xf7be0
(0x41a27be0〜) を実読した。入口処理は
s16[buf+8]=0、byte[buf+0x7c]=0x4e ('N')、
s16[buf+0xc]=0 を書いたうえで buf+0xe から
0x66 バイトを 0x41a44d68 (memset 系) で消去し、
先行空白 (u16==32) を読み飛ばす。空なら
s16[buf+0xc]=2 で復帰。非空なら [buf+0x74]=cur
とし、分類関数 0x41a44cb8 で先頭文字を判定する:
- 分類 != 0 (英字類) → **パーサ 0x27740 を呼ぶ**
  (呼出点 0x41a27c80、edwecli 内で唯一)
- 先頭が '"' (34) → 文字列ハンドラ 0x279e0
- 先頭が '(' (40) / ')' (41) → トークンコード
  40/41 を s16[buf+8] へ
- それ以外 → **-4054 を [UCB+0x8c] へ書く**
  (0x41a27cc0 の str、生成は mvn #0xf00 →
  eor #0xd5)
評価器本体は '(' で自分自身を再帰呼出する
(0x41a27db8 等から 0x41a27be0 への bl が複数)。
**帰結**: 製品の式テキストは '(' で始まるため、
製品文脈ではトークナイザが直接処理しパーサ
0x27740 は一切呼ばれない (run 197 の不発と整合)。
JVM 文脈では作業領域の先頭 u16=0x6c0f が英字類に
分類され、パーサがバイナリブロックに対して
呼ばれて未分類コード 0xc0 を残し、パーサ内の
0xf79bc で -4054 になる (§8.11.30 の同定と接続)。
すなわち (ii) の差異は「prepare が式テキストを
構築する条件」というより、**式テキストバッファ
自体が edjdb 経路では用意されず、評価器が
パラメータブロックの残骸を直接読む**ことに
ある。製品側でテキストを用意するのは DAL の
prepare/execute 経路で、SQL の CONTAINS 述語の
パラメータを ("...") 形式へ整形して文の作業
バッファへ置く処理とみられる (整形コードの
単一同定は未達)。

**run 207 — 雛形選択ミスで fetch_deep 未達
(同日、確定分)**: pygdb_trace207.py を
trace205 から作ったため、patch_call が False を
返し fetch_deep がスキップされた (trace206 で
入れた「regardless に進む」改修が入っていなかった)。
open 自体は mig が 1e6f4 復帰まで完遂。

**run 208 — ゲート verify の MISMATCH で
fetch_deep が即中止 (同日、確定分)**:
trace206 雛形 + ccf4/post-loop3 の待ちを 5 秒へ
短縮 + パーサ入口での式テキスト供給版 fetch_deep
で測定。mig は完遂したが、その後の dump_state で
globalObj=0xe3a02004 (命令ワード) のゴミ読みと
なり、ゲート 0x41a1d93c の verify が
real=00a0a0e3 (mov r0,#0) で MISMATCH、
fetch_deep は装填前に中止した。原因は mig の
タイムアウト割り込み停止 (0x03) が **別プロセス
文脈に着地**し、その文脈では edwecli の VA に
別内容がマップされていたこと (BP ヒットによる
停止では発生しない)。結果ファイル実物
(sd-jvm208 から読み) は OPENDB dbId=0 RC=0 /
FETCH_DB0_0_EXC -4053 / OPENDB_ENTER dbId=1
(ここで滞留) で、fetch は detach 後に無介入で
実行されていた。run 210 では fetch_deep 入口に
カナリア (ゲート実バイト) 確認→再開→再停止の
文脈リシンクループを追加して再測定する。

(以下、run 210 以降の実測を追記する)

**run 210 — リシンクは成功したが fetch 窓に間に
合わず (同日、確定分)**: fetch_deep 入口に
カナリア確認→再開→再停止のリシンクループを
追加 (trace210)。カナリアは attempt 7 で OK と
なりゲート BP の装填には成功した。しかし
リシンクの約 90 秒の間に FETCH_DB0_0 が
無介入で実行され -4053 で完了していた
(結果ファイル実物で確認)。割り込み停止の
着地文脈はランダムであり、リシンク方式では
窓を守れない。**run 211 では mig 自体を
1e6f4-ret (コールスレッド上の BP ヒット=
文脈保証) で打ち切り、ccf4/post-loop3 段を
短絡する**ことで、停止文脈を正しく保ったまま
即座にゲートを装填する方式へ改めた
(ccf4/post-loop3 は (0,2,0,1) では元々
経由しない)。

**run 211 — 式テキスト供給 (パーサ入口) は
遅すぎた。代わりに根本原因の接続を発見
(同日、確定分)**:
- 静的実読で 0x27740 の実体は「単語トークンの
  演算子分類器」と判明した: [buf] 先頭文字を
  'A'/'E'/'O' (と小文字) と比較し AND/OR 系の
  トークンコード (0x181/0x12b/0x182) を
  s16[buf+8] へ書き、どれでもなければ
  **0xc0** を書く。式全体のパーサではない。
- run 211 ではゲート装填に成功し fetch を捕捉、
  パーサ入口で ("源氏物語") を供給したが、
  分類器は供給した '(' を単語先頭として分類し
  0xc0 → -4054 のままだった (結果ファイル実物:
  FETCH_DB0_0_EXC **-4054**、ゲートは通過)。
  供給点はトークナイザが読む前 = **f7be0 入口**
  でなければならない (run 212 で実施)。
- **根本原因の接続 (重要)**: run 211 の供給前
  ダンプで、作業領域のテキストは
  [buf]=0xc1cc6 から「氏物語\0…」で始まって
  いた。すなわちパラメータ文字列は作業領域へ
  コピーされているが、**先頭 1 文字分 (2 バイト)
  ずれて**おり、末尾側はゴミが続く。ここで
  §8.11.15 以来の「サイズ値 28304 固定」に
  接続する: **28304 = 0x6E90 = 『源』(U+6E90)**
  そのものである。エンジンの値セル形式は
  {s16 バイト長; wchar 列} であり、FTS 実行
  経路はバインドパラメータをこの形式で解釈
  する。edjdb 経由のバインド (EntierTest39 の
  value0 = JNI 用 4 バイトヘッダ + 生テキスト)
  では、エンジンがテキスト先頭の『源』を
  バイト長 28304 として読み、ノードのサイズ
  欄に 28304 が入り (→ ゲートで >0x400 のため
  -4053)、式テキストポインタは +2 バイト
  ずれて「氏物語…」から始まる (→ 分類器/
  パーサがゴミを読み -4054)。製品 DAL は
  エンジン原生のセル形式でバインドするため
  両方とも起きない。**fetch 側の全障壁
  (-4053 のサイズ判定と -4054 の式テキスト
  不在) は、バインドパラメータの形式不一致
  という単一の根本原因に帰着する**ことが
  実測値の一致 (0x6E90=28304、先頭 1 文字
  ずれ) で強く支持された。確証には、セル形式
  {s16 長; テキスト} でバインドし直す測定
  (Java 側の値構築の変更、またはゲート前段
  でのセル書換え介入) が必要で、次手に残す。

**run 212 — 式テキストを f7be0 入口で供給し、
FTS ヒット行 3 件を Java 側で取得した
(同日、到達)**:
供給点を f7be0 入口 (トークナイザが読む前) へ
移した trace212 で測定。パーサ 0x27740 は
予想どおり呼ばれず (引用符付きテキストは
トークナイザが直接処理)、結果ファイル実物
(work-jvm95/jvm212_entier_result90.txt):
- **FETCH_DB0_0_RC=0 WN=1048582**
- **FETCH_DB0_1_RC=0 WN=1048970**
- **FETCH_DB0_2_RC=0 WN=1048977**
対症介入 (s16[buf+8] 書換え) なしに、式
テキスト供給のみで fetch が 3 行連続で
成功した。2 行目の -1310 も今回は発生
していない ((0,2,0,1) 配分 + 正常な式評価で
記述子状態が製品側に近づいたためとみられる)。
**留保**: WN 値 1048582/1048970/1048977 は
16 進で 0x100006/0x10018A/0x100191 であり、
大辞林の見出し規模 (~26.5 万件) を超える。
素の WORD_NUMBER ではなく 0x100000 を基底と
する複合値 (FTS 文書 ID 形式) の可能性が
高く、正規の WORD_NUMBER としての同定は
未達 (実データとの突合せが次手)。また
f7ret 段は mig の verify MISMATCH (パーサ
待ちタイムアウト停止の文脈汚染) で観測
できなかったが、結果ファイルが完遂を
証明している。保持構成: sd-jvm212。

**run 209 — (iv) 製品文脈の f7be0 復帰時
[UCB+0x8c] を採取した (同日、到達)**:
変数名衝突を修正した製品追跡スクリプトで
製品ブートし、大辞林の全文検索 (げんじ) を
実行。f7be0 #1 の入口は run 197 と完全一致
(UCB=0x185a490、buf=0x1680528、テキスト
("げんじ"))。復帰点 0x41a2811c での実測:
**[UCB+0x8c]=0** (エラーなし)。復帰時の
buf 状態: cur は '(' を消費して +2、
s16[buf+8]=40 ('(' のトークンコード)、
s16[buf+0xc]=2、[buf+0x74]=テキスト先頭。
続く f7be0 #2 は '(' に対する再帰呼出
(lr=0x41a28180、静的読みと一致)。製品の
検索は完遂し、ヒット一覧 (あいかぎ【合い鍵】
等、読みに「げんじ」を含む見出し群) が
画面に表示された (shots/jvm209-now1.png)。
なお初回の追跡は「パーサ待ち 60 秒の間に
評価が完了する」順序欠陥で復帰を逃し、
f7ret BP を即時装填する修正版で採取した。
保持構成: sd-jvm209。

**§8.11.32 の総括**:
- (ii) 根本原因は二層だった: (a) バインド
  パラメータのセル形式不一致 — エンジンは
  {s16 バイト長; テキスト} 形式で解釈する
  ため、先頭文字『源』=0x6E90=28304 が
  サイズ欄に入り -4053、式テキストは
  +2 バイトずれて分類不能となり -4054。
  (b) 式テキスト自体はパラメータから構築
  されるもので、独立した prepare 時構築は
  製品にも存在しない (製品では DAL が
  セル形式で正しく渡すため、評価器入口で
  ("…") 形式のテキストが揃う)。
- 介入試験: f7be0 入口で製品形式の式
  テキストを供給すると、対症介入なしに
  fetch が通り **3 行取得** (run 212)。
  これは (a) の仮説と整合する。確証は
  セル形式での再バインド測定 (次手)。
- (i) バインド/取得方法自体は正しい
  ことが確定した: PLAIN 照会 (run 74) と
  今回の FTS 3 行は同一の ctlBindCols
  (列型 4) + getInt 経路で返っている。
  §8.11.31 の「ポインタ欄の誤読」は
  精緻化される: 返値は応答レコードの
  データ欄から読まれたエンジン生成値
  であり、その値 (0x100006/0x10018A/
  0x100191) が素の WORD_NUMBER でない
  ことも確定済み。FTS 文書 ID (0x100000
  基底の複合値) から WORD_NUMBER への
  対応付けが正しいかの検証は未達で
  次手に残る。
- (iii) (0,2,0,1) 配分 + 介入込み fetch の
  実体採取は run 211/212 で達成 (fetch
  ノード 0x10d4b980、buf 0x10d4b148、
  [buf]=0xc1cc6/[buf+4]=0xc20c6 の
  1024 バイト作業領域、先頭 1 文字ずれ)。
- (iv) 製品 f7be0 復帰時 [UCB+0x8c]=0 を
  採取 (run 209)。

**次手の推奨 (§8.11.33、原文)**:
前提・規律は §8.11.32 と同一 (Brain
サンドボックス内のみ、pristine は snapshot
経由・開始/終了 sha256 確認 baseline =
2987f8e99f934ef82c41f4cd66399f57e3dfba4321e54f47b0d766c1a7cae64f、
保持 SD は従来19点に sd-jvm209・sd-jvm212 を
加えた21点、作業物は work-jvm95/、dump145.elf
は消さない、ラン番号は213以降、記録は
jvm-feasibility.md §8.11.33 以降、BP 規律 v2
(実メモリ検証つき・HW BP 実質1個・停止中のみ
設定/解除・タイムアウト後は 0x03 で停止して
から解除)、結果ファイルのポーリング方式、
プロセス停止は pidfile 経由、他ラインの
ゲストに触れない、省出力・詳細は報告書側)。
プロジェクトのメモリはサンドボックス内
MEMORY.md のみ。着手前にサンドボックス内
MEMORY.md と §8.11.15〜32 を読むこと。
作業開始前にストレージ整理 (再生成可能な
大きな作業ファイルのみ削除、dump145.elf は
対象外)。Jazelle / Avian 残件 / DOOM FPS には
着手しない。
(i) セル形式バインドの確証測定を主軸:
EntierTest39 のパラメータ構築を、エンジン
原生の値セル形式 {s16 バイト長; UTF-16LE
テキスト} に合わせて変更した版 (または
edjdb の ctlBindParams が期待する形式を
JNI 側の実読で特定した正規形式) で
バインドし直し、介入なし (ゲート書換え・
式テキスト供給・s16[buf+8] 書換えの全て
なし) で OPENDB RC=0 かつ FETCH が
通ることを示す。通れば §8.11.32 の
根本原因仮説 (a) が確証され、FTS 取得は
「正しいバインド形式」という恒常解を
得る。ブリッジ DLL 側でパラメータを
セル形式へ変換する実装も候補とする。
(ii) 返値の意味論の検証: run 212 の
返値 0x100006/0x10018A/0x100191 が
大辞林の実 WORD_NUMBER に対応するか、
抽出済み全文データ (extract-meta/entier、
EDSYS 0125 本体) から「源氏物語」を
含む見出しを列挙して突き合わせる。
対応しない場合は、FTS 文書 ID から
WORD_NUMBER への変換がエンジンの
どの段 (応答レコード生成 0xde8c 系か
fetch 後処理か) で行われるべきかを
静的解析で特定し、製品文脈 (run 209 系)
で製品が受け取る応答レコード実体と
比較する。
(iii) dbId=1 以降の完遂: run 212 の結果
ファイルは OPENDB_ENTER dbId=1 で
終わっている。dbId=1 のオープンと
後続処理 (AUX_DB1、2 本目の FTS) が
介入込み/確証バインドで完遂するか
測定し、EntierTest39 本来のフロー
(entier_result106.txt 系) へ接続する。

#### 8.11.33 セル形式バインド確証・返値意味論・dbId=1 完遂ライン (2026-11-29)

§8.11.32 の次手 (i)(ii)(iii) を引き継ぐ。着手時確認:
pristine sha256 は baseline 一致
(2987f8e99f934ef82c41f4cd66399f57e3dfba4321e54f47b0d766c1a7cae64f)、
空き 104G (整理は実質不要、ゲスト稼働なし・オーバーレイは
微小)、保持 SD は 21 点、作業物は work-jvm95/、
ラン番号は 213 以降。

**静的先行 — バインド経路の再確認と新テストの構築
(同日、確定分)**:
- 実行中のテストは classes105 版 EntierTest39
  (RUN105 フロー、5869 バイト) で、sd-jvm212 内の
  クラスと sha256 一致を確認した。現存する
  work-jvm95/src/EntierTest39.java は run-106 版で
  ソースが欠落していたため、javap で classes105 の
  全フローを復元した: openWriter は
  entier_result90.txt、hb は entier_hb105.txt、
  main は connect 後に dbId 0..7 のループ
  (OPENDB_ENTER → ctlOpenDBFile(conn, dbId, 1) →
  OPENDB RC → ftsFetch "DB<dbId>")、最後に
  ftsFetch "BASE"、disconnect/end。ftsFetch は
  3 回反復。パラメータ構築 value0 は
  {4 バイト零ヘッダ; UTF-16LE テキスト+NUL} で
  run-106 版と同一だった。
- ctlBindParams の JNI (edjdb RVA 0x261c、
  §8.11.13 run 78) は値バイト列をネイティブ
  バッファへコピーし SQLBindParam(buf, buf+4) を
  呼ぶ。buf+0..3 はインジケータセル (0 で
  execute 成功、run 81)、データは buf+4 からで、
  エンジンの FTS 経路はこのデータを値セル
  {s16 バイト長; テキスト} として解釈する
  (§8.11.32 の根本原因 (a))。
- 新テスト src213/EntierTest39.java: RUN105
  フローを復元したうえで、value0 を
  {4 バイト零ヘッダ; s16 バイト長; UTF-16LE
  テキスト (NUL なし)} へ変更 (「源氏物語」では
  長さ 8、値全体 14 バイトで従来と同サイズ)。
  ecj (Mysaifu rt.jar を bootclasspath、-source
  1.3 -target 1.2) で classes213 へコンパイルし
  major 46 を確認。build_sd213.py で
  sd-jvm212 から sd-jvm213 を構築しクラス
  差し替えを検証した。
- pygdb_trace213.py は trace212 の fetch_deep を
  観測専用へ差し替えたもの: ゲート書換え
  ([r2]=0x400)・式テキスト供給・s16[buf+8]
  書換えのいずれも行わず、ゲート入口の [r2]
  実読 (サイズセルの自然値)、f7be0 入口の
  バッファ実読 (エンジンが構築した式テキスト)、
  分類器 0x27740 の呼出有無、f7ret の
  [UCB+0x8c] と応答レコードを観測する。
  open 側のハーネス (construct_entry の
  (0,2,0,1) 偽エントリと mig の介入) は
  §8.11.32 の再現構成のまま。
- run 213 の初回投入は統括側の起動ミス
  (cwd の異なるシェルからトレースを起動し
  未起動) で、ゲストを pidfile 経由で停止して
  再投入した。測定への影響なし。

(以下、run 213 以降の実測を追記する)

**タスク (ii) 実データ突合せ — 返値は「主部序数」
と差分まで一致 (同日、確定分)**:
extract-meta/entier/streams_0125.json (大辞林
stem 0125 の再構成済み本文ストリーム、
263,390 節、chain_breaks なし) を
scripts/final_decode.py で復号し、「源氏物語」を
含む節をファイル順に列挙した (analyze213.py、
証拠 work-jvm95/analyze213_out.txt):
- 「源氏物語」を含む節は全 2,912 件。最初の
  3 件の序数 (1 始まり) は **6788, 7176, 7183**
  (見出し: あ彼 (あれ)、あいぎょう愛敬、
  あいぎょうづく愛敬付く)。
- run 212 の返値 0x100006/0x10018A/0x100191
  から基底 0x100000 を引くと 6, 394, 401。
  序数との差は 3 件とも **6782** で一定し、
  差分 (388, 7) が完全一致する。
- 序数 6782 の節は見出し「ア」(五十音図の
  最初の仮名見出し) で、序数 1〜6781 は
  数字・欧文・略語の前置部 (例: 序数 394 =
  AFWJ、401 = AGFIS、6778 = ZOPA)。
  すなわち返値の数値部は「ア以降の主部を
  0 始まりで数えた序数」と整合する。
- 序数 6/394/401 そのものの節 (1円パチンコ、
  AFWJ、AGFIS) は「源氏物語」と無関係で、
  返値が素の節序数 (= WORD_NUMBER と
  同一視できる並び) でないことも同時に確定。
- 残る検証: (a) この「主部序数」が
  WORD_NUMBER そのものか (WORD_NUMBER が
  主部基準で振られている可能性)、FTS 文書
  ID 専用の番号か。前置部の語 (例: パチンコ、
  序数 6 の節自体がヒットする語) への FTS
  応答が基底未満/欠落になるかで切り分けられる。
  (b) 製品の FTS 結果表示順が同じ見出し列
  (あれ→愛敬→愛敬付く) になるかの画面確認。

(以下、run 213 の実測を追記する)

**run 213 — セル形式 (裸の検索語) ではゲートを
自然通過したが式テキストは ("…") 形式でなく
-4054 (同日、確定分)**: pygdb_trace213.py
(観測専用、fetch 経路への介入なし) + classes213。
実測 (証拠 work-jvm95/pygdb_trace213.log、
結果ファイル work-jvm95/jvm213_entier_result90.txt):
- open は (0,2,0,1) ハーネスで完遂し
  OPENDB dbId=0 RC=0 / AUX_DB0_RC=0。
- ゲート入口で [r2] の実読 = **8** (セルに書いた
  バイト長そのもの)。書換えなしでサイズ判定を
  通過した — §8.11.15 以来の -4053 はセル形式で
  解消することが実測で確定。[UCB+0x8c]=0。
- f7be0 入口のバッファは [buf]=0xc1cc6、
  [buf+4]=+8、テキストは **'源氏物語'** (8 バイト、
  ずれなし) — エンジンはセルのテキストをそのまま
  式バッファへ置く。ただし製品 (run 197/209) の
  ("げんじ") と違い、括弧・引用符のない裸の語
  だったため、トークナイザは先頭文字を単語として
  分類器 0x27740 を呼び (実測で発火)、分類不能
  コードから **-4054** が生成された
  (f7ret で [UCB+0x8c]=-4054 を実測)。
  結果ファイルも FETCH_DB0_0_EXC -4054 で整合。
- 帰結: 製品 DAL がバインドするパラメータは
  セル形式であるだけでなく、そのテキスト自体が
  FTS 式 ("検索語") である。run 212 で供給した
  ("源氏物語") がまさにそれで、エンジンは
  セルテキストを verbatim に式バッファへ置く
  (本 run の [buf+4]=cur+セル長 が run 212 の
  供給後状態 cur+16 と同型)。よって恒常解は
  「セルテキスト = ("検索語")」で、run 214 で
  無介入のまま測定する。
- 結果ファイルは OPENDB_ENTER dbId=1 で終了
  (dbId=1 以降は未完、タスク (iii) は run 214 で
  継続)。保持構成: sd-jvm213。

(以下、run 214 以降の実測を追記する)

**run 214 — セル形式バインドで無介入のまま
FETCH 3 行取得、根本原因仮説 (a) を確証
(同日、到達)**: classes214 (セルテキストを
FTS 式 ("源氏物語") とした版) + trace214
(fetch 経路への介入は run 213 と同じく皆無)。
実測 (証拠 work-jvm95/pygdb_trace214.log、
結果ファイルはゲスト稼働中に SD の複製読みで
先行確認した行):
- ゲート入口 [r2] の実読 = **16** (セル長
  ("源氏物語") のバイト長)。-4053 は発生せず。
- f7be0 入口のバッファはテキスト
  **'("源氏物語")'** (16 バイト、raw
  28002200906e0f6c69729e8a22002900) で、
  run 212 でデバッガ供給した状態とバイト
  完全一致。これをエンジン自身がセルから
  構築した。分類器 0x27740 は不発 (引用符付き
  テキストの正常経路)。
- 結果ファイル実物: **OPENDB dbId=0 RC=0 /
  AUX_DB0_RC=0 / FETCH_DB0_0_RC=0 WN=1048582 /
  FETCH_DB0_1_RC=0 WN=1048970 /
  FETCH_DB0_2_RC=0 WN=1048977** — run 212
  (式テキスト供給あり) と WN まで完全一致。
- **結論: §8.11.32 の根本原因仮説 (a) は
  確証された。** -4053/-4054 の単一原因は
  バインドパラメータの形式不一致であり、
  恒常解は「値セル {s16 バイト長; テキスト}
  に FTS 式テキスト ("検索語") を載せて
  バインドする」こと。デバッガ介入
  (ゲート書換え・式テキスト供給・s16[buf+8]
  書換え) は一切不要になった。FTS ヒット行の
  Java 側取得は、open 側ハーネス (レジストリ
  偽エントリ構築ほか §8.11.24〜28 の介入) を
  前提としつつも、fetch 経路については
  製品 DAL と同じバインド形式で再現できる。

(以下、run 214 の dbId=1 以降の実測を追記する)

**run 214 の dbId=1 は「呼出内部で滞留」して
入口 BP では救済不能だった (同日、確定分)**:
trace214 は fetch_deep の 240 秒フリー走行の後に
patch_call(2) を試みたが、5110 入口は 600 秒
待っても発火しなかった。結果ファイルは
OPENDB_ENTER dbId=1 で終わっており、JVM は
フリー走行中に dbId=1 の ctlOpenDBFile へ
既に進入し、名前引数 (r1=1) の wcslen 障害
(§8.11.18 の障害待ち) で呼出内部に滞留していた。
入口 BP は進入済みの呼出には原理的に届かない。
対策: フリー走行を挟まず patch_call を連続実行し、
前呼出の終了停止中に次呼出の入口 BP を武装する
(run 215)。なお run 214 のゲスト/トレースは
call 3 の BP 設定直後に環境側で終了していたが、
タスク (i) の実測 (結果ファイル実物
work-jvm95/jvm214_entier_result90.txt) は
回収済みで影響なし。保持構成: sd-jvm214。

(以下、run 215 以降の実測を追記する)

**run 215 — dbId=1 の滞留は SQLOpenDBFile 本体
(RVA 0x116498) の 5110 呼出より手前 (同日、
確定分)**: trace215 (patch_call 連続実行) でも
call 2 の 5110 入口は発火せず、結果ファイルは
OPENDB_ENTER dbId=1 まで進んで停止した
(FETCH_DB0 は run 214 と同一の 3 行 RC=0 を
再現)。すなわち JVM は dbId=1 の呼出へ進入
したが 5110 入口に到達していない。滞留点の
候補を静的に確定した (edwecli フラット
イメージの本体逆アセンブル、証拠は本節):
本体 0x116498 の経路は
bl 0xa918 (セッション要求、要求ブロック
先頭バイト 0x4e) → [UCB+0xa04] 非 null なら
タグ 0x59 書込み + bl veneer 0x44cd8 →
bl 0xa478 → bl 0xa448 → bl 0x50c0 →
**bl 0x5110** (0x1165a0、復帰点 0x1165a4) →
bl 0x118c58 → bl 0x118e98 → 後処理
(0x38a4/0x118e24/0x5ddc/0x581c/veneer 0x44c60)。
よって dbId=1 の滞留は a918 / 0x44cd8 / a478 /
a448 / 0x50c0 のいずれか内部 (または本体進入
以前) で、run 216 で本体内部を 1 点ずつ歩測して
単一特定する。なおゲスト停止中のレジスタ取得は
カーネルスレッド文脈しか得られず滞留スレッドの
特定には使えないことも実測した (probe215)。

(以下、run 216 以降の実測を追記する)

**run 216 — walk 初版は担当側の wait_stop 署名
誤りで未実施に終わったが、物理 RAM 走査で
44cd8 (= coredll setjmp) 呼出の存在を確認
(同日、確定分と未確定分の区別つき)**:
trace216 の walk は本系譜の wait_stop が
(タイムアウト) の 1 引数でレジスタバイト列を
返すところを (timeout, label) の 2 引数・
タプル戻りと誤記して初回呼出で例外終了した
(担当側の実装誤り。ゲストは call 1 完了時点で
停止したまま無事)。再接続試行 (216b) も復旧時の
古い停止応答を誤判定した。その後ゲストが
フリー走行して dbId=1 呼出内部へ進んだため、
QEMU モニタ pmemsave で物理 RAM (0x40000000、
128MB、`info mtree` で確定) を走査した
(証拠 work-jvm95/ram216_stack_region.bin、
ダンプ本体は走査後に削除):
- UCB (この boot では 0x10eea490) と接続
  ハンドルと並んで **0x41a46534** (本体の
  bl 0x44cd8 の復帰アドレス) を含む構造が
  物理 0x57d5948 付近に存在した。
- veneer 0x41a44cd8 の実体は IAT 経由で
  **coredll の setjmp** (ROM VA 0x4005ab7c、
  coderead の coredll.dll.json で同定) と確定。
  本体は [UCB+0xa04]+8 を jmp_buf として
  setjmp を張る (例外フレームのアーム)。
- ただしこの構造が滞留スレッドの現行フレーム
  か、保存済み jmp_buf/要求レコードかは
  RAM 走査だけでは確定できない。滞留点の
  単一特定は、正しい署名で書き直した walk を
  新規ゲストで連続接続のまま実施する
  run 217 に委ねる。

(以下、run 217 以降の実測を追記する)

**run 217 — dbId=1 の滞留点を 0x50c0 → 0x5030 →
0x4dac の wcslen(1) 障害待ちと単一特定
(同日、到達; タスク (iii) の測定完了)**:
trace217b の本体歩測 (証拠
work-jvm95/pygdb_trace217b.log) で call 2 は
本体入口・a918 復帰・a478 呼出/復帰・a448 復帰
を全て通過し、**0x50c0 の呼出内部**で停止した
(復帰点 0x41a46588 は 240 秒で未達)。
静的確定した呼出鎖と機構:
- 本体 (0x116498) は a918 の応答ブロック
  +0x14/+0x18 を r6/r7 へ再読して使う。
  0x50c0 (session, r1=応答+0x18, out=sp+0x88):
  r1=0 なら UCB+0x6e のデフォルト名を out へ
  複写 (dbId=0 の正常路)。r1≠0 なら
  0x5030 (session, r1, mode=-3, out) を呼ぶ。
- 0x5030 は 0x4dac (session, &out, name=r1,
  mode=-3) を呼び、0x4dac は mode=-3 のとき
  veneer 0x41a44ce8 (coredll wcslen) で
  name の長さを取り、名前レコードを確保・
  複写する (確保子は [session+0xc]=='M' で
  0xe8c8c / それ以外は 0xeaa64)。
- JVM 文脈では応答 +0x18 が dbId の値 (1) の
  まま残るため、**wcslen(1) がアドレス 1 を
  読んで障害となり、未処理障害の待ちに駐車**
  する。これは §8.11.18 で 5110 経路に測定した
  障害と同型で、5110 入口 BP が dbId=1 で
  発火しなかった理由 (障害が 5110 より手前の
  ラッパで発生) がこれで確定した。製品では
  a918 の応答が dbId に対応する名前ポインタを
  返す (または製品は dbId=0 のみを使う) ため
  発生しない、が製品側の +0x18 実測は未実施。
- 帰結 (タスク (iii)): dbId=1 のオープンは
  現行ハーネスでは完遂しない。ただし滞留は
  恒常解のある同型障害で、次の一手は
  「0x50c0 入口で r1 を有効な名前へ書換える」
  測定 (5110 入口書換えの同型適用)。書換え先の
  名前が "ENTIER" で正しいか (dbId=1 が別の
  DB 名を持つか) は、a918 応答 +0x18 の製品
  実測か、書換え後の RC/応答レコード観測で
  判定する。結果ファイルは run 214/215/217
  とも OPENDB_ENTER dbId=1 で終了
  (証拠 work-jvm95/jvm217_entier_result90.txt)。

**§8.11.33 の総括 (同日)**:
- (i) **到達・確証**: セル形式バインド
  {s16 バイト長; FTS 式テキスト ("検索語")}
  で、fetch 経路への介入を全て外して
  OPENDB RC=0 + FETCH 3 行 RC=0 を run 214・
  215・217 で再現 (WN は run 212 と一致)。
  -4053/-4054 の根本原因仮説 (a) は確証され、
  FTS 取得の恒常解が確定した。
- (ii) **強い整合、最終判定は次ライン**:
  返値の数値部は大辞林主部 (序数 6782 =
  最初の仮名見出し「ア」以降) の 0 始まり
  序数と差分まで一致 (差 6782 が 3 件一定)。
  前置部のみに現れる語での識別測定 (予測値:
  パチンコ初回 = 0x100000+11661 = 1059213)
  は、フローが dbId=1 で止まるため未実施。
  classes215 に PACHI 測定は組み込み済みで、
  dbId 問題の解消後にそのまま測れる。
- (iii) **滞留点を単一特定、完遂は次ライン**:
  dbId=1 は 0x50c0→0x5030→0x4dac の
  wcslen(1) 障害待ち (上記)。open 側の
  残課題はこの 1 点に集約された。
- 保持構成: 従来 21 点 + sd-jvm213
  (セル形式でゲート自然通過・-4054 の構成)、
  sd-jvm214 (無介入 FETCH 成功の正規構成)、
  sd-jvm217 (classes215 + walk 構成)。
  sd-jvm215/216 は中間複製のため削除した。
  本ラインの担当側事故 2 件 (run 213 初回起動の
  cwd 誤り、run 216/217 初版 walk の wait_stop
  署名・pc オフセット誤記) はいずれもゲストの
  実測を汚染せず、報告書に記録済み。

**次手の推奨 (§8.11.34 へ、完全形)**:
前提・規律は §8.11.33 と同一 (Brain
サンドボックス内のみ、pristine は snapshot
経由・開始/終了 sha256 確認 baseline =
2987f8e99f934ef82c41f4cd66399f57e3dfba4321e54f47b0d766c1a7cae64f、
保持 SD は従来 21 点に sd-jvm213・sd-jvm214・
sd-jvm217 を加えた 24 点、作業物は work-jvm95/、
dump145.elf は消さない、ラン番号は 218 以降、
記録は jvm-feasibility.md §8.11.34 以降、
BP 規律 v2 (実メモリ検証つき・HW BP 実質
1 個・停止中のみ設定/解除・タイムアウト後は
0x03 で停止してから解除)、結果ファイルの
ポーリング方式、プロセス停止は pidfile 経由、
他ラインのゲストに触れない、省出力・詳細は
報告書側)。着手前にサンドボックス内
MEMORY.md と §8.11.15〜33 を読むこと。
作業開始前にストレージ整理 (再生成可能な
大きな作業ファイルのみ削除、dump145.elf は
対象外)。Jazelle / Avian 残件 / DOOM FPS には
着手しない。
(i) dbId=1 の完遂を主軸: run 218 で
SQLOpenDBFile 本体の歩測 (本体入口→a918 復帰
→a478→a448 の確立済み点列、trace217b の
walk を再利用し wait_stop(timeout) の 1 引数
署名と pc=u32(rb,60) を厳守) の続きとして、
0x50c0 入口 (0x41a46584 の呼出直前ではなく
0x419350c0 自身の入口) で r1 を有効な名前
ポインタへ書換える測定を行う。第一候補は
UCB+0x6e のデフォルト名 ("ENTIER")。
書換え後に 50c0 が復帰し、5110 入口
(従来の名前書換えは r1 が応答 +0x14 由来で
別途必要か観測する) → 118c58 (construct は
CONSTRUCT_ONCE=False で抑止) → migE と
進んで OPENDB dbId=1 RC がどうなるかを測る。
RC=0 なら AUX_DB1 と FETCH_DB1 (セル形式
バインド) の成否まで測り、EntierTest39 の
フロー (dbId=2..7、BASE、PACHI) がどこまで
進むか結果ファイルで確認する。-565 や
重複オープン系の RC が返る場合は、dbId=1 の
正しい名前を a918 応答 +0x18 の製品実測
(製品で dbId 相当の第 2 DB を開く操作があるか
含め) で特定する。
(ii) 返値意味論の最終判定: (i) でフローが
最後まで進めば classes215 組み込みの PACHI
測定 (予測 1059213) で「主部序数」仮説を
判定する。フローが dbId 段でなお止まる場合は、
dbId=0 のみの縮小フロー (ループ上限を 0 に
した EntierTest39 変種) で BASE+PACHI だけを
先に測る。
(iii) 製品側の裏取り (可能なら): 製品文脈で
SQLOpenDBFile 本体入口の r1/r2 と a918 応答
ブロック +0x14/+0x18 の実値を 1 回測り、
JVM 文脈との差 (名前ポインタが応答で返るか)
を確定する。

#### 8.11.34 dbId=1 完遂・返値意味論最終判定・製品裏取りライン (2026-11-29)

§8.11.33 の次手 (i)(ii)(iii) を引き継ぐ。着手時確認:
pristine sha256 は baseline 一致
(2987f8e99f934ef82c41f4cd66399f57e3dfba4321e54f47b0d766c1a7cae64f)、
空き 103G (整理は実質不要)、保持 SD は 24 点、
作業物は work-jvm95/、ラン番号は 218 以降。

**run 218 — 50c0 入口の r1 書換えで dbId=1 が
完遂し、EntierTest39 のフロー全体が初めて
最後まで流れた (同日、到達; タスク (i))**:
pygdb_trace218.py (trace217b の歩測を
wait_stop(timeout) 1 引数署名・pc=u32(rb,60)
で再構成し、50c0 入口ステージを追加した
単独完結版) + sd-jvm218 (sd-jvm217 の複製、
classes215 のまま)。call 1 は 46534 同期 +
patch_call(1, deep=True) で従来どおり処理。
call 2 の本体歩測 (証拠
work-jvm95/pygdb_trace218.log):
- 本体入口: r0=0x10edb928 (接続ハンドル)、
  **r1=1 (dbId)、r2=1**、lr=0x41a4457c。
- a918 復帰・a478 呼出の両時点で **r6=1、
  r7=1** — 応答ブロック +0x14/+0x18 は
  JVM 文脈ではどちらも dbId の値 1 のまま
  残ることを実測で確定した ([UCB+0xa04] は
  0x2fc310 でポインタ形でない)。
- 50c0 入口 (0x419350c0、実バイト
  10402de9 を flat と照合済み): r0=UCB、
  **r1=1**、r2(out)=0x10bdfab8、
  lr=0x41a46588。ここで r1 を UCB+0x6e
  (デフォルト名 "ENTIER"、実読で確認) へ
  書換えた (set_reg 応答 OK)。
- **50c0 は復帰した (復帰点 0x41a46588 で
  r0=0)**。続く 5110 呼出点では r1=1
  (+0x14 由来の名前引数も 1) で、
  patch_call(2) が 5110 入口で従来の
  書換えを別途行った — **50c0 入口と
  5110 入口の書換えは両方とも必要**と
  確定した。patch_call(2) の migE は
  call 1 と同一の到達署名
  (1e6f4 復帰まで) を記録した。
- 同じ 50c0 入口書換え (lr=0x41a46588 かつ
  r1 が小整数のときに限定) + patch_call
  deep を call 3〜8 (dbId=2〜7) へも
  適用し、各 call とも 50c0 入口で
  r1=2,3,4,5,6,7 を捕捉・書換え、migE は
  全 call で同一署名に到達した。
- 結果ファイル実物
  (work-jvm95/jvm218_entier_result90.txt):
  **OPENDB dbId=0〜7 全て RC=0、AUX_DB0〜7
  全て RC=0、FETCH_DB0〜7 全て 3 行 RC=0
  (WN=1048582/1048970/1048977)、
  AUX_BASE_RC=0 + FETCH_BASE 3 行 RC=0、
  AUX_PACHI_RC=0 + FETCH_PACHI 3 行 RC=0
  (WN=5/21/1435)、DISCONNECT_OK、
  RUN105_DONE**。-565 や重複オープン系の
  RC は一切返らなかった (全 dbId が名前
  "ENTIER" で同一 DB を開く)。
  留保 2 点: (a) patch_call の戻り値は
  migE の DONE 判定が短絡区間 (ccf4/
  post-loop3) のままのため False で、
  完遂の証拠は結果ファイル実物である。
  (b) DISCONNECT_OK の後に **END_EXC
  -318** が記録されている (終了/切断段の
  未処理例外。生成段は未同定で次手に残す)。
  本 run は全ステージがタイムアウトなしで
  命中し、投入から全 call のステージング
  完了まで数分で進行した (従来ラインの
  長時間化は主にミス時のタイムアウト待ち
  だった)。保持構成: sd-jvm218。

**タスク (ii) 最終判定 — 返値は「部 << 20 |
部内 0 始まり序数」の複合 ID と確定
(同日、到達)**: run 218 の PACHI 返値
5/21/1435 (基底なし) を実データと突合せた
(analyze218.py 系、証拠
work-jvm95/analyze218b_out.txt)。本文
デコードでは「パﾁﾝｺ」(半角形) で現れる:
- 「パﾁﾝｺ」を含む節は全 34 件、ファイル順の
  先頭 3 件は序数 (1 始まり) **6, 22, 1436**
  (1円パﾁﾝｺ、2円パﾁﾝｺ、CR機) で、
  前置部 (序数 1〜6781) 内の 0 始まり序数
  **5, 21, 1435** が返値と完全一致した。
- 最初の主部ヒットは序数 18443 で主部序数は
  **11661** — §8.11.33 のデータ側予測値と
  一致する (同節の予測式 0x100000+11661 の
  和の記載 1059213 は計算違いで、正しくは
  1060237。fetch は複合 ID 昇順に前置部
  ヒット 3 件を先に返したため、主部序数の
  実測は今回の突合せで代替した)。
- 「源氏物語」の前置部ヒットは 0 件で、
  主部ヒットが 0x100006〜 として返ることと
  整合する。
- **判定**: §8.11.33 の「主部序数」仮説は
  主部ヒットについては正しいが、全体像は
  **返値 = (部番号 << 20) | (部内の
  0 始まり序数)** (部 0 = 前置部 序数
  1〜6781、部 1 = 主部 序数 6782〜) の
  複合文書 ID であり、fetch はこの ID の
  昇順にヒットを返す、と精緻化して確定
  する。この複合 ID が大辞林の
  WORD_NUMBER そのものかは、通常経路
  (§8.11.13) の WORD_NUMBER と同一見出しで
  突き合わせる検証を次手に残す。

**run 219 (製品) — タスク (iii) 裏取り:
製品では 50c0 は r1=0 で呼ばれ、デフォルト名
経路を取ることを実測で確定 (同日、到達)**:
製品ブート (sd-jvm219 = sd-jvm209 の複製)
で大辞林の全文検索「げんじ」を実行し、
pygdb_prod219.py (ロードポーリング後に
本体入口 BP を装填) で SQLOpenDBFile の
初回呼出を採取した (証拠
work-jvm95/pygdb_prod219.log、検索結果の
画面実物 dynamic/jvm/shots/jvm219-exec1.png
で製品 FTS の正常完了も確認):
- **本体入口: r0=0x185b928 (ハンドル)、
  r1=0、r2=0xc854fc**、lr=0x41a4457c
  (JVM と同一の呼出側 veneer)。製品の
  DAL は dbId を渡さず r1=0 で呼ぶ。
- a918 復帰・a478 呼出: r6=0xc854fc、
  **r7=0**。[UCB+0xa04]=0x185b948
  (応答ブロック実ポインタ)。
- **50c0 入口: r1=0** — 応答 +0x18 が 0
  のため、50c0 は設計どおり r1==0 の
  デフォルト名 (UCB+0x6e) 経路を取る。
- **JVM 文脈との差 (確定)**: 製品では
  「a918 応答が名前ポインタを返す」の
  ではなく、呼出側が r1=0 で呼び応答
  +0x18 も 0 (NULL) のため 50c0 が
  デフォルト名経路に入る。JVM 文脈では
  edjdb の ctlOpenDBFile が dbId を本体
  引数 (r1/r2) と応答 +0x14/+0x18 の
  両方へ素通しするため、50c0 が r1=1 で
  呼ばれて wcslen(1) 障害となり、
  5110 の名前引数も 1 になる。run 218 の
  書換え先 (UCB+0x6e "ENTIER") は製品の
  設計経路そのものであることが裏付け
  られた。なお応答ブロック実体
  (resp+0x14/+0x18 の直接読) は採取時に
  メモリ読が返らず、r6/r7 経由の値で
  代替した (r6/r7 が本体の再読値である
  ことは §8.11.33 の静的確定による)。

**§8.11.34 の総括 (同日)**:
- (i) **到達**: 50c0 入口の r1 書換え
  (→ UCB+0x6e) + 5110 入口の従来書換えで
  dbId=1 が RC=0 で完遂し、同じ処置で
  dbId=2〜7・BASE・PACHI まで
  EntierTest39 のフロー全体が初めて
  最後まで流れた (RUN105_DONE)。
  残る例外は切断段の END_EXC -318 のみ。
- (ii) **最終判定済み**: FTS 返値は
  (部 << 20) | 部内 0 始まり序数 の複合
  文書 ID (前置部ヒット 5/21/1435 と
  主部序数予測 11661 の両方で実データと
  一致)。WORD_NUMBER そのものかは
  次手の突合せで判定する。
- (iii) **到達**: 製品は本体入口 r1=0・
  応答 +0x18=0 で 50c0 のデフォルト名
  経路を取ることを実測確定。JVM との差は
  edjdb の dbId 素通しに帰着した。
- 保持構成: 従来 24 点 + sd-jvm218
  (フロー全完遂の再現構成) + sd-jvm219
  (製品裏取りの再現構成) の 26 点。
  中間物 (trace218 の head/main 分割
  ファイル、SD 複製) は削除した。
  pristine 終了時 sha256 は baseline 一致、
  自ラインゲストは全停止した。

**次手の推奨 (§8.11.35 へ、完全形)**:
前提・規律は §8.11.34 と同一 (Brain
サンドボックス内のみ、pristine は snapshot
経由・開始/終了 sha256 確認 baseline =
2987f8e99f934ef82c41f4cd66399f57e3dfba4321e54f47b0d766c1a7cae64f、
保持 SD は従来 24 点に sd-jvm218・sd-jvm219
を加えた 26 点、作業物は work-jvm95/、
dump145.elf は消さない、ラン番号は 220 以降、
記録は jvm-feasibility.md §8.11.35 以降、
BP 規律 v2 (実メモリ検証つき・HW BP 実質
1 個・停止中のみ設定/解除・タイムアウト後は
0x03 で停止してから解除)、結果ファイルの
ポーリング方式、プロセス停止は pidfile 経由、
他ラインのゲストに触れない、省出力・詳細は
報告書側)。着手前にサンドボックス内
MEMORY.md と §8.11.15〜34 を読むこと。
作業開始前にストレージ整理 (再生成可能な
大きな作業ファイルのみ削除、dump145.elf は
対象外)。Jazelle / Avian 残件 / DOOM FPS には
着手しない。
(i) 恒常解への移行を主軸: run 218/219 で
確定した製品呼出規約 (本体入口 r1=0、
r2=0xc854fc 相当、応答 +0x18=0) を
デバッガ介入なしで再現する道を探る。
まず r2=0xc854fc の正体を特定する
(製品文脈で [UCB+0x6e] 周辺・セッション
テーブルとの関係を実測し、edwecli 静的
側では本体入口の r2 使用箇所を実読する)。
特定できれば、entierbridge 側から
SQLOpenDBFile を製品規約で直接呼ぶ open
経路 (ctlOpenDBFile の dbId 素通しを
経由しない) を実装し、50c0/5110 両入口の
名前書換え介入を外した状態で OPENDB
RC=0 を測る。レジストリ偽エントリ +
mig 系介入 (5110 名前・[rec+0x1c]=0・
[resp+0x1c]=0) の恒常化はその次の段と
し、本手では対象を名前経路に限る。
(ii) 切断段 END_EXC -318 の同定:
run 218 構成で DISCONNECT_OK 直後の
呼出列を追い、-318 の生成段 (landing pad
0x5584 経由か) と、どの close/disconnect
系呼出が [UCB+0x8c] 未設定のまま throw
するかを特定する。可能なら処置して
フロー全体の無例外完遂 (END_EXC なしの
RUN105_DONE) を測る。
(iii) 返値 = WORD_NUMBER の最終確認:
通常経路 (§8.11.13 の ctl 系照会) で
主部の実在見出し (例: あいかぎ【合い鍵】)
の WORD_NUMBER を取得し、同見出し節の
FTS 返値 (部 1 の複合 ID) と数値が一致
するか突き合わせる。一致すれば FTS
返値は WORD_NUMBER そのものと確定し、
不一致なら WORD_NUMBER と複合 ID の
変換関係を特定する。

### 8.11.35 製品呼出規約の恒常再現 (名前経路)・END_EXC -318 の同定・返値 = WORD_NUMBER の最終確定 (run 220〜232)

前提・規律は §8.11.34 と同一 (保持 SD は従来 26 点、本節で sd-jvm220・222・225・232 を追加し計 30 点、作業物は work-jvm95/、pristine 開始/終了 sha256 = 2987f8e99f934ef82c41f4cd66399f57e3dfba4321e54f47b0d766c1a7cae64f で baseline 一致を終了時にも確認)。

#### (i) 主軸: 製品呼出規約の特定と bridge による無介入再現 — 達成

**r2=0xc854fc の正体 (run 220、製品実測 + edwecli 静的実読)**:
- export stub (VA 0x41a44574) は r0/r1/r2 を無変換で本体 (RVA 0x116498) へ渡し、戻り値 s16 を符号拡張する。本体では r7=arg2 (入口 r1)、r6=arg3 (入口 r2) とし、要求ブロック (stack) の +0x14 ← arg3、+0x18 ← arg2 を書く。50c0 は (session, r1=arg2) で呼ばれ、arg2=0 のとき既定 DB 名 (UCB+0x6e) を使い、非 0 は名前ポインタとして扱う (wcslen(1) 落ちの原因)。5110 は (session, r1=arg3) で呼ばれ、arg3 を名前ポインタとして 5030/4dac で解決する。すなわち **arg2 = DB 名選択 (0=既定)、arg3 = テーブル名ポインタ**。
- 製品実測 (run 220、製品ブートで全文検索を実行): 本体入口 r1=0、r2=0xc854fc。**r2 はワイド文字列 "TBL_APL_DAIJIRIN" そのものを指す**。周辺は製品プロセス内のテーブル名テーブル (各エントリ {u32; wchar 名}、TBL_APL_P_NEWWIDE 等が並ぶ) で、呼出元レジスタ r5/r6 は EntierDal vtable (VA 0x41af6954) と 0xc854fc ポインタを含むオブジェクト領域を指す。下方 4MB 内に MZ はなく DLL の .rdata ではない (ヒープ/静的テーブル)。5110 入口実測 r1=0xc854fc・name='TBL_APL_DAIJIRIN'、50c0 入口 r1=0、UCB+0x6e は 'ENTIER' (生読み確認)。118c58 入力セルは cell1={len 12; "ENTIER"} (DB 名)、cell2={len 32; "TBL_APL_DAIJIRIN"} (テーブル名) — **製品は DB 名を既定経由、テーブル名をポインタ経由で両方渡す**。なお EntierDal の遅延 open (RVA 0x2ddc) は import thunk 経由で (conn, dbId, 1) を渡しており run 219 の本体引数実測と一致しないため、製品の FTS 検索の SQLOpenDBFile 呼出は DAL 0x2ddc の素通しではない (仲介層が再整形する)。本体レベルの規約 (r1=0、r2=名前ポインタ) が実測の真実である。

**bridge 実装**: SD の現行 bridge は v1 (bridge/entierbridge.c、1536 バイト)。新規 bridge/entierbridge3.c は ctlOpenDBFile(env, cls, connCell, dbId, flag) が dbId/flag を無視し、stub 0x41a44574 を (connCell, 0, bridge_table_name) で尾呼出する。bridge_table_name は .data の "TBL_APL_DAIJIRIN" (.rodata は PE builder が複写しないため .data 必須)。bridge/build_bridge3.py (clang パス修正済) で entierbridge3.dll (2560 バイト、md5 2ce5f2bdc57fd9a8d574aa8c318314fe) を生成し、逆アセンブルで r0=connCell、r1=0、r2=.data リテラル、bx stub を検証。sd-jvm221 = sd-jvm218 + bridge3 差替。

**run 221 (名前書換え全廃の初測)**: trace221 は 50c0/5110 両入口の書換えと rescue 書換えを全て外し観測のみ。5110 入口 r1=0x41cb3000 (bridge の .data) を実測、118c58 入力セルは製品と完全一致 (ENTIER / TBL_APL_DAIJIRIN)。**OPENDB dbId=0 RC=0 (書換えなし)**。ただし fetch は新規エラー **-1232** で失敗 (alloc/prepare/bind/aux 段、fetch 前)。仮説: 偽レジストリレコードの cellB が "ENTIER" のままで、open の cell2 (TBL_APL_DAIJIRIN) と不整合 (run 218 では両者 "ENTIER" で fetch 成功、製品の実レコードは (ENTIER, TBL_APL_DAIJIRIN) の対のはず)。
付随所見: migE の d6ac 入口 BP がレジストリ rec でなく応答 rec (0x10d4ac00) を捕捉し誤パッチ→「hung:inside-d6ac」となる非決定性を確認 (run 218 では全 call でレジストリ rec を捕捉)。本節の trace222 以降は d6ac ヒットを rec アドレスで判別し、対象外は無パッチで再開する方式に変更。

**run 222 (cellB 対整合 + 判別式 migE) — フロー全体が名前書換えなしで完遂**:
- construct_entry の cellB をテーブル名セル {s16 len 32; "TBL_APL_DAIJIRIN"} に変更 (cellA は "ENTIER" のまま)。
- 結果 (work-jvm95/jvm222_entier_result90.txt): **OPENDB dbId=0〜7 全 RC=0、AUX 全 RC=0、FETCH 全 3 行 RC=0 (WN は run 218 と同一)、BASE/PACHI RC=0、DISCONNECT_OK、RUN105_DONE**。-1232 は消失 → **fetch 失敗の原因は偽レコード cellB の不整合と確定** (レジストリレコードの第 2 名前セルはテーブル名でなければならない)。
- さらに、全 8 call で migE は d6ac 判別を使い切り「hung:before-d6ac」で離脱したにもかかわらず全 call が RC=0 で完遂した。すなわち現レジーム ((0,2,0,1) カウント + cell 対整合 + bridge3 規約) では、**open 経路に残るメモリ書換え型のデバッガ介入は construct_entry (偽レジストリ構築) のみ**であり、[rec+0x1c]=0・[resp+0x1c]=0・fixA・5110 名前書換えは一切発動していない (5110 入口同期停止は観測のみ)。恒常化の対象は偽レジストリ登録 1 点に絞られた (次段)。

#### (ii) END_EXC -318 の同定 — 達成 (生成段と呼出の特定まで。無例外完遂は次段)

- run 223: patch_call 後に landing pad (RVA 0x5584) へ BP を置く初回試行は、開局段の既知 throw (lr=0x419e92ec、§8.11.22 の size-0 throw) 8 回で上限を使い切った。
- run 224: pad がクエリ段でも超高頻度に発火することを実測 (BP 再アーム 90 万回超)。PLAIN 全表走査の各行 fetch の割当が同じ size-0 throw を踏み内部で捕捉されるためであり、pad 常時武装は EndSystem 帰属の手段として不適と確定 (ゲストも極端に低速化し、結果ファイル書込みが競合で化けた)。
- edjdb の所在特定: PE ヘッダ走査は XIP のため不発 (ヘッダ頁がマップされていない)、256KB 読取りは gdbstub の 'm' 上限超過で不発、4KB チャンクの export 名文字列探索は JVM 側の同名文字列 (0x41917efe) のみ検出 (名前開始は needle 位置 -37。接頭辞 'Java_jp_co_hitachi_1solutions_entier_' は 37 文字 — 当初の -51 は誤算)。run 231 stage A で **クエリ段 pad ヒットのスタック値 − edjdb export RVA (flat の export 表から全 59 件を抽出: ctlEndSystem RVA 0x1da8、ctlDisconnect RVA 0x1e9c) の 64KB 整列候補を検証** (名前文字列 @+0x7ed9 と prologue @+0x1da8 で照合) し、**edjdb ベース = 0x41910000** を確定。
- run 231: ctlEndSystem 入口 (0x41911da8) への BP は発火しなかった (set 自体は OK 応答。多数回の set/clr 後の BP スロット残留が疑われる stub の癖 — 単独事実として記録)。run 232 で ctlDisconnect 入口 (0x41911e9c) への BP は正常発火 (r2=接続ハンドル、lr=JVM インタプリタ)。
- **run 232 (決定的証拠)**: 切断入口ヒット直後に pad を武装すると、end 窓で pad が 3 回発火し、いずれも lr=0x419e92ec (開局段と同一の size-0 throw 部位)、[UCB+0x8c]=0、スタックに **ctlEndSystem のフレーム (edjdb RVA 0x1da8) と偽レジストリ node 0x10dca420 / rec 0x10dca438、118c58 系フレーム (RVA 0x136714 / 0x1366ac / 0xcaf54 / 0xbc760)** が載った。結果ファイルは DISCONNECT_OK → END_EXC -318 → RUN224_DONE。
- **判定: -318 は ctlEndSystem (edjdb) 配下の SQLEndSystem が、登録済み DB (偽エントリ) の閉局・記述子処理を行う過程で、開局段と同一の size-0 割当 throw (landing pad RVA 0x5584 経由、[UCB+0x8c]=0 のため pad が -318 を書く) として生成される。** ctlDisconnect 自体は正常完遂する (DISCONNECT_OK が先行)。処置 (無例外完遂) は、閉局経路にも耐える忠実な偽エントリ副構造 (arr 以下の実データ) が必要であり、これは (i) で残った唯一の介入 construct_entry の恒常化と同一の作業になるため、本節では同定までとし処置は次段へ送る。END_EXC -318 は本節の最終構成でも残存する。

#### (iii) 返値 = WORD_NUMBER の最終確認 — 達成 (FTS 返値 = WORD_NUMBER そのもの)

- データ側: 大辞林 stream (263,390 節) を復号し、あいかぎ【合い鍵】節のファイル序数 (1 始まり) = **7121** を特定 (主部 0 始まり序数 = 7121 − 6782 = **339**、予測複合 ID = (1<<20)|339 = **1048915**)。
- run 223/225 (EntierTest39/classes223・224、bridge3 open・偽レコード対整合の構成で通常経路照会):
  - PLAIN (WHERE WORD_NUMBER=7121): fetch RC=100 (該当行なし)
  - PLAIN (WORD_NUMBER=1048915): **RC=0、WN=1048915** (行が実在)
  - PLAIN (WORD_NUMBER=339): RC=0、WN=339 (前置部の行が実在)
  - FTS (「合い鍵」FULLTEXT): 初回ヒット **WN=1048915** — あいかぎ節の予測複合 ID と完全一致 (後続 1082783、2100652、…)
  - FTS (「源氏物語」): 1048582 / 1048970 / 1048977 (§8.11.34 と同一)
- **結論: FTS 返値は WORD_NUMBER そのものである。** WORD_NUMBER 列自体が (部番号 << 20) | (部内 0 始まり序数) の複合採番 (前置部 0〜6780、主部 1048576+序数) を持ち、§8.11.34 で「複合文書 ID」と呼んだものと WORD_NUMBER は同一の番号空間だった。通常経路の等値照会が同じ値を返すこと、7121 のような通し序数は存在しないことが直接証拠である (work-jvm95/jvm225_entier_result224.txt)。

#### 本節の run 一覧
- run 220 (製品): r2=0xc854fc → "TBL_APL_DAIJIRIN" 特定 (pygdb_prod220.log)。保持 SD: sd-jvm220。
- run 221 (sd-jvm221、削除済): bridge3 で OPENDB RC=0 (書換えなし)、fetch -1232。
- run 222 (sd-jvm222、保持): cellB 対整合でフロー全体完遂 (書換えなし)。証拠 jvm222_entier_result90.txt。
- run 223 (sd-jvm223、削除済): (iii) 初測 (PLAIN7121 行なし、FTS 合い鍵 1048915) + pad 初回試行。証拠 jvm223_entier_result223.txt。
- run 224 (sd-jvm224、削除済): pad 高頻度発火の実測 (結果ファイルは書込み競合で中盤破損、教訓として記録)。
- run 225 (sd-jvm225、保持): (iii) 完全確定 (PLAIN1048915 実在)。証拠 jvm225_entier_result224.txt。
- run 226〜230 (削除済): edjdb 探索の試行錯誤 (PE 走査不発、読取り上限、needle 誤算、範囲外)。
- run 231 (sd-jvm231、削除済): stage A で edjdb ベース 0x41910000 確定。EndSystem BP 不発 (stub の癖)。
- run 232 (sd-jvm232、保持): (ii) 決定的証拠 (切断入口発火 + end 窓 pad スタック)。証拠 jvm232_entier_result224.txt、pygdb_trace232.log。

**次手の推奨 (§8.11.36 へ、完全形)**:
前提・規律は §8.11.35 と同一 (Brain サンドボックス内のみ、pristine は snapshot 経由・開始/終了 sha256 確認 baseline = 2987f8e99f934ef82c41f4cd66399f57e3dfba4321e54f47b0d766c1a7cae64f、保持 SD は従来 26 点に sd-jvm220・sd-jvm222・sd-jvm225・sd-jvm232 を加えた 30 点、作業物は work-jvm95/、dump145.elf は消さない、ラン番号は 233 以降、記録は jvm-feasibility.md §8.11.36 以降、BP 規律 v2 (実メモリ検証つき・HW BP 実質1個・停止中のみ設定/解除・タイムアウト後は 0x03 で停止してから解除)、結果ファイルのポーリング方式、プロセス停止は pidfile 経由、他ラインのゲストに触れない、省出力・詳細は報告書側)。着手前にサンドボックス内 MEMORY.md と §8.11.15〜35 を読むこと。作業開始前にストレージ整理 (再生成可能な大きな作業ファイルのみ削除、dump145.elf は対象外)。Jazelle / Avian 残件 / DOOM FPS には着手しない。
(i) 主軸: 残る唯一のデバッガ介入 construct_entry (偽レジストリ登録) の恒常化。JVM 文脈でレジストリが空なのは edjdb が登録を行わないためであり、製品では SQLOpenDBFile 自身の後段が実エントリを事前登録済みにしている (§8.11.28〜34)。entierbridge 側の初期化 (例: ctlConnect 時または bridge の JNI_OnLoad) で、製品の実レコードと同形のエントリ (cellA="ENTIER"・cellB="TBL_APL_DAIJIRIN" の名前セル対、カウント (0,2,0,1) から導かれる size 816 のレコード、arr 副構造) をエンジンのレジストリ (free list は UCB+0x9b4/0x9b8 系、ノード 24 バイト・レコード 24 バイト形式は construct_entry 実装が既知) へ登録する経路を実装し、デバッガを一切接続しない状態で OPENDB dbId=0〜7 全 RC=0 + FETCH 全行 RC=0 + RUN105_DONE を測る。登録に必要なエンジン側 API (挿入関数 RVA 0xce48 の呼出規約) は静的実読で確定してから実装すること。
(ii) (i) の登録エントリで END_EXC -318 が消えるか測る。-318 は SQLEndSystem の閉局処理が登録済み DB の記述子処理で踏む size-0 throw (landing pad 0x5584、lr 0xb92ec、[UCB+0x8c]=0) と §8.11.35 で同定済みであり、arr 副構造が忠実なら throw 自体が発生しないはずである。消えなければ、閉局経路専用の不足フィールドを run 232 と同じ手法 (ctlDisconnect 入口 BP → pad 武装 → スタック解析) で特定する。ctlEndSystem 入口 BP は多数回の set/clr 後に不発だった実績があるため、帰属測定は ctlDisconnect 入口 BP を起点とする方式を既定とする。
(iii) 恒常化が済んだ構成で、デバッガ未接続の通常起動 (run_jvm スクリプトのみ) による最終回帰: EntierTest39 フロー全体 (OPENDB×8、FETCH、BASE/PACHI、DISCONNECT、EndSystem) を無例外で完遂し、結果ファイルを証拠として残す。これをもって Entier ラインの「Java 側 FTS ヒット行取得」という最終目標の達成判定とする。

### 8.11.36 Entier 締めキャンペーン — construct_entry 恒常化・END_EXC -318 解消・最終回帰 (run 233〜251)

完了の定義 = (iii) 最終回帰 (デバッガ未接続・無例外でフロー全体完遂)。**本節で達成し、Entier ラインを締める。**

#### (i) construct_entry の恒常化 — 達成 (run 233)

- 挿入関数 RVA 0xce48 の呼出規約を静的実読で確定: (r0=session/UCB, r1=入力レコード, r2=node+8 へ格納する値)。検索キーは [rec+8] の u32。ミス時は free list (gobj+0x368) からノードを取り先頭 (gobj+0x358) へ挿入し、arr 副構造を確保関数 RVA 0xb8c8c (size 92, type 0x4c, stack 引数 0x11) で確保する。戻り値 0=新規 / 16=既存 / 4=追い出し後新規。ただし呼出元 (0x7778 / 0x8500) は事前に 0xd0ec でトランザクションテンプレートからレコードを構築しており、bridge はテンプレートを持たないため、0xce48 の直接呼出ではなく construct_entry の実測形式を C で再現する方式とした。
- **entierbridge4.dll** (work-jvm95/bridge/entierbridge4.c、3,072 bytes、md5 53ce7126bc6060b41a36a4479575c625): 初回 ctlOpenDBFile 時に pygdb construct_entry をバイト単位で再現 (書込み順序を含む: 36 バイトの cellB 書込みが後続ノードブロックへ 12 バイト溢れ、後のノード書込みで修復される最終状態が実測動作状態)。レジストリ所在: edwecli base 0x41930000 (JVM 文脈)、gobj ポインタ変数 VA 0x41a666ac、プール base 変数 VA 0x41a66714、free 先頭 gobj+0x368、active 先頭/末尾 +0x358/+0x35c、プールブロック 24 バイト。冪等ガード = active リスト走査で cellA "ENTIER" を検出。
- **run 233 (sd-jvm233、デバッガ未接続) — (i) 達成**: OPENDB dbId=0〜7 全 RC=0、AUX/FETCH 全行 RC=0 (WN=1048582/1048970/1048977、PACHI WN=5/21/1435)、DISCONNECT_OK、RUN105_DONE。証拠 work-jvm95/jvm233_entier_result90.txt。ただし END_EXC -318 は残存 → (ii) 後段へ。

#### (ii) END_EXC -318 の再同定と解消 — 達成 (run 234〜241 同定、run 250 解消)

- §8.11.35 の仮説 (「arr 副構造が忠実なら throw は発生しない」) は方向としては正しかったが、throw の発生箇所は [UCB+0x970] セッション作業バッファの解放ではなかった。run 234〜241 の帰属測定 (ctlDisconnect 入口 BP 起点) で確定した実機構:
  - 切断時点でレジストリ (+0x358) には 2 エントリが存在する: エンジン自身のエントリ (open 後段で生成、refcount 3、arr は真正確保ブロック off 0x168928、ヘッダ {+0=0x2fc2d4, +4=自 off, +8=0x60, +12="USCH"}) と bridge の偽エントリ (refcount 0、arr はプールスロット)。
  - SQLEndSystem の解体処理 RVA 0xcae8c (システムセッション 0x10be0594) が +0x358 リストを走査し各ノードの arr を解放関数 RVA 0xb7b1c で解放する。0xb7b1c の検査 A ([base+[hdr+0]] == [gobj+0x3d0]) は真正ヘッダを持つブロックでのみ成立し、偽 arr (ヘッダ位置 sl=0x10dca440) で全ヒット同一に失敗する (run 241: エラー記録関数 0xb9134 の lr=0x419e7c14、sl=偽 arr のヘッダ位置で 6 ヒット全て同一)。これが -318 の直接原因である。なお [UCB+0x970] 作業バッファの解放は検査 A/B とも合格する (run 238)。
- 失敗した修正経路 (実測):
  - **bridge5 (a918 で UCB を解決し 0xb8c8c で arr を真正確保)**: a918 へ connCell (セルポインタ) を渡すと全 open が -319 (run 242)。alloc を無効化した bridge5a でも -319 (run 245) → a918 の余分な呼出自体がセッションを汚染する。ハンドル内容を渡す修正版は初回 open 内で停滞 (run 246)。
  - **bridge6 (a918 を使わず run 247 で実測したセッション構造体の逆ポインタ [handle+0x24] から UCB を取得し 0xb8c8c 呼出)**: 初回 open 内で停滞 (run 248)。0xb8c8c は薄いラッパで実体は RVA 0x8410 であり、bridge 文脈 (body の入場処理を経ていない状態) からの確保呼出は成立しないと判断した。
- **解消策 (bridge7)**: エンジン自身のエントリが初回 open の後段で生成され、以降の名前検索はそちらが担う (偽エントリの refcount は 0 のまま) ことに着目し、**2 回目の ctlOpenDBFile 成功後に偽エントリを +0x358/+0x35c リストから切り離す**。解体処理は偽 arr を二度と解放しない。
  - entierbridge7.dll (work-jvm95/bridge/entierbridge7.c、3,072 bytes、md5 80c3bc75655257283cc47956dda53fbb)。
  - **run 250 (sd-jvm250、デバッガ未接続): OPENDB dbId=0〜7 全 RC=0、FETCH 全行 RC=0、DISCONNECT_OK、END_RC=0、RUN105_DONE。END_EXC -318 消滅。** 証拠 work-jvm95/jvm250_entier_result90.txt。

#### (iii) 最終回帰 — 達成 (run 251)。Entier ラインの最終目標達成

- **run 251 (sd-jvm251、保持)**: entierbridge7 構成で run_jvm スクリプトのみによる通常起動 (デバッガは一切接続せず)。EntierTest39 フロー全体を無例外で完遂:
  - OPENDB dbId=0〜7 全 RC=0、AUX 全 RC=0、FETCH 全行 RC=0 (DB0〜7: WN=1048582/1048970/1048977、BASE: 同一 3 件、PACHI: WN=5/21/1435)
  - DISCONNECT_OK、**END_RC=0**、RUN105_DONE、結果ファイル内の例外 (EXC) 出現 0 件、RC=0 の行 50 件
  - 証拠: work-jvm95/jvm251_entier_result90.txt
- これにより Entier ラインの最終目標「Mysaifu JVM + edjdb (Brain ゲスト上) で Java 側から FTS ヒット行を取得する」を、**デバッガ介入ゼロの恒常構成 (entierbridge7) で達成**した。ラインを締める。残件 (到達限界) はない。なお本判定は当ライン内の実測証拠に基づくもので、第三者の独立再判定は経ていない。
- pristine eMMC sha256 は開始時・終了時とも baseline 2987f8e99f934ef82c41f4cd66399f57e3dfba4321e54f47b0d766c1a7cae64f に一致。

#### 本節の run 一覧
- run 233 (sd-jvm233、保持): bridge4 で (i) 達成 (デバッガ未接続・全 RC=0・END_EXC -318 のみ残存)。証拠 jvm233_entier_result90.txt。
- run 234〜236 (削除済): 解体時レジストリ採取 (2 エントリ)、解放呼出の帰属 (0xbadbc)、0xb7b1c 実バイト採取と検査 A/B 構造の確定。
- run 237〜238 (削除済): フロー中の解放は検査 A 合格、END 窓の [UCB+0x970] 解放も検査 A/B 合格 (ただし pad 発火は別対象だった)。
- run 239〜241 (削除済): エラー記録関数 0xb9134 の lr=0x419e7c14 と sl=偽 arr ヘッダ位置で失敗対象を単一同定。
- run 242〜246 (削除済): bridge5 系の失敗実測 (-319 / 停滞)。
- run 247 (削除済): セッション構造体の逆ポインタ ([UCB+0xa04]=session、session+4=UCB、handle=session-0x20) を採取。
- run 248〜249 (削除済): bridge6 の停滞実測と 0xb8c8c ラッパ構造の静的確定。
- run 250 (sd-jvm250、保持): bridge7 で -318 消滅を初測。
- run 251 (sd-jvm251、保持): (iii) 最終回帰 (無例外完遂)。証拠 jvm251_entier_result90.txt。

### 8.11.37 Entier 達成の独立再判定 (run 252、実施ラインとは独立の再判定ライン)

§8.11.36 の達成判定は実施ライン内の実測のみに基づいていたため、本節は実施者と独立に、報告書の記述と一次成果物だけを出発点として再現・照合したものである。

**再現方法 (独立側で新規に構築)**:
- 報告書 §8.11.36 と build_sd251.py の記述から構成を再構築した (build_sd252.py を新規作成): sd-jvm222.img の複製へ entierbridge7.dll (ディスク上の実物、md5 80c3bc75655257283cc47956dda53fbb で報告書記載と一致) を差し替え、旧結果ファイル2件を削除し、イメージ内の bridge バイト列と classes215/EntierTest39.class のバイト一致を独立側でも assert で確認した。新規イメージ sd-jvm252.img を使用し、保持構成 sd-jvm251.img には一切手を触れていない (結果ファイルの混入を避けるため)。
- 起動は run_jvm251.sh と同等の新規 run_jvm252.sh (タグと gdb ポートのみ変更、gdb スタブは待ち受けのみでデバッガクライアントは一切接続していない) による通常起動のみ。BP・メモリ書換え・QMP 操作は行っていない。
- ゲスト実行は他ライン (タッチ/ビルド) のゲストと直列化した (他ラインのゲストが全停止した窓で起動し、自ラインゲストは pidfile 経由で停止。他ラインのゲストには触れていない)。
- 結果は extract252.py (extract251.py の同等品) で SD イメージから直接読み出した。起動から約4分で RUN105_DONE まで完遂した。

**照合表 (§8.11.36 の報告項目 vs run 252 実測)**:

| 項目 | §8.11.36 報告 | run 252 実測 | 判定 |
|---|---|---|---|
| OPENDB dbId=0〜7 | 全 RC=0 | 全 RC=0 (8件) | 一致 |
| AUX (DB0〜7・BASE・PACHI) | 全 RC=0 | 全 RC=0 (10件) | 一致 |
| FETCH DB0〜7 (各3行) | 全 RC=0、WN=1048582/1048970/1048977 | 全 RC=0、WN 同一 (24件) | 一致 |
| FETCH_BASE (3行) | RC=0、WN 同一3件 | RC=0、WN=1048582/1048970/1048977 | 一致 |
| FETCH_PACHI (3行) | RC=0、WN=5/21/1435 | RC=0、WN=5/21/1435 | 一致 |
| DISCONNECT_OK | あり | あり | 一致 |
| END_RC | 0 (END_EXC -318 なし) | 0 | 一致 |
| 例外 (EXC) 出現 | 0件 | 0件 | 一致 |
| RC=0 の行数 | 50件 | 50件 | 一致 |
| RUN105_DONE | あり | あり | 一致 |
| 結果ファイル全体 | 1,394 bytes (jvm251_entier_result90.txt) | 1,394 bytes、本体がバイト単位で完全一致 (64行、CONNECT handle=0x10edb928 まで同一) | 一致 |
| ハートビート entier_hb105.txt | HB 0 | HB 0 | 一致 |

**判定: 再判定 — 達成を確認。** §8.11.36 の報告項目は全て (13項目中13項目) 独立再現と一致し、結果ファイルはバイト単位で同一だった。食い違い・条件付き事項はない。Entier ラインの最終目標「Mysaifu JVM + edjdb (Brain ゲスト上) で Java 側から FTS ヒット行を取得する」は、デバッガ介入ゼロの恒常構成 entierbridge7 で達成されていることを、実施ライン外の再判定として確認する。

- 証拠: work-jvm95/jvm252_entier_result90.txt (ポーリング時抽出)、work-jvm95/jvm252_final_extract.txt (ゲスト停止後の最終抽出、両者は同一内容)、work-jvm95/build_sd252.py、work-jvm95/run_jvm252.sh、work-jvm95/extract252.py、dynamic/jvm/jvm252-serial.log。
- 中間物 sd-jvm252.img と overlay-jvm252.qcow2 は削除した (build_sd252.py で再生成可能)。保持 SD は従来どおり33点 (sd-jvm251 を含む) で不変。
- pristine eMMC sha256 は開始時・終了時とも baseline 2987f8e99f934ef82c41f4cd66399f57e3dfba4321e54f47b0d766c1a7cae64f に一致。
