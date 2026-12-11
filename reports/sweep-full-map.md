# JzSweep 全域配送マップ最終報告

PW-AJ2（ARM926EJ-S / Jazelle）の JVM バイトコード全 256 件について、
「ハードウェアが直接実行するか（HW）／ハンドラ表のエントリへ配送
されるか（HANDLER）」を実機で測定した結果の統合判定。
JzSweep v1・v2.1・v2.2・v2.3 の4回の実機実行を統合したもので、
**全 256 件に観測結果が揃った**。255 件は HW / HANDLER のいずれかに
分類され、残る 0xFF（impdep2）は「BXJ 進入後に復帰もハンドラ配送も
なく停止」という観測結果をもって分類する（停止の機序は未確定）。

## データ源（実機 summary の op 行）

| 実行 | 範囲 | 件数 | 保存先 |
|---|---|---|---|
| v1 | op 0x00–0x5A | 91 | `results/jzsweep-realdevice-2026-12-07/jzsw_summary.txt` |
| v2.1 | ウォームアップ 0x00 ＋ op 0x5B–0x96 | 61 | `results/jzsweep-v21-realdevice-2026-12-07/jzsw_summary.txt` |
| v2.2 | ウォームアップ 0x00 ＋ op 0x97–0xFE | 105 | `results/jzsweep-v22-realdevice-2026-12-08/jzsw_summary.txt`（sha256 `c0670e33…59d65f34`、併せて result `1f55cb6d…c617a`、detail `37450b86…e5dad9554ab6` を同フォルダに保存） |
| v2.3 | ウォームアップ 0x00 ＋ op 0xFF | 2（0xFF は結果行なし。STAGE マーカーと detail で観測） | `results/jzsweep-v23-realdevice-2026-12-08/jzsw_summary.txt`（sha256 `a2db334b…953a5`、併せて result `1f55cb6d…c617a`、detail `e548c135…6392` を同フォルダに保存） |

統合はスクリプト `hidden_files/merge_sweep.py` で機械的に行い、
結果表は `hidden_files/sweep_merged.tsv` にある。

## 集計

- 観測結果あり: **256 / 256 件**
- **HW（ハードウェア実行）: 136 件**
- **HANDLER（ハンドラ配送）: 119 件**
- **停止（BXJ 進入後、復帰・ハンドラ配送なし）: 1 件（0xFF impdep2）**
- HW / HANDLER と分類された 255 件については、4回の実行を通じ
  子プロセス終了コードは全て 0 で、FAULT / TIMEOUT / NORESULT /
  SPECIAL の結果行は1件も無かった。0xFF については結果行だけで
  なく親の TIMEOUT 行も記録されなかった（後述）。

## 重複 op の照合

複数回測定された op は **0x00（nop）のみ**（v1・v2.1・v2.2・v2.3 の
ウォームアップ／初回ケースとして計4回）。4回とも
`class=HW、hits=172,260、exit=0x00000000` で完全に一致した
（260 = +0x410 Configuration Invalid の吸収、172 = ireturn）。
その他の op は各1回の測定で、name / class / entry の不一致は
統合時にゼロだった。

0xFF は例外で、v2.2・v2.3 の2回試行されたが、2回とも結果行は
得られず、同じ地点（config 書込み完了後、BXJ 進入直前までの記録）
で止まった（詳細は後述の 0xFF の節）。

## 全表

表記: `op 名前 class/entry`。entry は10進のハンドラ表インデックス。
HW のケースはハンドラ配送されず、バイトコード末尾の ireturn
（entry 172）到達で完了したもの。

| | | | |
|---|---|---|---|
| 0x00 nop HW/- | 0x01 aconst_null HW/- | 0x02 iconst_m1 HW/- | 0x03 iconst_0 HW/- |
| 0x04 iconst_1 HW/- | 0x05 iconst_2 HW/- | 0x06 iconst_3 HW/- | 0x07 iconst_4 HW/- |
| 0x08 iconst_5 HW/- | 0x09 lconst_0 HW/- | 0x0A lconst_1 HW/- | 0x0B fconst_0 HW/- |
| 0x0C fconst_1 HW/- | 0x0D fconst_2 HW/- | 0x0E dconst_0 HW/- | 0x0F dconst_1 HANDLER/15 |
| 0x10 bipush HW/- | 0x11 sipush HW/- | 0x12 ldc HANDLER/18 | 0x13 ldc_w HANDLER/19 |
| 0x14 ldc2_w HANDLER/20 | 0x15 iload HW/- | 0x16 lload HW/- | 0x17 fload HW/- |
| 0x18 dload HW/- | 0x19 aload HW/- | 0x1A iload_0 HW/- | 0x1B iload_1 HW/- |
| 0x1C iload_2 HW/- | 0x1D iload_3 HW/- | 0x1E lload_0 HW/- | 0x1F lload_1 HW/- |
| 0x20 lload_2 HW/- | 0x21 lload_3 HW/- | 0x22 fload_0 HW/- | 0x23 fload_1 HW/- |
| 0x24 fload_2 HW/- | 0x25 fload_3 HW/- | 0x26 dload_0 HW/- | 0x27 dload_1 HW/- |
| 0x28 dload_2 HW/- | 0x29 dload_3 HW/- | 0x2A aload_0 HW/- | 0x2B aload_1 HW/- |
| 0x2C aload_2 HW/- | 0x2D aload_3 HW/- | 0x2E iaload HW/- | 0x2F laload HW/- |
| 0x30 faload HW/- | 0x31 daload HW/- | 0x32 aaload HW/- | 0x33 baload HW/- |
| 0x34 caload HW/- | 0x35 saload HW/- | 0x36 istore HW/- | 0x37 lstore HW/- |
| 0x38 fstore HW/- | 0x39 dstore HW/- | 0x3A astore HW/- | 0x3B istore_0 HW/- |
| 0x3C istore_1 HW/- | 0x3D istore_2 HW/- | 0x3E istore_3 HW/- | 0x3F lstore_0 HW/- |
| 0x40 lstore_1 HW/- | 0x41 lstore_2 HW/- | 0x42 lstore_3 HW/- | 0x43 fstore_0 HW/- |
| 0x44 fstore_1 HW/- | 0x45 fstore_2 HW/- | 0x46 fstore_3 HW/- | 0x47 dstore_0 HW/- |
| 0x48 dstore_1 HW/- | 0x49 dstore_2 HW/- | 0x4A dstore_3 HW/- | 0x4B astore_0 HW/- |
| 0x4C astore_1 HW/- | 0x4D astore_2 HW/- | 0x4E astore_3 HW/- | 0x4F iastore HW/- |
| 0x50 lastore HW/- | 0x51 fastore HW/- | 0x52 dastore HW/- | 0x53 aastore HANDLER/83 |
| 0x54 bastore HW/- | 0x55 castore HW/- | 0x56 sastore HW/- | 0x57 pop HW/- |
| 0x58 pop2 HW/- | 0x59 dup HW/- | 0x5A dup_x1 HW/- | 0x5B dup_x2 HW/- |
| 0x5C dup2 HW/- | 0x5D dup2_x1 HW/- | 0x5E dup2_x2 HW/- | 0x5F swap HW/- |
| 0x60 iadd HW/- | 0x61 ladd HW/- | 0x62 fadd HANDLER/98 | 0x63 dadd HANDLER/99 |
| 0x64 isub HW/- | 0x65 lsub HW/- | 0x66 fsub HANDLER/102 | 0x67 dsub HANDLER/103 |
| 0x68 imul HW/- | 0x69 lmul HW/- | 0x6A fmul HANDLER/106 | 0x6B dmul HANDLER/107 |
| 0x6C idiv HANDLER/108 | 0x6D ldiv HANDLER/109 | 0x6E fdiv HANDLER/110 | 0x6F ddiv HANDLER/111 |
| 0x70 irem HANDLER/112 | 0x71 lrem HANDLER/113 | 0x72 frem HANDLER/114 | 0x73 drem HANDLER/115 |
| 0x74 ineg HW/- | 0x75 lneg HW/- | 0x76 fneg HW/- | 0x77 dneg HANDLER/119 |
| 0x78 ishl HW/- | 0x79 lshl HANDLER/121 | 0x7A ishr HW/- | 0x7B lshr HANDLER/123 |
| 0x7C iushr HW/- | 0x7D lushr HANDLER/125 | 0x7E iand HW/- | 0x7F land HW/- |
| 0x80 ior HW/- | 0x81 lor HW/- | 0x82 ixor HW/- | 0x83 lxor HW/- |
| 0x84 iinc HW/- | 0x85 i2l HW/- | 0x86 i2f HANDLER/134 | 0x87 i2d HANDLER/135 |
| 0x88 l2i HW/- | 0x89 l2f HANDLER/137 | 0x8A l2d HANDLER/138 | 0x8B f2i HANDLER/139 |
| 0x8C f2l HANDLER/140 | 0x8D f2d HANDLER/141 | 0x8E d2i HANDLER/142 | 0x8F d2l HANDLER/143 |
| 0x90 d2f HANDLER/144 | 0x91 i2b HW/- | 0x92 i2c HW/- | 0x93 i2s HW/- |
| 0x94 lcmp HW/- | 0x95 fcmpl HANDLER/149 | 0x96 fcmpg HANDLER/150 | 0x97 dcmpl HANDLER/151 |
| 0x98 dcmpg HANDLER/152 | 0x99 ifeq HW/- | 0x9A ifne HW/- | 0x9B iflt HW/- |
| 0x9C ifge HW/- | 0x9D ifgt HW/- | 0x9E ifle HW/- | 0x9F if_icmpeq HW/- |
| 0xA0 if_icmpne HW/- | 0xA1 if_icmplt HW/- | 0xA2 if_icmpge HW/- | 0xA3 if_icmpgt HW/- |
| 0xA4 if_icmple HW/- | 0xA5 if_acmpeq HW/- | 0xA6 if_acmpne HW/- | 0xA7 goto HW/- |
| 0xA8 jsr HW/- | 0xA9 ret HW/- | 0xAA tableswitch HANDLER/170 | 0xAB lookupswitch HANDLER/171 |
| 0xAC ireturn HANDLER/172 | 0xAD lreturn HANDLER/173 | 0xAE freturn HANDLER/174 | 0xAF dreturn HANDLER/175 |
| 0xB0 areturn HANDLER/176 | 0xB1 return HANDLER/177 | 0xB2 getstatic HANDLER/178 | 0xB3 putstatic HANDLER/179 |
| 0xB4 getfield HANDLER/180 | 0xB5 putfield HANDLER/181 | 0xB6 invokevirtual HANDLER/182 | 0xB7 invokespecial HANDLER/183 |
| 0xB8 invokestatic HANDLER/184 | 0xB9 invokeinterface HANDLER/185 | 0xBA invokedynamic HANDLER/186 | 0xBB new HANDLER/187 |
| 0xBC newarray HANDLER/188 | 0xBD anewarray HANDLER/189 | 0xBE arraylength HW/- | 0xBF athrow HANDLER/191 |
| 0xC0 checkcast HANDLER/192 | 0xC1 instanceof HANDLER/193 | 0xC2 monitorenter HANDLER/194 | 0xC3 monitorexit HANDLER/195 |
| 0xC4 wide HANDLER/196 | 0xC5 multianewarray HANDLER/197 | 0xC6 ifnull HW/- | 0xC7 ifnonnull HW/- |
| 0xC8 goto_w HANDLER/200 | 0xC9 jsr_w HANDLER/201 | 0xCA breakpoint HANDLER/202 | 0xCB res_CB HANDLER/203 |
| 0xCC res_CC HANDLER/204 | 0xCD res_CD HANDLER/205 | 0xCE res_CE HANDLER/206 | 0xCF res_CF HANDLER/207 |
| 0xD0 res_D0 HANDLER/208 | 0xD1 res_D1 HANDLER/209 | 0xD2 res_D2 HANDLER/210 | 0xD3 res_D3 HANDLER/211 |
| 0xD4 res_D4 HANDLER/212 | 0xD5 res_D5 HANDLER/213 | 0xD6 res_D6 HANDLER/214 | 0xD7 res_D7 HANDLER/215 |
| 0xD8 res_D8 HANDLER/216 | 0xD9 res_D9 HANDLER/217 | 0xDA res_DA HANDLER/218 | 0xDB res_DB HANDLER/219 |
| 0xDC res_DC HANDLER/220 | 0xDD res_DD HANDLER/221 | 0xDE res_DE HANDLER/222 | 0xDF res_DF HANDLER/223 |
| 0xE0 res_E0 HANDLER/224 | 0xE1 res_E1 HANDLER/225 | 0xE2 res_E2 HANDLER/226 | 0xE3 res_E3 HANDLER/227 |
| 0xE4 res_E4 HANDLER/228 | 0xE5 res_E5 HANDLER/229 | 0xE6 res_E6 HANDLER/230 | 0xE7 res_E7 HANDLER/231 |
| 0xE8 res_E8 HANDLER/232 | 0xE9 res_E9 HANDLER/233 | 0xEA res_EA HANDLER/234 | 0xEB res_EB HANDLER/235 |
| 0xEC res_EC HANDLER/236 | 0xED res_ED HANDLER/237 | 0xEE res_EE HANDLER/238 | 0xEF res_EF HANDLER/239 |
| 0xF0 res_F0 HANDLER/240 | 0xF1 res_F1 HANDLER/241 | 0xF2 res_F2 HANDLER/242 | 0xF3 res_F3 HANDLER/243 |
| 0xF4 res_F4 HANDLER/244 | 0xF5 res_F5 HANDLER/245 | 0xF6 res_F6 HANDLER/246 | 0xF7 res_F7 HANDLER/247 |
| 0xF8 res_F8 HANDLER/248 | 0xF9 res_F9 HANDLER/249 | 0xFA res_FA HANDLER/250 | 0xFB res_FB HANDLER/251 |
| 0xFC res_FC HANDLER/252 | 0xFD res_FD HANDLER/253 | 0xFE impdep1 HANDLER/254 | 0xFF impdep2 **停止**（BXJ 進入後、復帰・配送なし。2回再現。後述） |

## 観測事実（解釈を含まない）

1. **HANDLER の 119 件は例外なく「自身の op 値と同番号のエントリ」
   への配送だった**（entry = op 値、機械照合で例外ゼロ）。
2. **JVM 仕様で未割当の res 0xCB–0xFD（51 件）も全件が自身の
   エントリへ HANDLER 配送された。** 未割当だからといって一律の
   扱い（例: 共通の未定義エントリへの配送やフォルト）にはならず、
   バイト値そのままのエントリへ配送されることが実測された。
3. **impdep1（0xFE）も自身のエントリ 254 へ HANDLER 配送された。**
   breakpoint（0xCA）も自身のエントリ 202 へ HANDLER 配送された。
4. HW の 136 件は全件、末尾 ireturn（entry 172）のヒットを含んで
   完了した（hits に 172 を含まない HW ケースはゼロ）。
5. 0x97 dcmpl は v2.1 実行では結果行が得られなかったが、v2.2 実行で
   HANDLER/151 と確定した（v2.1 停止の機序は 0x97 固有の性質では
   説明できない。詳細は `reports/sweep-v21-realdevice-results.md`）。
6. v2.2 実行の最後のケース 0xFF については、子の detail に
   「STEP: config written, before BXJ」まで、result に
   「STAGE op=0xFF config_written」までが記録されたが、結果行は
   得られなかった。ユーザーは画面が固まったため途中で実行を
   終了した（ユーザー証言）。
7. v2.3 実行でも 0xFF は同じ地点で止まった。detail の最終行は
   「STEP: config written, before BXJ」、result は
   「STAGE op=0xFF config_written status=255」で、ハンドラヒットの
   記録、exec_jazelle からの復帰の記録、結果行のいずれも無かった。
   **v2.2 と合わせて2回の実行で同じ停止地点が再現した。**
   なお v2.3 の result ファイルは v2.2 のものとバイト同一だった
   （sha256 一致。内容は同じ STAGE 行）。
8. v2.3 実行では、summary は 0xFF の launching 行で終わり、
   親の TIMEOUT 行も記録されなかった。ユーザーは「今度は普通に
   固まった」と述べている（ユーザー証言）。

## v2.3 実行の判定

v2.3（0xFF 専用ミニパッケージ、2026-12-08 実機実行）の結果:

- ウォームアップ 0x00 は `class=HW、hits=172,260、exit=0x00000000`
  で完走し、過去3回の測定と完全に一致した。
- 0xFF は summary に launching 行のみで、結果行は無かった。
  result には「STAGE op=0xFF config_written status=255」の
  マーカーがあり、detail の最終行は「STEP: config written,
  before BXJ」だった。すなわち子は config 書込みを完了して
  BXJ へ進入したが、ハンドラヒットも、exec_jazelle からの
  復帰も、結果書込みも無く停止した。
- 親の TIMEOUT 行も記録されなかった。ユーザーは「今度は普通に
  固まった」と述べている（ユーザー証言）。
- v2.2 実行時の 0xFF も同じ地点までの記録しか残らなかった
  （観測事実 6）。**同じ停止は2回の実行で再現した。**

判定の詳細は `reports/sweep-v23-realdevice-results.md` にある。

## 0xFF（impdep2）について

**0xFF は HW でも HANDLER でもなく、「BXJ 進入後に復帰も
ハンドラ配送もなく停止」と分類する。** 根拠は観測事実 6・7 の
通りで、v2.2・v2.3 の2回の実行とも、子は config 書込みを完了し
BXJ へ進入した後、ハンドラヒット・復帰・結果書込みのいずれも
残さなかった。**ハンドラ entry 255 への配送は観測されなかった。**

**停止の機序は未確定であり、本報告では断定しない。** BXJ の中で
無限ループしているのか、CPU がストールしているのか、その他の
状態なのかは、summary / result / detail のいずれからも読み
取れない。親の TIMEOUT 行が記録されなかった理由も、証拠からは
断定できない。隣接する impdep1（0xFE）が HANDLER/254 だった
ことは事実として記録するが、それをもって 0xFF の振る舞いを
推測しない。

## 解釈（上記の事実とは分離する）

- HW と HANDLER の境界は op の意味的なまとまりとよく対応して
  いる: 整数演算・ロード/ストア・配列ロード/ストア（aastore を
  除く）・int 条件分岐・goto/jsr/ret は HW、浮動小数点演算・
  全ての除算/剰余・long シフト・浮動小数点が絡む型変換・
  リターン系・フィールド/invoke 系・switch は HANDLER。
  これは観測事実の要約であり、各 op の分類そのものは全表の
  実測値が正である。
- HANDLER 配送先が常に op 値と同番号のエントリであることは、
  ハンドラ表のインデックスがバイトコード値そのものであるという
  進入仕様（仕様書 §5）と整合する。
