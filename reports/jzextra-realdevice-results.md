# JzExtra v1 実機結果の判定 — 未測定項目のバッチ測定（44ケース全件完走）

作成: 2026-12-09（実機ログ受領・判定）
対象: SHARP Brain PW-AJ2（WinCE 6.0、ARM926EJ-S、JIDR=0x64100004）
設計根拠: [jzextra-build.md](jzextra-build.md)

## 1. 入力

ユーザーが実機で JzExtra v1 を実行し、戻しファイル3件がアップロードされた。サンドボックスへ保存済み（アップロード元とバイト一致を cmp で確認）:

- [results/jzextra-realdevice-2026-12-09/](../results/jzextra-realdevice-2026-12-09/) — jzex_summary.txt / jzex_result.txt / jzex_detail.txt

detail / result は固定名のため最終ケース（reg_tableswitch）の内容。summary に全44ケースの結果行と、regdump 対象7ケースの HIT 行が集約されている。任意パート JzCvCheck の戻しファイル（jzcv_summary.txt）は今回含まれていない（§7）。

全体: **44ケース全件が結果行を持ち、全件 exit=0、FAULT / TIMEOUT / NORESULT はゼロ**。TALLY: HANDLER=17、HW=26、SPECIAL=1。

## 2. 項目1: ゼロ除算 — 確定

| case | 結果 | 対照（正常系） |
|---|---|---|
| idiv_zero（42 ÷ 0） | HANDLER/108、status=1 | idiv_norm（42 ÷ 3）: HANDLER/108、status=1 |
| irem_zero（47 % 0） | HANDLER/112、status=1 | irem_norm: HANDLER/112、status=1 |
| ldiv_zero（42 ÷ 0） | HANDLER/109、status=1 | ldiv_norm: HANDLER/109、status=1 |
| lrem_zero（47 % 0） | HANDLER/113、status=1 | lrem_norm: HANDLER/113、status=1 |

確定したこと:

- **除数 0 でも配送先は変わらない**。idiv / irem / ldiv / lrem の全てが、正常系と同一の自身のエントリ（108 / 112 / 109 / 113）へ status=1 で配送された。専用エントリ（+0x408 等）は発火せず、status にも差はない。ゼロ除算の例外化はハードウェア側の特別扱いではなく、ハンドラ側の判断に委ねられることが確定した。
- idiv の regdump から、進入時のオペランド配置も正常系と同形であることが分かる（§6）: r0=被除数 42、r1=除数（zero では 0、norm では 3）。ハンドラは r1=0 を見て例外を判断できる状態で配送を受けている。

確定しなかったこと:

- 除算オーバーフロー（最小値 ÷ −1）の配送先は今回のケース表に含まれておらず、依然未測定。

## 3. 項目2: 配列まわり — ほぼ全件確定

### 3.1 arraylength の null — 確定

- arraylength_null: **SPECIAL/256（+0x400）、status=6**、hits=256。確定: **arraylength は null 参照で +0x400 へ status=6 で入る**。iaload の null と同一の専用エントリ・同一 status である。
- 進入時（HIT 行）: lr = バイトコード+1（arraylength の位置）、r0=0（null 参照そのもの）、r6 = jstack 基底+0、**r5 = 表基底+4**。E4a v3 の iaload 系（r5 = 表基底+9）と下位ビットが異なることは観測事実として記録する（下位ビットの意味づけ全般は依然未確定。スタック状態依存という読みは推測の域を出ない）。
- arraylength_norm: HW、r0=4（長さワード word[1]=4 がそのまま返る）。

### 3.2 各型ロードの要素レイアウト — 確定

型判定用配列（長さ16、データワード 0x11223344 / 0x55667788 / 0x99AABBCC / 0xDDEEFF00、データ開始 = word[2]）での結果:

| ケース | 結果値 | 判定 |
|---|---|---|
| iaload_typed_0 / _1 | 0x11223344 / 0x55667788 | word 単位（基準の再確認） |
| baload_0 / _1 / _4 | 0x44 / 0x33 / **0xFFFFFF88** | **バイト単位オフセット＋符号拡張**（idx4 = word3 の第0バイト 0x88 が 0xFFFFFF88 に拡張） |
| caload_0 / _1 / _3 | 0x3344 / 0x1122 / 0x5566 | **半ワード単位オフセット**（idx×2バイト） |
| saload_2 / _6 | 0x7788 / **0xFFFFFF00** | **半ワード単位オフセット＋符号拡張**（0xFF00 → 0xFFFFFF00） |
| laload_0 / _1 | スタック2ワード (0x11223344, 0x55667788) / (0x99AABBCC, 0xDDEEFF00) | **8バイト要素、低位ワード先行** |
| faload_0 / _1 | 0x11223344 / 0x55667788 | word 単位オフセット、ビットパターン素通し |
| daload_0 / _1 | laload と同じ2ワード | **8バイト要素、低位ワード先行** |
| aaload_0 / _1 | 0x001E0000（配列自身）/ 0x001D0000（バイトコード領域） | word 単位オフセット、参照値をそのままロード |

確定したこと: **JPR=0x1200 の下では、長さ=word[1]・要素開始=word[2] のレイアウトは iaload 以外の全ロード型（baload / caload / saload / laload / faload / daload / aaload）と arraylength にも同じく適用される**。要素サイズは型どおり（byte=1、char/short=2、int/float/参照=4、long/double=8）で、byte/short は符号拡張される。

確定しなかったこと:

- caload の拡張方式（ゼロ拡張か符号拡張か）は今回の測定値が全て 0x8000 未満の半ワードだったため判別できていない（JVM の char は符号なしであり、実害のある未確定ではないが、測定としては未判別と記録する）。
- ストア系（iastore 等）のレイアウト適用は今回測っていない（ロード系と arraylength のみ確定）。

### 3.3 負の長さの配列 — 確定

- neglen_arraylength: HW、**r0=0xFFFFFFFC**。確定: arraylength は長さワードをそのまま返す（0 への丸めも例外配送もない）。
- neglen_iaload_0 / _3: どちらも HW で要素 10 / 40 が返った。確定: **長さワード 0xFFFFFFFC の下ではインデックス 0 と 3 は範囲検査を通過する**。長さを符号付きの負値として解釈し全てを弾く動作ではない。検査の実装が符号なし比較であることと等価な振る舞いが観測された（比較方式そのものの同定はこの2ケースの範囲ではここまで）。

## 4. 項目3: JMCR FP=1 スポットチェック — 代表8件は分類不変（確定）

全件 JMCR=0x60000001（FP=bit30=1）で再実行し、FP=0 の全域マップ（[sweep-full-map.md](sweep-full-map.md)）とケース単位で照合した:

| case | FP=1 実測 | FP=0 マップ | 一致 |
|---|---|---|---|
| fadd_fp1 | HANDLER/98 | HANDLER/98 | ✓ |
| fdiv_fp1 | HANDLER/110 | HANDLER/110 | ✓ |
| i2f_fp1 | HANDLER/134 | HANDLER/134 | ✓ |
| fcmpl_fp1 | HANDLER/149 | HANDLER/149 | ✓ |
| dadd_fp1 | HANDLER/99 | HANDLER/99 | ✓ |
| iadd_fp1 | HW（r0=3） | HW | ✓ |
| iaload_fp1 | HW（r0=10） | HW | ✓ |
| nop_fp1 | HW | HW | ✓ |

確定したこと: FP 系5件・整数系2件・制御1件の代表8件では、**FP=1 にしても分類（HW / HANDLER と配送先エントリ）は FP=0 と変わらない**。FP=1 構成でも進入自体は正常に行える（nop_fp1）。

確定しなかったこと: 残り248件の FP=1 での分類は未測定（あくまでスポットチェックの範囲の確定）。

## 5. 項目4: ハンドラ配送時のレジスタ記録 — 観測確定

regdump の HIT 行が得られたのは7ケース（idiv_zero、idiv_norm、arraylength_null、reg_fadd、reg_getfield、reg_invokevirtual、reg_tableswitch）。横断して言えること:

### 確定したこと（観測）

- **r8 = 配送されたバイトコードの次のバイトコードのアドレス**が全7件で一貫した: idiv（lr=+3 → r8=+4、idiv は1バイト）、fadd（+2 → +3）、getfield（+1 → +4、3バイト命令のオペランドを越えた位置）、invokevirtual（+1 → +4、同）、tableswitch（+1 → +0x14 = バイトコード列の末尾、スイッチ表全体を越えた位置）、arraylength（+1 → +2）。lr が配送バイトコード自身を指すのに対し、r8 は「ハンドラ処理後に再開すべき位置」を指す値になっている。
- **オペランドは r0 / r1 とスタックメモリの両方に見える**: 2オペランド系（idiv: r0=42・r1=除数、スタック [r6-8]=42・[r6-4]=除数。fadd: r0=1・r1=2、スタックも同値）。1オペランド系（getfield / invokevirtual: r0=対象参照 0x001E0000、[r6-4]=同値。tableswitch: r0=キー 1、[r6-4]=同値）。
- **CPSR は全7件とも 0x60000010**（ARM 状態・ユーザモード。J ビット=0、すなわちハンドラ進入時点では Jazelle 状態を抜けている）。
- 通常エントリでは **r5 = 表基底そのもの**（下位ビット 0）。r4 = local0（0x001E0000）、r7 = ローカル領域基底（0x001B0000）も全件で規約どおり。
- r6 はスタック消費量と整合する（2オペランド系で基底+8、1オペランド系で基底+4、arraylength_null の +0x400 進入時は基底+0）。

### 確定しなかったこと

- CPSR のフラグビット（0x60000010 の Z/C 等）が何に由来するか、r5 下位ビットの符号化の内訳、r9 / r11 / r12（ハーネス・スタブ側の値を含む）の意味づけは、今回の観測だけでは確定しない。仕様書 §8 の「ハンドラ進入時のレジスタ意味づけの詳細」は、r8 の役割が判明した分だけ前進し、残りは未確定のまま。

## 6. CV に関する副次的観測

- warmup_nop の結果行は cv410=1（hits=172,260）で、以降の全ケースは cv410=0 だった。**JzExtra セッション開始時点では CV が未設定だった**ことが分かる。JzFF v2 のセッション（case 0 で hits に 260 を含む）で CV が設定されたはずであり、その後にリセット等で CV が失われたことを示唆するが、セッション間の操作はログに残っておらず、原因の特定はしない（観測事実のみ記録する）。

## 7. JzCvCheck（任意パート）について

- 今回の戻しファイルに jzcv_summary.txt は含まれておらず、**電源サイクル直後の +0x410 の有無は今回も未測定**のままである。

## 8. 仕様書への更新案（このタスクでは編集しない）

対象は repo/specs/jazelle-spec.md（内部版）と repo/specs/share/jazelle-spec.md（共有版）。節番号は共有版の現行構成による。

1. **§8「ゼロ除算・除算オーバーフローの配送先」**: ゼロ除算の分を確定へ移す — idiv / irem / ldiv / lrem は除数 0 でも自身のエントリ（108 / 112 / 109 / 113）へ status=1 で配送され、専用エントリは発火しない。本文（§6 の該当注記）へ記載し、未確定には除算オーバーフロー（最小値 ÷ −1）のみを残す。
2. **§8「ハンドラ系バイトコードの null 条件」**: arraylength の null が +0x400 / status=6 で確定した分を本文（§4.2 の +0x400 の項）へ移し、未確定の対象を aastore / checkcast / instanceof / getfield / monitorenter 等の残りに絞る。
3. **§8「JPR 解釈の iaload 以外への適用」**: ロード系全型と arraylength については確定へ移す — 長さ=word[1]・要素開始=word[2]、要素サイズ byte=1（符号拡張）/ char・short=2（short は符号拡張）/ int・float・参照=4 / long・double=8（低位ワード先行）。未確定にはストア系のみを残す。
4. **§8「負の長さの配列の扱い」**: 確定へ移す — arraylength は長さワード 0xFFFFFFFC をそのまま返し、iaload の範囲検査はインデックス 0 / 3 を通過させる（符号付きの負値として全拒否する動作ではない）。
5. **§8「JMCR の FP ビット = 1 での分類」**: 「未測定」から「スポットチェック済み」へ — 代表8件（fadd / fdiv / i2f / fcmpl / dadd / iadd / iaload / nop）は FP=1 でも分類不変。全件測定でない旨を残す。
6. **§8「ハンドラ進入時のレジスタ意味づけの詳細」**: 確定分を本文（§3 のレジスタ規約）へ追記する — 進入時 r8 = 次バイトコードのアドレス、オペランドは r0/r1 とスタックメモリの双方に現れる、CPSR=0x60000010（J=0）が全観測で一貫。r5 下位ビットの内訳等は未確定に残す。
7. **§4.2（+0x400 の項）**: arraylength の null も +0x400 / status=6 で入ることと、進入時 r5 = 表基底+4（iaload 系の +9 と異なる観測値）を追記する。
