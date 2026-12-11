# P0: Brain の CPU コア同定 (フェーズ2)

作成: 2026-12-05
方法: コミュニティ資料を最優先し、eMMC の読み取り専用検査 (実測) で交差確認した。既存 repo 資料 (二次資料) は結論の根拠に使っていない。Brain Hackers Scrapbox の Jazelle ページはユーザー自身の執筆のため除外した (reports/community-sources.md 参照)。
eMMC の扱い: 読み取り専用で検査したのみ (書き込み・マウント・QEMU 起動なし)。検査前後で sha256 が原本と一致することを確認した (2987f8e9…cae64f、報告書末尾)。

## 結論

- **対象機種: SHARP Brain PW-AJ2** (2019年10月発売、中学生モデル) — eMMC 内の一次証拠で同定した (証拠 E-1)。
- **SoC: NXP (Freescale) i.MX28 系**。型番グレード (i.MX283 等) はこの eMMC からは確定できない (後述「未確定」)。
  - WinCE カーネル (NK) 自身が持つプロセッサ情報文字列が "i.MX28 / Freescale i.MX28 EVK" であり、BSP が Freescale の i.MX28 EVK PDK 由来であることが NK 内のパス文字列で確認できる (E-2)。
  - コミュニティの分解実測では同世代 Brain の SoC 刻印は MCIMX283DVM4B (E-6)。ただしこれは他機種の実測であり、対象機の刻印を直接見たわけではない。
- **CPU コア: ARM926EJ-S (ARMv5TEJ)** — NK のプロセッサ情報文字列 (E-2) と NXP 公式データシート (E-7) の双方で一致。**P0 はこれで確定とする。**
  - したがって次フェーズ以降の主たる参照系は ARMv7 系ではなく **ARMv5TEJ / ARM926EJ-S 系** (ARM DDI 0100I の Jazelle 章、Hackspire の ARM926EJ-S 実測等) である。フェーズ1計画書が併記していた ARMv7 系資料 (Cortex-A 系 TRM の JOSCR/JMCR) は、ビット定義の参考にはなっても Brain 実機の主系ではない、と位置づけを改める。
- **Jazelle の実装形態 (trivial か否か) は未確定**。ただし ARM926EJ-S での非 trivial な実働例が Wii の Starlet で実証されている (E-8) ため、「コア世代的に trivial しかあり得ない」という前提は置けない。最終判定は特権モードでの JIDR 実測 (E4 系) が必要で、期待値は 0x64100004 (E-9)。

## 証拠 (実測 = eMMC 読み取り専用検査)

### E-1. [実測] p1 (FAT32) ルートの VERSION.TXT が機種を名指す
- 場所: パーティション1 (FAT32、開始セクタ 1624073) ルートディレクトリ、`VERSION TXT` (48 バイト)。
- 内容 (実測、そのまま):
  ```
  0.80
  ED-AJ2
  PWAJ2
  PWSXXXX
  ```
- 言えること: この eMMC のデータ領域はプラットフォーム "ED-AJ2"、機種 "PWAJ2" (= PW-AJ2) 向けである。
- 裏付け: Brain 本体の version.txt が機種情報を保持するファイルであることは Brain Hackers の version-txt-dumper (コミュニティ) でも前提にされている (community-sources #3)。
- 言えないこと: 本体基板の刻印などハードウェア実物そのものの確認ではない (eMMC イメージ内の自己申告である)。

### E-2. [実測] p3 (NK イメージ) の OAL プロセッサ情報と BSP パス
- 場所: パーティション3 (開始セクタ 2304、32MiB、WinCE NK イメージ格納領域)。
- プロセッサ情報文字列 (UTF-16LE、イメージ内オフセット 0x121876 付近に連続): `ARM926EJ-S` / `MX28` / `Freescale` / `Freescale i.MX28 EVK` / `i.MX28`
  - これは WinCE OAL の OALIoCtlProcessorInfo が返すプロセッサ情報 (コア名・ベンダ・プラットフォーム名) の文字列群とみられる (近傍に `+OALIoCtlProcessorInfo(...)` 等の OAL ログ文字列がある)。
- BSP パス文字列 (複数): `C:\WINCE600\PLATFORM\iMX28-EVK-PDK1_9\SRC\...`、`C:\WINCE600\PLATFORM\COMMON\SRC\SOC\MX28_FSL_V2_PDK1_9\...`、ドライバパス内に `SRC\EDNA2\...` (キーボード、タッチ等)。
  - ドライバ名にも EDNA2 系統が現れる: `keybd_EDNA2.dll`、`SDBus_EDNA2.dll`、`SDMEMORY_EDNA2.DLL` 等。
- カーネルビルド文字列: `Windows CE Kernel for ARM (Thumb Enabled) Built on May  7 2012 at 12:47:43`
- 言えること: この NK は Freescale i.MX28 EVK 用 WinCE 6.0 BSP を土台に、SHARP の EDNA2 系統ドライバを載せたビルドであり、カーネル自身が CPU コアを ARM926EJ-S と申告している。
- 言えないこと: SoC の型番グレード (i.MX280/283/287 のどれか)。BSP は i.MX28 ファミリ共通であり、文字列はファミリ名までしか与えない。

### E-3. [実測] NK / ブート領域のプラットフォーム名 (ED-AA2 / ED-SH6 / ED-AJ2 の関係)
- パーティション2 (開始セクタ 256、512KiB) のヘッダ (オフセット 0x523e4): `SHARP   ED-AA2  V030`
- パーティション3 先頭 (オフセット 0x121008 付近): `SHARP   ED-AA2  V030` と `ED-SH6`
- 一方で E-1 の VERSION.TXT は `ED-AJ2 / PWAJ2`。
- WCEPRJ.EXE (p1 ルート) 内の PDB パス: `d:\WorkSpace\svn_release\branches\PW-AA2AJ2\EDColor3\... \EDAA2SDK (ARMV4I)\Release\wceprj.pdb`
- 言えること: NK 側のプラットフォーム名は ED-AA2 (バージョン 030) で、データ側は ED-AJ2。アプリケーションビルドのブランチ名 "PW-AA2AJ2" が示す通り、PW-AA2 と PW-AJ2 は同一ソフトウェア系統を共有する。SHARP 公式のアップデート情報でも PW-AA2 と PW-AJ2 は常に対で扱われる (community-sources #21)。
- 言えないこと: ED-SH6 の文字列が NK ヘッダに併記される理由 (共通イメージの対象リスト等) は、このイメージだけからは断定しない。PW-SH6 と同一 NK かどうかも未確認。

### E-4. [実測] NK 内に Jazelle の明示文字列はない
- p2/p3 を走査し、`Jazelle` の文字列 (ASCII / UTF-16 とも) は0件だった。
- `java` のヒットは辞書単語リストや Java クラス参照 (`[Ljava/lang/String;` を含むモジュール) であり、Jazelle の証拠にはならない。
- 言えること: 少なくとも NK の文字列レベルでは、WinCE 側が Jazelle を意識している痕跡は見つからなかった (E1〜E3 の前提として記録する。Jazelle の有無そのものは文字列では決まらない)。

### E-5. [実測] パーティション構成 (参考)
- MBR: p1 = FAT32 (データ/辞書)、p2 = 512KiB (ブート系、ED-AA2 ヘッダ)、p3 = 32MiB (NK イメージ)、p4 = FAT16 (BOOK 領域)。
- eMMC 総容量 8GB はコミュニティ実測の同世代機 (THGBM4G6D2HBAIR 8GB) と整合するが、容量は機種同定の決め手には使っていない。

## 証拠 (コミュニティ資料)

### E-6. [コミュニティ] Brain の世代と SoC の対応
- puhitaku (Brain Hackers) の世代整理: 2012〜2020年機 = NXP i.MX28 (ARMv5TEJ) + 128MiB DRAM + Windows CE (community-sources #7)。PW-AJ2 は 2019年発売でこの範囲に入る。
- 日経クロステック (Brainux 著者): 第2世代 = i.MX283 (community-sources #8)。
- Brain Hackers Scrapbox の分解実測 (PW-A9300、wordtank Z900): SoC 刻印 MCIMX283DVM4B、eMMC 8GB (community-sources #4, #5)。
- Qiita / Notion の PW-SH6 実測系記録: PW-SH6 = i.MX283 / ARM926EJ-S (ARMv5TEJ) 454MHz / RAM 128MiB (community-sources #10, #11)。
- Brain Hackers linux-brain の DTS: PW-SH1 以降が `fsl,imx28` 互換で統一 (community-sources #1, #2)。
- 言えること: コミュニティの複数独立ソースが「2012〜2020年の WinCE 世代 Brain = i.MX28 系 (実測刻印は i.MX283)」で一致し、E-2 の実測と矛盾しない。
- 言えないこと: PW-AJ2 実機そのものの分解・刻印確認はコミュニティ資料にも (今回の調査範囲では) 見つからなかった。SoC グレードの最終確定には実機分解か、SoC のレジスタ (例: アナログ/デジタル ID 系) の実測が要る。

### E-7. [公式] i.MX28 のコアは ARM926EJ-S
- NXP i.MX28 データシート (IMX28CEC Rev.4): "The core of the i.MX28 is NXP's implementation of the ARM926EJ-S core, with speeds of up to 454 MHz" (community-sources #19)。
- これにより「i.MX28 系 SoC ⇒ コアは ARM926EJ-S」が公式に裏付けられ、E-2 の自己申告と一致する (交差確認成立)。

## 証拠 (Jazelle 研究資料 — 次フェーズへの知見)

### E-8. [コミュニティ] ARM926EJ-S の Jazelle は実働しうる (Wii Starlet)
- thamugadi/jazelle-wii: Starlet (ARM926EJ-S) 上で特権側から Jazelle モードを設定し、JVM バイトコードを直接実行した PoC が実在する (community-sources #12)。
- 重要な留保 (同 repo の明記): ネイティブ未対応のバイトコードは定義済み ARM ハンドラが必要で、ireturn 以外のハンドラは未実装のため大半のプログラムは失敗する。つまり「Jazelle に入れる」ことと「例外/未対応時の受け口をどう作るか」は一体の問題であり、これは WinCE 側で例外を捕まえる本プロジェクトの課題設定と同型である。

### E-9. [コミュニティ] JIDR の期待値と読み方 (ARM926EJ-S)
- Hackspire (TI-Nspire = ARM926EJ-S 実機コミュニティ): JIDR のフィールド実測 — Architecture=6、Implementor=0x41、Subarchitecture=0 (Jazelle V1)、subarch-defined=4 → **期待 JIDR = 0x64100004**。JOSCR (c1): CD=bit0 / CV=bit1、JMCR (c2): JE=bit0。ハンドラテーブルのオフセット定義 (+0x40C: JE=0 で突入、+0x410: Configuration invalid で CV が自動的に 1、+0x414: Prefetch Abort) とレジスタ規約 (r5 bit10–31 = ハンドラテーブル、要 1024 バイト境界) も実測整理されている (community-sources #17)。
- libjz: JIDR 読みはカーネルモード手順 (JOSCR に 2 を書いてから MRC) で行い、ユーザーモードでの CP14 Jazelle アクセス (jzk* 関数) は未定義命令例外になる (community-sources #15)。
  - これは E1 (ユーザーモードから JIDR 読みを SEH で囲む) の解釈に直結する: ユーザーモードで未定義命令になるのは「Jazelle が無い」証拠ではなく、特権分離の想定内挙動である可能性が高い。E1 の結果は E3 (対照実験) と E4 (特権側読み) とセットで初めて意味を持つ。

## 未確定事項と、確定に必要な証拠

1. **SoC の型番グレード** (i.MX283 か否か): コミュニティ実測は同世代他機種のもの。確定には (a) PW-AJ2 実機の分解/刻印、または (b) SoC のチップ ID レジスタの実機/QEMU 実測が必要。P0 の主目的 (コア同定) には影響しない (ファミリ内は全て ARM926EJ-S、E-7)。
2. **Jazelle が trivial 実装かどうか**: 静的証拠では決まらない。特権モードで JIDR を読み、0x64100004 (非 trivial の Jazelle V1) か 0 (trivial の RAZ) かを実測する必要がある (E4 の課題)。QEMU パッチ報告 (community-sources #18) が示す通り、エミュレータ上の JIDR は実機の代わりにならない。
3. **WinCE カーネルが Jazelle を有効化しているか (JE/CV の初期値)**: NK の文字列からは分からない (E-4)。特権側での JOSCR/JMCR 実測が必要。
4. **ED-SH6 併記の意味と NK の機種間共通範囲**: 追加の実測 (他機種イメージとの比較等) がない限り断定しない。

## 既存 repo 資料 (二次資料) との関係

- 本フェーズでは repo/specs 等を根拠に使っていないため、個別主張との真偽照合は行っていない。
- 記録しておく食い違いは1点: フェーズ1計画書 (本サンドボックス reports/) は ARMv7 系資料を ARM926EJ-S 系と併記していたが、P0 の結論により主系は ARMv5TEJ に確定した。計画書の実験設計 (E1〜E4) 自体はこの結論と矛盾しないが、解釈の基準は ARMv5TEJ 側 (DDI 0100I、Hackspire、libjz) に置く。

## 検査の完全性

- 対象: `~/workspace/sandboxes/brain-jazelle/emmc.img` (サンドボックス内に eMMC はこの1つのみ。他に再生成可能な大きな作業ファイルはなく、ストレージ整理で削除したものはない)。
- 検査後 sha256: 2987f8e99f934ef82c41f4cd66399f57e3dfba4321e54f47b0d766c1a7cae64f (原本と一致、書き込みなし)。
