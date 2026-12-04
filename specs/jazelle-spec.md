# Jazelle 仕様書 — ARM926EJ-S (ED-AJ2) における Jazelle DBX プログラミング仕様

最終版: 2026-12-05。本書は、SHARP Brain ED-AJ2 (ARM926EJ-S、SoC は i.MX28、OS は Windows CE 6) 上で Jazelle DBX を使うための**実装規範**である。レジスタ・ビットフィールド・レジスタ規約・テーブル配置・有効化シーケンス・分類・制約を定める。測定の経緯と判定記録は親報告書 `jvm-jazelle.md` (§1〜§19.9)、`jazelle-probe-e.md`、`work-avian-jazelle/CAMPAIGN-JB.md` にあり、本書には持ち込まない。

## 出所の凡例

各項目には出所タグを付ける。これは各仕様項目の根拠の種別を示すものである。

| タグ | 意味 |
|---|---|
| [公開文書] | ARM Architecture Reference Manual (DDI 0406)、Cortex-A9/A5/A8 TRM、ARM ホワイトペーパー・技術記事等の公開一次文書 |
| [公開コミュニティ] | Hackspire (TI-Nspire / ARM926EJ-S)、neuschaefer/jzvm、SonoSooS/libjz の公開成果 |
| [実測] | ED-AJ2 実機で確認された、このプラットフォームのパラメータと挙動。親報告書の節番号を併記する |
| [推定] | 根拠のある推論だが未確定のもの |

「ARM926EJ-S 一般の仕様」と「ED-AJ2 個体＋WinCE 6 というプラットフォームでの確定事項」は性質が異なるため、後者は §7 に分離して記す。

## 目次

1. 概要
2. 設定レジスタ仕様
3. Jazelle 状態のレジスタ規約
4. ハンドラ表仕様
5. 有効化シーケンス
6. バイトコード分類
7. プラットフォーム制約 (ED-AJ2 + WinCE 6)
8. 未確定事項
付録: 主要パラメータ一覧

---

## 1. 概要

### 1.1 Jazelle DBX とは

- Jazelle DBX (Direct Bytecode Execution) は、ARMv5TEJ で規定された **第3の実行状態** である。プロセッサには ARM 状態 / Thumb 状態 / Jazelle 状態があり、CPSR の J ビット (=1) と T ビット (=0) の組合せで Jazelle 状態が示される [公開文書]。
- バイトコードのデコードはパイプラインのフェッチ段とデコード段の間の追加段で行われ、認識したバイトコードはネイティブ ARM 命令列へ低レベル変換される [公開文書]。
- ハードウェアが直接実行するのは頻出の単純なバイトコードで、残りはソフトウェア側のハンドラ (JVM の実装) へ委ねられる。ハード/ハンドラの振り分けは JVM から透過であり、正しく実装されたハンドラがあれば機能的には全バイトコードが実行できる (分類は性能だけの問題である) [公開文書]。
- 実行状態は全て通常の ARM 汎用レジスタの中にあることが設計の要であり、専用の Jazelle 状態レジスタは存在しない [公開文書]。

### 1.2 BXJ 命令

進入は専用命令 **BXJ** (Branch and eXchange to Java) 1つだけである。動作は JMCR.JE と JOSCR.CV で決まる [公開文書]:

| 条件 | BXJ の動作 |
|---|---|
| JE=0 | 通常の BX と全く同じ動作 (分岐先へ ARM 状態で分岐)。Jazelle を知らないコード・OS と共存できる所以 |
| JE=1 かつ CV=1 | Jazelle 状態へ入り、分岐先アドレスから Java バイトコードとして実行する |
| JE=1 かつ CV=0 | Configuration Invalid ハンドラ (ハンドラ表 +0x410) へ入る。CV はハードが自動で 1 にする。ハンドラは設定を書いてから BXJ を再試行する (遅延初期化の仕組み) |

- BXJ のエンコーディングは `0xE12FFF2C` (bxj r12 の場合) [実測 §9.6]。
- JE=1・CV=0 からの遅延初期化経路は本プラットフォームでもこのとおり機能する [実測 §12]。

### 1.3 対象コアとプラットフォームの識別値

- 対象コア: **ARM926EJ-S**。コア名の "EJ" が Jazelle 入りを表し、Jazelle は切り離せない統合マクロセルとして供給された [公開文書]。
- 本プラットフォームの JIDR 値: **`0x64100004`** [実測 §11.1]。内訳は §2.1 のビット表による:

| フィールド | 値 | 意味 |
|---|---|---|
| Arch [31:28] | 6 | ARMv5TEJ 世代 |
| Implementer [27:20] | 0x41 | ARM |
| SArchMajor [19:12] | 0 | Jazelle V1 |
| 低12ビット [11:0] | 4 | 下位分割は §2.1 注記参照 (未確定部分を含む) |

- この値は「Jazelle V1 present, non-trivial (中身のある実装)」を意味する。trivial 実装 (名前だけの実装) では Implementer・SArchMajor 欄が 0 になり、JMCR は読んでも 0 (RAZ/WI)、BXJ は常時 BX として動作するため、JIDR を読めば個体の実装種別が判定できる [公開文書]。
- オープンソース実装 jzvm の文書でも、JIDR `0x64100004` (ARM926EJ-S) は "fully featured" と評価されている [公開コミュニティ]。

---

## 2. 設定レジスタ仕様

アクセスは全て CP14 経由: `MRC/MCR p14, 7, Rd, CRn, c0` [公開文書]。

| CRn | レジスタ | 役割 |
|---|---|---|
| c0 | JIDR | ID (読取専用)。実装種別とバージョンの識別 |
| c1 | JOSCR | OS 制御 (特権専用)。CD / CV |
| c2 | JMCR | 主設定。JE と参照・配列・FP の扱い |
| c3 | JPR | Jazelle Parameters Register。配列・オブジェクト・静的アクセスの配置パラメータ |
| c4 | JCOTTR | 設定可能オペコード変換表 (後世代コアの追加。後世代 TRM では特権専用と明記されており、本個体での実装有無はユーザモードからは確定不能、§8) |

### 2.1 JIDR (c0、読取専用)

出典は Cortex-A9/A5 TRM のビット表で、Hackspire の実測できた全フィールド位置と一致する [公開文書] [公開コミュニティ]。

| Bits | 名前 | 意味 |
|---|---|---|
| [31:28] | Arch | アーキテクチャコード (MIDR と同じコード。926 は 6) |
| [27:20] | Implementer | サブアーキテクチャ設計者 (0x41 = ARM) |
| [19:12] | SArchMajor | サブアーキテクチャコード。**0 = Jazelle v1** |
| [11:8] | SArchMinor | サブアーキテクチャのマイナーコード |
| [7] | — | RAZ |
| [6] | TrTbleFrm | JCOTTR (設定可能オペコード変換表) の形式 |
| [5:0] | TrTbleSz | JCOTTR のサイズ |

- 本プラットフォームの値 `0x64100004` [実測 §11.1]。
- 注記: 低12ビットの下位分割 ([11:8] / [6] / [5:0]) を値 4 に当てはめると SArchMinor=0・TrTbleSz=4 と読めるが、この分割自体は 926 では未確定である [推定 §9.3]。

### 2.2 JOSCR (c1、特権専用)

| Bits | 名前 | 意味 |
|---|---|---|
| [0] | CD | Configuration Disabled。1 でユーザモードからの設定アクセスを禁止 |
| [1] | CV | Configuration Valid。設定が有効であることを示す |

- リセット値: CD・CV ともに **0** [公開文書]。
- JOSCR は常時特権モード専用であり、CD/CV を変えられるのは OS のみ [公開文書]。
- CV は Configuration Invalid ハンドラ進入時にハードが自動で 1 にし、例外進入で自動クリアされる。したがって JVM が JOSCR を書く必要はない [公開文書 §9.4]。
- CV はコア側の状態であり、JMCR=0 への復元では消えず、プロセス終了を跨いで持続し、リセットで 0 に戻る [実測 §15.7]。

### 2.3 JMCR (c2、主設定)

出典は Cortex-A9/A5 TRM の全ビット表 [公開文書 §9.1]。

| Bits | 名前 | 意味 |
|---|---|---|
| [31] | nAR | not Array Operations。0 = 配列操作をハードで実行 (未実装分はハンドラ表へ)。1 = **全ての配列操作をハンドラ表経由に強制** |
| [30] | FP | 0 = 全 FP バイトコードをハンドラへ。1 = 可能なものは VFP 命令で実行 (本プラットフォームは VFP 無し) |
| [29] | AP | Array Pointer。オペランドスタック上の配列参照が 0 = ハンドル / 1 = ポインタ |
| [28] | OP | Object Pointer。スタック上のオブジェクト参照が 0 = ハンドル / 1 = ポインタ |
| [27] | IS | Index Size (quick フィールドアクセスの索引幅)。0 = 8ビット / 1 = 16ビット |
| [26] | SP | Static Pointer。静的参照が 0 = ハンドル / 1 = ポインタ |
| [25:1] | — | SBZP (0 を書くこと) |
| [0] | JE | Jazelle Enable。リセット値 0 |

- AP (bit29) が決めるのはスタック上の**参照値そのもの**がハンドルかポインタかであり、配列の内部配置 (要素内蔵かデータポインタか) は JPR.ARO の管轄である。両者を混同してはならない (§7.3) [公開文書 §9.1]。
- FP ビット (bit30) は本プラットフォームでは実行分類に影響しない。FP=0 でも FP=1 でも §6 の分類は同一である [実測 jazelle-probe-e.md 実測節]。
- IS / OP / SP は quick 形式 (定数プール参照の解決後に置換される形) のデータ表現をハードウェアへ教えるための設定であり、固定設定 (§2.5) では全てハンドル・8ビット側に倒れている。変換表未設定であることと合わせ、本設定では 0xCB–0xFD が全件ハンドラになる (§6.2) [公開文書 Cortex-A5 TRM]。

### 2.4 JPR (c3、Jazelle Parameters Register)

配列専用ではなく、低位はオブジェクト/静的アクセスの設定を含む [公開文書 §9.2]。

| Bits | 名前 | 意味 |
|---|---|---|
| [31:22] | — | SBZP |
| [21:17] | BSH | Bounds Shift: 配列記述子ワード**内**での要素数フィールドのビットオフセット |
| [16:12] | sADO | signed Array Descriptor Offset: 配列参照から記述子 (長さ) ワードまでのワードオフセット。bit16 = 符号 (0 = 加算 / 1 = 減算)、[15:12] = 大きさ |
| [11:8] | ARO | Array Reference Offset: 配列参照から要素データ**またはデータポインタ**までのワードオフセット |
| [7:4] | STO | Static Offset: 静的参照から静的実体までのワードオフセット |
| [3:0] | ODO | Object Descriptor Offset: オブジェクトデータブロック基底からフィールドまでのワードオフセット |

- リセット値は公表されておらず、未使用ビットは SBZP のため、JVM は完全な意図値を書く必要がある [公開文書 §9.2]。

### 2.5 固定設定

本プラットフォームで使う設定は次の値に固定する [実測 §8.5、§9.2、§13.2]:

| レジスタ | 値 | 復号 |
|---|---|---|
| JMCR | `0x20000001` | JE=1、AP=1 (スタック上の配列参照は直接ポインタ)、FP=0、nAR=0、その他 0 |
| JPR | `0x1200` | ARO=2、sADO=+1 (符号0・大きさ1)、BSH=0、STO=0、ODO=0 |

- この設定が前提とする配列レイアウトは「長さ (要素数そのもの) がワード1に入り、要素がワード2からオブジェクト内に直接並ぶ」形であり、参照は直接ポインタである (ゆえに AP=1)。JPR=0x1200 の復号はこのレイアウトと正確に一致する [実測 §8.5、§9.1、§9.2]。
- JPR=0x1200 の解釈は次のとおり確定している [実測 §15.3]:
  - arraylength → 配列参照の **+1 ワード** を読む (長さはワード1)
  - iaload (索引1) → **+3 ワード** (要素基底 +2 に索引1)。laload (索引1) → +4/+5 ワード (要素基底 +2 から doubleword 単位)。faload/aaload/daload も同じ基底 +2
  - baload は要素基底 (+2 ワード) からのバイト単位アクセス (リトルエンディアン)、caload/saload は半ワード単位アクセス
  - ストア系も全て上記に対応する位置へ書き込む

### 2.6 アクセス権 (ユーザモード、CD=0 の場合)

Cortex-A9 TRM がビット単位で明文規定する非対称なアクセスモデル [公開文書 §9.4]:

| 操作 | CD=0 のとき | CD=1 のとき |
|---|---|---|
| JIDR の読取り | 成功する | 未定義命令例外 |
| 他の設定レジスタ (JMCR/JPR 等) の読取り | **未定義命令例外** | 未定義命令例外 |
| JOSCR の書込み | 未定義命令例外 (常時特権専用) | 未定義命令例外 |
| 他の設定レジスタ (JMCR/JPR 等) への書込み | **成功する** | 未定義命令例外 |

- 含意: ユーザモードでは JMCR/JPR を**読み戻せない**ため、JVM は設定値をメモリ上にシャドウ保持しなければならず、読取り→変更→書込みは不可能である [公開文書 §9.4]。起動時検証は JIDR の確認と BXJ の成否で代替する。
- 本プラットフォームの WinCE は CD=1 を書いていない (上表の CD=0 列がそのまま成立する) [実測 §11.2、§11.3]。このアクセスモデルが本プラットフォームで引き起こす具体的な帰結は §7.2 の禁止事項を参照。

---

## 3. Jazelle 状態のレジスタ規約

Jazelle 状態での汎用レジスタの役割 [公開コミュニティ (Hackspire)、公開文書 (ARM 執筆記事) で裏付け、本プラットフォームでも同規約で動作する]:

| レジスタ | 役割 |
|---|---|
| r0–r3 | Java オペランドスタックの最上位最大4ワード (レジスタスタックキャッシュ) |
| r4 | ローカル変数0の写し |
| r5 | ハンドラ表ベース (bits[31:10]) ＋ スタックキャッシュの簿記 (下位ビット。下記) |
| r6 | Java スタックポインタ (上に伸びる) |
| r7 | ローカル変数領域ポインタ |
| r8 | 用途は未確定 (§8)。ハードウェアは r8 を書かず、ハード実行は r8 の内容に依存しない [実測 jazelle-probe-e.md 実測節]。実装は r8 に何も前提を置いてはならない |
| r9–r11 | Jazelle は使わない。JVM の自由領域 |
| lr (r14) | 次バイトコードへのポインタ (Java の PC 相当) |

- r5 の下位ビットの符号化 [公開コミュニティ §9.5]: bits[31:10] = ハンドラ表基底 (ゆえに表は 1024 バイト整列必須)、bits[1:0] = r0–r3 のどれがスタック最上位か、bits[4:2] = レジスタ内に保持しているスタックワード数、bit5 と bits[9:6] は Jazelle 進入時にクリアされる領域 (bit5 はバイトコードを読む前にアボートした場合のみ例外)。ハンドラは表基底を `r5 & ~0x3FF` で取り出す前提になる。
- BXJ の分岐先レジスタは実装側の選択である [実測 §8.2]。

---

## 4. ハンドラ表仕様

### 4.1 配置とエントリ構造

- ハンドラ表 (VM Implementation Table) は **1024 バイト整列** が必須で、基底は r5 の bits[31:10] に置かれる [公開コミュニティ §9.5]。
- 先頭 256 エントリ (各4バイト、+0x000〜+0x3FC) がバイトコード番号で引く未処理バイトコード用エントリで、その後 (+0x400 以降) に専用エントリが続く [公開コミュニティ] [実測 §8.2、§13.2]。
- 全 256 スロットにハンドラを置くことが前提の設計である。ハード実行されるバイトコードでは対応エントリは使われないが、空けてはならない [公開文書 §9.7 の含意] [実測 §8.5]。

### 4.2 専用エントリ (+0x400〜+0x41C、8スロット)

専用エントリは +0x400 から **8 スロット (+0x400..+0x41C)** ある [公開コミュニティ §13.1 (libjz の `jzVector` 設計: Handler[256] の後に ErrHandler[8])]。各スロットの用途と確定状態:

| オフセット | 用途 | 状態 |
|---|---|---|
| +0x400 | Null ポインタ例外 | **確定** [実測 §15.2 (b)、jazelle-probe-e.md 実測節]: ハード実行されるバイトコード (iaload / iastore / baload / arraylength 等) の null 参照で進入する。ハンドラ系バイトコードは委ねない (§6.3) |
| +0x404 | 配列範囲例外 | **確定** [実測 §15.2 (b)]: ハード実行されるバイトコード (iaload / iastore 等) の範囲外アクセスで進入する |
| +0x408 | 不明 | **未確定** (§8)。「算術例外エントリ」説は成り立たない: ゼロ除算は対象バイトコード自身のハンドラに入る [実測 §15.2 (a)] |
| +0x40C | 未確定 | 「JE=0 で Jazelle に入った場合」という割当て [公開コミュニティ] は本プラットフォームでは成り立たない (JE=0 の BXJ は通常の BX として動作する) [実測 jazelle-probe-e.md 実測節]。用途自体は未確定 (§8)。なお Cortex-A9 TRM には、CPSR の J ビットを設定すると Jazelle-Disabled 例外が発生するという、BXJ とは別の進入経路の記述がある [公開文書]。本プラットフォームのユーザモードでは J ビットを立てる手段がなく、この経路は切り分け不能である (§8) |
| +0x410 | Configuration Invalid (CV=0 で進入) | **確定** [実測 §12、§15.7]: 初回 BXJ で進入し、CV 自動設定後に再試行される |
| +0x414 | 命令途中プリフェッチアボート [公開コミュニティ] | 割当ては資料によるもの。ARM 特許はこの機構を具体的に示す: 可変長バイトコードのオペランドバイトがページ境界を跨いでプリフェッチアボートした場合、ハードウェアはアボートを抑制し、専用ハンドラで当該バイトコードをエミュレーションする [公開文書 US7089539B2 FIG.12–16]。本プラットフォームでの発火は未確認であり、発火条件は未確定 (§8) |
| +0x418 | 不明 | **未確定** (§8)。スロットの存在のみ libjz が示唆する |
| +0x41C | 不明 | **未確定** (§8)。同上 |

- 実装上の要件: 用途不明のスロットにも、安全なスタブ (ソフトウェアへ退出する既定ハンドラ) を必ず置くこと [公開コミュニティ §9.5]。

### 4.3 進入時の状態 (ハンドラ実装の前提)

- **通常のハンドラ進入 (対象バイトコード自身のエントリ) と ireturn 終端では、オペランドスタックはメモリへフラッシュされた状態で読める** (r5 下位ビット=0) [実測 §15.6]。ハンドラはメモリスタックからオペランドを回収してよい。
- **+0x400 / +0x404 進入時は、オペランドはメモリへフラッシュされていない** [実測 §15.6]。オペランドはレジスタスタック側 (r0–r3 と r5 下位の符号化) に残った状態で入るため、実ハンドラはオペランドを r5 の符号化に従ってレジスタから回収しなければならない。メモリスタック像を前提にしてはならない。
- Configuration Invalid 進入時: CV はハードが自動で 1 にしている。ハンドラは設定を書いて (または書かれた前提で) BXJ を再試行する。再試行は1回で直接実行に入る [実測 §12]。
- ireturn のハンドラは、フラッシュ済みスタックから戻り値を回収できる [実測 §12]。return 系バイトコードは全てハンドラ側で処理される設計であり、フレームの解体は JVM 側の仕事である [実測 §15.5]。
- ハンドラは ARM スタックを使わずに退出できる (進入時のレジスタを壊す前に状態を退避する設計) [実測 §8.2、§13.2]。
- **境界での全状態採取 (JzBoundary、2026-12-05)**: ハンドラ表の全エントリを記録スタブ化して侵入時の全レジスタを採取した実測では、通常ハンドラ進入 (idiv / irem) で entry_lr がバイトコード位置を指し、その位置のバイトコード (0x6C / 0x70) と、フラッシュ済みスタック上の被演算子 (100、7) がそのまま読めた。+0x400 / +0x404 進入 (iaload の null / 負インデックス) でも entry_lr とバイトコード (0x2E)、ローカル変数 (r7 先) は無傷であり、オペランドは r5 の簿記どおりレジスタスタック側に残っていた (iaload#null で r5 下位 = 8) [実測 results/jzboundary-realdevice-2026-12-05 (2 run で tick 以外一致)]。
- 境界進入時の CPSR は ARM 状態 (ユーザモード、J=0) である。境界観測で取れるのは Java PC・Java スタック・ローカル変数等の論理状態であり、Jazelle 実行中の CPSR (J=1) そのものではない (§7.3) [実測 同上]。

---

## 5. 有効化シーケンス

本プラットフォームで使う手順 [実測 §11、§12、§13.2、§14.5]:

1. **JIDR を読む** (ユーザモードで読める唯一の設定系レジスタ)。Implementer=0x41 かつ SArchMajor=0 で非 trivial を確認する。
2. **ハンドラ表を構築する** (1024バイト整列、全256エントリ＋専用エントリにスタブを配置)。
3. **JPR へ `0x1200` を書く** (MCR p14, 7, c3)。
4. **JMCR へ `0x20000001` を書く** (MCR p14, 7, c2)。
5. レジスタ規約 (§3) に沿って r5 (表基底＋簿記)、r6 (スタック)、r7 (ローカル変数)、r4 (ローカル変数0の写し)、分岐先レジスタ (バイトコード列のアドレス) を設定し、**BXJ を実行する**。
6. 初回は Configuration Invalid (+0x410) を経由する。CV が自動設定されるので、ハンドラから BXJ を再試行すれば直接実行に入る。JOSCR は書かない (書く必要がなく、ユーザモードでは書けない)。
7. 終了時は **JMCR=0、JPR=0 を書いて復元する**。ただし CV はこの復元では消えず、リセットまで持続する (§2.2) [実測 §15.7]。したがって、いったん Configuration Invalid を消費した後は、リセットを挟まない限り後続の実行は初回でも +0x410 を経由せず直接実行に入る [実測 §15.7]。

前提条件:

- **単一プロセス・固定設定** に限ること。設定レジスタは全プロセス共有のグローバル資源であり、Jazelle を知らない OS は文脈保存しない。これは ARM ARM が明示する「Jazelle をサポートしない OS の下での EJVM 動作」の正規条件に一致する [公開文書 §4.1]。
- バイトコード列・スタック・ローカル変数・参照先オブジェクトは全て **コミット済みメモリ** に置くこと (§7.3) [実測 §13.2]。
- 設定レジスタは **JIDR 以外を絶対に読まない** こと、**JOSCR には触らない** こと。理由は §7.2。
- 書込みの順序は JPR→JMCR でも JMCR→JPR でもよい [実測 §11.3、§13.3]。

---

## 6. バイトコード分類

本節は、固定設定 (§2.5: JMCR=`0x20000001`、JPR=`0x1200`) の下で、各バイトコードがハードウェアで実行されるか、ハンドラ表の対応エントリへ委ねられるかを示す、本個体 (JIDR=`0x64100004`) の分類である。全256件の個別分類は §6.4 の表に示す。

### 6.1 集計

| 区分 | 件数 |
|---|---|
| ハード実行 | **136** |
| ハンドラ | **119** |
| 分類を定めない | **1** (impdep2 のみ) |
| 合計 | 256 |

- 集計は D / D2 / E / M の各測定系の合算である。ireturn は自身のエントリで捕捉されるためハンドラに数える (この1件の根拠は他の return 系より弱い)。
- impdep1 (0xFE) はハンドラである。直接イメージ方式の測定 (JzProbeU1R、2026-12-04) で全5形状が自身のハンドラ (eoff=1016) に入った [実測 results/jzprobe-u1r-2026-12-04]。
- impdep2 (0xFF) は分類を定めない。ARM 特許は impdep1/impdep2 に Jazelle の固定バインディングが指定されていると明記するが内容は非開示であり [公開文書 US7089539B2]、impdep2 の測定は当該テストでデバイス級ハングが発生して path が得られなかった (§8)。
- JMCR の FP ビットは分類に影響しない。FP=0 でも FP=1 でも本節の分類は同一である [実測 jazelle-probe-e.md 実測節]。
- ARM の公称値との差の帰属は未確定である (§8)。公称値自体が資料間で一致せず、134 (ARM 執筆の Embedded.com 記事)、138、140 (quick 形式を直接実行に数える系統、ARM 系発表資料・Real World Tech) の3値がある [公開文書]。実測 136 (標準オプコードのみを数え、0xCB–0xFD は全件ハンドラとして数えた値) はこの範囲内にある。

### 6.2 分類の要約

分類はカテゴリ内でも一様ではない。実装が前提としてよい規則は次のとおり [実測 §15.5、§19.8、§19.9、jazelle-probe-e.md 実測節]:

- **定数・単純なデータ移動**: おおむねハード実行。例外: **dconst_1 のみハンドラ** (dconst_0 はハード実行)。ldc / ldc_w / ldc2_w はハンドラ。**fneg はハード実行、dneg はハンドラ**。
- **整数・long 算術**: 加減乗はハード実行。シフトは int 幅 (ishl/ishr/iushr) のみハード実行で、long のシフト (lshl/lshr/lushr) はハンドラ。**除算・剰余は int/long とも全てハンドラ** で、ゼロ除算もオーバーフロー (最小値 ÷ −1) も同じハンドラに入る (§4.2)。
- **浮動小数点**: 実演算を要しないもの (定数・ロード/ストア・fneg) はハード実行。四則・剰余・比較 (fcmpl/fcmpg/dcmpl/dcmpg) と、FP が関わる型変換は全てハンドラ。これは FP ビット=0 の下での分類であり、FP=1 でも変わらない (§6.1)。
- **型変換**: 整数だけの変換 (i2l/l2i/i2b/i2c/i2s) と lcmp はハード実行。
- **配列**: ロード/ストア・arraylength はハード実行で、例外条件 (null・範囲外) では専用エントリへ入る (§4.2)。例外は **aastore のみハンドラ** (型チェックを要する)。配列の確保 (anewarray / multianewarray) はハンドラ。
- **フィールド・静的・呼出し・確保・型判定・モニタ**: getstatic / putstatic / getfield / putfield、invoke 系5件 (invokevirtual / invokespecial / invokestatic / invokeinterface / invokedynamic)、new、checkcast / instanceof、monitorenter / monitorexit は **全てハンドラ**。
- **制御**: goto / jsr はハード実行。goto_w / jsr_w、tableswitch / lookupswitch、wide はハンドラ。
- **復帰・例外**: return 系は全てハンドラ側で処理される。athrow もハンドラ。
- **設定可能オプコード (configurable opcodes)**: 0xCB–0xFD (51件) は JCOTTR (設定可能オペコード変換表) の変換対象範囲であり、「未定義オプコード」ではない。この空間は JVM 実装の伝統では `_quick` 内部命令 (定数プール参照の解決後にオプコードが置換される形) の置き場であり、ARM 特許はこの範囲を quick 形式のための programmable bindings と明記して JVMS 第1版を典拠に引く [公開文書 Cortex-A9/A5 TRM、特許 US7089539B2、JVMS 第1版]。割当ては実装ごとに異なる内部空間であり、Jazelle 固有の割当て表は公開されていない (JVMS 第1版の `_quick` 対応表を付録に参考として置くが、これは Jazelle の割当て表ではない)。本プラットフォームでは変換表は未設定の状態にあり、その状態では51件全てがバイトコード別ハンドラへ入る [実測 §13 (D2a)]。このハンドラ行きは文脈に依存しない: 代表オプコード (0xCB / 0xD5 / 0xE7 / 0xFD) はスタック形状・継続シーケンス・到達経路 (途中実行・分岐先・0xFF 列の後続) を変えても全てハンドラであり、r8 に有効な定数プール様ポインタを置いても変わらなかった [実測 JzProbeU1R]。breakpoint (0xCA) もハンドラである。トラップや暴走は起きない。
- **未定義命令例外は取られない**: Jazelle 状態の実行中に未定義命令例外は取られてはならず、ハードウェアが認識しないバイトコードは全てハンドラ表経由で処理されるのがアーキテクチャの原則である [公開文書 ARM ARM]。上記の全件ハンドラ行きはこの原則と整合する。

### 6.3 null と境界に関する挙動

- **null の帰属**: ハード実行されるバイトコードの null 参照は専用エントリ +0x400 へ入る。一方、ハンドラ系バイトコードは、オペランドが null でも専用エントリへ委ねず自前ハンドラで処理する (aastore、checkcast、instanceof、getfield、monitorenter の null 条件で成立する挙動) [実測 jazelle-probe-e.md 実測節、§19.9]。
- **配列参照の型検査は行われない**: ハードウェアは参照先が実際に配列であるかを検査せず、通常のオブジェクト配置であっても長さワードと要素として解釈して実行する [実測 jazelle-probe-e.md 実測節]。参照が配列であることの保証は JVM 側の責任である。
- **負の長さの配列**: ハードウェアの境界検査は配列長を **符号なし** として扱う (負の長さは範囲内として通過する)。arraylength は長さワードの生の値をそのまま返す [実測 jazelle-probe-e.md 実測節]。

### 6.4 個別分類表 (全256件)

固定設定 (§2.5) の下での全バイトコードの分類。根拠欄の記法: path=1 はハード実行のまま終端に到達、path=3 は対象バイトコード自身のハンドラへ進入、path=6/7 は専用エントリ +0x400/+0x404 へ進入したことを示す。接頭辞は測定系の区別 (D / D2a / D2b = 素のバイトコード列での測定、E1 = 例外条件の測定、M = JVM 文脈での測定)。

| op | 名称 | 分類 | 根拠 (テスト別 path) |
|---|---|---|---|
| 0x00 | nop | ハード実行 | D:nop=path1 |
| 0x01 | aconst_null | ハード実行 | D:aconst_null=path1 |
| 0x02 | iconst_m1 | ハード実行 | D:iconst_m1=path1 |
| 0x03 | iconst_0 | ハード実行 | D:iconst_0=path1 |
| 0x04 | iconst_1 | ハード実行 | D:iconst_1=path1 |
| 0x05 | iconst_2 | ハード実行 | D:iconst_2=path1 |
| 0x06 | iconst_3 | ハード実行 | D:iconst_3=path1 |
| 0x07 | iconst_4 | ハード実行 | D:iconst_4=path1 |
| 0x08 | iconst_5 | ハード実行 | D:iconst_5=path1 |
| 0x09 | lconst_0 | ハード実行 | D:lconst_0=path1 |
| 0x0A | lconst_1 | ハード実行 | D:lconst_1=path1 |
| 0x0B | fconst_0 | ハード実行 | D:fconst_0=path1 |
| 0x0C | fconst_1 | ハード実行 | D:fconst_1=path1 |
| 0x0D | fconst_2 | ハード実行 | D:fconst_2=path1 |
| 0x0E | dconst_0 | ハード実行 | D:dconst_0=path1 |
| 0x0F | dconst_1 | ハンドラ | D:dconst_1=path3 |
| 0x10 | bipush | ハード実行 | D:bipush=path1 |
| 0x11 | sipush | ハード実行 | D:sipush=path1 |
| 0x12 | ldc | ハンドラ | D2a:ldc#x=path3 |
| 0x13 | ldc_w | ハンドラ | D2a:ldc_w#x=path3 |
| 0x14 | ldc2_w | ハンドラ | M:t_ldc2w raw=2 pc=0 (JVM文脈測定 §19.8、ケース PASS) |
| 0x15 | iload | ハード実行 | D:iload=path1 |
| 0x16 | lload | ハード実行 | D:lload=path1 |
| 0x17 | fload | ハード実行 | D:fload=path1 |
| 0x18 | dload | ハード実行 | D:dload=path1 |
| 0x19 | aload | ハード実行 | D:aload=path1 |
| 0x1A | iload_0 | ハード実行 | D:iload_0=path1 |
| 0x1B | iload_1 | ハード実行 | D:iload_1=path1 |
| 0x1C | iload_2 | ハード実行 | D:iload_2=path1 |
| 0x1D | iload_3 | ハード実行 | D:iload_3=path1 |
| 0x1E | lload_0 | ハード実行 | D:lload_0=path1 |
| 0x1F | lload_1 | ハード実行 | D:lload_1=path1 |
| 0x20 | lload_2 | ハード実行 | D:lload_2=path1 |
| 0x21 | lload_3 | ハード実行 | D:lload_3=path1 |
| 0x22 | fload_0 | ハード実行 | D:fload_0=path1 |
| 0x23 | fload_1 | ハード実行 | D:fload_1=path1 |
| 0x24 | fload_2 | ハード実行 | D:fload_2=path1 |
| 0x25 | fload_3 | ハード実行 | D:fload_3=path1 |
| 0x26 | dload_0 | ハード実行 | D:dload_0=path1 |
| 0x27 | dload_1 | ハード実行 | D:dload_1=path1 |
| 0x28 | dload_2 | ハード実行 | D:dload_2=path1 |
| 0x29 | dload_3 | ハード実行 | D:dload_3=path1 |
| 0x2A | aload_0 | ハード実行 | D:aload_0=path1 |
| 0x2B | aload_1 | ハード実行 | D:aload_1=path1 |
| 0x2C | aload_2 | ハード実行 | D:aload_2=path1 |
| 0x2D | aload_3 | ハード実行 | D:aload_3=path1 |
| 0x2E | iaload | ハード実行 (例外条件で専用エントリ) | D2b:iaload=path1, D2b:iaload#null=path6, D2b:iaload#oob=path7; null 時 +0x400、範囲外時 +0x404 へ入ることを実測 |
| 0x2F | laload | ハード実行 | D2b:laload=path1 |
| 0x30 | faload | ハード実行 | D2b:faload=path1 |
| 0x31 | daload | ハード実行 | D2b:daload=path1 |
| 0x32 | aaload | ハード実行 | D2b:aaload=path1 |
| 0x33 | baload | ハード実行 (例外条件で専用エントリ) | D2b:baload=path1, D2b:baload#sx=path1, D2b:baload#null=path6; null 時 +0x400 へ入ることを実測 |
| 0x34 | caload | ハード実行 | D2b:caload=path1 |
| 0x35 | saload | ハード実行 | D2b:saload=path1 |
| 0x36 | istore | ハード実行 | D:istore=path1 |
| 0x37 | lstore | ハード実行 | D:lstore=path1 |
| 0x38 | fstore | ハード実行 | D:fstore=path1 |
| 0x39 | dstore | ハード実行 | D:dstore=path1 |
| 0x3A | astore | ハード実行 | D:astore=path1 |
| 0x3B | istore_0 | ハード実行 | D:istore_0=path1 |
| 0x3C | istore_1 | ハード実行 | D:istore_1=path1 |
| 0x3D | istore_2 | ハード実行 | D:istore_2=path1 |
| 0x3E | istore_3 | ハード実行 | D:istore_3=path1 |
| 0x3F | lstore_0 | ハード実行 | D:lstore_0=path1 |
| 0x40 | lstore_1 | ハード実行 | D:lstore_1=path1 |
| 0x41 | lstore_2 | ハード実行 | D:lstore_2=path1 |
| 0x42 | lstore_3 | ハード実行 | D:lstore_3=path1 |
| 0x43 | fstore_0 | ハード実行 | D:fstore_0=path1 |
| 0x44 | fstore_1 | ハード実行 | D:fstore_1=path1 |
| 0x45 | fstore_2 | ハード実行 | D:fstore_2=path1 |
| 0x46 | fstore_3 | ハード実行 | D:fstore_3=path1 |
| 0x47 | dstore_0 | ハード実行 | D:dstore_0=path1 |
| 0x48 | dstore_1 | ハード実行 | D:dstore_1=path1 |
| 0x49 | dstore_2 | ハード実行 | D:dstore_2=path1 |
| 0x4A | dstore_3 | ハード実行 | D:dstore_3=path1 |
| 0x4B | astore_0 | ハード実行 | D:astore_0=path1 |
| 0x4C | astore_1 | ハード実行 | D:astore_1=path1 |
| 0x4D | astore_2 | ハード実行 | D:astore_2=path1 |
| 0x4E | astore_3 | ハード実行 | D:astore_3=path1 |
| 0x4F | iastore | ハード実行 (例外条件で専用エントリ) | D2b:iastore=path1, D2b:iastore#oob=path7; 範囲外時 +0x404 へ入ることを実測 |
| 0x50 | lastore | ハード実行 | D2b:lastore=path1 |
| 0x51 | fastore | ハード実行 | D2b:fastore=path1 |
| 0x52 | dastore | ハード実行 | D2b:dastore=path1 |
| 0x53 | aastore | ハンドラ | D2b:aastore=path3, D2b:aastore#badtype=path3 |
| 0x54 | bastore | ハード実行 | D2b:bastore=path1 |
| 0x55 | castore | ハード実行 | D2b:castore=path1 |
| 0x56 | sastore | ハード実行 | D2b:sastore=path1 |
| 0x57 | pop | ハード実行 | D2a:pop=path1 |
| 0x58 | pop2 | ハード実行 | D2a:pop2=path1 |
| 0x59 | dup | ハード実行 | D2a:dup=path1 |
| 0x5A | dup_x1 | ハード実行 | D2a:dup_x1=path1 |
| 0x5B | dup_x2 | ハード実行 | D2a:dup_x2=path1 |
| 0x5C | dup2 | ハード実行 | D2a:dup2=path1 |
| 0x5D | dup2_x1 | ハード実行 | D2a:dup2_x1=path1 |
| 0x5E | dup2_x2 | ハード実行 | D2a:dup2_x2=path1 |
| 0x5F | swap | ハード実行 | D2a:swap=path1 |
| 0x60 | iadd | ハード実行 | D2a:iadd=path1 |
| 0x61 | ladd | ハード実行 | D2a:ladd=path1 |
| 0x62 | fadd | ハンドラ | D2a:fadd=path3 |
| 0x63 | dadd | ハンドラ | D2a:dadd=path3 |
| 0x64 | isub | ハード実行 | D2a:isub=path1 |
| 0x65 | lsub | ハード実行 | D2a:lsub=path1 |
| 0x66 | fsub | ハンドラ | D2a:fsub=path3 |
| 0x67 | dsub | ハンドラ | D2a:dsub=path3 |
| 0x68 | imul | ハード実行 | D2a:imul=path1 |
| 0x69 | lmul | ハード実行 | D2a:lmul=path1 |
| 0x6A | fmul | ハンドラ | D2a:fmul=path3 |
| 0x6B | dmul | ハンドラ | D2a:dmul=path3 |
| 0x6C | idiv | ハンドラ | D2a:idiv=path3, D2a:idiv#zero=path3 |
| 0x6D | ldiv | ハンドラ | D2a:ldiv=path3, D2a:ldiv#zero=path3 |
| 0x6E | fdiv | ハンドラ | D2a:fdiv=path3 |
| 0x6F | ddiv | ハンドラ | D2a:ddiv=path3 |
| 0x70 | irem | ハンドラ | D2a:irem=path3, D2a:irem#zero=path3 |
| 0x71 | lrem | ハンドラ | D2a:lrem=path3 |
| 0x72 | frem | ハンドラ | D2a:frem=path3 |
| 0x73 | drem | ハンドラ | D2a:drem=path3 |
| 0x74 | ineg | ハード実行 | D2a:ineg=path1 |
| 0x75 | lneg | ハード実行 | D2a:lneg=path1 |
| 0x76 | fneg | ハード実行 | D2a:fneg=path1 |
| 0x77 | dneg | ハンドラ | D2a:dneg=path3 |
| 0x78 | ishl | ハード実行 | D2a:ishl=path1 |
| 0x79 | lshl | ハンドラ | D2a:lshl=path3 |
| 0x7A | ishr | ハード実行 | D2a:ishr=path1 |
| 0x7B | lshr | ハンドラ | D2a:lshr=path3 |
| 0x7C | iushr | ハード実行 | D2a:iushr=path1 |
| 0x7D | lushr | ハンドラ | D2a:lushr=path3 |
| 0x7E | iand | ハード実行 | D2a:iand=path1 |
| 0x7F | land | ハード実行 | D2a:land=path1 |
| 0x80 | ior | ハード実行 | D2a:ior=path1 |
| 0x81 | lor | ハード実行 | D2a:lor=path1 |
| 0x82 | ixor | ハード実行 | D2a:ixor=path1 |
| 0x83 | lxor | ハード実行 | D2a:lxor=path1 |
| 0x84 | iinc | ハード実行 | D2a:iinc=path1 |
| 0x85 | i2l | ハード実行 | D2a:i2l=path1 |
| 0x86 | i2f | ハンドラ | D2a:i2f=path3 |
| 0x87 | i2d | ハンドラ | D2a:i2d=path3 |
| 0x88 | l2i | ハード実行 | D2a:l2i=path1 |
| 0x89 | l2f | ハンドラ | D2a:l2f=path3 |
| 0x8A | l2d | ハンドラ | D2a:l2d=path3 |
| 0x8B | f2i | ハンドラ | D2a:f2i=path3 |
| 0x8C | f2l | ハンドラ | D2a:f2l=path3 |
| 0x8D | f2d | ハンドラ | D2a:f2d=path3 |
| 0x8E | d2i | ハンドラ | D2a:d2i=path3 |
| 0x8F | d2l | ハンドラ | D2a:d2l=path3 |
| 0x90 | d2f | ハンドラ | D2a:d2f=path3 |
| 0x91 | i2b | ハード実行 | D2a:i2b=path1 |
| 0x92 | i2c | ハード実行 | D2a:i2c=path1 |
| 0x93 | i2s | ハード実行 | D2a:i2s=path1 |
| 0x94 | lcmp | ハード実行 | D2a:lcmp=path1 |
| 0x95 | fcmpl | ハンドラ | D2a:fcmpl=path3 |
| 0x96 | fcmpg | ハンドラ | D2a:fcmpg=path3 |
| 0x97 | dcmpl | ハンドラ | D2a:dcmpl=path3 |
| 0x98 | dcmpg | ハンドラ | D2a:dcmpg=path3 |
| 0x99 | ifeq | ハード実行 | D2a:ifeq=t=path1, D2a:ifeq=n=path1 |
| 0x9A | ifne | ハード実行 | D2a:ifne=t=path1, D2a:ifne=n=path1 |
| 0x9B | iflt | ハード実行 | D2a:iflt=t=path1, D2a:iflt=n=path1 |
| 0x9C | ifge | ハード実行 | D2a:ifge=t=path1, D2a:ifge=n=path1 |
| 0x9D | ifgt | ハード実行 | D2a:ifgt=t=path1, D2a:ifgt=n=path1 |
| 0x9E | ifle | ハード実行 | D2a:ifle=t=path1, D2a:ifle=n=path1 |
| 0x9F | if_icmpeq | ハード実行 | D2a:if_icmpeq=t=path1, D2a:if_icmpeq=n=path1 |
| 0xA0 | if_icmpne | ハード実行 | D2a:if_icmpne=t=path1, D2a:if_icmpne=n=path1 |
| 0xA1 | if_icmplt | ハード実行 | D2a:if_icmplt=t=path1, D2a:if_icmplt=n=path1 |
| 0xA2 | if_icmpge | ハード実行 | D2a:if_icmpge=t=path1, D2a:if_icmpge=n=path1 |
| 0xA3 | if_icmpgt | ハード実行 | D2a:if_icmpgt=t=path1, D2a:if_icmpgt=n=path1 |
| 0xA4 | if_icmple | ハード実行 | D2a:if_icmple=t=path1, D2a:if_icmple=n=path1 |
| 0xA5 | if_acmpeq | ハード実行 | D2a:if_acmpeq=t=path1, D2a:if_acmpeq=n=path1 |
| 0xA6 | if_acmpne | ハード実行 | D2a:if_acmpne=t=path1, D2a:if_acmpne=n=path1 |
| 0xA7 | goto | ハード実行 | D2a:goto=path1 |
| 0xA8 | jsr | ハード実行 | D2a:jsr+ret=path1 |
| 0xA9 | ret | ハード実行 | jsr+ret ペアが path=1 で完走し戻りアドレス/値が正しいため、ペア内でハード実行されたと判定 |
| 0xAA | tableswitch | ハンドラ | D2a:tableswitch=hit=path3, D2a:tableswitch=default=path3 |
| 0xAB | lookupswitch | ハンドラ | D2a:lookupswitch=hit=path3, D2a:lookupswitch=default=path3 |
| 0xAC | ireturn | ハンドラ (自身のエントリ) | 単独実行で ireturn 自身のエントリが path=1 で捕捉 (lroff=0) |
| 0xAD | lreturn | ハンドラ | D2a:lreturn=path3 |
| 0xAE | freturn | ハンドラ | D2a:freturn=path3 |
| 0xAF | dreturn | ハンドラ | D2a:dreturn=path3 |
| 0xB0 | areturn | ハンドラ | D2a:areturn=path3 |
| 0xB1 | return | ハンドラ | D2a:return=path3 |
| 0xB2 | getstatic | ハンドラ | M:t_getstatic raw=2 pc=0 (JVM文脈測定 §19.8、ケース PASS) |
| 0xB3 | putstatic | ハンドラ | M:t_putstatic raw=2 pc=1 (JVM文脈測定 §19.8、ケース PASS) |
| 0xB4 | getfield | ハンドラ | M:t_getfield/t_getfieldL raw=2 pc=1 (JVM文脈測定 §19.8、ケース PASS) |
| 0xB5 | putfield | ハンドラ | M:t_putfield raw=2 pc=2 (JVM文脈測定 §19.8、ケース PASS) |
| 0xB6 | invokevirtual | ハンドラ | M:t_invokevirtual raw=2 pc=2 (JVM文脈測定 §19.8、ケース PASS) |
| 0xB7 | invokespecial | ハンドラ | M:<init> raw=2 pc=1 / t_special raw=2 pc=2 (JVM文脈測定 §19.8、ケース PASS) |
| 0xB8 | invokestatic | ハンドラ | M:t_invokestatic raw=2 pc=1 (JVM文脈測定 §19.8、ケース PASS) |
| 0xB9 | invokeinterface | ハンドラ | M:t_invokeinterface raw=2 pc=2 (JVM文脈測定 §19.8、ケース PASS) |
| 0xBA | invokedynamic | ハンドラ | M:t_indy raw=2 pc=0 (JVM文脈測定 §19.8、ケース PASS) |
| 0xBB | new | ハンドラ | M:t_new raw=2 pc=0 (JVM文脈測定 §19.8、ケース PASS) |
| 0xBC | newarray | ハンドラ | D2a:newarray#x=path3 |
| 0xBD | anewarray | ハンドラ | M:t_anewarray raw=2 pc=1 (JVM文脈測定 §19.8、ケース PASS) |
| 0xBE | arraylength | ハード実行 (例外条件で専用エントリ) | D2b:arraylength=path1, D2b:arraylength#null=path6; null 時 +0x400 へ入ることを実測 |
| 0xBF | athrow | ハンドラ | E1:athrow=path3 (eoff=764)。偽例外オブジェクト (bigbuf アンカー) での実測 (jazelle-probe-e.md 実測節) |
| 0xC0 | checkcast | ハンドラ | M:t_checkcast raw=2 pc=1 (JVM文脈測定 §19.9、ケース PASS。null ケースも自前ハンドラで +0x400 帰属なし) |
| 0xC1 | instanceof | ハンドラ | M:t_instanceof raw=2 pc=1 (JVM文脈測定 §19.9、ケース PASS。null ケースも自前ハンドラで +0x400 帰属なし) |
| 0xC2 | monitorenter | ハンドラ | M:t_monitorenter raw=2 pc=1 (JVM文脈測定 §19.9、ケース PASS。null ケースも自前ハンドラで +0x400 帰属なし) |
| 0xC3 | monitorexit | ハンドラ | M:t_monitorexit raw=2 pc=1 (JVM文脈測定 §19.9、ケース PASS) |
| 0xC4 | wide | ハンドラ | D2a:wide_iload=path3, D2a:wide_iinc=path3 |
| 0xC5 | multianewarray | ハンドラ | M:t_multianewarray raw=2 pc=2 (JVM文脈測定 §19.9、ケース PASS) |
| 0xC6 | ifnull | ハード実行 | D2a:ifnull=t=path1, D2a:ifnull=n=path1 |
| 0xC7 | ifnonnull | ハード実行 | D2a:ifnonnull=t=path1, D2a:ifnonnull=n=path1 |
| 0xC8 | goto_w | ハンドラ | D2a:goto_w=path3 |
| 0xC9 | jsr_w | ハンドラ | D2a:jsr_w+ret=path3 |
| 0xCA | breakpoint | ハンドラ | D2a:breakpoint=path3 |
| 0xCB | (設定可能) | ハンドラ | D2a:undef_cb=path3 |
| 0xCC | (設定可能) | ハンドラ | D2a:undef_cc=path3 |
| 0xCD | (設定可能) | ハンドラ | D2a:undef_cd=path3 |
| 0xCE | (設定可能) | ハンドラ | D2a:undef_ce=path3 |
| 0xCF | (設定可能) | ハンドラ | D2a:undef_cf=path3 |
| 0xD0 | (設定可能) | ハンドラ | D2a:undef_d0=path3 |
| 0xD1 | (設定可能) | ハンドラ | D2a:undef_d1=path3 |
| 0xD2 | (設定可能) | ハンドラ | D2a:undef_d2=path3 |
| 0xD3 | (設定可能) | ハンドラ | D2a:undef_d3=path3 |
| 0xD4 | (設定可能) | ハンドラ | D2a:undef_d4=path3 |
| 0xD5 | (設定可能) | ハンドラ | D2a:undef_d5=path3 |
| 0xD6 | (設定可能) | ハンドラ | D2a:undef_d6=path3 |
| 0xD7 | (設定可能) | ハンドラ | D2a:undef_d7=path3 |
| 0xD8 | (設定可能) | ハンドラ | D2a:undef_d8=path3 |
| 0xD9 | (設定可能) | ハンドラ | D2a:undef_d9=path3 |
| 0xDA | (設定可能) | ハンドラ | D2a:undef_da=path3 |
| 0xDB | (設定可能) | ハンドラ | D2a:undef_db=path3 |
| 0xDC | (設定可能) | ハンドラ | D2a:undef_dc=path3 |
| 0xDD | (設定可能) | ハンドラ | D2a:undef_dd=path3 |
| 0xDE | (設定可能) | ハンドラ | D2a:undef_de=path3 |
| 0xDF | (設定可能) | ハンドラ | D2a:undef_df=path3 |
| 0xE0 | (設定可能) | ハンドラ | D2a:undef_e0=path3 |
| 0xE1 | (設定可能) | ハンドラ | D2a:undef_e1=path3 |
| 0xE2 | (設定可能) | ハンドラ | D2a:undef_e2=path3 |
| 0xE3 | (設定可能) | ハンドラ | D2a:undef_e3=path3 |
| 0xE4 | (設定可能) | ハンドラ | D2a:undef_e4=path3 |
| 0xE5 | (設定可能) | ハンドラ | D2a:undef_e5=path3 |
| 0xE6 | (設定可能) | ハンドラ | D2a:undef_e6=path3 |
| 0xE7 | (設定可能) | ハンドラ | D2a:undef_e7=path3 |
| 0xE8 | (設定可能) | ハンドラ | D2a:undef_e8=path3 |
| 0xE9 | (設定可能) | ハンドラ | D2a:undef_e9=path3 |
| 0xEA | (設定可能) | ハンドラ | D2a:undef_ea=path3 |
| 0xEB | (設定可能) | ハンドラ | D2a:undef_eb=path3 |
| 0xEC | (設定可能) | ハンドラ | D2a:undef_ec=path3 |
| 0xED | (設定可能) | ハンドラ | D2a:undef_ed=path3 |
| 0xEE | (設定可能) | ハンドラ | D2a:undef_ee=path3 |
| 0xEF | (設定可能) | ハンドラ | D2a:undef_ef=path3 |
| 0xF0 | (設定可能) | ハンドラ | D2a:undef_f0=path3 |
| 0xF1 | (設定可能) | ハンドラ | D2a:undef_f1=path3 |
| 0xF2 | (設定可能) | ハンドラ | D2a:undef_f2=path3 |
| 0xF3 | (設定可能) | ハンドラ | D2a:undef_f3=path3 |
| 0xF4 | (設定可能) | ハンドラ | D2a:undef_f4=path3 |
| 0xF5 | (設定可能) | ハンドラ | D2a:undef_f5=path3 |
| 0xF6 | (設定可能) | ハンドラ | D2a:undef_f6=path3 |
| 0xF7 | (設定可能) | ハンドラ | D2a:undef_f7=path3 |
| 0xF8 | (設定可能) | ハンドラ | D2a:undef_f8=path3 |
| 0xF9 | (設定可能) | ハンドラ | D2a:undef_f9=path3 |
| 0xFA | (設定可能) | ハンドラ | D2a:undef_fa=path3 |
| 0xFB | (設定可能) | ハンドラ | D2a:undef_fb=path3 |
| 0xFC | (設定可能) | ハンドラ | D2a:undef_fc=path3 |
| 0xFD | (設定可能) | ハンドラ | D2a:undef_fd=path3 |
| 0xFE | impdep1 | ハンドラ | U1R: impdep1#empty/#stk2/#seq/#mid/#branch の全5形状が path3 (eoff=1016、自身のエントリ) [実測 2026-12-04] |
| 0xFF | impdep2 | 分類を定めない | U1R / I2E の直接イメージ方式で測定を試みたが、当該テストでデバイス級ハングが発生し path が得られなかった (§8) |

---

## 7. プラットフォーム制約 (ED-AJ2 + WinCE 6)

本節は「ARM926EJ-S 一般の仕様」ではなく、**ED-AJ2 個体とその WinCE 6 ビルドでの確定事項** である。他個体・他 OS へそのまま一般化してはならない。

### 7.1 OS・ファームウェアは Jazelle に関与しない

- ファームウェア (XIP 全モジュール、ブートストリーム、XLDR、EBOOT、カーネル) のいずれも Jazelle を使わず、設定レジスタにも触れない [実測 §2、§3]。
- したがって OS 起動時点で Jazelle 設定レジスタはリセット値 (JE=0、CV=0、CD=0) のまま引き渡される。「無効化されている」のではなく「誰も有効化していない」状態である [実測 §2、§3]。
- カーネルはスレッド切替で Jazelle 状態を保存・復元しない [実測 §2]。§5 の前提条件 (単一プロセス・固定設定) はこの事実に基づく。

### 7.2 設定レジスタの読取りはデバイス再起動に至る

- アーキテクチャ上、CD=0 のユーザモードでの設定レジスタ読取りは未定義命令例外になる (§2.6) が、本プラットフォームの WinCE ではその例外はプロセス終了では済まず **デバイス再起動に至る** [実測 §11.2]。
- 恒久ルール: **設定レジスタは JIDR 以外を本プラットフォームで読んではならない**。設定値はメモリ上のシャドウで保持すること [実測 §11.2、§12]。
- 確定範囲の区別: 「読取り→再起動」の直接の実測は **JMCR 読取りの1点のみ** である。JOSCR / JPR / JCOTTR の読取りは個別には実測しておらず、「CD=0 でも JIDR 以外の読取りは未定義命令例外になる」というアーキテクチャ規定 [公開文書 Cortex-A9 TRM] と JMCR の1点の実測からの **外挿** である。
- 再起動の内訳 (候補であり断定しない): 未処理例外の受け先として JIT デバッガが起動する経路が候補として挙がっている。その登録自体は実機で確認済みである: HKLM\Debug の "JITDebugger" の実値は **"MyJITDebugger.exe"** (REG_SZ) で、ROM デフォルトと稼働中ハイブで一致した [実測 JzStage0 2026-12-04]。MyJITDebugger はクラッシュ画面を表示する型であり、Jazelle の解釈処理は持たない (eMMC 静的解析)。ただし「設定レジスタ読取り→再起動」がこの経路で起きること自体の直接の切り分けは無く、内訳として確定はしない。
- 運用注記: Selector 等のアプリを常駐させておくと、未処理例外でも OS が落ちなくなるという運用知識が、本プラットフォームのコミュニティからの直接説明としてある (一次情報)。公開資料による裏付けは取れていないため本書では運用知識として記録するに留め、上記の恒久ルールはこの注記によって変更しない。

### 7.3 例外とフォルト — Jazelle 状態のフォルトは OS に処理されない

本プラットフォームの OS は Jazelle に関与せず (§7.1)、例外の受け先である MyJITDebugger も Jazelle の解釈処理を持たない (§7.2)。この前提の下で、例外とフォルトの扱いは次のとおり実測されている。

- **ハンドラ表経由の例外は正常に処理できる**: null 参照・配列範囲外は専用エントリ (+0x400 / +0x404) へ、ハンドラ系バイトコードの例外条件は対象バイトコード自身のハンドラへ入り、JVM 側で処理できる (§4.2、§6.3)。境界 (ハンドラ/専用エントリの入口) では Java PC・オペランドスタック・ローカル変数が無傷で採取できることが全レジスタ採取で確認されている (§4.3) [実測 JzBoundary 2026-12-05]。
- **Jazelle 状態でのデータアボートは、どの経路にも正常に配送されない**: ハード実行中の iaload に未マップのワイルド参照 (0x10000000、その長さワードは 0x10000004) を食わせた測定では、(a) ハンドラ入口にも専用エントリにも到達せず境界記録が残らない、(b) プロセス内の SEH の発火記録も残らず、親プロセスのタイムアウト記録すら書かれないまま止まる、(c) デバッガを事前アタッチした構成でも、届いた例外はコード 0xC0000005 でありながらアドレス・Pc が共に 0、Psr が System モード (J=0) という Jazelle 実行中の姿をしていない形であり、継続処理に到達しなかった。いずれの構成でも実行は **デバイス級ハング** (要手動リセット) に至った [実測 JzStage2 2026-12-05 (デバッガ有り)、JzBoundary 2026-12-05 (デバッガ無し、2 run)]。
- したがって本プラットフォームでは、Jazelle 状態で発生したアボートを OS 例外として回収する経路は存在しないものとして設計しなければならない。配送のどの段階で失われるか (配送過程で壊れるのか、カーネル側で詰まるのか) は切り分けられていない。
- 帰結として、バイトコード列・スタック・ローカル変数・参照先オブジェクトは全てコミット済みメモリに置き、参照の解釈 (JMCR.AP 等) を JVM の表現と一致させなければならない。AP の解釈が食い違うと、ハードウェアは参照値を別のアドレスとして読みに行く [実測 §15.4]。

### 7.4 エミュレータでは検証できない

- 公開されているエミュレータの Jazelle は trivial 実装のみであり (QEMU は CP14 Jazelle アクセスを未定義命令として弾く)、本書の挙動は再現できない [実測 §8.4]。本仕様に基づく実装の挙動確認は実機でのみ行うこと。

---

## 8. 未確定事項

本書の時点で確定していない事項。「分からない」ことを仕様の一部として明記する。決着した事項は本文 (§4.2、§6) に移してあり、ここには残していない。

| 項目 | 状態 | 未確定の理由 |
|---|---|---|
| 専用エントリ +0x408 の用途 | 未解明 | あらゆる測定条件 (算術例外条件を含む) で発火せず、全資料 (ARM 文書・特許・Hackspire・jzvm) でも無名であり、発火条件を意図的に作る手段が無い [実測 §15.2 (a)] [公開コミュニティ §9.5]。JzProbeU1R の群C 18件 (および記録スタブを武装して通過した全54件) でも発火しなかったが、これは不発火の累計が増えただけであり用途の否定ではない [実測 2026-12-04] |
| 専用エントリ +0x40C の用途 | 未解明 | 「JE=0 で BXJ」説は棄却済み (§4.2)。Cortex-A9 TRM が示す CPSR J ビット経由の Jazelle-Disabled 例外という別経路の可能性は残るが [公開文書]、本プラットフォームのユーザモードでは J ビットを立てる手段がなく、切り分け不能である |
| 専用エントリ +0x414 の本プラットフォームでの発火条件 | 未確定 | 割当て (プリフェッチアボート) は [公開コミュニティ] によるもので、機構自体は ARM 特許が裏付ける (可変長バイトコードのオペランドバイトがページ境界を跨いでプリフェッチアボートすると、ハードウェアはアボートを抑制し専用ハンドラで当該バイトコードをエミュレーションする) [公開文書 US7089539B2 FIG.12–16]。ただし本プラットフォームでの発火は未確認であり、ページ配置を制御する手段が無く、Jazelle 状態でのアボートは回復不能 class のため、誘発して確かめる設計が取りにくい。JzProbeU1R の群C でも発火しなかった [実測 2026-12-04] |
| 専用エントリ +0x418 / +0x41C の用途 | 未解明 | スロットの存在は libjz の設計が示唆するのみで、用途を示す資料が無く、記録スタブを武装しても発火しなかった [実測 §13.1]。JzProbeU1R (群C 18件・全54件) でも発火しなかった [実測 2026-12-04] |
| r8 の役割 | 未確定 | ハードウェアが r8 を書かないこと・ハード実行が r8 に依存しないことは確定している (§3) が、役割そのものは定まらない。定数プール基底説は Maemo コミュニティの要約が主張するに留まり、Hackspire 自身も「未確認」としている [公開コミュニティ §9.5]。r8 に有効な定数プール様ポインタを置いても 0xCB の分類 (ハンドラ) は変わらなかった [実測 JzProbeU1R] が、これは変換表未設定の下での結果であり、定数プール基底説の反証ではない |
| impdep2 (0xFF) の分類 | 未確定 | impdep1 (0xFE) はハンドラと確定したため §6 へ移した。impdep2 は直接イメージ方式の2系統で測定を試みたが、いずれも当該テスト (impdep2#empty) でデバイス級ハングが発生し、path が得られなかった: JzProbeU1R の多形状 run では当該テストの開始マーカーすら結果ファイルに残らず、残り4形状は未測定である [実測 2026-12-04]。子プロセス隔離の単独 run (JzProbeI2E) でも Selector の有無によらず同一のデバイス級停止が再現した [実測 2026-12-04]。ARM 特許は impdep1/impdep2 に Jazelle の固定バインディングが指定されていると明記するが、その内容は非開示である [公開文書 US7089539B2] |
| 公称値との差の帰属 | 特定不能 | impdep1 がハンドラと確定したため、「未分類の2件がハード実行である」説は impdep1 分について否定された。残る未分類は impdep2 の1件のみで、それがハード実行だとしても実測は 137 となり公称 138 には届かない。公称値自体が資料間で一致せず (134 / 138 / 140、§6.1)、集計条件 (quick を数えるか等) が非公開であるため、差の帰属は特定できない |
| JCOTTR (CP14 c4) の実装有無 | 未確認 (到達限界) | 後世代コアには書込み専用のオペコード変換表 (c4) があるが、ARM926EJ-S が実装するかは未確認。JIDR 低位の値 4 が変換表サイズ欄と読める可能性はあるが、実装を前提にしない [公開文書 §9.7] [推定 §9.3]。後世代 TRM は JCOTTR を特権専用と明記しており、本プラットフォームのユーザモードから書込みで判別する試行は未定義命令例外から再起動級の結果が予測されるため実施しない。到達限界として記録する |
| JIDR 低位フィールドの 926 での分割 | 未確定 | [11:8] / [6] / [5:0] の分割は A9/A5 世代のビット表によるもので、926 のシリコンでビット単位に確認されたわけではない [公開文書 §9.3] |
| プリエンプション時の状態保存の実挙動 | 未確定 | カーネルに Jazelle 文脈保存コードは無い (§7.1)。アーキテクチャ上は「実行状態は全て汎用レジスタにあり、例外ハンドラが通常どおりレジスタを保存・復元すれば正しく往復する」「割込みがバイトコード途中で入った場合は、そのバイトコードを冪等に再実行できることがハード側の要件」と規定されている [公開文書 §4.2] が、Jazelle 状態でのスレッド切替・割込みの本プラットフォームでの挙動は定まっていない |
| データアボート時の Jazelle 状態の扱い | 未確定 | アボートが OS 例外として正常に配送されないこと自体は実測された (§7.3) が、配送のどの段階で失われるかと、アボートからの復帰意味論は直接観測できていない [実測 §14.4、JzStage2 / JzBoundary 2026-12-05] |

---

## 付録: 主要パラメータ一覧

| パラメータ | 値 | 出所 |
|---|---|---|
| JIDR (本プラットフォーム) | 0x64100004 | [実測 §11.1] |
| 固定設定 JMCR / JPR | 0x20000001 / 0x1200 | [実測 §8.5、§9.2] |
| ハンドラ表の整列 | 1024 バイト | [公開コミュニティ §9.5] |
| 専用エントリ | +0x400〜+0x41C の8スロット | [公開コミュニティ §13.1] |
| ハード実行 (公称) | 138 (FP オプション付き構成では 152)。資料により 134 とするもの、quick を含めて 140 とするものもある (§8) | [公開文書 §9.7] |
| ハード実行 (本個体) | 136 | [実測 §15.8] |
| ハンドラ (本個体) | 119 (§19.9 の 118 に impdep1 を加えた) | [実測 §19.9、JzProbeU1R] |
| 分類を定めない | 1 (impdep2 のみ) | [実測 §19.1、JzProbeU1R / JzProbeI2E] |

### 参考: JVMS 第1版の `_quick` 対応表

0xCB–0xFD の空間の伝統的用途を示す参考であり、**Jazelle の割当て表ではない** [公開文書 JVMS 第1版]。JVMS 第1版の付録が名前を与えるのは 0xCB–0xE4 の25件である。0xDC は第1版の表では欠番 (Sun classic JVM 実装では invokeignored_quick)、0xE5 は Sun classic 実装の nonnull_quick、0xE6–0xFD はいずれの表でも名前がない。割当ては実装ごとに一致しない。

| op | 名称 | op | 名称 | op | 名称 |
|---|---|---|---|---|---|
| 0xCB | ldc_quick | 0xD4 | getstatic2_quick | 0xDD | new_quick |
| 0xCC | ldc_w_quick | 0xD5 | putstatic2_quick | 0xDE | anewarray_quick |
| 0xCD | ldc2_w_quick | 0xD6 | invokevirtual_quick | 0xDF | multianewarray_quick |
| 0xCE | getfield_quick | 0xD7 | invokenonvirtual_quick | 0xE0 | checkcast_quick |
| 0xCF | putfield_quick | 0xD8 | invokesuper_quick | 0xE1 | instanceof_quick |
| 0xD0 | getfield2_quick | 0xD9 | invokestatic_quick | 0xE2 | invokevirtual_quick_w |
| 0xD1 | putfield2_quick | 0xDA | invokeinterface_quick | 0xE3 | getfield_quick_w |
| 0xD2 | getstatic_quick | 0xDB | invokevirtualobject_quick | 0xE4 | putfield_quick_w |
| 0xD3 | putstatic_quick | | | | |

---

## 変更履歴

| 日付 | 内容 |
|---|---|
| 2026-12-03 | 前版 (この日付を最終版として発行した版) |
| 2026-12-05 | JzProbeU1R / JzProbeI2E / JzStage2 / JzBoundary の実機結果、確度表 (evidence-grading)、Web 再検証 (undefined-web-reexam) を反映。impdep1 をハンドラと確定し集計を ハード136 / ハンドラ119 / 分類を定めない1 に更新 (§6.1、§6.4、付録)。0xCB–0xFD の位置づけに `_quick` / configurable の由来と文脈非依存性の実測を追記し、付録に `_quick` 参考表を追加 (§6.2)。JMCR の IS/OP/SP と quick の関係を明記 (§2.3)。境界観測による進入時状態の全レジスタ採取を追記 (§4.3)。§7.3 を「例外とフォルト」として拡充し、Jazelle 状態のデータアボートが SEH・デバッガのいずれにも正常配送されずデバイス級ハングに至る実測を明記。§7.2 の JIT デバッガ登録を実測値 ("MyJITDebugger.exe") で確定。公称値に 140 を追加 (§6.1、§8、付録)。JCOTTR は到達限界と明記 (§2、§8) |
