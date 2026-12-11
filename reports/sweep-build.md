# バイトコード全域スイープ パッケージ 設計・ビルド報告

作成: 2026-12-07
前提: ユーザーの方針変更 (2026-12-07: 実機テストは 1 回で多数の問いをまとめて測るキャンペーン方式) の第 1 弾。土台は E4a v3 で実機確定した進入ハーネス (`src/e4av3/`)。並行ライン (E4a v3 判定記録) の担当範囲 (results/ と他 reports) には触れていない。

## 成果物

- パッケージ: `packages/jzsweep.zip` (sha256 `739fc65a…59ad`、展開形 `packages/JzSweep/`、README-jzsweep.txt + アプリ/JzSweep/{AppMain.exe, AppMain.blr, index.din} + src 一式)
- AppMain.exe: 35,328 bytes、sha256 `0cebdf5a…dff6`
- AppMain.blr: sha256 `8e5930dd…feb`、blr_build の verify: True
- ソース: `src/sweep/` (probe_sweep.c、jz_sweep_asm.s = E4a v3 の asm と同一内容、jz_table_gen.py、jz_sweep_gen.py、生成物 jz_sweep_cases.h、wincedef.h、build_sweep.sh)。ビルド出力は `build/sweep/`。

## 設計

### 進入ハーネス (E4a v3 から無変更で継承)

- 進入シーケンス: JIDR 確認 → ハンドラ表構築 (エントリ = 生成スタブのアドレス) → JPR=0x1200 → JMCR=0x20000001 → lr にバイトコードアドレス → BXJ。終了時に JMCR=0 / JPR=0 復元。
- +0x410 (idx 260) は asm 側で BXJ 再試行 (上限 4 回)。ireturn (idx 172) → status 0、+0x400 (idx 256) → status 6、+0x404 (idx 257) → status 7、その他のエントリ → status 1 で退出。
- 記録方式は E4a v2 のワード単位メモリ採取 (mem_mask / not_captured) をそのまま使用。例外捕捉は BER 委任 (プロセス内 VEH は使わない)。
- JMCR 設定から BXJ の区間にはシステムコール・スリープ・ログ書き込みを挟まない (従来通り)。

### ケース構成 (全 256 ケース)

- 対象: JVM バイトコード **0x00–0xFF の全 256 種**。対象外は無し (未割当の 0xCB–0xFD も res_XX として試行する。Jazelle のハンドラ表は全 256 エントリを持つため、未割当域への配送有無自体が測定になる)。
- ケースごとに子プロセスを分け、進入は各 1 回だけ試行する (E4a は各 2 回だったが、CV がプロセスを跨いで持続することは E2 v2 で実測済みで、+0x410 は最初のケースで asm が吸収するため、スイープでは 1 回に削減して実機時間を半分にした)。
- 列は「カテゴリ別の最小スタック準備 + 対象バイトコード 1 つ + オペランド」をバイトコードバッファ (256 バイト) の先頭に置き、残りは全て ireturn (0xAC) で満たす。着地点はオフセット 200。
- ケース定義は `jz_sweep_gen.py` が生成する `jz_sweep_cases.h` の 256 件の表 (op / ニーモニック / 準備バイト列 / オペランド種別 / リテラル / フラグ)。生成時に件数と op の連続性を assert で検証している。

準備カテゴリの例:
- 演算系: iconst 列で必要ワード数を積む (long/double 系は 2 ワード単位、ldiv/lrem は割る側 long が 0 にならない列)
- 配列ロード/ストア系: aload_0 (= 自前の配列、v3 レイアウト) + iconst_0 (index 0、範囲内)
- 参照系: aload_0 または aconst_null
- フィールド/invoke 系: 参照を積み、CP インデックスはダミー 0

オペランドの付け方 (全て JVM 仕様通りビッグエンディアン):
- リテラル: ldc/ldc_w/getfield/invoke 系のインデックス、bipush/sipush の値、newarray の atype=10、multianewarray の dims=2、invokeinterface/invokedynamic の 4 バイト形、wide は wide iload 0 の形 (C4 15 00 00)、iinc は index 0 / +1、ret は index 1
- 分岐 (2/4 バイト): オフセットは命令アドレス基準で着地点 (200) を指す
- tableswitch / lookupswitch: 命令位置から整列パディングを計算して構築。default・全ケースのオフセットを着地点に向ける (tableswitch は low=high=0 でケース 1 件、lookupswitch は npairs=1 / match=0)

### 安全設計 (飛び先を自前の範囲に閉じる)

- バッファ全体が ireturn 埋めのため、分岐が取られても取られなくても (フォールスルー先も 0xAC) 必ず自前の ireturn に落ちる。分岐は全て前方 (着地点) で、後方分岐は作らない = ループにならない。
- ret (0xA9) はローカル変数 1 に着地点アドレス (bytecode+200) を置く (ケースフラグ)。jsr 系は戻りアドレスを積むが飛び先は着地点。
- 配列参照は自前の配列か null のみで、範囲外アクセスは起こさない。除算は割る数 0 を避ける。書き込み系 (iastore 等) の書き先は自前の配列内。
- 子プロセス分離 + 親の 20 秒タイムアウト (超過時は TerminateProcess して TIMEOUT と記録し次へ進む) で、1 ケースの異常が全体を止めない。

### 分類方法

子が進入記録 (時系列順のヒット列) から分類し、結果ファイル (jzsw_rNNN.txt) に 1 行で書き、親が summary (jzsw_summary.txt) にケースごとに 1 行集約する (逐次 flush。途中停止しても結果が残る。再実行時は summary を作り直す)。

- HANDLER: 対象バイトコード自身のエントリ (idx = opcode) へ配送された (ireturn 自身が対象の場合は idx 172 を自身のエントリとして HANDLER に分類)
- HW: 対象は踏まれず ireturn (idx 172) まで到達 = ハードウェア実行
- SPECIAL: 専用エントリ (idx 256–263) へ配送 (athrow / monitorenter の null 参照などで +0x400 系が出ればここ)
- OTHER: それ以外のエントリへ配送 (準備バイトコードの配送など)
- NOHIT: どのエントリも踏まずに退出 (status で内訳を判別)
- FAULT: 子が例外で終了 (親が終了コード = 例外コードから記録)
- TIMEOUT: 20 秒で終わらず親が終了させた
- NORESULT: 子は正常終了したが結果ファイルが無い

分類の決め手は「+0x410 (idx 260) を除く最初のヒット」で、summary の各行には hits (踏まれた idx の一覧) と status も併記するので、後から分類を精査できる。親ログは summary のみで、子の詳細ログ (jzsw_cNNN.txt、レジスタダンプ込み) はアプリフォルダにケース別に残る。末尾に TALLY 行 (分類ごとの件数) が付く。

## 検証 (静的実測)

- ツールチェーン: clang-19 → ld.lld-19 -r → pe-link47 → blr_build (確立済みチェーン)。
- PE: Machine 0x01C2 / Subsystem 9 (CE GUI) / ImageBase 0x10000 / Entry RVA 0x11E0 / 5 セクション (形式は E4a v3 と同一)。
- 輸入: COREDLL.dll のみ 16 件・全て序数輸入で、関数集合は E4a v3 と同一。
- 命令バイト走査 (exe 全体、E4a v3 と同値): BXJ r12 = 2 件、JMCR 書込み = 2 件、JPR 書込み = 2 件、JIDR 読み = 1 件、JMCR 読取り = 0 件、JOSCR 読み/書き = 0 件、スタブプロローグ = 264 件。
- AppMain.blr は verify: True。パッケージ収録の exe/blr/src はビルド出力・ソースとバイト一致。再ビルドで exe/blr とも同一ハッシュになることを確認。
- 列構築ロジックの机上検証 (代表ケース): goto (op 位置 0) → `A7 00 C8` (オフセット 200)。ifeq (準備 1 バイト、op 位置 1) → `04 99 00 C7` (オフセット 199)。tableswitch (op 位置 1) → パディング 2 バイトで default が 4 バイト境界 (位置 4) に乗り、default/case 0 ともオフセット 199 (着地点 200)。lookupswitch も同形で npairs=1。goto_w → オフセット 200 の 4 バイト形。ret → オペランド index 1 + ローカル変数 1 = 着地点アドレス。
- 開発中の自己点検で 1 件修正: 結果ファイル書込み後に子の詳細ログのハンドルが閉じたままになり CHILD END 行が落ちる問題を、詳細ログを開き直す形に直した (再ビルド・再検証済み)。

## 残っている問題

- 実機実行は未実施。所要時間はケースごとの子プロセス起動 + SD 書込みに支配されるため机上では確定できない (README には目安として数分程度と記載。256 ケース × 20 秒タイムアウトが理論上の上限だが、通常ケースは E4a 実績から短時間で終わる想定)。
- 分類の解釈上の注意: HANDLER/HW の別は「この最小構成での配送有無」であり、オペランド値やスタック内容が変われば配送先が変わるバイトコード (例: iaload の null/範囲外は E4a で専用エントリ行きを確認済み) では、結果はあくまで本構成での測定として読む必要がある。summary に hits と status が残るので、想定外の配送は後から追える。
- FAULT が出たケースの内訳 (例外コード・PC・PSR の J ビット) は BER ログ側の回収が必要 (README に併記済み)。
