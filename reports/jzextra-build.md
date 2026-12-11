# JzExtra v1 ビルド報告 — 未測定項目のバッチ測定プローブ

作成: 2026-12-09（ビルドのみ。実機実行はしていない）

- パッケージ: `packages/jzextra.zip`（sha256 `fe3d52064d3bdd139d6794f5986c1c09c1b035f50f5e219e2826e008e68d753e`、展開形 `packages/JzExtra/`、README-jzextra.txt 付き）
- ソース: `src/jzextra/`（probe_jzextra.c、jz_extra_cases.h、wincedef.h、jz_sweep_asm.s、生成スタブ、生成器、build_jzextra.sh）と `src/jzcv/`（JzCvCheck 用のケース表差し替えと build_jzcv.sh）
- ビルド出力: `build/jzextra/AppMain.exe`（32,256 バイト、sha256 `e787875d1aabbef2f4515aa8eb47d33feb0fe6e4e11f353c9357e0964a8457fd`）+ AppMain.blr（sha256 `52b56d87eb6fe33f8fe49e2a47106ab74a99c7549303d6e39151194f9787f1fc`）、`build/jzcv/JzCvCheck.exe`（29,696 バイト、sha256 `c450a522a46166233708d10ab1f1b50f62c7ec94cec4c5f7946113212aaebf07`）+ JzCvCheck.blr（sha256 `2eb6f751542f8fb61704b0d5c07c8a7dc8bdbec583e790ffca70e85f6dd320a5`）

## 背景と目的

全域スイープ（JzSweep v1〜v2.3）で全 256 バイトコードの配送マップが確定し（HW 136 / HANDLER 119 / 停止 1）、JzFF で 0xFF の切り分けを試みた後に残った未測定項目を、ユーザーの方針（実機テストは 1 回で多数の問いをまとめて測る）に従い 1 パッケージにまとめた。分類定義は [sweep-full-map.md](sweep-full-map.md) と内部版仕様書に準拠する。

## 基盤と設計判断

基盤は JzSweep v2.3 ハーネス（子プロセス分離、固定名 3 ファイル、summary 逐次追記、CASE 進捗行、STAGE マーカー、センチネル、親タイムアウト 20 秒/件）。進入 asm（jz_sweep_asm.s）と記録スタブ（jz_stubs_gen.s、同一生成器で生成）は v2.3 とバイト同一（cmp で確認）。

v2.3 からの変更点と理由:

1. **ケース表の差し替え**: opcode 索引の 256 件表を廃し、任意バイトコード列・対象 opcode・配列種別・local0 null 指定・JMCR 値・regdump 指定を持つ 44 件の専用表（jz_extra_cases.h、手書き）にした。測定対象が「opcode 単体」ではなく「条件を変えた列」になったため。
2. **結果行の拡張**: `case=<id> class=<CLASS> entry=<dec|-> status=<dec> hits=<csv> r0=<hex|-> m8/m4/m0/mp4=<hex|-> jmcr=<値> cv410=<0|1>`。r0 とメモリワードは「決定ヒット」（分類を決めた最初の非 260 ヒット）の記録から取る。HW ケースでは決定ヒットが ireturn（172）になり、E4a v3 で確認済みの「ireturn 進入時 r0 = 結果値」の対応により、演算結果（商・剰余・要素値・長さ）を summary の 1 行で観測できる。
3. **メモリ採取の全エントリ拡張**: jz_record_hit は従来 idx 172/256/257 のみ r6 相対ワードを採取していたが、全エントリに拡張した（Java スタック範囲内のワードだけを採取する境界検査は従来通り。r6 が規約外の値を持つエントリでは mem_mask=0 となり not_captured と区別できる）。ハンドラ配送時のオペランド観測（項目4）と、専用エントリ配送時の状態記録のため。
4. **regdump の summary 集約方式**: regdump ケースでは子が結果ファイルに結果行＋全ヒットのレジスタブロック（1 ヒット 1 行）を書き、親が検証後に summary へインデント付きで転記する。ファイル数は従来の 3 つのまま増やさない。親の結果ファイル読み取り上限は 16KB（24 ヒット上限でも十分収まる）。
5. **配列種別 4 種**: 標準 int（E4a v3 確定レイアウト）/ 型判定用（長さ 16、データワード 0x11223344, 0x55667788, 0x99AABBCC, 0xDDEEFF00）/ 負長さ（長さワード 0xFFFFFFFC、データは標準と同じ 10,20,30,40）/ 参照用（要素 = 配列自身・バイトコード領域・ローカル領域の実アドレスと 0）。
6. **JMCR のケース別指定**: FP=1 ケースは JMCR=0x60000001（JE=1、AP=1、FP=bit30=1。FP ビット位置は仕様書の JMCR 定義に基づく）。結果行に jmcr= を併記し、summary ヘッダにも両構成の値を明記した。比較対象の FP=0 分類は sweep-full-map.md の全域マップ。

## ケース一覧（全 44 件）と各ケースが判定すること

### 0. ウォームアップ

| case | 列 | 判定すること |
|---|---|---|
| warmup_nop | `00` | +0x410 の吸収とハーネス全体の健全性確認（JzSweep 踏襲） |

### 項目1: ゼロ除算（除数 0 の配送先と status。正常系が対照）

| case | 列 | 判定すること |
|---|---|---|
| idiv_zero | bipush 42, iconst_0, idiv | class/entry が idiv_norm と同じか（自身のエントリ 108 か、専用エントリか、その他か） |
| idiv_norm | bipush 42, iconst_3, idiv | 対照。HANDLER/108 が前提どおりか |
| irem_zero | bipush 47, iconst_0, irem | 同上（エントリ 112 か） |
| irem_norm | bipush 47, iconst_3, irem | 対照（剰余 2 が観測できるか） |
| ldiv_zero | long 42, long 0, ldiv | 同上（エントリ 109 か） |
| ldiv_norm | long 42, long 3, ldiv | 対照（商 14 が 2 ワードで観測できるか） |
| lrem_zero | long 47, long 0, lrem | 同上（エントリ 113 か） |
| lrem_norm | long 47, long 3, lrem | 対照（剰余 2） |

long の積み方は word 対（低位, 高位）の順で、JzSweep の ldiv/lrem prep と同じ規約。

### 項目2: 配列まわり

| case | 条件 | 判定すること |
|---|---|---|
| arraylength_null | local0=0、aload_0, arraylength | +0x400（idx 256, SPECIAL）へ入るか。regdump で進入時レジスタも記録 |
| arraylength_norm | 標準配列、aload_0, arraylength | HW 実行され、返り値 4 が r0/スタックに残るか |
| iaload_typed_0 / _1 | 型判定用配列、idx 0 / 1 | 0x11223344 / 0x55667788 が返れば iaload の word 単位レイアウトが型判定用配列でも同じことの再確認（基準） |
| baload_0 / _1 / _4 | 型判定用配列、idx 0 / 1 / 4 | 返り値が 0x44 / 0x33 / 0xFFFFFF88 なら「データ先頭 + idx バイト、符号拡張あり」。idx4 のバイト 0x88 が符号拡張の判別点 |
| caload_0 / _1 / _3 | 型判定用配列、idx 0 / 1 / 3 | 0x3344 / 0x1122 / 0x5566 なら半ワード単位（オフセット = idx×2）。idx×4 なら別の値になり判別できる |
| saload_2 / _6 | 型判定用配列、idx 2 / 6 | 0x7788 / 0xFFFFFF00 なら半ワード単位 + 符号拡張あり（0xFF00 が判別点） |
| laload_0 / _1 | 型判定用配列、idx 0 / 1 | ireturn 時スタック 2 ワードが (0x11223344, 0x55667788) / (0x99AABBCC, 0xDDEEFF00) なら 8 バイト要素・word 順は低位先行 |
| faload_0 / _1 | 型判定用配列、idx 0 / 1 | ビットパターン 0x11223344 / 0x55667788 が返れば word 単位オフセット |
| daload_0 / _1 | 型判定用配列、idx 0 / 1 | laload と同じ 2 ワードが観測できるか |
| aaload_0 / _1 | 参照用配列、idx 0 / 1 | 配列自身のアドレス / バイトコード領域アドレスがそのまま返れば、参照のロードのみで参照解決をしないことと word 単位オフセットが分かる（アドレス実値は detail の array_addr / bytecode_addr と突き合わせる） |
| neglen_arraylength | 負長さ配列、arraylength | 返り値が 0xFFFFFFFC のままか、0 か、配送が起きるか |
| neglen_iaload_0 / _3 | 負長さ配列、idx 0 / 3 | 範囲検査が長さを符号付きで見るなら両方とも +0x404（SPECIAL/257）。符号なしで見るなら検査を通過し 10 / 40 が返る。インデックスは 0 と 3 のみで、通過しても要素アドレスは配列バッファ（256 バイト）内側に収まる |

### 項目3: JMCR FP=1 スポットチェック（全件 JMCR=0x60000001）

| case | FP=0 マップでの分類 | 判定すること |
|---|---|---|
| fadd_fp1 | HANDLER/98 | FP=1 で分類が変わるか |
| fdiv_fp1 | HANDLER/110 | 同上 |
| i2f_fp1 | HANDLER/134 | 同上（FP が関わる型変換の代表） |
| fcmpl_fp1 | HANDLER/149 | 同上（FP 比較の代表） |
| dadd_fp1 | HANDLER/99 | 同上（double 系の代表） |
| iadd_fp1 | HW | 整数系が FP=1 の影響を受けないか |
| iaload_fp1 | HW | 配列系の整数代表 |
| nop_fp1 | HW | FP=1 構成そのもので進入できるかの制御 |

### 項目4: ハンドラ配送時レジスタ記録（regdump）

対象: idiv_zero、idiv_norm、arraylength_null（上記に含む）と次の 4 件。いずれも結果行に続けて、記録した全ヒットの `idx / lr(java_pc) / cpsr / r0–r12 / saved_lr / m8/m4/m0/mp4` が summary に集約される。

| case | 列 | 見ること |
|---|---|---|
| reg_fadd | iconst_1, iconst_2, fadd | エントリ 98 進入時のオペランド配置（レジスタとスタックのどちらに何があるか） |
| reg_getfield | aload_0, getfield #0 | エントリ 180 進入時の対象参照と CP 索引の渡り方 |
| reg_invokevirtual | aload_0, invokevirtual #0 | エントリ 182 進入時の状態 |
| reg_tableswitch | iconst_1, tableswitch（low=0, high=0, 全オフセット着地点向き） | エントリ 170 進入時のキー値とスイッチ表位置の渡り方 |

## JzCvCheck（任意パート、同梱の別アプリ）

「電源を切って入れ直した直後の初回進入で +0x410 を踏むか」だけを見る。nop を別々の子プロセスで 2 回実行し（cv_run1_first_entry / cv_run2_second_entry）、結果行の cv410= と hits で判定する。本体ソースは JzExtra と共有し（probe_jzextra.c）、ケース表（src/jzcv/jz_extra_cases.h）とファイル名（jzcv_summary.txt 等、-D で差し替え）だけが異なる。手順は README に分離して記載し、必須パートではないことを明記した。なお JzExtra 本体も各ケースの結果行に cv410= を含むため、通常セッション内での +0x410 出現は本体側でも観測できる。

## 安全設計

- バイトコードバッファの残りは全て ireturn（0xAC）で満たし、分岐・スイッチの飛び先は自前の着地点（位置 200）に閉じた。後方分岐は作らない。
- 配列参照は自前配列か null のみ。負長さケースは「負の長さという条件設定」に留め、意図的な範囲外アクセスは行わない（インデックス 0/3 は検査通過時もバッファ内）。
- Jazelle 状態データアボート（E4b 領域）には踏み込まない。JMCR/JOSCR の読み取りは含まない（命令走査で 0 件を確認）。
- JMCR 設定から BXJ までの区間にシステムコール・スリープ・ログ書き込みを挟まない。例外捕捉は BER に委任（プロセス内 VEH なし）。

## 検証結果（従来水準、全項目パス）

- **PE**: 両 exe とも Machine 0x01C2 / Subsystem 9 / ImageBase 0x10000 / Entry RVA 0x11D0 / 5 セクション（v2.3 と同値）。
- **輸入**: 両 exe とも COREDLL.dll への序数輸入のみ 16 件。全件が pe-link47 の実機検証済みシード表（序数 6 = ExitThread はマージされる coredll-exports.json 側）で名前と一致することを輸入表から機械確認した。輸入集合は実証済みの JzSweep v2.3 バイナリと同一。
- **命令バイト走査**（verify_sweep_exe.py、両 exe とも v2.3 と全項目同値）: BXJ 2 / JMCR 書 2 / JPR 書 2 / JIDR 読 1 / JMCR 読 0 / JOSCR 書 0 / JOSCR 読 0 / スタブプロローグ 264。
- **blr verify**: 両 exe とも True。
- **再ビルド同一ハッシュ**: 両 exe / blr とも再ビルドでバイト一致（上記 sha256）。
- **パッケージ照合**: jzextra.zip を展開し、収録 exe / blr がビルド出力と、収録ソースが src/jzextra・src/jzcv とバイト一致することを確認した。
- 備考: ファイル名文字列（jzex_summary.txt 等）は -O2 の定数畳み込みで exe 内に文字列として残らないが、これは実証済みの v2.3 / JzFF バイナリでも同じであり、実機でファイルが作成されることは実証済みの挙動である。

## 実機実行時の戻しファイル

必須パート: `jzex_summary.txt`（本体。可能なら `jzex_detail.txt` も）。任意パート（JzCvCheck）: `jzcv_summary.txt`。
