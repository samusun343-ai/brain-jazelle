# brain-jazelle

SHARP Brain（PW-AJ2 / ED-AJ2、ARM926EJ-S / i.MX28、Windows CE）上で **Jazelle DBX を実機実測**し、あわせて同じ SoC のハードウェアブロック（DCP / PXP / OCRAM）をユーザモードから使うための調査を行ったプロジェクトの、仕様書・プローブ・作業記録・実機結果の置き場です。

すべての実測は実機（PW-AJ2 / ED-AJ2）で行いました。QEMU の ARM926 Jazelle は trivial 実装のため、Jazelle の挙動判定は実機でのみ行っています。

## 仕様の正本

**Jazelle 仕様の正本は [`specs/latest/jazelle-scrapbox-fixed.txt`](specs/latest/jazelle-scrapbox-fixed.txt)** です。仕様の確定事項はまずここを見てください。

- `specs/latest/jazelle-implementation-spec.md` — QEMU 実装用仕様書（CPU モデル側の振る舞いを定める実装仕様。全記述に出所タグ付き、未確定事項を一覧化。正本が「実機で使うための実装メモ」であるのに対し、こちらは「エミュレータに実装するための仕様」）
- `specs/share/jazelle-spec.md` — 共有版（単体で完結する版）
- `specs/share/jazelle-spec-cosense.md` — 共有版を Cosense（Scrapbox）貼り付け用に機械変換したコピー（内容は共有版と同一）
- `specs/dcp-spec.md` / `specs/ocram-spec.md` — DCP / OCRAM 仕様の内部版（共有版は `specs/share/` に同名で置く）

## 要点

以下は概要です。現行の確定事項は正本（`specs/latest/jazelle-scrapbox-fixed.txt`）によります。

### Jazelle / Java

- **BXJ によるバイトコードのハードウェア実行を実機で確認**（プローブC v2: path=1、result=4、再起動なしで完走）。固定設定は JMCR=0x20000001（JE=1、AP=1 直接ポインタ）/ JPR=0x1200。
- **全バイトコード分類が完了：ハード実行 136 / ハンドラ 119 / 停止 1**（136+119+1=256、2026-12-05〜12-08 の再測定 JzSweep で全件を取り直し確定）。HANDLER の 119 件は例外なく自身の op 番号のエントリへの配送。impdep1（0xFE）は HANDLER/254、impdep2（0xFF）は BXJ 進入後に復帰も配送もなく停止（スイープ、JzFF v1 / v2、JzAll で通算7回再現、機序は未確定）。
- 専用エントリは +0x400（null、iaload で確定）/ +0x404（範囲外、iaload で確定。進入時 r12 に要素アドレスの計算位置が残る）/ +0x410（設定無効）を実測確定。+0x408 / +0x40C / +0x414 / +0x418 / +0x41C は再測定でも発火せず用途未確定。
- 0xCB–0xFD は JVM 仕様で未割当の域だが、本機では 51 件全てが自身の番号のエントリへハンドラ配送される（実測）。文献上は JCOTTR の設定可能オプコードの範囲とされるが、本機に JCOTTR が存在するかは未確認。
- 安全上の運用ルール：ユーザモードで JIDR 以外の Jazelle 設定レジスタを**読まない**（設定値はシャドウ保持のみ）。なお「読むと実機が再起動する」という旧記録は、2026-12 の再測定では確認していない（再測定のプローブは読取り命令自体を含まない）。未処理例外が再起動に至ること自体は再測定でも観測されており、BER（Brain Exception Reporter）を JIT デバッガとして登録すると再起動なしに例外を捕捉できることを実測で確認した（Jazelle 起源のフォルトも捕捉できた）。
- （旧ラインの成果）Avian（JVM）への Jazelle 統合ミニマム（キャンペーン J-B）が実機で完走：`runs=253 returned=251 bail=0 npe=1 aioobe=1 cfginv=1`、BAIL も後続測定で実機確定（nar 回で bail=3）。経緯は `campaigns/CAMPAIGN-JB.md`。

### DCP / PXP / OCRAM

- **DCP**：ユーザモードから OCRAM 経由で **SHA-256 ジョブをエンドツーエンド実行できる**ことを実測。DCP のバスマスタは OCRAM へ到達し、ダイジェストは **全体バイト反転** の形で書き戻される（読み取り時にバイト順を戻す必要あり）。通常 RAM の物理アドレス取得（LockPages 等）は全変種失敗で未達成。Scalpel で物理アドレスを読む運用経路は PaHelper で実証待ち。
- **PXP**：レジスタへの到達と読み取りは実測済み（CTRL=0x000ca146 はファームウェア構成の残留）。全容解明キャンペーンのフェーズ1（レジスタ全ダンプ用 PxpProbe1）を構築済みで実機待ち。
- **OCRAM**：物理アドレス 0x00000000 から 128KB。オフセット＝物理アドレスで、DMA バッファとして使用可能（DCP ジョブで実証）。

記録は `campaigns/PROBE-DCP.md`（DCP）と `campaigns/CAMPAIGN-PXP.md`（PXP）。

## 構成

| パス | 内容 | 位置づけ |
|---|---|---|
| `specs/latest/jazelle-scrapbox-fixed.txt` | Jazelle 仕様の正本（最新の実装メモ） | **現行・正本** |
| `specs/latest/jazelle-implementation-spec.md` | QEMU 実装用仕様書（出所タグ付き、未確定事項一覧つき） | 現行 |
| `specs/share/` | 仕様書の共有版（`jazelle-spec.md`、Cosense 用コピー `jazelle-spec-cosense.md`、`dcp-spec.md`、`ocram-spec.md`） | 現行 |
| `specs/dcp-spec.md` / `specs/ocram-spec.md` | DCP / OCRAM 仕様の内部版 | 現行 |
| `probes-2026-12/` | 2026-12 の再測定で作成したプローブ／テストソース一式（E1/E3、E2、E4a、全域スイープ JzSweep、0xFF 切り分け JzFF v1 / v2、追加測定 JzExtra / JzCvCheck、全再測定 JzAll、BerFault、BER ビルド記録）。`src/` が本体（共通部品は `src/common/`）、`readme/` が各パッケージの手順書、`tools/` が解析スクリプトと統合結果表 `sweep_merged.tsv` | 現行の測定系 |
| `reports/jazelle-bytecode-table.md` | 全バイトコード実測対応表。再測定と全件機械照合済み | 現行参照可 |
| `reports/` のその他 | 旧ラインの報告・調査記録（`jvm-jazelle.md` 等）と、2026-12 再測定の設計・ビルド・判定報告（`p0-cpu-identification.md`、`community-sources.md`、`ber-mechanism.md`、`e2-*.md`、`e4a-*.md`、`sweep-*.md`、`jzff-*.md`、`jzextra-*.md`、`jzall-*.md`、`jzall2-build.md` 等） | 旧ライン分は歴史的記録、再測定分は判定の根拠記録（本文は当時のまま） |
| `campaigns/` | 作業ログ：`CAMPAIGN-JB.md`（Avian 統合）、`CAMPAIGN-JU.md`（Jazelle 未確定事項）、`CAMPAIGN-W.md`（自前 JVM の到達限界）、`CAMPAIGN-PXP.md`（PXP 全容解明）、`PROBE-DCP.md`（DCP/PXP/OCRAM マップ可否プローブ） | 歴史的記録 |
| `results/` | 実機結果の生データ（一次資料）：旧ライン分（`probes-2026-11-30/`、`jzavian-2026-12-01/`、`jzall-2026-12-02/`、`jzlight-2026-12-03/`、`jzfinal-2026-12-03/`、`dcpprobe.txt`）と 2026-12 再測定分（`jzprobe-e1e3*-realdevice-2026-12-06/`、`berfault-realdevice-2026-12-06/`、`jzprobe-e2*-realdevice-2026-12-06/`・`-2026-12-07/`、`jzprobe-e4a*-realdevice-2026-12-07/`、`jzsweep*-realdevice-2026-12-07/`・`-2026-12-08/`、`jzff-realdevice-2026-12-09/`、`jzff-v2-realdevice-2026-12-09/`、`jzextra-realdevice-2026-12-09/`、`jzall-realdevice-2026-12-11/`） | 一次資料 |

旧 `probes/` と `hw/` のツリーは整理済みで現存しません（プローブは `probes-2026-12/` に置き換え、hw 配下の記録は `campaigns/` / `results/` へ統合）。

## 注意

- `probes-2026-12/` の JzFF（0xFF 切り分け用）は、実機が固まりリセットが必要になる前提の実験用です。実行前に同梱 README を必ず確認してください。設定レジスタの読取りを含むプローブは現行一式には含まれません。
- 収録していないもの：eMMC / SD イメージ、ツールチェーンのバイナリ、ビルド中間物。これらは再生成可能な大きなファイルのため除外しました。
