# DCP/PXP/OCRAM 物理メモリマップ可否プローブ (2026-11-30 構築、2026-12-01 実機実測完了)

## 目的

Brain (ED-AJ2 / WinCE / i.MX28) のファームウェア未使用ブロック DCP・PXP と、ブート後未使用の OCRAM を自作アプリから使えるかは、「ユーザモードから物理メモリをマップできるか」で決まる。本プローブはその可否と、通る経路を実機で判定する。

事前調査で判明した前提 (静的証拠):

- **この機体の coredll は MmMapIoSpace を輸出していない**。モジュールメモリ像から復元した coredll 輸出台帳 (work-avian-jazelle/ce-jb/def/coredll.def、1796 行) に Mm 系の項目が皆無。したがって第1経路は解決段階で失敗する見込みで、その記録自体が判定の一部。
- 代替経路の材料は揃っている: VirtualAlloc @524 / VirtualCopy @560 は pe-link47 の種表にあり輸入可能。さらに Brain 解析ラインが本機実機で実働を確認済みの経路として、SharpLib.dll の休眠輸出 EdMmMapIoSpace (@103、実体は VMCopy ドライバ IOCTL 0x80002007 → 呼出プロセスへ PAGE_READWRITE で VirtualCopy) がある (wince-imgs 報告書 hidden-diagapp.md)。

## 設計

試行順 (ターゲットごとに独立に試し、成否と経路番号を記録):

| 経路 | 手段 | 備考 |
|---|---|---|
| M1 | coredll MmMapIoSpace (GetModuleHandleW + GetProcAddressA で実行時解決) | 輸出台帳に無いため NOT_EXPORTED 見込み |
| M2 | VirtualAlloc(MEM_RESERVE) + VirtualCopy(PAGE_PHYSICAL \| PAGE_READWRITE \| PAGE_NOCACHE)、物理アドレスは >>8 で渡す CE 規約 | 輸入は種表で解決 |
| M3 | SharpLib.dll EdMmMapIoSpace (LoadLibraryW + GetProcAddressA) | 本機で実働確認済みの VMCopy 経由 |

ターゲット (すべてマップ長はページ単位):

| 対象 | 物理アドレス | 長さ | アクセス |
|---|---|---|---|
| DCP | 0x80028000 | 0x1000 | 読み取りのみ: CTRL (+0x000)、STAT (+0x010)、CAPABILITY0 (+0x030)、CAPABILITY1 (+0x040) の生値 |
| PXP | 0x8002A000 | 0x1000 | 読み取りのみ: CTRL (+0x000)、VERSION 相当候補 (+0x0F0、レジスタブロック末尾側) |
| OCRAM | 0x00000000 | 0x20000 (128KB) | 読み取り + 末尾 64 バイトのみ可逆テスト (原値保存→パターン書込み→読み戻し照合→原値復元→照合) |

安全設計: DCP/PXP レジスタへの書込みは一切なし。唯一の書込みは OCRAM 末尾 64 バイトの可逆テスト。各試行・各レジスタ読み取りの直前に開始マーカーを結果ファイルへ書いて flush する (落ちても最後の `step:` 行が到達点を示す)。結果ファイルは `\Storage Card\dcpprobe.txt` (代替 `\dcpprobe.txt`)、逐次書出し。

MmMapIoSpace の呼出し規約: 第1引数は 64 ビット PHYSICAL_ADDRESS のため、関数ポインタ型を `(unsigned long long, U32, U32)` とし AAPCS の r0:r1 配置に合わせた。

## ビルド値

- 構築基盤: work-jazelle と同じ流儀 (clang-19 → ld.lld-19 -r → pe-link47.py `--entry ce_entry`、AppMain.blr は tools/blr_build.py)。
- exe: `out/dcpprobe.exe` = パッケージ内 `アプリ/DcpProbe/AppMain.exe`、**9,728 バイト、sha256 `1b9dc3c131f4b76884dcb04d311af3cf756b671c9ca2209d08537bd988909575`**
- 輸入: **coredll のみ 12 件** (CreateFileW, WriteFile, FlushFileBuffers, CloseHandle, ExitThread, GetModuleHandleW, GetProcAddressA, LoadLibraryW, VirtualAlloc, VirtualFree, VirtualCopy, GetLastError)
- **AppMain.blr verify: True**
- 配布 zip: `work-dcp/dcpprobe.zip`、**5,423 バイト、sha256 `3c25e74728feae6d117d29ceae36385207799ededb56f22fdea5bdb26ddcbb43`** (内容: アプリ/DcpProbe/{AppMain.exe, AppMain.blr, index.din} + README-dcpprobe.txt)
- ソース: `probe_dcp.c`、`jz_log.h` (Jazelle プローブ群と共用)、`build_probe_dcp.sh`、`README-dcpprobe.txt`

## 実機手順

1. zip の「アプリ」フォルダを SD へコピーし、追加アプリ一覧から DcpProbe を起動。
2. 終了後、SD 直下の `dcpprobe.txt` を回収する。固まった場合は数分待ってリセットし、そのままのファイルを回収 (最後の `step:` 行が停止点)。
3. 判定: 各ターゲットの `*_method=` が通った経路 (1/2/3)、`map=ALL_FAILED` なら全経路不通。DCP/PXP はレジスタ生値が読めていれば存在と疎通が確定。OCRAM は `OCRAM_write_test_ok=` / `OCRAM_restore_ok=` で読み書きと復元を確認。

**実機実行済み (2026-12-01)。** 結果は次節。

## 実測結果 (2026-12-01、実機 ED-AJ2、完走)

結果ファイル `work-dcp/dcpprobe.txt` は最終行 `DCPPROBE DONE` まで到達した (全ステップ完走、ハング・リブートなし)。

### 経路判定 (3 ターゲット共通)

| 経路 | 結果 |
|---|---|
| M1: coredll MmMapIoSpace | **NOT_EXPORTED** (実行時解決でも MmMapIoSpace=0x00000000、MmUnmapIoSpace=0x00000000。静的台帳の予測どおり、この機体の coredll が MmMapIoSpace を輸出していないことが実機でも確定) |
| M2: VirtualAlloc + VirtualCopy | **失敗** (VirtualAlloc は成功するが VirtualCopy が ok=0、gle=0x00000032。3 ターゲットとも同一) |
| M3: SharpLib EdMmMapIoSpace | **成功** (DCP/PXP/OCRAM の 3 件とも `method=3`) |

### DCP (物理 0x80028000、method=3、読み取りのみ)

- CTRL (+0x000) = `0x30c00000`
- STAT (+0x010) = `0x10000008`
- CAPABILITY0 (+0x030) = `0x00000404` (生値のまま記録。フィールド解釈はしない)
- CAPABILITY1 (+0x040) = `0x00070001`
  - Linux メインライン `drivers/crypto/mxs-dcp.c` の定義 (CAPABILITY1 は +0x40、AES128 が bit0、SHA の選択が bits16〜) と整合する範囲では、bit0=1 で **AES-128 有効**、SHA フィールドは `0b111` で **SHA-1/SHA-256 の文書化された値を含む**形である。それ以上のフィールド解釈は i.MX28 RM の裏取りなしに断定しない。

### PXP (物理 0x8002A000、method=3、読み取りのみ)

- CTRL (+0x000) = `0x000ca146`
- VERSION 候補 (+0x0F0) = `0x079b076c` — バージョンらしい値ではない。この世代の PXP にバージョン レジスタが無い、または別オフセットにある可能性があり、**未確定**として記録する。

### OCRAM (物理 0x00000000、128KB、method=3)

- マップ成功。first word (+0x0) = `0x0000014f`、+0x10000 のワード = `0x00000000`
- 末尾 64 バイトの可逆テスト: **書込みテスト ok=1、原値復元 ok=1** (原値先頭ワード `0xe0702a45`、末尾ワード `0xfff00c1a` を保存→パターン書込み→照合→復元→再照合まで一致)

### 結論

**ユーザモードの自作アプリから M3 経路 (SharpLib EdMmMapIoSpace / VMCopy ドライバ IOCTL) で DCP・PXP・OCRAM のレジスタへ到達できることが実機で確定した。** 標準的な M1 (coredll MmMapIoSpace) は輸出自体が無く、M2 (VirtualCopy の PAGE_PHYSICAL) は gle=0x32 で不通だった。

一方、**第二の関門 — DCP/PXP へ DMA ジョブを渡すためのバッファの物理アドレス取得 (およびキャッシュ整合) — は未検証のまま残る**。今回確定したのはレジスタ到達までで、DCP の暗号ジョブ実行や PXP の描画ジョブ実行そのものはまだ実証していない。

---

## プローブ第2弾: 物理アドレス取得 + DCP SHA-256 ジョブ (2026-12-01 構築、実機判定待ち)

第1弾で残った「第二の関門」— DMA バッファの物理アドレス取得 — を判定し、通れば同一パッケージ内で DCP の実ジョブまで自動継続する。ユーザーの「順に続けて」指示による継続の第3弾。

### フェーズ1の候補機構 (静的調査済み)

| 候補 | 調査結果 |
|---|---|
| (a) coredll LockPages | **台帳に存在する**。復元台帳 coredll.def に `LockPages @1161` / `UnlockPages @1162` (他に VirtualCopyEx @2565、VirtualAllocCopyEx @2566、CeVirtualSharedAlloc @1812)。MmMapIoSpace と違い輸出されているため、本命。実行時解決 (GetModuleHandleW + GetProcAddressA) で呼ぶ |
| (b) SharpLib.dll の Ed* 輸出 | 輸出センサス (work-jvmown/build/sbinc/sharplib.h) でメモリ系は EdVirtualCopy @102 / EdMmMapIoSpace @103 / EdMmUnmapIoSpace @104 のみ。**VA→PA 変換に使える輸出は無い**。EdVirtualCopy は名前のみで署名不明のため呼ばない (記録のみ) |
| (c) VMCopy ドライバの他 IOCTL | 既知コードは 0x80002007 (PA→VA マップ、EdMmMapIoSpace の実体そのもの) と 0x8000223F / 0x80002243 (サブ MCU 共有状態の読取り、hidden-diagapp.md)。**VA→PA のコードは知られていない** (記録のみ) |

### フェーズ1の検証方法 (推測で進めないための設計)

1. 2 ページ (8 KiB) のユーザバッファを確保し、既知パターン (ページ0: `0xA5A50000|i`、ページ1: `0x5A5A0000|i`) をキャッシュ付き VA 経由で書く。
2. 512 KiB のスクラッチを読み書きしてデータキャッシュ (16 KiB) から自ページを追い出す (キャッシュ上のコピーと DRAM の不一致による誤判定を防ぐ)。
3. LockPages(buf, 8192, pfn, READ|WRITE=0x30) を呼び、PFN 配列 (先行2件 + センチネル) と pfn[1]-pfn[0] の差分を記録する。
4. 候補スケーリング PA = PFN<<8 (CE の VirtualCopy >>8 規約が本命)、PFN<<12 (4 KiB ページ単位)、PFN<<0 の順に、M3 (EdMmMapIoSpace、非キャッシュ) で張り直し、両ページ分のパターン照合が完全一致したものを「検証済み PA」とする。どのスケーリングも一致しなければフェーズ1失敗として記録し、フェーズ2は実行しない。
5. 逆方向チェック (別名経由でパターン B を書き、追い出し後にキャッシュ付き VA で読み戻す) も記録する。

### フェーズ2 (フェーズ1 PASS の場合のみ自動継続)

検証済みページ0内に、記述子・データの全てを **非キャッシュ別名経由でのみ** 配置し、キャッシュ一貫性の問題を回避する:

| オフセット | 内容 |
|---|---|
| +0x000 | DCP 記述子 (8 ワード) |
| +0x040 | コンテキスト領域 (256 バイト、ゼロ初期化。CONTEXT レジスタに設定) |
| +0x200 | 入力 "abc" (3 バイト) |
| +0x300 | ダイジェスト出力 (64 バイト、0xAA センチネル初期化) |

レジスタ配置と記述子形式は Linux メインライン `drivers/crypto/mxs-dcp.c` に従う: CTRL 0x00、STAT 0x10、STAT_CLR 0x18、CHANNELCTRL 0x20、CAPABILITY1 0x40、CONTEXT 0x50、CH0_CMDPTR 0x100、CH0_SEMA 0x110、CH0_STAT 0x120、CH0_STAT_CLR 0x128。記述子は next=0、control0 = INTERRUPT(1<<0) | DECR_SEMAPHORE(1<<1) | ENABLE_HASH(1<<6) | HASH_INIT(1<<12) | HASH_TERM(1<<13) = 0x3043、control1 = HASH_SELECT_SHA256 (2<<16)、source = 入力 PA、destination = 0、size = 3、payload = ダイジェスト PA、status = 0xDEADBEEF (完了検出用センチネル)。投入手順は 状態クリア → CONTEXT 設定 → CHANNELCTRL で ch0 有効化 → CMDPTR → SEMA=1。完了は記述子 status の変化でポーリング判定 (上限 3,000,000 回、途中で STAT / CH0_STAT / SEMA のスナップショットを記録)。

期待値 SHA-256("abc") = `ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad` を exe に埋め込み、実機側でバイト単位照合 (そのまま一致 = PASS、ワード単位バイト反転で一致 = PASS_WORDSWAPPED) し、生ダイジェストも hex で必ず記録する。

DCP のクロック/電源がファームウェア未使用のため落ちている可能性は設計に織り込み済み: ジョブが進まなければ `P2_result=NO_PROGRESS` とスナップショットを残すところまでとし、**クロック制御レジスタ群は操作しない**。DCP レジスタへの書込みはジョブ投入に必要な範囲のみ。

### ビルド値とホスト側確認

- exe: `out/dcpprobe2.exe` = パッケージ内 `アプリ/DcpProbe2/AppMain.exe`、**14,848 バイト、sha256 `e36f3aebdddb3c64ca8ec74ccd4d0020dac3fb9cd890b54c79a37e427c28ce93`**
- 輸入: **coredll のみ 11 件** (CreateFileW, WriteFile, FlushFileBuffers, CloseHandle, ExitThread, GetModuleHandleW, GetProcAddressA, LoadLibraryW, VirtualAlloc, VirtualFree, GetLastError)。第1弾より1件少ないのは VirtualCopy を使わないため。LockPages / UnlockPages / EdMmMapIoSpace は全て実行時解決で、静的輸入を増やしていない (理由: 輸出の有無自体が判定対象であり、解決失敗を記録として残すため)
- **AppMain.blr verify: True**
- 配布 zip: `work-dcp/dcpprobe2.zip`、**7,839 バイト、sha256 `e1b373b8cbf649d30f22efb8ae3dd0fc80e5d45b28a9289d38f18284b1c0641f`** (内容: アプリ/DcpProbe2/{AppMain.exe, AppMain.blr, index.din} + README-dcpprobe2.txt)
- ホスト側確認: SHA-256("abc") を python3 hashlib で計算し埋め込み定数と一致を確認。exe バイナリ内に期待ダイジェストのバイト列・結果ファイル名・"LockPages" 文字列が含まれることも確認済み
- ソース: `probe_dcp2.c`、`build_probe_dcp2.sh`、`README-dcpprobe2.txt`
- 結果ファイル: `\Storage Card\dcpprobe2.txt` (代替 `\dcpprobe2.txt`)、第1弾と同じマーカー方式

**実機判定は結果ファイル待ち。** 戻れば本節に実測節を追記する (P1 の成否とスケーリング、P2 の PASS/FAIL/NO_PROGRESS と生ダイジェスト)。

### 実機実行の記録 (2026-12-02、JzAll 経由): DCP 回に到達せず未実施

- DcpProbe2 は統合パッケージ JzAll の 7/7 として組み込まれていたが、2026-12-02 に戻った集約ファイル jz-all-results.txt は 1/7 (bench off) の途中で終わっており (証拠と停止点の分析は reports/jvm-jazelle.md §18.7)、7/7 の DcpProbe2 は開始されていない。dcpprobe2.txt は戻っていない。
- **フェーズ1 (LockPages の物理アドレス検証)・フェーズ2 (SHA-256 ジョブ) ともに未実施であり、PASS/FAIL/NO_PROGRESS のいずれの判定も付けられない。** 第二の関門は引き続き未検証のまま。再実行 (JzAll または dcpprobe2.zip 単体) の結果が戻れば本節に実測節を追記する。

### 実測 (2026-12-03、JzLight 経由): フェーズ1 は LockPages 呼出し自体で失敗、フェーズ2 は未実施

- 実行形態: 軽量パッケージ JzLight (CAMPAIGN-JB.md §20) の 5/5 として実行され、2026-12-03 に結果が戻った。証拠は `work-avian-jazelle/pkg-jb-light/realdevice-2026-12-03/dcpprobe2.txt` (736 バイト、sha256 `8eaa15fc…`)。ランチャ記録では wait_result=0 / exit_code=0 / elapsed_ms=296 でプローブ自体は完走した。
- **フェーズ1: 失敗 (呼出し段階)**。結果ファイルの記録どおり: coredll ハンドル取得 (0x87ffe5b8)、LockPages = 0x400240ec / UnlockPages = 0x40024140 の実行時解決、SharpLib の EdMmMapIoSpace = 0x4072fe14 の解決までは成功。2ページバッファ確保 (VA=0x00190000)、パターン書込み、512 KiB トラフィックによるキャッシュ追い出し (evict_checksum=0x864f0000) を経て、**`LockPages(buf, 8192, pfn, READ|WRITE)` が戻り値 0 で失敗し、`P1_lockpages_gle=0x00000006`、プローブ自身の記録は `P1_result=FAIL_LOCKPAGES_CALL`**。PFN は得られておらず、候補スケーリング (<<8 / <<12 / <<0) のパターン照合には到達していない。後始末の UnlockPages も戻り値 0 (unlockpages_ok=0) で、ロックが成立していなかったことと整合する。gle の値の解釈 (なぜ呼出しが拒否されたか) は戻ったファイルからは断定しない。
- **フェーズ2: 未実施**。プローブの設計どおり、フェーズ1で物理アドレスが検証できなかったため自動的にスキップされた (結果ファイルに `PHASE 2 SKIPPED (phase 1 did not verify a physical address)`)。PASS/FAIL/NO_PROGRESS のいずれでもなく「未実施」が正しい記録である。
- **第二の関門への結論**: 本命だった coredll LockPages 経路は、この呼出し形式では実機で成立しないことが実測で確定した。静的調査で残っていた他の候補は、(b) SharpLib の Ed* に VA→PA 変換が無いこと、(c) VMCopy の既知 IOCTL に VA→PA が無いことが判明済みであり、実装済みの経路はこれで尽きた。物理アドレス取得は未達成のまま残り、DCP の DMA ジョブ (および物理アドレスを前提とする PXP の DMA 転送) はこの関門を越える別経路が見つかるまで到達できない。レジスタ直読み書きの範囲 (第1弾で確定) には影響しない。

---

---

## プローブ第3弾: LockPages 呼出し修正 (経路A) + OCRAM 迂回ジョブ (経路B) (2026-12-03 構築、同日実測済み — 実測節は本節末尾)

第2弾のフェーズ1が LockPages 呼出し自体で失敗 (gle=0x00000006) したことを受け、ユーザーが DCP を進めると決定した継続。2経路を1パッケージに入れ、1回の実機実行で経路A→経路B の順に両方判定する。

### 経路A: 第2弾ソース (probe_dcp2.c) の精査結果

WinCE の LockPages 仕様 (公開資料: pkfuncs.h の定義 — MSDN から HaRET が再構成したもの、および CE SDK マニュアルに転載された API 解説で相互に一致) と照らした結果:

| 項目 | 第2弾の実装 | 仕様 | 判定 |
|---|---|---|---|
| fOptions の値 | LOCKFLAG_READ=0x10 / LOCKFLAG_WRITE=0x20 と**誤って定義**し、0x30 を渡した | **LOCKFLAG_WRITE=0x001、LOCKFLAG_QUERY_ONLY=0x002、LOCKFLAG_READ=0x004** | **具体的な不備**。0x30 は定義済みマスク (0x007) の外のビットであり、呼出し拒否 (gle=0x06) の最有力候補。ただし gle の値から原因を断定はできない (第2弾の記録どおり) ため、経路Aは「修正した呼び方で通るか」を実機で判定する形にした |
| UnlockPages の署名 | LockPages と同じ4引数 typedef で呼び、(buf, 8192, 0, 0) と渡した | **UnlockPages(LPVOID, DWORD) の2引数** (復元ヘッダ work-jvmown/build/sbinc/coredll_rest.h / k.coredll.h でも序数1162は引数2個と記録) | 不備だが軽微。ARM の呼出し規約では余分な引数は無視されるため失敗原因ではない。第3弾では正しい2引数で宣言し直した |
| バッファのアライメント・確保方法 | VirtualAlloc(0, 8192, COMMIT\|RESERVE, PAGE_READWRITE) | VirtualAlloc はページ境界に整列し、8192 はちょうど2ページ | 不備なし |
| PFN 配列 | 先行2件+センチネル2件の4要素配列 | 2ページ分には2要素で足りる | 不備なし (余裕あり) |

### 経路A: 試行設計 (1回の実行で順に試し、各々の戻り値・gle・PFN を記録)

| 変種 | fOptions | 意味 |
|---|---|---|
| A0: 0x30_orig_probe2 | 0x30 | 第2弾の呼出しそのもの (対照: 同じ失敗が再現するか) |
| A1: 0x05_read_write | 0x005 | 修正した READ\|WRITE |
| A2: 0x01_write | 0x001 | WRITE のみ |
| A3: 0x00_none | 0x000 | フラグなし |
| A4: 0x07_query_rw | 0x007 | QUERY_ONLY\|READ\|WRITE (ページインするがロックしない) |

各変種は新しい2ページバッファで独立に試す。最初に成功した変種で第2弾と同じスケーリング照合 (候補 PA = PFN<<8 / <<12 / <<0 を M3 非キャッシュ別名で張り直しパターン照合、逆方向チェック付き) まで進め、検証後に正しい2引数 UnlockPages で解放して経路Aを終える (成功した時点で以降の変種は試さない)。QUERY_ONLY で成功した場合は「ロックされていない」旨も記録する。

### 経路B: OCRAM 迂回 (本命)

記述子・コンテキスト・入力・ダイジェストを全て OCRAM 内に配置し、LockPages を一切使わない。OCRAM は物理アドレスが既知 (i.MX28 の OCRAM は物理 0x00000000、第1弾で M3 マップと読み書きを実証済み)。

- マップは第1弾と同じ形 (EdMmMapIoSpace(0, 0x20000, 非キャッシュ))。作業領域は **オフセット 0x10000 から 4 KiB** (第1弾の可逆テスト範囲 = 末尾64バイト 0x1FFC0〜 と競合しない。第1弾で +0x10000 のワードは 0x00000000 と観測済み)。
- 作業領域の元の内容は使用前に 4 KiB 全てを退避し、**全ての終了経路で復元**する (復元後に照合し `B_ocram_restore_ok=` を記録)。
- 内部レイアウトは第2弾フェーズ2と同一の相対配置: 記述子 +0x000、コンテキスト +0x040 (256バイト)、入力 "abc" +0x200、ダイジェスト +0x300 (64バイト、0xAA センチネル)。物理アドレスはそれぞれ 0x10000 / 0x10040 / 0x10200 / 0x10300。
- ジョブ投入手順も第2弾フェーズ2と同一 (mxs-dcp.c の記述子形式、control0=0x3043、control1=SHA256 選択、状態クリア → CONTEXT 設定 → CHANNELCTRL で ch0 有効化 → CMDPTR → SEMA=1、完了は記述子 status センチネルでポーリング、上限 3,000,000 回 + スナップショット記録)。期待値 SHA-256("abc")=ba7816bf…f20015ad を埋め込み、バイト照合 (ワード反転一致も別判定) と生ダイジェスト hex を記録する。
- 本命の不確定点は「DCP のバスマスタが OCRAM へ到達できるか」。到達しない/クロック未供給の場合は `B_result=NO_PROGRESS` と観測値 (STAT / CH0_STAT / SEMA のスナップショット) までで止める。**クロック制御レジスタには触れない** (第2弾と同方針)。

### 判定基準

- 経路A: `A_result=PASS` (いずれかの変種でロック成功 + スケーリング検証一致) / `FAIL_ALL_VARIANTS` (5通り全て呼出し失敗) / `FAIL_NO_SCALE_VERIFIED` (ロック成功も照合不一致) / `FAIL_NO_EDMAP` 等。
- 経路B: `B_result=PASS` / `PASS_WORDSWAPPED` / `FAIL_DIGEST_MISMATCH` (完了したが値が違う) / `NO_PROGRESS` (完了せず、スナップショットで切り分け材料を残す)。
- 両経路とも独立に判定し、片方の失敗が他方を止めることはない (経路Bは経路Aの結果によらず必ず実行する)。

### ビルド値とホスト側確認

- exe: `out/dcpprobe3.exe` = パッケージ内 `アプリ/DcpProbe3/AppMain.exe`、**15,872 バイト、sha256 `b7221b28d87966017dc272e2efbc489eb218c100d06e4bc9097d3b7318a5a350`**
- 輸入: **coredll のみ 11 件** (CreateFileW, WriteFile, FlushFileBuffers, CloseHandle, ExitThread, GetModuleHandleW, GetProcAddressA, LoadLibraryW, VirtualAlloc, VirtualFree, GetLastError)。第2弾と同一集合で、LockPages / UnlockPages / EdMmMapIoSpace は全て実行時解決 (静的輸入を増やしていない)
- **AppMain.blr verify: True**
- 配布 zip: `work-dcp/dcpprobe3.zip`、**9,237 バイト、sha256 `34b02a14172654fd0391e71aedae5303b6333a35b64bf3f277764cdb9da2bcf8`** (内容: アプリ/DcpProbe3/{AppMain.exe, AppMain.blr, index.din} + README-dcpprobe3.txt)
- ホスト側確認: SHA-256("abc") を python3 hashlib で再計算し埋め込み定数と一致。exe 内に期待ダイジェストのバイト列、結果ファイル名 (UTF-16LE のパス文字列)、"LockPages" / "UnlockPages" / "EdMmMapIoSpace" の各文字列が含まれることを確認済み
- ソース: `probe_dcp3.c`、`build_probe_dcp3.sh`、`README-dcpprobe3.txt`
- 結果ファイル: `\Storage Card\dcpprobe3.txt` (代替 `\dcpprobe3.txt`)、第1弾と同じマーカー方式 (経路ごとに開始マーカーと結果を flush)

### 実測 (2026-12-03、JzFinal 経由): 経路A は全変種失敗でフラグ値説は棄却、経路B はジョブ完走し正しいハッシュがバイト反転順で得られた

- 実行形態: 統合パッケージ JzFinal (CAMPAIGN-JB.md §23) の 4/4 として実行され、2026-12-03 に結果が戻った。子プロセスは wait_result=0 / exit_code=0 / elapsed 941ms で完走。証拠は `work-avian-jazelle/pkg-jb-final/realdevice-2026-12-03/dcpprobe3.txt` (2,905 バイト、sha256 `17b46dd5…`、集約 jz-final-results.txt にも同内容を収録)。
- **経路A: `A_result=FAIL_ALL_VARIANTS`** (判定基準どおり)。5変種全てが戻り値 0・gle=0x00000006 で失敗した:

| 変種 | fOptions | ok | gle |
|---|---|---|---|
| A0: 0x30_orig_probe2 (対照) | 0x30 | 0 | 0x00000006 |
| A1: 0x05_read_write (修正版) | 0x05 | 0 | 0x00000006 |
| A2: 0x01_write | 0x01 | 0 | 0x00000006 |
| A3: 0x00_none | 0x00 | 0 | 0x00000006 |
| A4: 0x07_query_rw | 0x07 | 0 | 0x00000006 |

  - これにより「第2弾の失敗原因は fOptions の値の誤り」という精査時の最有力候補は**棄却**された。仕様どおりの 0x05 でも、最小の 0x01 でも、フラグなし 0x00 でも、QUERY_ONLY を含む 0x07 でも、結果は第2弾と完全に同一 (gle=0x06 = ERROR_INVALID_HANDLE) である。失敗はフラグ値に依存しない層で起きている。それ以上の原因は戻ったファイルからは特定できない (記録はここまで)。
  - 成功した変種が無いためスケーリング照合には到達せず、LockPages 経由の検証済み PA は得られなかった。第2弾実測節の結論 (実装済みの PA 取得候補経路は尽きた) は変わらない。ただし経路B が代替として機能した (下記)。
- **経路B: ジョブは完走した。形式判定は `B_result=FAIL_DIGEST_MISMATCH`** (判定基準どおり。B_digest_match=0、B_digest_match_wordswapped=0 で、PASS / PASS_WORDSWAPPED のいずれでもない)。ただし生の実測事実は次のとおりで、区別して記録する:
  - **DCP のバスマスタは OCRAM へ到達した (本命の不確定点が肯定で決着)**。キック後、ポーリング初回 (B_poll_iters=0) で既に B_completed=1、B_desc_status=0x00000001。DCP は OCRAM 上の記述子・コンテキスト・入力を読み、ダイジェスト置き場へ書き戻した。
  - **書き戻された 32 バイトは SHA-256("abc") の全体バイト反転と完全一致する**。生ダイジェスト `ad1500f261ff10b49c7a1796a36103b02322ae5dde404141eacf018fbf1678ba` をバイト順に反転すると `ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad` = 期待値そのものになる (ホストで python3 により照合済み)。ワード順のみの反転 (バイト内順序を保つ変換) では一致しないことも確認済みで、プローブの wordswapped 判定 0 と整合する。すなわち DCP は正しい SHA-256 を計算して OCRAM へ DMA 書込みまで完了しており、不一致は「出力のバイト順の規約が、事前登録した2つの照合 (完全一致 / ワード反転) のどちらでもなかった」という点にのみある。判定基準に無い変換を PASS に読み替えることはしないが、事実としてこの対応は正確である。
  - レジスタ観測値: ベースライン DCP_CTRL=0x30c00000、DCP_STAT=0x10000008、DCP_CAPABILITY1=0x00070001 (いずれも第1弾と同一)。DCP_CHANNELCTRL 0x00000008 → 0x00000009 (ch0 有効化)、DCP_CONTEXT 0xffff0000 → 0x00010040 (OCRAM コンテキスト PA)、CH0_CMDPTR 読み戻し 0x00010000、STAT はキック後・最終とも 0x10000009、CH0_STAT_final=0x00000000、CH0_SEMA_final=0x00000000。記述子は設計どおり control0=0x00003043、control1=0x00020000、source=0x00010200、payload=0x00010300。OCRAM 作業領域は復元され B_ocram_restore_ok=1。
- **第3弾の結論**: 第二の関門 (DMA バッファの物理アドレス取得) は、通常 RAM については LockPages の全変種失敗により未達成のまま。しかし OCRAM (物理アドレス既知) にバッファを置く迂回路では、ユーザモードのアプリから DCP の SHA-256 ジョブをエンドツーエンドで実行できることが実測で示された (完了ステータス、OCRAM への DMA 書戻し、正しいハッシュ値 — ただし出力は全体バイト反転順で得られるため、統合側は読み取り時にバイト順を戻す必要がある)。クロック制御レジスタは今回も操作していない (ジョブは既存のクロック供給で完走した)。

## PaHelper: Scalpel 経由 PA の運用 (2026-12-04 構築、実機実行待ち)

### 経緯と位置づけ

- 第3弾までの結論: プログラムから通常 RAM の PA を得る経路 (LockPages の全変種、SharpLib の Ed 系、VMCopy の既知 IOCTL) は尽きた。残る経路は運用による取得で、ユーザーがコミュニティから直接聞いた一次情報として「物理アドレスと仮想アドレスのマッピングは Scalpel で見れる」がある (出所と調査経緯は reports/selector-scalpel-notes.md)。
- Scalpel (NexHawks 作、対象バージョン 1.31) の画面構成は Brain Hackers Scrapbox「Scalpelでダンプ」ページで確認できた: 既定は VirMem (仮想メモリ) 表示で、画面上部の `[VirMem]` をタップすると PhyMem (物理メモリ) に切り替わり、上部の `Address:` にベースアドレスを入力すると中央のエディタに内容が表示され、下部 `[Dump]` で任意範囲をファイルへダンプできる (ダンプ先は Scalpel の AppMain.exe と同じフォルダの `Dumps`)。VirMem がどのプロセスの空間か、VA→PA 対応そのものを表示する画面があるかは公開資料に無く、実機確認事項として残す。
- したがって PaHelper は「Scalpel で PA がどう見えるか」の詳細に依存しない設計にした: PaHelper が VA と識別パターンを提示し、ユーザーが何らかの形で PA を得てファイルで渡し、PaHelper がパターン照合で検証してからでなければ PA を信用しない。
- LockPages との関係: Scalpel は LockPages の代替である (PA を得る目的は同じ)。ただし LockPages が呼出し自体で失敗する以上、PFN スケーリング照合 (<<8 の CE 規約か等) の検証材料は Scalpel からは得られない — Scalpel で得られるのは PA そのもので、PFN との対応付けはできない。スケーリング問題は復活せず、置換される。

### PaHelper の動作 (pa_helper.c)

1. 通常 RAM に 8 KiB バッファを確保し、識別パターンで埋める: word0 = 0x5041484C ("PAHL")、word1 = バッファの VA そのもの、word2 = 0x5CA1BEEF、word3 以降 = 0x5CA10000|i の連番ワード。キャッシュ追い出し (512 KiB ストリーム) でパターンを RAM へ押し出してから待機に入る。
2. 結果ファイル `\Storage Card\pahelper.txt` に `PAHELPER READY` と `lookup_va=` を flush し、`\Storage Card\painput.txt` (代替 `\painput.txt`) を最大 600 秒ポーリングする (1 秒間隔、30 秒ごとにハートビート)。開始時に古い painput.txt の削除を試みる (前回の残り PA の誤消費防止)。
3. painput.txt の内容は16進テキスト (0x 前置可) として解釈し、非ゼロかつページ境界に揃った値だけを候補とする。候補 PA を M3 非キャッシュ別名で張り、パターンをページ単位 (ページ0 / ページ1) で全照合する。8 KiB は2ページで物理的に非連続なことがあり得るため、ジョブに必要なのはページ0のみとし、ページ1の結果は独立に記録する。不一致の候補は1回だけ記録してポーリングを続け、ユーザーはファイルを書き直して再試行できる。
4. ページ0が完全一致したら `PA_verified=` とし、その PA で DCP SHA-256("abc") ジョブを実行する。記述子とコンテキストは第3弾経路Bで実績のある OCRAM 配置 (オフセット 0x10000、原内容は退避・復元) を流用し、source = PA+0x400、payload = PA+0x500 (いずれも検証済みページ0内) とする。ジョブデータの書込みとダイジェストの読み戻しは全て非キャッシュ別名経由で行い、キャッシュ整合性を問題にしない。ダイジェスト照合は完全一致 / ワード単位バイト反転 / 全体バイト反転 (経路Bで実測されたこの機体の規約) を分けて記録する。
5. 後始末は全終了経路で実施: DCP の CONTEXT と CHANNELCTRL をジョブ前の値へ復元、OCRAM 作業領域の復元と照合 (`job_ocram_restore_ok=`)、バッファ解放。クロック制御レジスタには触れない。

### 判定基準 (事前登録)

- `PA_job_result=PASS`: 通常 RAM バッファでジョブが完了し、ダイジェストが期待値と完全一致。これが出れば「Scalpel 経由で得た通常 RAM の PA で DMA ジョブが実行できる」ことが実測で確定する。
- `PA_job_result=PASS_BYTEREVERSED` / `PASS_WORDSWAPPED`: 完了し、反転形で一致 (経路Bと同じ規約の再現確認になる)。
- `PA_job_result=NO_PROGRESS`: PA はパターン検証済みなのにジョブが完了しない (切り分けはスナップショット側)。
- `PA_result=TIMEOUT`: 600 秒以内に検証済み PA が得られなかった (Scalpel 側の見え方の問題か、入力運用の問題かはファイルからは分離できない)。
- `PA_verify=MISMATCH` の繰り返しは「候補 PA が実バッファと違う」ことの記録であり、機構の失敗ではない。

### ビルド値とホスト側確認

- exe: `out/pahelper.exe` = パッケージ内 `アプリ/PaHelper/AppMain.exe`、**16,896 バイト、sha256 `a053953e0f870f7352bfebae2e723875c0905c02e6a64eb62dc459fb743e1f71`**
- 輸入: **coredll のみ 13 件** (CreateFileW, WriteFile, FlushFileBuffers, CloseHandle, ExitThread, LoadLibraryW, GetProcAddressA, DeleteFileW, GetLastError, VirtualAlloc, VirtualFree, ReadFile, Sleep)。EdMmMapIoSpace は実行時解決で静的輸入は増やしていない
- **AppMain.blr verify: True**
- 配布 zip: `work-dcp/pahelper.zip`、**9,929 バイト、sha256 `ce34f3af7b253483fed00358a97ba0e95e1e26827448421cc2999e60f5c34596`** (内容: アプリ/PaHelper/{AppMain.exe, AppMain.blr, index.din} + README-pahelper.txt)
- ソース: `pa_helper.c`、`build_pa_helper.sh`、`README-pahelper.txt`
- 結果ファイル: `\Storage Card\pahelper.txt` (代替 `\pahelper.txt`)、入力ファイル: `\Storage Card\painput.txt` (代替 `\painput.txt`)

## MEMORY 追記案 (親がサンドボックス MEMORY.md へ統合する用)

- **DCP/PXP/OCRAM マップ可否プローブ実測完了 (2026-12-01、実機 ED-AJ2 で完走)**: 作業は work-dcp/、記録は work-dcp/PROBE-DCP.md 実測節、結果ファイルは work-dcp/dcpprobe.txt。全ターゲット共通で M1 (coredll MmMapIoSpace) = NOT_EXPORTED (この機体の coredll は輸出していないことが実行時解決でも確定)、M2 (VirtualAlloc+VirtualCopy) = 失敗 (gle=0x32)、**M3 (SharpLib EdMmMapIoSpace、VMCopy IOCTL 0x80002007 経由) = 成功 (3件とも method=3)**。DCP 生値: CTRL=0x30c00000、STAT=0x10000008、CAPABILITY0=0x00000404 (生値のみ)、CAPABILITY1=0x00070001 (mxs-dcp.c の定義と整合する範囲で AES-128 有効 bit0=1、SHA フィールド 0b111 で SHA-1/SHA-256 の文書化値を含む。それ以上の解釈は RM 裏取りなしに断定しない)。PXP: CTRL=0x000ca146、VERSION 候補 +0x0F0=0x079b076c はバージョンらしい値でなく未確定。OCRAM: マップ成功、first word=0x0000014f、末尾64バイト書込みテスト ok=1・原値復元 ok=1。**結論: ユーザモード自作アプリから M3 経路で DCP/PXP/OCRAM のレジスタへ到達できることが実機確定。第二の関門 (DMA バッファの物理アドレス取得) は未検証で残る。** プローブ自体: exe 9,728B、sha256 1b9dc3c1…、輸入 coredll 12件のみ、blr verify: True、zip は work-dcp/dcpprobe.zip (sha256 3c25e747…)。

## MEMORY 追記案2 (プローブ第2弾、親が統合する用)

- **DCP プローブ第2弾 構築完了 (2026-12-01)、実機判定待ち**: 作業は work-dcp/、記録は work-dcp/PROBE-DCP.md 第2弾節。第二の関門 (DMA バッファの物理アドレス取得) の候補調査: (a) coredll LockPages は台帳に存在 (LockPages @1161 / UnlockPages @1162) し本命。(b) SharpLib の Ed* に VA→PA 変換は無い (メモリ系は EdVirtualCopy @102 / EdMmMapIoSpace @103 / EdMmUnmapIoSpace @104 のみ)。(c) VMCopy の既知 IOCTL (0x80002007、0x8000223F、0x80002243) に VA→PA は無い。プローブ (probe_dcp2.c) はフェーズ1で LockPages の PFN を M3 非キャッシュ別名からのパターン照合で検証し (候補スケーリング <<8 / <<12 / <<0)、PASS の場合のみフェーズ2で DCP SHA-256("abc") ジョブ (mxs-dcp.c の記述子形式、control0=0x3043、control1=SHA256、期待値 ba7816bf…f20015ad を埋め込み照合) まで自動継続する。クロック未供給の場合は NO_PROGRESS とスナップショット記録までとし、クロック制御レジスタは操作しない。exe 14,848B、sha256 e36f3aeb…、輸入 coredll 11件のみ (LockPages 等は実行時解決)、blr verify: True、zip は work-dcp/dcpprobe2.zip (sha256 e1b373b8…)。

(追記 2026-12-01: DcpProbe2 は統合パッケージ JzAll (work-avian-jazelle/jzall.zip、アプリ/JzAll) にもバイト同一で同梱され、JzAll を1回起動すれば bench/measure の6回に続いて自動実行される。結果は個別の dcpprobe2.txt に加え、集約ファイル jz-all-results.txt にも取り込まれる。記録は CAMPAIGN-JB.md §17。)

(追記 2026-12-02: DcpProbe2 は軽量パッケージ JzLight (work-avian-jazelle/jzlight.zip、アプリ/JzLight) にもバイト同一で同梱された。JzAll では 7/7 に回らず未実施だったため、JzLight ではベンチを除いた全5回のうち 5/5 として自動実行される。結果は個別の dcpprobe2.txt に加え、集約ファイル jz-light-results.txt にも取り込まれる。記録は CAMPAIGN-JB.md §20。)

## MEMORY 追記案3 (プローブ第3弾、親が統合する用)

- **DCP プローブ第3弾 構築完了 (2026-12-03)、実機判定待ち**: 作業は work-dcp/、記録は work-dcp/PROBE-DCP.md 第3弾節。第2弾の LockPages 失敗 (gle=0x06) を受けた精査で**具体的な不備を特定: 第2弾は fOptions の値を誤っていた** (LOCKFLAG_READ=0x10/WRITE=0x20 と定義し 0x30 を渡したが、WinCE の仕様値は WRITE=0x001 / QUERY_ONLY=0x002 / READ=0x004。pkfuncs.h の定義と CE SDK マニュアルで一致)。副次的に UnlockPages の署名も4引数で誤っていた (正しくは2引数、失敗原因ではない)。バッファのアライメントと PFN 配列には不備なし。第3弾 (probe_dcp3.c) は2経路を1パッケージ化: 経路A = fOptions の5変種 (第2弾の 0x30 の対照を含む) を順に試し、成功すれば第2弾と同じスケーリング照合まで進める。経路B (本命) = 記述子・コンテキスト・入力・ダイジェストを物理アドレス既知の OCRAM (オフセット 0x10000 から 4 KiB、原内容は退避・復元) に全て配置し、LockPages なしで DCP SHA-256("abc") ジョブを実行 (手順は第2弾フェーズ2と同一)。不確定点は DCP バスマスタが OCRAM へ届くかで、届かなければ NO_PROGRESS + 観測値まで。クロック制御レジスタは操作しない。exe 15,872B、sha256 b7221b28…、輸入 coredll 11件のみ (LockPages 等は実行時解決)、blr verify: True、zip は work-dcp/dcpprobe3.zip (sha256 34b02a14…)。

## MEMORY 追記案4 (PaHelper、親が統合する用)

- **PaHelper 構築完了 (2026-12-04)、実機実行待ち**: 作業は work-dcp/、記録は work-dcp/PROBE-DCP.md の PaHelper 節。通常 RAM の PA 取得はプログラム経路が全滅 (LockPages 全変種 gle=0x06) のため、ユーザーがコミュニティから直接聞いた一次情報「PA/VA マッピングは Scalpel で見れる」に基づく運用経路を実証する道具。Scalpel 1.31 の画面 (VirMem/PhyMem 切替、Address 入力、エディタ表示、Dump) は Brain Hackers Scrapbox「Scalpelでダンプ」ページで確認済み (reports/selector-scalpel-notes.md 追記)。PaHelper は 8 KiB バッファに識別パターン (word0=0x5041484C、word1=VA、以降 0x5CA10000|i の連番) を埋めて VA を `\Storage Card\pahelper.txt` に出し、ユーザーが Scalpel で読んだ PA を `\Storage Card\painput.txt` に16進で書くのを最大600秒待つ。候補 PA は M3 非キャッシュ別名からのパターン照合 (ページ0/ページ1を分けて記録) で検証してからでなければ使わず、検証済み PA で DCP SHA-256("abc") ジョブを通常 RAM バッファ実行する (記述子は OCRAM 配置を流用、照合は完全一致/ワード反転/全体バイト反転を分離)。Scalpel は LockPages の代替であり、PFN スケーリング照合は復活しない (得られるのは PA そのもの)。exe 16,896B、sha256 a053953e…、輸入 coredll 13件のみ、blr verify: True、zip は work-dcp/pahelper.zip (9,929B、sha256 ce34f3af…)。
