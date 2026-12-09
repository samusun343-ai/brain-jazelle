# Selector / Scalpel 調査ノート (2026-12-04)

> **位置づけ注記 (2026-12-09)**: 本書は旧ラインの調査ノートであり、本文は当時の記録のまま残してある。Selector / Scalpel の運用知識と、DCP / PXP の物理アドレス取得運用の根拠資料。現行の DCP / OCRAM 仕様は `specs/dcp-spec.md` / `specs/ocram-spec.md`、Jazelle 仕様の正本は `specs/latest/jazelle-scrapbox-fixed.txt` による。

ユーザー提供の実機環境知識 (2026-12-04):

- 「unhandled exception で OS ごと落ちるのは、そういう仕様の debugger が
  仕込まれているからで、Selector とか起動しとくと落ちなくなる」
- 「物理アドレスと仮想アドレスのマッピングは Scalpel で見れます」

本ノートは、この2件を Web の公開資料で裏付け・具体化し、既存ライン
(Jazelle J-U / DCP / PXP) へ組み込むための調査記録である。他人の未検証
情報は仮説として扱い、出所を明記する。見つからなかった点は明記する。

## 1. Selector

### 公開資料で確認できたこと

- **作者は NexHawks**。Brain 用ソフトウェア一覧 (atwiki「Brainで動作する
  ソフトウェアの判別方法」) に、Scalpel と並んで掲載されている:
  - Scalpel — Nexhawks、`http://at.nexhawks.net/sw/brain/scalpel.shtml`
    —「システムの状態を表示・操作するための開発者向けツール」
  - Selector — Nexhawks、`http://at.nexhawks.net/sw/brain/selector.shtml`
    —「ウィンドウを切り替えるためのアプリケーション」
  (配布元 at.nexhawks.net は本調査時点で到達不能。本文は取得できなかった)
- Brain Wiki (wiki3.jp)「タスク管理」ページの説明: 「Selector — ウィンドウ
  を切り替えるためのアプリで、アプリランチャーとして使用することもでき
  ます。また、対応機種では Extended モードでキーボードにない数字や記号
  の入力と音量変更ができます」
- 旧 Brain Wiki (atwiki) の起動方法ページ: 「Selector (NexHawks氏作成)
  Selector-0.32.zip」がタスク管理アプリの候補として TestCE / ceOpener /
  TaskSwitcher と並べて推奨されている。Q&A では「SDカードではなく内蔵
  メモリ (NAND3) にアプリを入れたい or Brain自体をSDカードリーダライタ
  として使いたい → Nexhawks氏のSelector か Knatech氏のUSB Storage」と
  いう用途も記録されている。
- 5ch 過去ログ (SHARP BrainのWindows CEを活用する Part6) でも
  「TaskSwitcherとSelectorはVerUpで新型に対応」と言及があるのみ。

### 見つからなかったこと

- **Selector が debugger として例外を捕捉する、あるいは例外で OS が落ち
  なくなる、という公開記述は見つからなかった。** 公開資料上の Selector
  は一貫して「ウィンドウ切替/ランチャー」アプリである。
- したがって、ユーザーの言う「Selector とか起動しとくと落ちなくなる」
  の機構は公開資料では裏付けが取れていない (仮説として扱う)。候補:
  (a) Selector 自体が後述の JIT デバッガ経路に何らかの形で関与している、
  (b) 「Selector とか」の "とか" に、例外時に起動される側のアプリを差し
  替える運用が含まれている、(c) 常駐アプリがいることで例外処理パス
  (ウィンドウ/フォーカス状態等) が変わる。切り分けは実機でのみ可能。

### 「仕込まれている debugger」の実体候補: MyJITDebugger.exe

- Brain Wiki (wiki3.jp)「起動しないCEアプリを動くようにする」§「落ちる・
  フリーズする」に明文がある:
  > 「落ちる場合、/Windows/MyJITDebugger.exe を適当な EXE で上書きする
  > と、強制リセットの代わりに上書きした EXE が実行されます。その状態
  > で Scalpel のログを見ると、手掛かりとなる情報が出力されているかも
  > しれません」
- つまりこの機体群では、未処理例外の受け先として **MyJITDebugger.exe**
  (WinCE の JIT デバッガ登録先) が仕込まれており、その標準動作が強制
  リセットである、と読める。これはユーザーの言う「そういう仕様の
  debugger が仕込まれている」と整合する。
- Jazelle ラインで観測してきた「設定レジスタ読取り → 実機再起動」も、
  未定義命令例外 → unhandled → MyJITDebugger (強制リセット) という経路
  で説明できる (これまで「未定義命令例外がプロセス終了では済まず再起動
  する」と記録してきた現象の内訳候補)。
- なお本プロジェクトのキャンペーン W では「未処理ネイティブ例外が
  プロセスを殺さずスレッドを例外ホールドに残す」挙動も観測されている。
  例外の種類・発生文脈で経路が違う可能性があり、一括りにはしない。

## 2. Scalpel

### 公開資料で確認できたこと

- **作者は NexHawks**、「システムの状態を表示・操作するための開発者
  向けツール」(atwiki のソフトウェア一覧、上記)。
- Brain Wiki (wiki3.jp) の「開発者用ツール」ページに掲載されている
  (トップページの最近更新一覧にも同ページが現れる)。
- Brain Hackers の Scrapbox (scrapbox.io/brain-hackers) トップには
  「Scalpelでダンプ」というページが、COREDLL.DLL 抽出や CeGCC の経緯と
  並ぶ項目としてリンクされている (メモリ/システムのダンプ用途)。
- 同 Scrapbox の PW-GC610 ページでは、NOR Flash の容量判定が
  「*Scalpelより」と出典付きで記録されており、物理メモリ構成の確認に
  使われた実績がある。
- 上記のとおり、例外で落ちた際の手掛かりは「Scalpel のログ」に出ると
  Brain Wiki が案内している (例外発生時のシステム状態の記録先として
  Scalpel が想定されている)。

### 見つからなかったこと

- **PA/VA マッピング表示の具体的な操作手順・表示粒度 (ページ単位か、
  対象プロセスの選び方、実行中プロセスのメモリを見られるか) を記した
  公開資料は見つからなかった。** 配布元 (at.nexhawks.net) が到達不能で
  本体の説明ページが読めず、Scrapbox の「Scalpelでダンプ」ページ本文も
  検索経由では取得できなかった。
- ユーザーの「物理アドレスと仮想アドレスのマッピングは Scalpel で
  見れる」は、「システムの状態を表示・操作する開発者向けツール」
  「ダンプ用途」「物理メモリ構成の判定に使用」という公開情報と矛盾は
  しないが、粒度等の詳細は実機で確認する前提で設計する (本ノートに
  基づく DCP/PXP 側の設計は、PA がページ単位で得られる想定 + 識別
  パターンによる照合で粒度不明を吸収する形にしてある)。

## 3. 既存ラインへの含意 (設計判断)

1. **Jazelle (J-U)**: 「読取り = 再起動」の経路が unhandled 例外 → JIT
   デバッガ (強制リセット) なら、例外を自前で捕捉できれば読取り試行が
   生存可能になる可能性がある。捕捉層は2段構えにする:
   (a) プローブ自身の VEH (AddVectoredExceptionHandler、coredll 序数
   2546 は J-B ラインで実機台帳確認済み) で例外を捕捉し、フォルト命令
   を読み飛ばして継続する、(b) それでも unhandled になった場合の受け
   先として、ユーザーの運用 (Selector 等の常駐 / JIT デバッガ経路の
   差し替え) を前提条件とする。U2 は (a) の自己テスト (無害な UDF 命令
   での捕捉確認) を通過した場合にのみ JMCR 読取りへ進む段階設計とし、
   Selector 等なしでは絶対に実行しない。
   なお、読取り命令自体が例外を出す以上、例外ハンドラ経由でも
   **読み取り値そのものは得られない** (デスティネーションレジスタに
   値は入らない)。U2 で得られるのは「例外の捕捉可能性と例外コード」
   「OS が落ちずに継続できるか」であって、JMCR の読み戻し値ではない。
   値の確認は従来どおり書込みの副作用 (BXJ 挙動) で見るしかない。
2. **DCP/PXP**: Scalpel で自プロセスのバッファの PA が引けるなら、
   LockPages 全滅で到達限界とした「通常 RAM の PA 取得」が運用で
   回避できる。ヘルパーアプリ (PaHelper) が VA と識別パターンを提示
   して生存し続け、ユーザーが Scalpel で引いた PA を入力ファイルで
   渡すと、非キャッシュ別名 (M3) でのパターン照合で PA を検証して
   から DCP ジョブで照合する設計にした (work-dcp/PROBE-DCP.md の
   Scalpel 節)。LockPages の PFN スケーリングについても、同じ PA が
   分かれば PFN との対応 (<<8 の CE 規約か等) を後から照合できる
   (ただし LockPages 自体が失敗する原因の解明にはならない)。

## 出所一覧

- atwiki「Brainで動作するソフトウェアの判別方法」(ソフトウェア一覧:
  Scalpel / Selector の作者・説明・URL)
  https://atwiki.jp/wiki/Brain%E3%81%A7%E5%8B%95%E4%BD%9C%E3%81%99%E3%82%8B%E3%82%BD%E3%83%95%E3%83%88%E3%81%AE%E5%88%A4%E5%88%A5%E6%96%B9%E6%B3%95
- wiki3.jp Brain Wiki「タスク管理」(Selector の説明)
  https://wiki3.jp/brain/page/93
- wiki3.jp Brain Wiki「起動しないCEアプリを動くようにする」
  (MyJITDebugger.exe 上書きと Scalpel のログ)
  https://wiki3.jp/brain/page/115
- scrapbox.io/brain-hackers トップ (「Scalpelでダンプ」へのリンク)
  https://scrapbox.io/brain-hackers/
- scrapbox.io/brain-hackers PW-GC610 (「Scalpelより」の物理情報判定)
  https://scrapbox.io/brain-hackers/PW-GC610
- at.nexhawks.net の Scalpel / Selector 本体ページは到達不能で未読。

---

## 追記 (2026-12-04、調査継続: Scalpel の画面と操作手順)

前回「Scrapbox の『Scalpelでダンプ』ページ本文は検索経由では取得でき
なかった」とした点は、今回ページ本文を直接取得して解消した。

### Brain Hackers Scrapbox「Scalpelでダンプ」ページの内容 (取得済み)

出所: https://scrapbox.io/brain-hackers/Scalpel%E3%81%A7%E3%83%80%E3%83%B3%E3%83%97

- 対象バージョンは **Scalpel 1.31**。
- 起動すると Disclaimer (免責事項) ダイアログが出て、OK で閉じる。
- **メモリリージョンの切替**: 画面上部に `[VirMem]` と表示されており、
  そこをタップして `PhyMem` をタップすると**物理メモリ領域**を参照
  できる。仮想メモリ領域を対象にする場合はこの工程を飛ばす (つまり
  既定は VirMem=仮想メモリ表示で、アドレスを入れて内容を参照する
  メモリエディタ画面が本体)。
- **ベースアドレス指定**: 画面上部の `Address:[0......][H]` をタップ
  するとアドレス入力画面が出て、テンキーで先頭アドレスを入力し OK を
  押すと、そのアドレスの内容が画面中央のエディタに表示される
  (`[H]` は 16進/10進表記の切替)。
- **ダンプ**: 画面下部の `[Dump]` をタップするとダイアログが出て、
  File Name と Max Size (バイト数) を入力して `[Dump]` を押すと
  「**** bytes were written.」と表示される。ダンプしたデータは
  Scalpel の AppMain.exe と同じフォルダに作られる `Dumps` フォルダ
  に保存される。

### この手順から分かること・分からないこと

- 分かること: Scalpel は VirMem / PhyMem の両空間を同じエディタ画面
  で切り替えて参照でき、任意のベースアドレスから内容表示とファイル
  へのダンプができる。したがって「PA/VA マッピングが見れる」という
  ユーザーの一次情報の運用形は、(a) VirMem で VA の内容を確認し、
  (b) PhyMem で物理側の内容と突き合わせる、という形が最低限成立
  する。PaHelper の識別パターンは PhyMem 側で目視/ダンプ照合できる
  よう、特徴的なマジック + 連番ワードで設計した (work-dcp/pa_helper.c)。
- 分からないこと (引き続き公開資料に無し):
  - VirMem 表示が「どのプロセスの仮想空間か」(Scalpel 自身の空間か、
    システム全体/他プロセスの空間へアクセスできるのか) の明記。
  - エディタ内に文字列/バイト列の検索機能があるか。
  - VirMem 側で VA→PA の対応そのものを表示する画面があるか
    (ページの記述はアドレス入力→内容表示までで、対応表の表示には
    言及していない)。
  - いずれも実機で PaHelper を動かしながらの確認事項として残す。
- GitHub 上に NexHawks 版 Scalpel の公開リポジトリ/ソースは見つから
  なかった (同名の別ツールのみ)。配布元 at.nexhawks.net は到達不能、
  Web Archive 経由の本体ページ取得もアクセス拒否で未読のまま。

### 出所 (追記分)

- scrapbox.io/brain-hackers「Scalpelでダンプ」(本文取得済み)
  https://scrapbox.io/brain-hackers/Scalpel%E3%81%A7%E3%83%80%E3%83%B3%E3%83%97

---

## 追記 (2026-12-04、ユーザー訂正)

「Selector 等を起動しておくと unhandled exception で OS が落ちなくなる」は、ユーザーがコミュニティから直接聞いて説明された内容である (一次情報)。本ノートの「公開資料では裏付けが取れず仮説として記録」という扱いは、この出所を踏まえて「公開資料には現れないが、コミュニティの直接説明に基づく確度の高い運用知識」に改める。公開記述が見つからなかったことは反証にはならない。

---

## 4. 調査継続 (2026-12-04 第2弾): MyJITDebugger の仕組みと Selector 関与経路の仮説

### 4.1 WinCE の JIT デバッグ機構 (Microsoft 公式資料)

出所: Microsoft Learn「DebugActiveProcess (Windows CE 3.0)」Remarks
https://learn.microsoft.com/en-us/previous-versions/ms939422(v=msdn.10)

- Windows CE 2.0 以降、JIT デバッグを標準搭載。JIT デバッガは
  **レジストリ HKEY_LOCAL_MACHINE\Debug の文字列値 "JITDebugger"** に
  デバッガの名前を置いて登録する。登録を有効化するには **ウォーム
  リセットが必要**。
- **CE の JIT は first-chance 例外ハンドラ**である (NT の JIT は
  second-chance。この違いが重要: CE では例外が発生した時点で、
  プロセス側にデバッガがアタッチされていなければ JIT デバッガが
  起動される)。
- JIT デバッガが起動されるとき、**デバッグ対象プロセスの PID が
  コマンドラインで渡される**。例外情報・レジスタの受け渡しはここ
  では起きない。
- デバッガ側 EXE はその PID に対して DebugActiveProcess を呼ぶ。
  システムは対象プロセスの全スレッドをサスペンドし、
  CREATE_PROCESS_DEBUG_EVENT / CREATE_THREAD_DEBUG_EVENT /
  LOAD_DLL_DEBUG_EVENT を送り、第一スレッドにブレークポイントを
  仕掛けて再開させる。再開直後に EXCEPTION_DEBUG_EVENT が届き、
  その中の EXCEPTION_DEBUG_INFO (例外コード・例外アドレス等) と、
  GetThreadContext で得るスレッドコンテキスト (全レジスタ) が、
  デバッガ側が例外について知る全情報になる。
  → つまり「レジスタや例外情報がデバッガ側 EXE にどう渡るか」の
  答えは: PID はコマンドライン、例外レコードとレジスタは
  DebugActiveProcess 後のデバッグイベント経由、の2段である。
- 補足: NT 系の UnhandledExceptionFilter は MSDN ミラー
  (techshelps.github.io の UnhandledExceptionFilter 文書) で
  「Windows CE: Unsupported」と明記されている。CE アプリは
  NT 流の最上位フィルタに頼れず、未処理例外の行き先は
  カーネルと JIT デバッガ側で決まる。

### 4.2 Brain での対応付け (推論を含む)

- Brain Wiki の「/Windows/MyJITDebugger.exe を適当な EXE で
  上書きすると、強制リセットの代わりに上書きした EXE が実行
  される」は、HKLM\Debug\JITDebugger が \Windows\MyJITDebugger.exe
  を指していることと整合する [推論: レジストリ値そのものの実機
  確認は未実施]。ファイルを差し替えればレジストリを触らずに
  JIT デバッガを差し替えられる、というのがコミュニティ運用の
  実体とみられる。
- 標準の MyJITDebugger.exe の動作が「強制リセット」であることは
  Brain Wiki の文面とユーザーのコミュニティ一次情報の双方と
  整合する。なぜリセットする設計なのか (デバッガ不在時の安全策
  としての OEM 実装) は公開資料には無い。
- したがって Jazelle ラインの「設定レジスタ読取り → 再起動」は、
  未定義命令例外 → (first-chance) JIT 起動 → MyJITDebugger の
  強制リセット、という経路でほぼ説明が付く。例外そのものは
  プロセス1つの未定義命令例外にすぎず、OS が落ちるのは
  JIT デバッガ側の仕様である、という整理になる。

### 4.3 Scalpel のログ機能について (追加で分かったこと)

- Scrapbox の PW-A9300 ページには「scalpel によるレジスタダンプ
  により調べた」という記述があり、Scalpel には **レジスタ/
  システム状態のダンプ機能** があることが分かる (ハードウェア
  解析用途での使用実績)。PW-GC610 の物理メモリ構成判定の出典
  「Scalpelより」も同系統の機能とみられる。
  出所: https://scrapbox.io/brain-hackers/PW-A9300
- Brain Wiki の案内 (落ちた場合は MyJITDebugger を差し替えた
  状態で「Scalpel のログ」を見る) と合わせると、Scalpel は
  システム状態の **ログ (記録) 機能** を持ち、例外発生前後の
  状態がそこに残る運用が想定されている。
- **見つからなかったこと**: Scalpel のログの保存先・形式・
  記録条件を記した公開資料は今回も見つからなかった。ログに
  例外コードやレジスタがどの粒度で残るかは実機で確認する
  しかない (段階1テストの README に「実行後は Scalpel の
  ログも回収対象」と明記した)。

### 4.4 Selector が常駐時に例外へ関与し得る経路 (仮説整理)

公開資料上 Selector はウィンドウ切替/ランチャーであり、例外
捕捉の記述は無い。コミュニティ一次情報 (「Selector とか起動
しとくと落ちなくなる」) を前提に、関与経路の仮説を確度順に
並べる。いずれも仮説であり、切り分けは段階1テスト (JzExcTest)
と実機観察で行う。

- **H1 (差し替え先仮説)**: コミュニティ運用では Selector (等)
  が MyJITDebugger の差し替え先、または差し替えとセットで
  使われている。ランチャーは「起動されて前面に出るだけ」の
  EXE なので、強制リセットの代わりに実行される EXE として
  自然である。「Selector とか」の "とか" はこの種の常駐/
  ランチャー EXE 一般を指す、と読む。この仮説では、Selector
  を普通に起動しただけでは効かず、JIT 経路の差し替えが本質。
- **H2 (レジストリ自己登録仮説)**: Selector の起動時に
  HKLM\Debug\JITDebugger を自分 (または相方 EXE) へ向ける
  書き換えを行っている。実機で Selector 起動前後のレジストリ
  値を読めば切り分け可能 (レジストリ読み取りは安全)。
- **H3 (GWES 状態仮説)**: Selector 常駐 (前面ウィンドウ所有、
  Extended モードのキーフック等) により GWES 側の状態が
  変わり、例外のエスカレーション経路 (エラーダイアログや
  シェル経由のリセット要求) の挙動が変わる。機構としては
  弱いが、H1/H2 が否定された場合の候補。
- **H4 (単なる常駐効果)**: 任意の常駐プロセスがいることで
  プロセススロットやメモリ条件が変わる。最も非特異的で
  可能性は低い。

段階1 (JzExcTest) の判定との対応: Selector 常駐のみで生存
すれば H2/H3/H4 の側、生存せず MyJITDebugger 差し替えでのみ
生存すれば H1 が支持される。

### 4.5 出所一覧 (第2弾で追加)

- Microsoft Learn, DebugActiveProcess (Windows CE 3.0) —
  JITDebugger レジストリ、first-chance 性質、PID のコマンド
  ライン受け渡し、デバッグイベントの流れ
  https://learn.microsoft.com/en-us/previous-versions/ms939422(v=msdn.10)
- MSDN ミラー (techshelps.github.io), UnhandledExceptionFilter —
  Windows CE: Unsupported の明記
  https://techshelps.github.io/MSDN/WINBASE/devdoc/live/pdwbase/structex_9gky.htm
- Scrapbox Brain Hackers, PW-A9300 — scalpel によるレジスタ
  ダンプの使用実績
  https://scrapbox.io/brain-hackers/PW-A9300
- wiki3.jp Brain Wiki「起動しないCEアプリを動くようにする」
  (第1弾で収録済み) — MyJITDebugger.exe 上書きと Scalpel の
  ログへの案内
  https://wiki3.jp/brain/page/115
