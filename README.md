# brain-jazelle

SHARP Brain（PW-AJ2 / ED-AJ2、ARM926EJ-S / i.MX28、Windows CE）上で **Jazelle DBX を実機実測**し、あわせて同じ SoC のハードウェアブロック（DCP / PXP / OCRAM）をユーザモードから使うための調査を行ったプロジェクトの、作業ログ・生成物・成果物の置き場です。

すべての実測は実機（PW-AJ2 / ED-AJ2）で行いました。QEMU の ARM926 Jazelle は trivial 実装のため、Jazelle の挙動判定は実機でのみ行っています。

## 要点

### Jazelle / Java

- **BXJ によるバイトコードのハードウェア実行を実機で確認**（プローブC v2: path=1、result=4、再起動なしで完走）。固定設定は JMCR=0x20000001（JE=1、AP=1 直接ポインタ）/ JPR=0x1200。
- **全バイトコード分類が完了：ハード実行 136 / ハンドラ 119 / 停止 1**（136+119+1=256、2026-12-05〜12-08 の再測定 JzSweep で全件を取り直し確定）。HANDLER の 119 件は例外なく自身の op 番号のエントリへの配送。impdep1（0xFE）は HANDLER/254、impdep2（0xFF）は BXJ 進入後に復帰も配送もなく停止（2回再現、機序は未確定）。
- 専用エントリは +0x400（null、iaload で確定）/ +0x404（範囲外、iaload で確定。進入時 r12 に要素アドレスの計算位置が残る）/ +0x410（設定無効）を実測確定。+0x408 / +0x40C / +0x414 / +0x418 / +0x41C は再測定でも発火せず用途未確定。
- 0xCB–0xFD は JVM 仕様で未割当の域だが、本機では 51 件全てが自身の番号のエントリへハンドラ配送される（実測）。文献上は JCOTTR の設定可能オプコードの範囲とされるが、本機に JCOTTR が存在するかは未確認。
- 安全上の運用ルール：ユーザモードで JIDR 以外の Jazelle 設定レジスタを**読まない**（設定値はシャドウ保持のみ）。なお「読むと実機が再起動する」という旧記録は、2026-12 の再測定では確認していない（再測定のプローブは読取り命令自体を含まない）。未処理例外が再起動に至ること自体は再測定でも観測されており、BER（Brain Exception Reporter）を JIT デバッガとして登録すると再起動なしに例外を捕捉できることを実測で確認した（Jazelle 起源のフォルトも捕捉できた）。
- Avian（JVM）への Jazelle 統合ミニマム（キャンペーン J-B）が実機で完走：`runs=253 returned=251 bail=0 npe=1 aioobe=1 cfginv=1`、BAIL も後続測定で実機確定（nar 回で bail=3）。

### DCP / PXP / OCRAM（hw/）

- **DCP**：ユーザモードから OCRAM 経由で **SHA-256 ジョブをエンドツーエンド実行できる**ことを実測。DCP のバスマスタは OCRAM へ到達し、ダイジェストは **全体バイト反転** の形で書き戻される（読み取り時にバイト順を戻す必要あり）。通常 RAM の物理アドレス取得（LockPages 等）は全変種失敗で未達成。Scalpel で物理アドレスを読む運用経路は PaHelper で実証待ち。
- **PXP**：レジスタへの到達と読み取りは実測済み（CTRL=0x000ca146 はファームウェア構成の残留）。全容解明キャンペーンのフェーズ1（レジスタ全ダンプ用 PxpProbe1）を構築済みで実機待ち。
- **OCRAM**：物理アドレス 0x00000000 から 128KB。オフセット＝物理アドレスで、DMA バッファとして使用可能（DCP ジョブで実証）。

## 構成

| パス | 内容 |
|---|---|
| `specs/` | 仕様書（内部版）。Jazelle / DCP / OCRAM の3本 |
| `specs/share/` | 仕様書の共有版（単発共有用に独立化した版） |
| `reports/` | 報告書・調査記録（Jazelle 総合報告、バイトコード対応表、プローブE、「未定義」再検証、Selector/Scalpel 調査、Avian / Entier / 自前 JVM / Doom の各報告） |
| `campaigns/` | キャンペーン記録（J-U: Jazelle 未確定事項、J-B: Avian 統合、W: 自前 JVM の到達限界） |
| `probes-2026-12/` | 2026-12 の再測定で新規作成したテストソース一式（E1/E3、E2、E4a、全域スイープ JzSweep、0xFF 切り分け JzFF、BerFault、BER ビルド記録）。旧 `probes/` は削除し、本ディレクトリに置き換えた |
| `results/` | 実機結果の証拠テキスト（プローブ A–E、Avian 統合 v2、JzAll、JzLight、JzFinal の各回） |
| `hw/campaigns/` | DCP プローブ記録（PROBE-DCP）、PXP キャンペーン記録 |
| `hw/probes/src/` | DCP プローブと PaHelper のソース |
| `hw/probes/src-pxp/` | PXP プローブのソース |
| `hw/probes/packages/` | DCP / PXP / PaHelper の実機パッケージ（zip） |
| `hw/results/` | DCP プローブ第1弾の実機結果 |

## 注意

- `probes-2026-12/` の JzFF（0xFF 切り分け用）は、実機が固まりリセットが必要になる前提の実験用です。実行前に同梱 README を必ず確認してください。設定レジスタの読取りを含むプローブは現行一式には含まれません。
- 収録していないもの：eMMC / SD イメージ、ツールチェーンのバイナリ、ビルド中間物。これらは再生成可能な大きなファイルのため除外しました。
