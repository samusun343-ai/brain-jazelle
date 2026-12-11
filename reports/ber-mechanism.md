# BER (Brain Exception Reporter) の仕組み — 2026-12-06

対象: Sgch/ber (https://github.com/Sgch/ber、MIT ライセンス)。
clone はサンドボックス内 `research/ber/`、HEAD は
`02ea04ad431a105f525f6c6f5efdf5fdf63606cc` (initial commit、
2026-04-12)。以下は全てこのソースの実読に基づく。ファイル名と
関数名で引用する。

## ユーザーの実機確認 (確定事実)

- ユーザーが 2026-12-06 に「berはAJ2で動いたよ」と述べた。
  **BER は PW-AJ2 で動作することがユーザーの実機で確認済み**である。
- ber の readme.md の動作確認済み機種は PW-G4200 / PW-G5300 /
  PW-SH1 で PW-AJ2 は載っていないが、上記の実機確認を優先する。

## 構成 (Makefile)

生成物は3つの exe と付属ファイル:

| ファイル | 中身 |
|---|---|
| AppMain.exe | main.c + installer.c + common.c (インストーラ/アンインストーラ) |
| BERDebugger.exe | debugger.c + common.c (JIT デバッガ本体) |
| BER.exe | viewer.c + common.c (ダンプ表示ビューア) |
| index.din / AppMain.cfg | 空ファイル (Makefile で touch) |

ビルドは CeGCC (brain-hackers/cegcc-build、Makefile の
`arm-mingw32ce-gcc`、`-mcpu=arm926ej-s -D_WIN32_WCE=0x600`、
リンク時 `--image-base=0x100000`)。

## 登録方式 (installer.c / main.c / common.h)

AppMain.exe はトグル動作: 起動時に
`HKLM\SOFTWARE\BER` の `Installed` (REG_DWORD) が 1 なら
アンインストール、そうでなければインストールを実行する (main.c)。

インストール (installer.c `Install()`) の手順:

1. `BERDebugger.exe` を `\Windows\BERDebugger.exe` へコピー
   (common.h `DEBUGGER_DST_PATH`)。
2. `BER.exe` を `\Windows\BER.exe` へコピー (`VIEWER_DST_PATH`)。
3. レジストリ `HKLM\SOFTWARE\BER` を作成し、
   `Installed`=1 (DWORD)、`ExceptionLogPath`=
   `"\Storage Card\BER\"` (REG_SZ、common.h `DEFAULT_LOG_PATH`)
   を書く。
4. **JIT デバッガの登録**: coredll から `GetProcAddress` で取得した
   `KernelLibIoControl` を
   `KernelLibIoControl((HANDLE)KMOD_CORE /* =1 */,
   IOCTL_KLIB_SETJITDBGRPATH /* =18 */,
   L"\Windows\BERDebugger.exe", 0, NULL, 0, NULL)`
   と呼ぶ (installer.c `SetJITDebuggerPath()`、定数は common.h)。
   成功すると「BER installed successfully.」のメッセージボックス。

つまり登録の本体はレジストリ値ではなく**カーネルへの IOCTL
(IOCTL_KLIB_SETJITDBGRPATH) による JIT デバッガパスの設定**であり、
レジストリは BER 自身の設定 (Installed / ExceptionLogPath) のみ。
この IOCTL で設定したパスがデバイス再起動を越えて保持されるかは、
ソースからは読み取れない (未確認。再起動後に BER が効かない場合は
AppMain.exe の再実行による再インストールが切り分けになる)。

## 例外発生時の経路 (debugger.c)

1. 未処理例外が発生すると、カーネルが登録済み JIT デバッガ
   (BERDebugger.exe) を、**フォルトしたプロセスの ID を
   `"0x%08x"` 形式の引数**として起動する (debugger.c `WinMain` が
   `0x` で始まる16進文字列を `swscanf` でプロセス ID に解析する)。
2. BERDebugger は `DebugActiveProcess(processId)` でアタッチし、
   `WaitForDebugEvent` のループ (タイムアウト 10ms) でデバッグ
   イベントを受け取る。**最初の `EXCEPTION_DEBUG_EVENT`** から
   `ExceptionRecord.ExceptionCode` と
   `ExceptionRecord.ExceptionAddress` を採取する
   (debugger.c `RunDebugger()`)。
3. フォルトしたスレッドのレジスタは、`OpenThread` (coredll から
   動的取得) + `GetThreadContext` (`CONTEXT_FULL`) で採取する。
4. 各イベントは `ContinueDebugEvent(..., DBG_EXCEPTION_NOT_HANDLED)`
   で継続され、イベントが途切れたらループを抜ける。
5. `OpenProcess` + `GetModuleFileName` でフォルトしたプロセスの
   イメージパスを取得する。
6. **ログファイルを先に書く** (debugger.c `WriteDumpToFile()`):
   保存先 (後述) に `yyyy-mm-dd_<PID 16進8桁>.log` を作り、
   `FormatDump` のテキストを UTF-16LE で書き出す。
7. その後ビューア `\Windows\BER.exe` を同じ引数で
   `ShellExecuteEx` 起動し、名前付きイベント
   `BERDumpReady_%08X` (common.h `EVENT_NAME_FMT`) で同期して、
   ウィンドウへ `WM_COPYDATA` (`dwData = 0xdeadbeef`、
   `BERExceptionContext_t` 構造体そのもの) を送って画面表示させる。
8. 最後にフォルトしたプロセスを `TerminateProcess(..., 1)` で
   終了させる。**フォルトしたプロセスは継続実行されない**
   (観測は1回きり、プロセスは終了する)。

ビューア (viewer.c) は受け取った構造体を `FormatDump` で整形して
全画面ウィンドウに表示するだけで、ログ保存には関与しない。
そのため、画面表示を待たなくてもログファイルは既に書かれている。

## ログの形式と保存先 (common.c `FormatDump()`)

保存先: レジストリ `HKLM\SOFTWARE\BER\ExceptionLogPath` (REG_SZ)。
既定値は `\Storage Card\BER\` (SD カードルートの `BER` フォルダ)。
debugger.c `GetExceptionLogPath()` が毎回レジストリを読み、
読めなければ既定値にフォールバックする。変更はこの値を書き換える
だけでよい (readme.md にも明記)。

ファイル名: `yyyy-mm-dd_<PID>.log` (日付 + プロセス ID)。
中身 (UTF-16LE テキスト) の項目:

```
BER - Brain Exception Reporter
==============================

Process: <フォルトした exe のフルパス>
PID: 0x........   TID: 0x........

Exception: 0x........ (<名前>)
Address:   0x........

---- Register Dump ----
R0 : ........   R1 : ........   R2 : ........   R3 : ........
R4 : ........   R5 : ........   R6 : ........   R7 : ........
R8 : ........   R9 : ........   R10: ........   R11: ........
R12: ........
SP : ........   LR : ........   PC : ........
PSR: ........
```

例外名は `GetExceptionName()` の表にあるコード
(EXCEPTION_ACCESS_VIOLATION / STACK_OVERFLOW /
ILLEGAL_INSTRUCTION / IN_PAGE_ERROR / INT_DIVIDE_BY_ZERO /
PRIV_INSTRUCTION / DATATYPE_MISALIGNMENT) のみ名前付きで、
それ以外は "Unknown" と出るが、**例外コードの数値は常に出る**。

なお BER 自身の動作エラーログは別系統で、`\Storage Card\BER\BER.log`
に追記される (common.c `AppendLog()`、common.h `ERROR_LOG_PATH`)。

## アンインストール (installer.c `Uninstall()`)

AppMain.exe を再実行すると (Installed=1 のため) アンインストール:

1. JIT デバッガパスを `\Windows\MyJITDebugger.exe`
   (common.h `ORIGINAL_JIT_PATH`) に戻す IOCTL を呼ぶ。
   **インストール前のパスは保存されておらず、復元先は固定**。
2. `\Windows\BERDebugger.exe` と `\Windows\BER.exe` を削除。
3. `HKLM\SOFTWARE\BER` キーを削除。
4. 「BER uninstalled successfully.」表示。

## 干渉の警告

readme.md に明記: 「`Selector` (Nexhawks氏) などの例外ハンドラを
システムに登録するアプリと干渉します」。JIT デバッガパスは
システムに1つだけなので、Selector 等と相互に上書きする関係にある
(installer.c の `SetJITDebuggerPath` は単一パスの設定のみを行う)。
BER を使う実験の前後では、Selector 等の登録状態が変わっていないか
注意が要る。

## 既定 debugger と再起動についてのユーザー説明 (2026-12-06)

ユーザーが述べた説明 (言葉のまま):

- 「jazelleはどうだか知らないけど、unhandled exception で OS
  ごと落ちるのは、そういう仕様の debugger が仕込まれてるからで、
  Selector とか起動しとくと落ちなくなります」

整理 (確定範囲はユーザーの説明の範囲まで):

- E3 系で未処理例外のたびにデバイスが再起動したのは、仕込まれて
  いる既定の debugger の仕様による、という説明である。
  BER のアンインストールが JIT パスを `\Windows\MyJITDebugger.exe`
  に戻す実装 (上記) は、この「仕込まれている debugger」の実体が
  既定の JIT デバッガであることと整合する。コミュニティ側の記録
  でも、Brain Wiki (wiki3.jp) に「落ちる場合、
  /Windows/MyJITDebugger.exe を適当な EXE で上書きすると、
  強制リセットの代わりに上書きした EXE が実行されます」とあり、
  既定の受け先の標準動作が強制リセットであると読める
  (出典: 作業リポジトリ repo/reports/selector-scalpel-notes.md §1)。
- Selector 等の例外ハンドラを起動/登録しておくと落ちなくなる、
  というのがユーザーの運用知識である。BER はこの登録型の経路を
  正規に差し替えるものであり、次フェーズ以降のフォルトを伴う
  実験は、**BER (または Selector 等の登録型例外ハンドラ) が
  登録されている状態で実行する**ことを前提条件とする。
- なお、この整理は E3 の内部経路 (こちらの VEH に配送されたか
  否か) を断定するものではない (reports/
  e3-v3-realdevice-results.md の追記と同じ線引き)。

## Scalpel による PA/VA マッピング確認 (今後の前提情報)

ユーザーが述べた実機情報 (2026-12-06、言葉のまま):

- 「物理アドレスと仮想アドレスのマッピングは Scalpel で
  見れます。(aj2で確認済み)」

今後のフェーズ (ハンドラ表の配置、JPR の指すアドレス、物理
メモリ観測) では、**PA/VA マッピングは Scalpel で確認でき、
PW-AJ2 で確認済み**であることを前提情報として使う。

Scalpel 本体についての出典 (repo/reports/
selector-scalpel-notes.md の記録):

- 作者は Nexhawks。配布ページは
  `http://at.nexhawks.net/sw/brain/scalpel.shtml`
  (「システムの状態を表示・操作するための開発者向けツール」。
  同ノート調査時点で at.nexhawks.net は到達不能)。
- Brain Hackers Scrapbox「Scalpelでダンプ」ページに使用法の
  記録がある (対象は Scalpel 1.31、VirMem / PhyMem の両空間を
  扱える)。https://scrapbox.io/brain-hackers/Scalpelでダンプ
- GitHub 上に Nexhawks 版 Scalpel の公開リポジトリ/ソースは
  同ノート調査では見つかっていない。本体入手は上記の配布経路
  (到達不能のため現時点ではコミュニティ経由) が前提になる。

## Jazelle 実験 (E2) への適用評価

E2 = 確定シーケンスで Jazelle へ進入し、進入後に起きる例外を
WinCE 側から観測する実験、という前提で評価する。

BER のログで取れるもの:

- 例外コード (数値。未定義命令・アクセス違反等はそのまま残る)
- 例外アドレス (`ExceptionAddress`)
- フォルト時点の汎用レジスタ全て (R0–R12、SP、LR、PC、PSR)
- フォルトしたプロセスのイメージパス、PID / TID

取れないもの (debugger.c / common.c の実装範囲から):

- `ExceptionRecord.ExceptionInformation[]`
  (データアボート時のアクセス種別 (読み/書き) と対象アドレス)。
  データアボートの観測では「どのアドレスへのアクセスで落ちたか」が
  BER ログ単体では分からない。
- `ExceptionFlags`、メモリダンプ、スタック内容。
- CP14 等のコプロセッサレジスタ (JIDR / JMCR 等の値は CONTEXT に
  含まれない)。
- 2回目以降の例外 (採取は最初の EXCEPTION_DEBUG_EVENT のみ)。
- 継続実行 (プロセスは TerminateProcess される)。

判定:

- 「進入後に例外が起きたか / どのアドレス (PC) で / どのコードで /
  その時の汎用レジスタは何だったか」の観測には**十分**。
  E2 の基本形 (最小バイトコードの実行結果をレジスタで確認する等)
  は、正常時は戻り値・レジスタをアプリ側ログで、異常時は BER
  ログで、と役割分担できる。
- v1–v3 の VEH プローブでは、フォルトしたケースで記録が何も
  残らずデバイス再起動に至った (reports/e3-v3-realdevice-results.md)。
  BER は例外時点でカーネルがデバッガを起動する経路であり、
  プロセス内ハンドラ (VEH) とは配送経路が異なる。ユーザー実機で
  BER が AJ2 で動作確認済みである以上、**現時点で「WinCE 側から
  例外を捕まえる」実績のある唯一の経路**がこれである。
  ただし Jazelle 起因の例外で BER が起動するか自体は未実測であり、
  次フェーズの最小フォルトアプリでまず通常のフォルト (ヌル読み /
  UDF) で捕捉を確認してから E2 に進むのが順序である。
- データアボートの対象アドレスが要る実験では、BER ログだけでは
  不足する。アプリ側で「フォルト直前の対象アドレスをレジスタや
  自前マーカーに残す」設計で補う必要がある。


## 追記 (2026-12-06、ユーザーの言葉と前提の訂正)

- ユーザー: 「berは手元にないよ」— ユーザーは BER のバイナリを
  手元に持っていない。「AJ2 で動いた」は動作実績の話であり現物は
  無い。このため BER のビルドが必要になり、フェーズ10で
  brain-hackers/cegcc-build の CeGCC により原典無改造でビルドした
  (reports/ber-build.md)。
- ユーザー: 「再起動後は維持されないから (そもそも再起動後は多分
  維持されないのでは? / わからんけど)」— BER の JIT 登録は再起動
  後は維持されない、というユーザーの認識。本人の留保 (「多分」
  「わからんけど」) つきのまま記録する。実務上の前提としては
  「再起動したら BER のインストールからやり直す」とし、実験は
  再起動を挟まずに BER 登録 → BerFault 実行の順で進める。
