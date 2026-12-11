# コミュニティ資料一覧 (フェーズ2 / P0 調査で収集)

収集: 2026-12-05
方針: ユーザー指定によりコミュニティ資料を最優先する。Brain Hackers Scrapbox の Jazelle 関係ページはユーザー自身の執筆のため、証拠・参考として使わない (下記「除外」に記録のみ)。
種別: [コミュニティ] / [公式] / [実測] を明記する。

## A. SHARP Brain の機種・SoC・CPU に関する資料

1. [コミュニティ] Brain Hackers (GitHub org) — linux-brain
   - URL: https://github.com/brain-hackers/linux-brain
   - 著者/組織: Brain Hackers。"Linux kernel source tree for SHARP Brain series (PW-SH1 or later)"
   - 証拠: `arch/arm/boot/dts/imx28-brain.dtsi` (https://github.com/brain-hackers/linux-brain/blob/brain/arch/arm/boot/dts/imx28-brain.dtsi) は `#include "imx28.dtsi"`、`model = "SHARP Brain PW-SH1"`、`compatible = "sharp,pw-sh1", "fsl,imx28"`、メモリ 128MiB。Brain の Linux 移植が i.MX28 前提で構築されていることの実コード証拠。

2. [コミュニティ] Brain Hackers (GitHub org) — buildbrain / Brainux
   - URL: https://github.com/brain-hackers/buildbrain (検索経由で確認。派生チュートリアル: https://vintage2000.org/linux_on_sharp_brain)
   - 証拠: 機種別 DTB が `imx28-pwsh1` 〜 `imx28-pwsh7` と命名され、Sx1〜Sx7 世代を通じて i.MX28 系 DTB を使う構成。nk.bin のファイル名表 (EDSA1EXE.BIN 等、機種系統ごとの EBOOT 命名規則)。

3. [コミュニティ] Brain Hackers (GitHub org) — version-txt-dumper
   - URL: https://github.com/brain-hackers/version-txt-dumper
   - 著者/組織: Brain Hackers (2022-04 作成)。
   - 証拠: 「Shows the body of version.txt in SHARP Brain」— Brain 本体内の version.txt が機種同定情報を持つファイルとしてコミュニティに認識されていること。本フェーズで eMMC 内 VERSION.TXT を一次証拠に使った方法の裏付け。

4. [コミュニティ] Brain Hackers Scrapbox — PW-A9300 (Jazelle 以外のページ)
   - URL: https://scrapbox.io/brain-hackers/PW-A9300
   - 証拠: 分解・回路解析の実測記録。「CPU: Freescale MCIMX283DVM4B」「eMMC: TOSHIBA THGBM4G6D2HBAIR 8GByte」。ブートログに EBOOT のデバイス名 `MX2843204`、NK イメージ読込先 0x40200000 等。i.MX28 世代 Brain の SoC 型番 (MCIMX283) の実機分解証拠。
   - 注: 対象は PW-A9300 (旧世代機) であり、対象機 (PW-AJ2) そのものの分解記録ではない。SoC ファミリの傍証としてのみ使う。

5. [コミュニティ] Brain Hackers Scrapbox — Canon wordtank Z900 (Jazelle 以外のページ)
   - URL: https://scrapbox.io/brain-hackers/Canon_wordtank_Z900
   - 証拠: ハードウェア欄「SoC: MCIMX283DVM4B」「eMMC: Toshiba THGBM4G6D2HBAIR 8GB」、EBOOT 表示 "Microsoft Windows CE Ethernet Bootloader 1.0 for MX28"。同世代プラットフォームの構成が他社機でも共通である傍証。

6. [コミュニティ] Brain Hackers Scrapbox — PW-A7400 (Jazelle 以外のページ)
   - URL: https://scrapbox.io/brain-hackers/PW-A7400
   - 証拠: 基板・ブートログの実測記録 (NK ファイル名 EDNA3EXE.BIN 等)。EDNA 系プラットフォーム命名の傍証。

7. [コミュニティ] Takumi Sueda (@puhitaku, Brain Hackers) — 詳解・電子辞書で Linux がブートするまで (Speaker Deck, Brain Hackers Meetup #1, 2021-10-31 公開)
   - URL: https://speakerdeck.com/puhitaku/boot-linux-on-sharp-brain-explained
   - 証拠: Brain 世代整理 — 2011年機は東芝 TMPA9xx (ARMv4)、2012〜2020年機は NXP i.MX28 (ARMv5TEJ) + 128MiB DRAM + Windows CE、2021年機は i.MX 7ULP。i.MX28 のオンチップ ROM/RAM、ARM926EJ-S コアの図。対象機 PW-AJ2 (2019年発売) はこの整理では i.MX28 世代に入る。

8. [コミュニティ/メディア] 日経クロステック — 中古電子辞書がパソコンに変身！ (Brainux 著者による解説、2022年)
   - URL: https://xtech.nikkei.com/atcl/nxt/column/18/02170/083100006/
   - 証拠: 「第2世代が NXP (旧 Freescale) の i.MX283」「2022年7月時点では第2世代の i.MX283 への対応が最も整備」。SoC の世代対応表。

9. [コミュニティ] Brain wiki (wiki3.jp) — 第5世代ページ (世代整理の参照)
   - URL: https://wiki3.jp/brain/page/113
   - 証拠: 2021年機で SoC が i.MX 7ULP に刷新された経緯、対象型番表。それ以前 (〜2020年) の世代と区別するための参照。

10. [コミュニティ] Qiita — 電子辞書 SHARP Brain PW-SH6 を Nerves/Elixir で KIOSK 端末にした (kurokouji)
    - URL: https://qiita.com/kurokouji/items/66ddd4884cefbc89d736
    - 証拠: 「PW-SH6 の中身は NXP i.MX283 (ARM926EJ-S、454MHz、RAM 128MiB)」「SoC: NXP i.MX283、ARM926EJ-S (ARMv5TEJ) 454MHz、FPU なし」。PW-SH6 は対象機と同年 (2019年) の Sx6 世代機で、対象 eMMC の NK ヘッダにも ED-SH6 の文字列があるため、プラットフォーム近接機種の実測系証拠として使う。

11. [コミュニティ] Notion — Brain PW-SH6 Linux化 (Brainux) 導入記録
    - URL: https://app.notion.com/p/Brain-PW-SH6-Linux-Brainux-41369f08f9f881288da7efdf3a0e042a
    - 証拠: 「機種: PW-SH6 (Sx6世代 / i.MX283 / ARMv5)」「デバイスツリー名 imx28-pwsh6」。上記10の交差確認。

## B. Wii / ARM926EJ-S / i.MX28 の Jazelle 研究資料

12. [コミュニティ] thamugadi/jazelle-wii (GitHub, 2024-11-25 作成)
    - URL: https://github.com/thamugadi/jazelle-wii
    - 証拠: Wii の Starlet (ARM926EJ-S) 上で、特権側で Jazelle モードを設定し JVM バイトコードを直接実行した実働 PoC。「多くの命令はネイティブ未対応で、定義済み ARM ハンドラが必要。ireturn 以外は未実装で大半のプログラムは失敗する」「ハンドラの置き場は src/arm/instr_handlers.s」。ARM926EJ-S の Jazelle が (少なくとも Starlet では) trivial でなく実働することの実証。

13. [コミュニティ] WiiBrew — Hardware/Starlet
    - URL: https://wiibrew.org/w/index.php?title=Hardware/Starlet&diff=117040&oldid=116553 (差分ページ経由で確認)
    - 証拠: Starlet = NEC ARM926EJ-S SoC、243MHz、例外ベクタは 0xFFFF0000。ARM926EJ-S の例外まわりの実機知見。

14. [コミュニティ/ブログ] Rodrigo Copetti — Wii Architecture | A Practical Analysis
    - URL: https://www.copetti.org/writings/consoles/wii/
    - 証拠: Starlet は ARM926EJ-S で 'J' は Jazelle (Java バイトコードの専用実行ユニット) を示す、という整理。

15. [コミュニティ] SonoSooS/libjz (GitHub, 2021-06-03 作成) — Jazelle ドライバとドキュメント
    - URL: https://github.com/SonoSooS/libjz
    - 証拠 (E1〜E4 に直接効く実測知見):
      - JIDR の読みはカーネルモードで行う手順が示されている: `MOV r0,#2; MCR p14,7,r0,c1,c0,0` (JOSCR に CV 設定) の後 `MRC p14,7,r0,c0,c0,0` (JIDR 読み)。
      - 「Jazelle コアが存在すれば例外が発生せず、ビットパターンの特徴的な値が返る」。ARM11 MPCore での実測 JIDR = 0x74100064。
      - ARM926EJ-S (ARMv5TEJ) は Jazelle を持つ既知の CPU として列挙。
      - `jzk*` 関数 (カーネルモード専用) はユーザーモードで実行すると未定義命令例外になる、と明記 — ユーザーモードからの CP14 Jazelle アクセスが未定義命令になることの実装経験による裏付け。

16. [コミュニティ] neuschaefer/jzvm (GitHub, 2023-11-23 作成) — Jazelle DBX 実験
    - URL: https://github.com/neuschaefer/jzvm
    - 証拠: Jazelle DBX は BXJ で入る、ARM926EJ-S と ARM1176JZF-S に広く搭載、ソフトウェアサポートは希少でハードウェアは公開文書化されていない、という整理と、オープンな実装・文書化の試み。

17. [コミュニティ] Hackspire wiki — Jazelle (TI-Nspire = ARM926EJ-S の homebrew コミュニティ)
    - URL: https://hackspire.org/index.php/Jazelle
    - 証拠 (ARM926EJ-S 実機ベースの詳細):
      - JIDR のフィールド実測: 下位 12bit (subarch-defined) = 4、Subarchitecture = 0 (Jazelle V1)、Implementor = 0x41 (ARM)、Architecture = 6。すなわち ARM926EJ-S 系の期待 JIDR = 0x64100004。
      - JOSCR: bit0 = CD、bit1 = CV。JMCR: bit0 = JE。
      - ソフトウェアハンドラテーブルのレイアウト: +0x000–0x3FF 未処理バイトコード、+0x400 NullPointer、+0x404 配列範囲外、+0x40C JE=0 で Jazelle に入った、+0x410 Configuration invalid (CV=0; 入ると CV が自動で 1)、+0x414 命令途中の Prefetch Abort。
      - レジスタ規約: r5 の bit10–31 がハンドラテーブルへのポインタ (1024 バイト境界)、r6 = スタックトップ、r7 = ローカル変数、lr = バイトコードアドレス (BXJ は lr を使う)。
      - サンプルコード: JOSCR=2 (CV)、JMCR=1 (JE) を設定してから BXJ で入る手順。

18. [コミュニティ/ML] James Bates — QEMU trivial Jazelle 実装パッチ (qemu-arm, 2016-11-03)
    - URL: https://lists.gnu.org/archive/html/qemu-arm/2016-11/msg00017.html
    - 証拠: ARM DDI 0100I (ARMv5 系 ARM) の Jazelle 章の要約 — CP14 レジスタ (JIDR/JMCR/JOSCR) の位置、trivial 実装では BXJ=BX かつ3レジスタが RAZ/WI になること、JIDR 読みで trivial か否かを切り分けるテスト手法。QEMU (ユーザーモード) では JIDR が 0 で trivial と判定された実測報告を含む。

## C. 公式資料 (裏取り用)

19. [公式] NXP i.MX28 データシート (IMX28CEC Rev.4, 2018-10 / Mouser 掲載の NXP 文書)
    - URL: https://www.mouser.jp/datasheet/2/302/IMX28CEC-3138281.pdf
    - 証拠: 「The core of the i.MX28 is NXP's implementation of the ARM926EJ-S core, with speeds of up to 454 MHz」「ARM926EJ-S CPU running at 454 MHz: 16KB I-cache / 32KB D-cache」。i.MX28 系 SoC の CPU コアが ARM926EJ-S であることの一次裏付け。

20. [公式] NXP i.MX283 製品ページ
    - URL: https://www.nxp.jp/products/i.MX283
    - 証拠: i.MX283 の機能一覧 (LCD コントローラ、eMMC 4.4 対応、BCH 等)。型番ファミリの位置づけ。

21. [公式] SHARP 製品アップデート情報
    - URL: https://jp.sharp/support/dictionary/update/
    - 証拠: 「PW-AA2、PW-AJ2 のバージョン情報を掲載 (2019/09/26)」「対象機種 PW-AA2、PW-AJ2 / 最新バージョン 1.4」— PW-AJ2 と PW-AA2 が同時期・同一系統として扱われる公式情報 (eMMC 内 PDB パス "PW-AA2AJ2" と整合)。

## 除外 (ユーザーの執筆のため)

- Brain Hackers Scrapbox の Jazelle 関係ページ — ユーザー自身の執筆のため、参考に値しないとして除外した (内容は根拠にも引用にも使っていない)。
