# PXP 全容解明キャンペーン (2026-12-03 開始)

## 目的と完了定義

SHARP Brain (PW-AJ2 / ED-AJ2、WinCE、i.MX28) の PXP (Pixel Pipeline) を、ユーザモードの自作アプリから実機でどこまで使えるかを実測で解明する。DCP キャンペーン (work-dcp/PROBE-DCP.md) で確立した到達経路 (SharpLib EdMmMapIoSpace / VMCopy IOCTL 0x80002007) と DMA バッファ迂回 (OCRAM 配置) を前提に進める。

**「全容解明」の完了定義** (全て PASS である必要はなく、全項目に実測判定が付くことが完了):

| 段階 | 内容 | 判定物 |
|---|---|---|
| フェーズ1 | レジスタマップ確定 (公開情報の整理 + 実機全域ダンプによる裏付け)、バージョン確定 (オフセットと値。存在しない/特定不能ならその根拠つき記録) | 本ファイルのマップ表 + PxpProbe1 結果 |
| フェーズ2 | 基本ジョブ (OCRAM バッファでの 1:1 コピー) の実機完走と期待値照合 | PxpProbe2 結果 (設計は本ファイル §4) |
| フェーズ3 | 各機能の実機確認: 塗りつぶし (背景色)、拡大/縮小、回転・反転、色空間変換 (CSC)、アルファ合成 (AS) — 機能ごとに小プローブ + ホスト側期待値計算で照合 | 機能ごとの判定行 |
| フェーズ4 | 統合: 実機で確認できた事実のみで仕様書 (reports/pxp-spec.md) を書き、未確定事項を明記して締める | 仕様書 |

到達限界が出た項目は「観測限界・到達限界」として理由つきで記録し、推測で PASS にしない。

## 既知の出発点 (実測済み)

- PXP レジスタ到達: DCP プローブ第1弾 (2026-12-01 実機) で物理 0x8002A000 を M3 経路でマップし、CTRL (+0x000) = `0x000ca146`、+0x0F0 = `0x079b076c` を読み取り済み (work-dcp/PROBE-DCP.md)。
- CTRL の解釈 (下記 §2 の新世代ヘッダのフィールド配置を仮定した読み): ENABLE=0 (アイドル)、IRQ_ENABLE / NEXT_IRQ_ENABLE = 1、ROTATE0=1 (ROT_90)、ROTATE1=2 (ROT_180)、VFLIP1=1、WFE_A / WFE_B = 1、CLKGATE=0 / SFTRST=0 (クロック供給あり)。**リセット値ではなく、ファームウェアが設定した構成が残っている**と読める。Brain 解析ラインの静的調査でも PXP にはファームウェア使用証拠があった (DCP とは対照的)。したがってクロック未供給の問題は無い見込みで、ジョブ投入時のレジスタ退避・復元が必須になる (フェーズ2設計 §4 の安全条件)。
- +0x0F0 は第1弾では「VERSION 候補」としたが、下記マップでは **PS_PITCH** に当たる。値 0x079b076c は下位16ビット (PITCH 本体) = 0x076c = 1900 バイトと読める一方、上位16ビットが予約フィールドのはずが 0x079b と非ゼロで、新世代ヘッダの定義と完全には整合しない。フェーズ1のダンプとフェーズ2の書込み/読み戻しで確定する (未確定事項 §5)。
- DMA バッファ: 通常 RAM の物理アドレス取得は全滅確定 (LockPages 全変種 gle=0x06、work-dcp 第3弾)。PXP の入出力バッファは DCP で完走実績のある **OCRAM 配置 (物理 0x00000000〜、オフセット=物理アドレス)** を前提とする。PXP のバスマスタが OCRAM へ届くか自体がフェーズ2の判定対象 (DCP は届いたが PXP は別マスタなので未確定)。

## 1. 公開情報の出所

| 出所 | 内容 | 位置づけ |
|---|---|---|
| Linux メインライン V4L2 ドライバ `drivers/media/platform/nxp/imx-pxp.c` + `imx-pxp.h` (Philipp Zabel / Pengutronix、2018 年に i.MX6ULL 向けに提出、後に i.MX7D 対応追加) | レジスタ定義は Freescale の `pxp_dma_v3.h` (Xml Revision 1.77) 由来。ドライバは legacy パイプラインのみ使用 | レジスタマップの主たる出所 |
| 同ドライバのパッチ序文 (patchwork, 2018-09-06) | 「PXP は i.MX23 から i.MX7 まで各世代に存在し、本ドライバの使う legacy パイプラインは i.MX6UL/6SX/6SL/**i.MX28**/i.MX23 の旧世代へも拡張が容易なはず」と明記 | i.MX28 の PXP が legacy パイプライン世代である根拠。ただしメインラインの実対応は i.MX6ULL / i.MX7D のみで、**i.MX28 実機での裏付けは公開情報には無い** |
| i.MX7D 対応パッチ序文 (2023-01, spinics) | 「PXP にはバージョン レジスタがあり、i.MX6ULL と i.MX7D では同じ値を返す」と明記。ドライバは HW_PXP_VERSION を読んで表示する | バージョン レジスタの存在自体は公開情報で確認。**オフセットは今回参照した 2018 年版ヘッダには含まれず** (バージョン検出は 2023 年に追加)、§5 の未確定事項 |
| i.MX28 リファレンスマニュアル (MCIMX28RM Rev.1, 2010) | PXP 章が存在すること自体は目次で確認 | 本キャンペーンでは RM 本文のレジスタ表を直接参照できていない。マップの確定は実機ダンプで行う |

**確定と推測の分け方**: 以下のマップ表で「世代」欄が legacy のものは i.MX28 にも存在する見込みが高い (ドライバ序文の記述に基づく推定であり実機未確認)。0x1D0 以降は新世代 (i.MX6/7) で追加されたブロックで、i.MX28 での存在は不明 — フェーズ1ダンプで「値が構造を持つか / 0 や 0xFFFFFFFF の連続か」を見て判定する。最終確定は全て実機ダンプとフェーズ2以降の書込み/読み戻しで行う。

## 2. レジスタマップ (公開情報による整理、実機確定はフェーズ1以降)

ベース物理アドレス 0x8002A000。各レジスタは +0x04 に SET、+0x08 に CLR、+0x0C に TOG の別名を持つものがある (CTRL / STAT / OUT_CTRL / PS_CTRL で確認。表では本体のみ記載)。

| オフセット | 名称 | 内容 | 世代 |
|---|---|---|---|
| 0x000 | CTRL | 制御 (ビット表は下記) | legacy |
| 0x010 | STAT | 状態・割込み・AXI エラー・現在ブロック座標 | legacy |
| 0x020 | OUT_CTRL | 出力フォーマット等 (下記) | legacy |
| 0x030 | OUT_BUF | 出力バッファ物理アドレス | legacy |
| 0x040 | OUT_BUF2 | 第2出力バッファ (2プレーン出力用) | legacy |
| 0x050 | OUT_PITCH | 出力ピッチ (下位16ビット、バイト数) | legacy |
| 0x060 | OUT_LRC | 出力右下座標 (X: bits29:16、Y: bits13:0) | legacy |
| 0x070 | OUT_PS_ULC | 出力内 PS 左上座標 (同形式) | legacy |
| 0x080 | OUT_PS_LRC | 出力内 PS 右下座標 | legacy |
| 0x090 | OUT_AS_ULC | 出力内 AS 左上座標 | legacy |
| 0x0A0 | OUT_AS_LRC | 出力内 AS 右下座標 | legacy |
| 0x0B0 | PS_CTRL | PS (処理面) 入力フォーマット等 (下記) | legacy |
| 0x0C0 | PS_BUF | PS 入力バッファ物理アドレス | legacy |
| 0x0D0 | PS_UBUF | PS U プレーン物理アドレス | legacy |
| 0x0E0 | PS_VBUF | PS V プレーン物理アドレス | legacy |
| 0x0F0 | PS_PITCH | PS ピッチ (下位16ビット)。**第1弾で VERSION 候補と誤認したオフセット** | legacy |
| 0x100 | PS_BACKGROUND_0 | PS 背景色 (下位24ビット) | legacy |
| 0x110 | PS_SCALE | 拡大率 (XSCALE: bits14:0、YSCALE: bits30:16、固定小数点) | legacy |
| 0x120 | PS_OFFSET | PS オフセット (X: bits11:0、Y: bits27:16) | legacy |
| 0x130 | PS_CLRKEYLOW_0 | PS カラーキー下限 (下位24ビット) | legacy |
| 0x140 | PS_CLRKEYHIGH_0 | PS カラーキー上限 | legacy |
| 0x150 | AS_CTRL | AS (アルファ面) 制御 (下記) | legacy |
| 0x160 | AS_BUF | AS 入力バッファ物理アドレス | legacy |
| 0x170 | AS_PITCH | AS ピッチ (下位16ビット) | legacy |
| 0x180 | AS_CLRKEYLOW_0 | AS カラーキー下限 | legacy |
| 0x190 | AS_CLRKEYHIGH_0 | AS カラーキー上限 | legacy |
| 0x1A0 | CSC1_COEF0 | CSC1 係数0 (BYPASS: bit30、YCBCR_MODE: bit31、C0/オフセット内蔵) | legacy |
| 0x1B0 | CSC1_COEF1 | CSC1 係数1 | legacy |
| 0x1C0 | CSC1_COEF2 | CSC1 係数2 | legacy |
| 0x1D0 | CSC2_CTRL | CSC2 制御 | 新世代 (i.MX28 存在不明) |
| 0x1E0–0x230 | CSC2_COEF0–5 | CSC2 係数 | 新世代 (同上) |
| 0x240 | LUT_CTRL | LUT 制御 | 新世代 (同上) |
| 0x250 | LUT_ADDR | LUT アドレス | 新世代 (同上) |
| 0x260 | LUT_DATA | LUT データ | 新世代 (同上) |
| 0x270 | LUT_EXTMEM | LUT 外部メモリ | 新世代 (同上) |
| 0x280 | CFA | CFA (ベイヤー処理) | 新世代 (同上) |
| 0x290 | ALPHA_A_CTRL | アルファ A 制御 | 新世代 (同上) |
| 0x2A0 | ALPHA_B_CTRL | アルファ B 制御 | 新世代 (同上) |
| 0x2B0 以降 | (NEXT / VERSION / POWER 等が新世代にはあるとされる) | **オフセット未特定** — フェーズ1ダンプ範囲 (〜0x2FC) に含めて実測で拾う | 未確定 |

### CTRL (0x000) の主なビット (imx-pxp.h)

| ビット | 名称 | 意味 |
|---|---|---|
| 31 | SFTRST | ソフトリセット |
| 30 | CLKGATE | クロックゲート (1 でクロック停止) |
| 28 | EN_REPEAT | 繰り返し実行 |
| 27 / 26 | ENABLE_ROTATE1 / 0 | 回転ブロック 1 / 0 の有効化 |
| 25 | ENABLE_LUT | LUT 有効化 |
| 24 | ENABLE_CSC2 | CSC2 有効化 |
| 23 | BLOCK_SIZE | 0=8x8、1=16x16 |
| 21 | ENABLE_ALPHA_B | アルファ B 有効化 |
| 20 | ENABLE_INPUT_FETCH_STORE | 入力フェッチ/ストア有効化 |
| 19 / 18 | ENABLE_WFE_B / A | イベント待ち (LCD ハンドシェイク系) |
| 17 | ENABLE_DITHER | ディザ有効化 |
| 16 | ENABLE_PS_AS_OUT | PS/AS をそのまま出力 |
| 15 / 14 | VFLIP1 / HFLIP1 | パス1の縦/横反転 |
| 13:12 | ROTATE1 | パス1回転 (0/90/180/270) |
| 11 / 10 | VFLIP0 / HFLIP0 | パス0の縦/横反転 |
| 9:8 | ROTATE0 | パス0回転 (0/90/180/270) |
| 4 | ENABLE_LCD0_HANDSHAKE | LCD0 ハンドシェイク |
| 2 / 1 | NEXT_IRQ_ENABLE / IRQ_ENABLE | 割込み有効化 |
| 0 | ENABLE | 処理開始 (セットでジョブ開始) |

### STAT (0x010) の主なビット

| ビット | 名称 |
|---|---|
| 31:24 / 23:16 | BLOCKX / BLOCKY (処理中ブロック座標) |
| 15:12 / 7:4 | AXI_ERROR_ID_1 / _0 |
| 10 / 9 | AXI_READ_ERROR_1 / AXI_WRITE_ERROR_1 |
| 8 | LUT_DMA_LOAD_DONE_IRQ |
| 3 | NEXT_IRQ |
| 2 / 1 | AXI_READ_ERROR_0 / AXI_WRITE_ERROR_0 |
| 0 | IRQ0 (ジョブ完了) |

### OUT_CTRL (0x020) / PS_CTRL (0x0B0) / AS_CTRL (0x150) の要点

- OUT_CTRL: FORMAT (bits4:0)、INTERLACED_OUTPUT (bits9:8)、ALPHA_OUTPUT (bit23)、ALPHA (bits31:24、出力アルファ値)。
- PS_CTRL: FORMAT (bits5:0)、WB_SWAP (bit6、ワード内バイト順入替)、DECY (bits9:8、0=無効、1/2/3=1/2・1/4・1/8 間引き)、DECX (bits11:10、同)。
- フォーマット値 (OUT/PS 共通系): ARGB8888=0x0 (PS には無し)、RGB888=0x4、RGB888P=0x5 (OUT のみ)、ARGB1555=0x8、ARGB4444=0x9、RGB555=0xC、RGB444=0xD、RGB565=0xE、YUV1P444=0x10、UYVY1P422=0x12、VYUY1P422=0x13、Y8=0x14、Y4=0x15、YUV2P422=0x18、YUV2P420=0x19、YVU2P422=0x1A、YVU2P420=0x1B。PS のみ YUV422=0x1E / YUV420=0x1F も定義あり。
- AS_CTRL: ALPHA_CTRL (bits2:1、0=Embedded、1=Override、2=Multiply、3=ROPs)、ENABLE_COLORKEY (bit3)、FORMAT (bits7:4、値は OUT 系と同番号)、ALPHA (bits15:8)、ROP (bits19:16、0x0=MASKAS、0x3=MERGEAS、0xA=XORAS 等 16 種)、ALPHA0_INVERT (bit20)、ALPHA1_INVERT (bit21)。

## 3. フェーズ1: PxpProbe1 (構築済み、実機実行待ち)

設計: PXP レジスタへの**書込みは一切なし**。M3 を含む既存3経路 (DCP プローブ第1弾と同一コード) で 0x8002A000 を 0x1000 マップし、オフセット 0x000〜0x2FC を 4 バイト刻みで全ダンプ (192 ワード、`PXPREG_0xNNN=0x........` 形式)。0x40 バイトブロックごとに flush 付き `step:` マーカーを先行させる (読取りで落ちても停止点が残る)。末尾に CTRL / STAT / +0x0F0 の名前つき再掲と CTRL/STAT の安定性再読み取りを置く。結果は `\Storage Card\pxpprobe1.txt` (代替 `\pxpprobe1.txt`)。

ビルド値 (既存プローブと同じ検証基準):

- exe: `out/pxpprobe1.exe` = パッケージ内 `アプリ/PxpProbe1/AppMain.exe`、**7,680 バイト、sha256 `dd927a53a75fd2e2955cd4e6d99e1c44bfc336b8fca9635dd6efc89894faf6ed`**
- 輸入: **coredll のみ 12 件** (CreateFileW, WriteFile, FlushFileBuffers, CloseHandle, ExitThread, GetModuleHandleW, GetProcAddressA, LoadLibraryW, VirtualAlloc, VirtualFree, VirtualCopy, GetLastError — DCP プローブ第1弾と同一集合。EdMmMapIoSpace は実行時解決)
- **AppMain.blr verify: True**
- 配布 zip: `work-pxp/pxpprobe1.zip`、**3,704 バイト、sha256 `f3f2b0119e49f29890a6b6bc1b8eba210377dcc0f6fe576d8614aaf2fac30d0f`** (内容: アプリ/PxpProbe1/{AppMain.exe, AppMain.blr, index.din} + README-pxpprobe1.txt)
- ホスト側確認: exe 内に結果ファイル名 (UTF-16LE) と "EdMmMapIoSpace" / "PXPPROBE1 START" 文字列が含まれることを確認済み
- ソース: `probe_pxp.c`、`jz_log.h` (work-dcp から複写)、`build_probe_pxp.sh`、`README-pxpprobe1.txt`

### 事前登録した判定基準 (結果が戻ってから動かさない)

1. 完走: `PXP_method=3` かつ PXPREG 行が 192 行そろい、最終行 `PXPPROBE1 DONE` があること。
2. マップのアンカー: OUT_BUF (0x030) / PS_BUF (0x0C0) 等のバッファアドレス レジスタに物理アドレスらしい残留値があれば公開マップと本機の一致の傍証とする。CSC1_COEF0 (0x1A0) が係数らしい構造 (BYPASS ビットや係数フィールド) を持つかも傍証とする。
3. バージョン: ダンプ範囲内のいずれかのオフセットが「バージョンらしい値」(上位バイトが小さい非ゼロで残りが 0 に近い等、major/minor として読める形) を持ち、かつバッファアドレスやピッチ等の残留値として説明できない場合にのみ、そのオフセットをバージョン候補として採用する。**どのオフセットも該当しなければ「バージョン レジスタは 0x000–0x2FC のダンプからは特定不能」がフェーズ1の正式な判定**であり、プローブの失敗ではない。
4. +0x0F0: 周辺 (PS_BUF 0x0C0、PS_UBUF 0x0D0、PS_VBUF 0x0E0、PS_BACKGROUND 0x100) が公開マップと整合すれば +0x0F0 = PS_PITCH として確定し、値 0x079b076c は「下位16ビット=1900 バイトのピッチ、上位は新世代ヘッダの予約定義と異なる残留」と記録する。整合しなければマップ自体を再検討する。
5. 0x1D0 以降: 構造のある値が続けば新世代ブロックの存在を記録し、全て 0 / 0xFFFFFFFF なら「この世代には存在しない (または未実装で読み値が固定)」と記録する。どちらも断定はダンプ値の形に基づいて行い、名前の割り当ては公開マップとの一致範囲に限る。

## 4. フェーズ2設計: 最小コピージョブ (PxpProbe2、設計のみ — 構築はフェーズ1結果の後)

前提: バッファは全て OCRAM。作業領域は DCP 第3弾と同じ **オフセット 0x10000 から 8 KiB** (使用前に全量退避し、全終了経路で復元・照合する)。マップは M3 (EdMmMapIoSpace、非キャッシュ) で PXP (0x8002A000、0x1000) と OCRAM (0x0、0x20000) の2本。

バッファ配置 (16x16 ピクセル、RGB565、ピッチ 32 バイト、1面 512 バイト):

| 場所 | 物理アドレス | 内容 |
|---|---|---|
| OCRAM +0x10000 | 0x00010000 | PS 入力: ワード i (0..127) = `0x1000 + i` の識別パターン (CPU が非キャッシュ別名経由で書く) |
| OCRAM +0x10800 | 0x00010800 | OUT 出力: 0xAA センチネルで初期化 |

レジスタ書込み手順 (PXP はファームウェア使用中のため、**書込み前に 0x000–0x2FC 全レジスタを退避し、ジョブ終了後に全て復元**する。STAT は STAT_CLR 経由のクリアのみ):

1. ベースライン記録: CTRL / STAT を記録。
2. PS_CTRL (0x0B0) = `0x0000000E` (FORMAT=RGB565、DECX/DECY=無効、WB_SWAP=0)。
3. PS_BUF (0x0C0) = 0x00010000。PS_PITCH (0x0F0) = 32。PS_OFFSET (0x120) = 0。
4. PS_SCALE (0x110) = `0x10001000` (XSCALE=YSCALE=0x1000 を 1.0 とする公開ドライバ系の規約。**この符号化自体が本ジョブの検証対象**: 1:1 コピーが崩れれば真っ先にここを疑う)。
5. OUT_PS_ULC (0x070) = 0、OUT_PS_LRC (0x080) = `0x000F000F` (X=15, Y=15)。
6. OUT_AS_ULC (0x090) = 0、OUT_AS_LRC (0x0A0) = 0 (AS ウィンドウを空にして AS パスを無効化する、ドライバの慣行に従う)。
7. OUT_CTRL (0x020) = `0xFF00000E` (FORMAT=RGB565、ALPHA=0xFF)。OUT_BUF (0x030) = 0x00010800。OUT_PITCH (0x050) = 32。OUT_LRC (0x060) = `0x000F000F`。
8. STAT_CLR (0x018) に 0x1 を書いて IRQ0 をクリアし、STAT を記録。
9. 開始 (変種A): CTRL_SET (0x004) に ENABLE (bit0) のみを書く (ファームウェアの CTRL 構成を保持したまま開始)。
10. 完了判定: STAT の IRQ0 (bit0) をポーリング (上限 1,000,000 回、途中と最終で STAT / CTRL のスナップショットを記録)。CTRL.ENABLE の自動クリアも併せて記録する。
11. 照合: OUT 領域 128 ワードを PS パターンと全照合し、不一致数と最初の不一致 (オフセット・期待値・実値) を記録。
12. 変種B (変種A が NO_PROGRESS の場合のみ自動継続): レジスタを一旦全復元した上で、CTRL 本体へ `ENABLE` のみ (0x00000001) を書いて開始する (WFE_A/B 等のイベント待ちビットを落とした形)。ファームウェア構成と異なるため、ジョブ後に必ず全復元する。
13. 後始末: PXP 全レジスタ復元、OCRAM 作業領域復元 + 照合 (`ocram_restore_ok=`)、ベースライン再読み取り。

判定基準 (事前登録):

- `P2_result=PASS`: 完了 (IRQ0) し、OUT が PS パターンと完全一致。
- `P2_result=FAIL_MISMATCH`: 完了したが値が違う (不一致パターンを記録。PS_SCALE 符号化・フォーマット解釈の切り分け材料にする)。
- `P2_result=NO_PROGRESS`: 変種A・B とも完了せず (スナップショットで切り分け。PXP バスマスタが OCRAM へ届かない可能性と、データパス構成不足の可能性は、この段階では分離できないことを明記する)。
- 変種ごとの結果は `P2A_result=` / `P2B_result=` として独立に記録する。

安全条件: クロック制御レジスタ (CLKCTRL 等) には触れない。書込みは PXP ブロック内と OCRAM 作業領域のみ。PXP が表示パスに関与している可能性があるため、ジョブは1回だけ短時間で実行し、復元を全終了経路に置く。

## 5. 未確定事項 (フェーズ1開始時点)

1. バージョン レジスタのオフセット (公開ヘッダの 2018 年版に無く、2023 年版ドライバが読むことは判明。フェーズ1ダンプで候補を拾い、拾えなければ「特定不能」と記録)。
2. +0x0F0 = PS_PITCH 説と値の上位16ビット (0x079b) の意味 (世代差か、別フィールドか)。
3. 0x1D0 以降の新世代ブロック (CSC2 / LUT / CFA / ALPHA_A・B) が i.MX28 世代に存在するか。
4. PXP バスマスタが OCRAM へ到達できるか (フェーズ2)。
5. PS_SCALE の固定小数点符号化 (1.0 = 0x1000 説。フェーズ2の 1:1 コピーとフェーズ3の拡大で検証)。
6. データパス構成 (メインライン ドライバの data_path_ctrl0 相当 — どのブロックを有効化すれば PS→OUT が通るか) の i.MX28 世代での正解。フェーズ2は「ファームウェア構成の保持 (変種A)」と「最小構成 (変種B)」の2通りで切り分ける。

## 6. Scalpel 経由 PA の運用 (2026-12-04 追記)

フェーズ2設計 (§4) はバッファを全て OCRAM に置く前提だが、PA 取得にはもう1つの経路ができた。

- ユーザーがコミュニティから直接聞いた一次情報: 「物理アドレスと仮想アドレスのマッピングは Scalpel で見れる」。Scalpel (NexHawks 作、1.31) の画面は Brain Hackers Scrapbox「Scalpelでダンプ」で確認済み: 既定 VirMem 表示、`[VirMem]` タップで PhyMem へ切替、上部 `Address:` 入力で内容表示、下部 `[Dump]` でファイル化できる (詳細は reports/selector-scalpel-notes.md の追記)。
- DCP 側でこの運用を実証する **PaHelper** を構築済み (work-dcp/pa_helper.c、記録は work-dcp/PROBE-DCP.md の PaHelper 節): 通常 RAM のバッファの VA と識別パターンを提示して生存し、ユーザーが Scalpel で読んだ PA を入力ファイルで受け取り、パターン照合で検証してから DCP ジョブで照合する。
- **PXP への含意**: PaHelper で「Scalpel 経由の PA が DMA に使える」ことが実測確定すれば、PXP フェーズ2/3 でも同じ PA 取得が使える。特にフェーズ3 (拡大・回転・色変換等) ではフレームサイズが OCRAM の作業領域 (0x10000 から 8 KiB) に収まらないケースが出るため、通常 RAM バッファ + Scalpel PA が事実上必須の経路になる。フェーズ2の最小コピー (512 バイト×2面) は OCRAM で足りるので現設計のまま先行でき、Scalpel 経路は PaHelper の実測結果が戻ってからフェーズ2の変種として追加するかを判断する。
- なお Scalpel は LockPages の代替であり、PFN スケーリング照合 (<<8 の CE 規約か等) は Scalpel からは検証できない (得られるのは PA そのもの)。この点は DCP 側の記録と共通。

## MEMORY 追記提案 (親がサンドボックス MEMORY.md へ統合する用)

- **PXP 全容解明キャンペーン開始 (2026-12-03)、フェーズ1構築完了・実機実行待ち**: 作業は work-pxp/、記録は work-pxp/CAMPAIGN-PXP.md。完了定義は段階制 (フェーズ1=レジスタマップ+バージョン確定、2=OCRAM バッファでの基本コピージョブ完走、3=塗りつぶし/拡大/回転/色変換/アルファ合成の各機能確認、4=仕様書統合)。公開マップは Linux メインライン imx-pxp.h (Freescale pxp_dma_v3.h 由来) を主出所とし、legacy パイプライン (0x000–0x1C0) は i.MX28 世代にも存在する見込み (ドライバ序文の記述に基づく推定)、0x1D0 以降の新世代ブロックは存在不明と整理。既測 CTRL=0x000ca146 はリセット値ではなくファームウェア構成の残留 (ROTATE0=90°、ROTATE1=180°+VFLIP1、WFE A/B 有効、ENABLE=0、クロック供給あり) と読み直した。+0x0F0 は公開マップでは PS_PITCH であり第1弾の VERSION 候補説は後退 (値の上位16ビット 0x079b は未確定のまま)。PxpProbe1 (読み取り専用、0x000–0x2FC の192ワード全ダンプ) を構築: exe 7,680B、sha256 dd927a53…、輸入 coredll 12件のみ、blr verify: True、zip は work-pxp/pxpprobe1.zip (sha256 f3f2b011…)。バージョン判定を含む事前登録基準と、フェーズ2 (最小コピージョブ、OCRAM 配置、レジスタ全退避・復元つき) の設計まで CAMPAIGN-PXP.md に記録済み。
- **PXP への Scalpel 経由 PA の含意 (2026-12-04 追記)**: CAMPAIGN-PXP.md §6 に新節。ユーザー一次情報「PA/VA マッピングは Scalpel で見れる」に基づく PA 取得運用は、DCP 側の PaHelper (work-dcp/pa_helper.c、pahelper.zip) で先に実証する。実測確定すれば PXP でも同じ取得法が使え、特にフェーズ3 (OCRAM 作業領域に収まらないフレームサイズ) では通常 RAM バッファ + Scalpel PA が必須経路になる。フェーズ2の最小コピーは OCRAM で足りるため現設計で先行可能。
