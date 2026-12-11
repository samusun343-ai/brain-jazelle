# E2 実機結果の判定 (2026-12-06, フェーズ15)

一次資料: `results/jzprobe-e2-realdevice-2026-12-06/` (親ログ、子ログ3件、BER ログ3件、sha256 記録済み)。
BER ログの日付は実機時計の 2026-09-16 表記。

## 1. 実機で起きたこと (実測)

全3ケースとも attempt 1 の「config written, before BXJ」の直後で子が終了し、終了コードは
全て 0xC0000005。再起動はなく、親は全ケースを完走した (DONE 到達)。BER が3件とも捕捉した。

| ケース | BER ログ | 例外 | PC (=Address) | LR | 主要レジスタ |
|---|---|---|---|---|---|
| e2_main | 2026-09-16_046D0042.log | 0xC0000005 | 0xEAFA11BD | 0x001D0000 (bytecode+0) | R0=0, R6=0x001A0000 (jstack 基底) |
| e2_lr | 2026-09-16_05FB0042.log | 0xC0000005 | 0xEAFA0FAD | 0x001D0003 (bytecode+3) | R0=4, R1=2, R6=0x001A0004 (jstack+4) |
| e2_op | 2026-09-16_048A0096.log | 0xC0000005 | 0xEAFA10CD | 0x00012DAC (exe 内スタブ) | R0=0, R6=0x001A0000 |

全件で R5=0x00190000 (表基底)、SP=0x001C2000 (ハンドラスタック最上位＝スタブ未実行)、
PSR は 0xA0000030 / 0x80000030 / 0x00000030 (いずれも J ビット=0)。

## 2. PC の照合 (決定的)

3件の PC は、いずれも**ハンドラ表のエントリに書かれていた ARM 分岐命令のワードそのもの**である。
パッケージ収録 exe の `jz_stub_addrs` と表構築式 (probe_e2.c setup_areas) から逆算すると:

- 0xEAFA11BD = 表 idx 260 (オフセット +0x410) のエントリ語 (スタブ 0x00014B0C への分岐命令)
- 0xEAFA0FAD = 表 idx 172 (オフセット +0x2B0、バイトコード 0xAC ireturn) のエントリ語 (スタブ 0x0001416C への分岐命令)
- 0xEAFA10CD = 表 idx 220 (オフセット +0x370、バイトコード 0xDC) のエントリ語 (スタブ 0x000146AC への分岐命令)

つまり CPU はハンドラ配送時に**エントリのワードを読み、それを PC にロードした**。
エントリには分岐命令ではなく**ハンドラのアドレス**が入っていなければならない。
これが3ケース全滅の単一の原因である (後述の Hackspire 実例・jazelle-wii 実装でも裏取り済み)。

## 3. ケース別の読み (実測からの判定)

- **e2_main**: 初回進入で +0x410 (Configuration Invalid) へ配送された (idx 260、LR=bytecode+0、
  スタック空)。仕様書 §5 の記述通りであり、CV はこの配送でハードウェアが自動設定したはずである。
- **e2_lr**: ireturn まで到達した (idx 172)。LR=bytecode+3 は ireturn の位置、R0=4 は iadd の結果、
  R6=jstack+4 はスタックがフラッシュされ結果1ワードがメモリ側に残った形と整合する。
  **iconst_2, iconst_2, iadd がハードウェアで実行された**ことの実測証拠である。
  CV が立っていた理由は、e2_main の +0x410 配送で設定された CV がプロセスを跨いで残っていた
  ためと解釈できる (WinCE は Jazelle を一切管理しないという前提と整合するが、この解釈自体は推定)。
- **e2_op**: LR に置いた exe 内スタブ (0x00012DAC) の先頭バイト 0xDC がバイトコードとして
  配送された (idx 220)。exe の実バイト列でも 0x12DAC の先頭は 0xDC であることを確認した。

## 4. web 調査 (論点別)

### 4.1 JPR の意味と値の形式
- ARM 公式 (Cortex-A9 TRM の Jazelle DBX レジスタ説明、一次資料): CP14 c3 は
  **Jazelle Parameters Register (JPR)** で、配列ディスクリプタのオフセット類を設定する:
  BSH [21:17]、sADO [16:12]、ARO [11:8]、STO [7:4]、ODO [3:0]。
  **アドレスレジスタではない** (物理／仮想の区別も、シフトも存在しない)。
- 今回書いた 0x1200 は sADO=+1、ARO=2 と解釈でき、配列レイアウトのパラメータとしては
  あり得る値である。配列を使わない今回のバイトコードでは実害はなかった。
- **ハンドラ表のポインタは JPR ではなく R5 のビット [31:10]** (1024 バイト整列) に置く。
  今回のプローブは R5=表基底も正しく設定していたため、配送先の表自体は正しく引かれていた。
  E2 設計側の「JPR が表に関係する」という理解は誤りであり、訂正する。

### 4.2 ハンドラ表のエントリ形式と配置制約
- Hackspire の実例 (コミュニティの実測資料、TI-Nspire の ARM926EJ-S): ireturn 用に
  `adr r0, ireturn` / `str r0, [r5, #0xAC * 4]` と、**ハンドラのアドレスをエントリに格納**している。
- jazelle-wii (Wii Starlet = ARM926EJ-S 上の動作実装、一次資料に近い実装記録):
  `src/arm/table.s` は全エントリを `.4byte <HANDLER>` (アドレス) で構成している。
- 配置制約: 表基底は 1024 バイト整列 (R5 の下位10ビットが兼用フィールドのため)。
  今回の表 (VirtualAlloc、0x00190000) はこの制約を満たしていた。
- 今回の実測 (PC=エントリ語) は上記2資料と完全に一致する。分岐命令を書いた当方の形式が誤り。
- なお cs140e の学生実験リポジトリには専用エントリへ分岐命令を置く表が見られるが (二次資料)、
  今回の AJ2 実測とは一致しないため採用しない。

### 4.3 BXJ のレジスタ規約と ireturn の扱い
- Hackspire: 「lr を BXJ はバイトコードのアドレスとして使う。ハンドラ呼出し時、lr には
  配送対象バイトコードのアドレスが入る」。実例では BXJ オペランド r12 に ARM 側の
  フォールバック先 (jazelle_unavailable) を置く。
- jazelle-wii の arm_code.s も同一構成: r12=exit_jazelle (ARM 側退出先)、lr=バイトコード、
  `bxj r12`。JOSCR (c1) には 2 (CV=1) を、JMCR (c2) には 1 (JE=1) を直接書いている。c3 は書かない。
- 今回の実測はこれと一致する: バイトコード PC は lr (e2_op で lr 側のバイトが配送された)、
  オペランドは ARM 側の宛先である。
- ireturn はハードウェア未実装側で、ハンドラ配送される。配送前にスタックはメモリへ
  フラッシュされる (Hackspire)。結果は [r6-4] から読むのが実例の方式で、今回の実測
  (R6=jstack+4、R0=4) とも矛盾しない。

### 4.4 成功構成との差 (今回の構成との差分)
1. **表エントリ形式**: 成功構成はアドレス格納。当方は分岐命令 → 全滅の原因。これが主因。
2. **JMCR の値**: 成功構成は 1 (JE のみ)。当方は 0x20000001 (JE + AP ビット [29])。
   今回のバイトコードでは無関係だが、成功構成に合わせるのが無難。
3. **CV の立て方**: 成功構成は JOSCR (c1) に CV=1 を直接書く。当方は仕様書 §5 に従い
   JOSCR に触らず +0x410 配送経由で立てた。実測ではこの経路も機能した (e2_main で配送発生、
   e2_lr で進入成立) ため、必須の変更ではない。ただし再起動後の初回は必ず +0x410 を踏む。
4. **JPR (c3)**: 成功構成は書かない。当方は 0x1200 を書いた (配列パラメータとして無害)。
5. 専用エントリのオフセット割当: Hackspire は +0x400 NPE / +0x404 OOB / +0x40C JE=0 /
   +0x410 Configuration Invalid / +0x414 Prefetch Abort。jazelle-wii の table.s は
   専用エントリが5つで INVALID_CONFIG が +0x40C の位置に来る並びになっており、Hackspire と
   ずれている (二次的な実装差異として記録)。**AJ2 実測では Configuration Invalid 配送先は
   +0x410 で、Hackspire と一致した。**

## 5. 判定

- **Jazelle 進入は AJ2 実機で成立した。** 根拠: e2_lr で iconst_2 / iconst_2 / iadd が
  ハードウェア実行され (R0=4、LR=bytecode+3、R6 の進行)、ireturn が正しいエントリへ
  配送された。trivial 実装ではない。
- **BXJ のバイトコードアドレスは lr である**ことが、e2_op / e2_lr の対比で確定した。
- **+0x410 Configuration Invalid 配送**が初回進入で発生することが確定した (e2_main)。
- **失敗原因はハンドラ表のエントリ形式** (アドレスではなく分岐命令を書いた) に特定できた。
  次回はエントリへ `jz_stub_addrs[i]` のアドレスそのものを書けばよい。
- BER による捕捉も3件全てで機能し、再起動はなかった。Jazelle 起源の配送失敗 (未マップ
  アドレスへのフェッチ) も通常の AV として BER に届くことが分かった。
- 未確定: ハンドラが実際に実行された先の挙動 (アドレス形式に直した後の +0x410 再試行、
  ireturn ハンドラでの結果回収) は次回の実機で確定する。CV のプロセス跨ぎ持続は推定のまま。

## 6. 参照 URL

- Hackspire — Jazelle (コミュニティ実測資料): https://www.hackspire.org/Jazelle/
- jazelle-wii (Wii Starlet 上の動作実装、著者ブログ): https://aramya.neocities.org/jazelle-wii/
  および GitHub リポジトリ thamugadi/jazelle-wii (`src/arm/table.s`, `src/arm/arm_code.s` を実読)
- ARM 公式 Cortex-A9 TRM — Jazelle Parameters Register (c3=JPR の定義):
  https://support.arm.com/documentation/ddi0388/f/Jazelle-DBX-registers/CP14-Jazelle-register-descriptions/Jazelle-Parameters-Register
- ARM 公式 Cortex-A9 TRM — JMCR (AP ビット [29] 等の定義):
  https://support.arm.com/documentation/ddi0388/h/Jazelle-DBX-registers/CP14-Jazelle-register-descriptions/Jazelle-Main-Configuration-Register?lang=en
- QEMU trivial Jazelle パッチ投稿 (ARM DDI 0100I のレジスタ構成の整理、二次資料):
  https://lists.gnu.org/archive/html/qemu-arm/2016-11/msg00017.html
- cs140e-jazelle 実験リポジトリ (二次資料、専用エントリの形式は実測と不一致のため不採用):
  http://lair.masot.net/git/cs140e-jazelle.git/patch/?id=c0c9eadbfae1aacae4c75e7745dc7b3ebf460cb5
