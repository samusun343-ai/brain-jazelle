# brain-jazelle

SHARP Brain（PW-AJ2 / ED-AJ2、ARM926EJ-S / i.MX28、Windows CE）上で **Jazelle DBX を実機実測**し、あわせて同じ SoC のハードウェアブロック（DCP / PXP / OCRAM）をユーザモードから使うための調査を行ったプロジェクトの、作業ログ・生成物・成果物の置き場です。

すべての実測は実機（PW-AJ2 / ED-AJ2）で行いました。QEMU の ARM926 Jazelle は trivial 実装のため、Jazelle の挙動判定は実機でのみ行っています。

## 要点

### Jazelle / Java

- **BXJ によるバイトコードのハードウェア実行を実機で確認**（プローブC v2: path=1、result=4、再起動なしで完走）。固定設定は JMCR=0x20000001（JE=1、AP=1 直接ポインタ）/ JPR=0x1200。
- **全バイトコード分類が到達可能な範囲で完了：ハード実行 136 / ハンドラ 118 / 未測定 2**（136+118+2=256）。未測定は impdep1 / impdep2 のみで、ロード可能なクラスファイルに現れ得ないため到達不能（障壁を明記）。直接イメージ方式での測定パッケージ（JzProbeU1）が実機待ち。
- 専用エントリは +0x400（null）/ +0x404（範囲外）/ +0x410（設定無効）を実測確定。+0x408 / +0x40C / +0x414 / +0x418 / +0x41C は累計580件超のテストで不発火で用途未確定。
- 0xCB–0xFD は「未定義」ではなく JCOTTR の **設定可能オプコード（configurable opcodes）** で、本機では変換表未設定のため全てハンドラに入る、と文献再検証で文言を更新済み。
- 安全上の確定事項：ユーザモードで JIDR 以外の Jazelle 設定レジスタを**読む**と実機が再起動する（内訳は未処理例外 → JIT デバッガの強制リセットが候補）。設定値はシャドウ保持のみとし、読取りは行わない。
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
| `probes/src/` | Jazelle プローブのソース一式（C / アセンブリ / テスト生成器 / ビルドスクリプト） |
| `probes/packages/` | 実機実行パッケージ（zip）。プローブ C v2 / D / D2 / E / U1、例外生存テスト、Avian 統合系（JzAvian / JzLight / JzFinal 等） |
| `results/` | 実機結果の証拠テキスト（プローブ A–E、Avian 統合 v2、JzAll、JzLight、JzFinal の各回） |
| `hw/campaigns/` | DCP プローブ記録（PROBE-DCP）、PXP キャンペーン記録 |
| `hw/probes/src/` | DCP プローブと PaHelper のソース |
| `hw/probes/src-pxp/` | PXP プローブのソース |
| `hw/probes/packages/` | DCP / PXP / PaHelper の実機パッケージ（zip） |
| `hw/results/` | DCP プローブ第1弾の実機結果 |

## 注意

- 実機プローブには再実行禁止のものが含まれます（旧プローブ B / C v1 は設定レジスタ読取りで必ず再起動するため。現行パッケージの README と報告書の安全制約を必ず確認してください）。
- 収録していないもの：eMMC / SD イメージ、ツールチェーンのバイナリ、ビルド中間物。これらは再生成可能な大きなファイルのため除外しました。
