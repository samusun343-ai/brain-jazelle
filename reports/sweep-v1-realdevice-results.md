# JzSweep v1 実機結果の判定（部分実行分）

- 対象: JzSweep v1（バイトコード全域スイープ、計画 256 ケース）
- 実機: SHARP Brain PW-AJ2
- ログ保存先: `results/jzsweep-realdevice-2026-12-07/`（jzsw_summary.txt、jzsw_c000–c090.txt、jzsw_r000–r090.txt、計 183 ファイル）
- 状況: ユーザー報告では実行中にフォルダ破損が発生し、実行は途中で止まった。本報告は回収できたログのみに基づく判定であり、破損の原因については断定しない（観測事実のみを §4 に記す）。

## 1. 実行できた範囲

- summary に記録されたケース: **91 件（op 0x00–0x5A）**。op 値は 0x00 から 0x5A まで欠落・重複なしの連番。
- 子ファイルも同範囲で揃っている: 詳細ログ c000–c090（91 件）、結果ファイル r000–r090（91 件）。ファイル番号（10進）は op 値と一致する。
- 全 91 件の子プロセス終了コードは 0x00000000。
- **未実行範囲: op 0x5B–0xFF の 165 件**。根拠: summary の最終行が op=0x5A（dup_x1）であり、その次のケース 0x5B に対応する c/r ファイル（091 番）が存在しない。親の完了印（TALLY 行、および DONE/END 相当の行）は summary に無い。

## 2. 分類件数（91 件中）

| class | 件数 | 備考 |
|---|---|---|
| HW | 86 | 全件 status=0、hits=172（ireturn 到達）のみ。ただし op 0x00 のみ hits=172,260 |
| HANDLER | 5 | 全件 status=1、配送先 entry は自身の op 値と一致 |
| SPECIAL | 0 | 記録範囲内では発生なし |
| FAULT | 0 | 全件 exit=0x00000000 |
| TIMEOUT | 0 | |
| NORESULT / NOHIT / OTHER | 0 | |

HANDLER の 5 件: 0x0F dconst_1（entry 15）、0x12 ldc（entry 18）、0x13 ldc_w（entry 19）、0x14 ldc2_w（entry 20）、0x53 aastore（entry 83）。

特記事項:
- op 0x00（nop）はセッション最初のケースで、+0x410（idx 260, Configuration Invalid）を 1 回踏んでから再試行し ireturn（idx 172）へ到達した。残り 90 件では 260 の再発なし（CV 持続と整合）。
- 0x0E dconst_0 は HW だが隣の 0x0F dconst_1 は HANDLER という非対称が実測された（解釈は本報告では行わない。事実として記録する）。

## 3. 配送マップ（実行済み範囲 0x00–0x5A）

| | | | |
|---|---|---|---|
| 0x00 nop → HW | 0x01 aconst_null → HW | 0x02 iconst_m1 → HW | 0x03 iconst_0 → HW |
| 0x04 iconst_1 → HW | 0x05 iconst_2 → HW | 0x06 iconst_3 → HW | 0x07 iconst_4 → HW |
| 0x08 iconst_5 → HW | 0x09 lconst_0 → HW | 0x0A lconst_1 → HW | 0x0B fconst_0 → HW |
| 0x0C fconst_1 → HW | 0x0D fconst_2 → HW | 0x0E dconst_0 → HW | 0x0F dconst_1 → HANDLER (entry 15) |
| 0x10 bipush → HW | 0x11 sipush → HW | 0x12 ldc → HANDLER (entry 18) | 0x13 ldc_w → HANDLER (entry 19) |
| 0x14 ldc2_w → HANDLER (entry 20) | 0x15 iload → HW | 0x16 lload → HW | 0x17 fload → HW |
| 0x18 dload → HW | 0x19 aload → HW | 0x1A iload_0 → HW | 0x1B iload_1 → HW |
| 0x1C iload_2 → HW | 0x1D iload_3 → HW | 0x1E lload_0 → HW | 0x1F lload_1 → HW |
| 0x20 lload_2 → HW | 0x21 lload_3 → HW | 0x22 fload_0 → HW | 0x23 fload_1 → HW |
| 0x24 fload_2 → HW | 0x25 fload_3 → HW | 0x26 dload_0 → HW | 0x27 dload_1 → HW |
| 0x28 dload_2 → HW | 0x29 dload_3 → HW | 0x2A aload_0 → HW | 0x2B aload_1 → HW |
| 0x2C aload_2 → HW | 0x2D aload_3 → HW | 0x2E iaload → HW | 0x2F laload → HW |
| 0x30 faload → HW | 0x31 daload → HW | 0x32 aaload → HW | 0x33 baload → HW |
| 0x34 caload → HW | 0x35 saload → HW | 0x36 istore → HW | 0x37 lstore → HW |
| 0x38 fstore → HW | 0x39 dstore → HW | 0x3A astore → HW | 0x3B istore_0 → HW |
| 0x3C istore_1 → HW | 0x3D istore_2 → HW | 0x3E istore_3 → HW | 0x3F lstore_0 → HW |
| 0x40 lstore_1 → HW | 0x41 lstore_2 → HW | 0x42 lstore_3 → HW | 0x43 fstore_0 → HW |
| 0x44 fstore_1 → HW | 0x45 fstore_2 → HW | 0x46 fstore_3 → HW | 0x47 dstore_0 → HW |
| 0x48 dstore_1 → HW | 0x49 dstore_2 → HW | 0x4A dstore_3 → HW | 0x4B astore_0 → HW |
| 0x4C astore_1 → HW | 0x4D astore_2 → HW | 0x4E astore_3 → HW | 0x4F iastore → HW |
| 0x50 lastore → HW | 0x51 fastore → HW | 0x52 dastore → HW | 0x53 aastore → HANDLER (entry 83) |
| 0x54 bastore → HW | 0x55 castore → HW | 0x56 sastore → HW | 0x57 pop → HW |
| 0x58 pop2 → HW | 0x59 dup → HW | 0x5A dup_x1 → HW |

HW = ハンドラ配送を受けず ireturn（idx 172）まで到達。HANDLER = 自身のエントリへ配送され status=1 で終了。

## 4. データの完全性についての所見（観測事実のみ）

- summary は 94 行（ヘッダ 3 行＋ケース 91 行）。最終行（op=0x5A）は完全な形式で改行終端しており、途中切断の兆候はない。逐次 flush により、停止時点までの 91 行は無事に残ったと判断できる。
- summary の各行と、対応する r ファイル（1 行）および c ファイル内の SWEEP_RESULT 行は、**全 91 件で完全一致**（自動照合、mismatch 0 件）。全 c ファイルに CHILD START と CHILD END の両方が存在する。
- 全 183 ファイルを通して、文字化け（非 ASCII バイト混入）、重複行、欠落したケース番号は検出されなかった。全ファイルが改行で終わっている。
- すなわち、回収できたログファイル群の内容自体に破損の兆候は見当たらない。破損が起きたのは少なくともこの 91 件の書込み完了後であり、0x5B 以降の未実行はそれと整合する。ただし、破損の発生箇所・原因についてはログからは判定できないため、本報告では断定しない。

## 5. 結論

- 実行済み 91 件（0x00–0x5A）については配送マップが確定した: HW 86 件、HANDLER 5 件（0x0F, 0x12, 0x13, 0x14, 0x53）、フォルト・タイムアウトなし。
- 未実行 165 件（0x5B–0xFF）は未測定のまま残る。次回実行する場合は、この範囲だけを対象にすればよい（0x00 の +0x410 は初回ケースで再び踏む可能性がある点に留意）。
