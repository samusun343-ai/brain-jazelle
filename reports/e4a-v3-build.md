# E4a v3 パッケージ ビルド報告

作成: 2026-12-07
前提: E4a v2 (`reports/e4a-v2-build.md`) と、その実機結果 (e4a_ok は結果 40 で ireturn、e4a_oob は +0x404 へ行かず結果 0 で ireturn、e4a_null は idx 256 / status=6 で確定)。v3 は配列レイアウトに関する作業仮説を検証するための版で、変更は配列構築の1点のみ。

## 作業仮説 (v3 で検証する対象)

JPR=0x1200 の配列パラメータにより、ハードウェアは「長さフィールドは word1、データ開始は word2」と解釈する。

- v2 の配列は word0=長さ 4、word1..4=要素 10,20,30,40 (+word5=50) で構築されていた。
- この仮説では ok の index 2 → word4 = 40 (v2 実測と一致)、oob の index 9 は長さ 10 (word1 の値) 未満で範囲内となり word11 = 0 を読む (v2 実測と一致)。

## 成果物

- パッケージ: `packages/jzprobe-e4a-v3.zip` (sha256 `68cc4cc5…357b`、展開形 `packages/JzProbeE4av3/`、README-jzprobe-e4a-v3.txt + アプリ/JzProbeE4av3/{AppMain.exe, AppMain.blr, index.din} + src 一式)
- AppMain.exe: 23,040 bytes、sha256 `9b0c60c0…7f4` (サイズは v2 と同一。差分は配列の即値とログ出力ループ分で、セクションのパディング内に収まった)
- AppMain.blr: sha256 `18ec809e…e26`

## 変更点 (v2 からの差分はこの1点のみ)

対象: `src/e4av3/probe_e4a.c` の `setup_areas()` の配列構築。ソースは `src/e4av3/` に分離し、`src/e4av2/` は無変更で保持。ビルドスクリプトは `src/e4av3/build_e4av3.sh`、出力は `build/e4av3/`。

- 配列の構築を以下に変更した:
  - v2: word0=4 (長さ)、word1..5 = 10, 20, 30, 40, 50
  - v3: word0=0 (ダミー)、word1=4 (長さ)、word2..5 = 10, 20, 30, 40
- 構築した配列の全ワード (word0..5) を子ログに `E4a array[i]=0x…` として出力する行を `run_case()` に追加し、証跡として残すようにした。
- それ以外は v2 と完全同一: 進入条件 (JPR=0x1200、JMCR=0x20000001、レジスタ規約、表はアドレス形式)、ケース構成 (e4a_ok / e4a_null / e4a_oob、各2試行)、バイトコード列、status の付け方 (172→0、256→6、257→7、260→再試行/4、その他→1 等)、記録方式と採取ゲート (v2 のワード単位採取、mem_mask / not_captured)、子プロセス分離、BER 委任。非機能変更はコメント追随とログの版数文字列 (e4av3、START/DONE の v3 表記) のみ。`jz_e4a_asm.s` / `jz_table_gen.py` / `wincedef.h` は v2 と同一で、生成される `jz_stubs_gen.s` も v2 とバイト一致を確認した。
- ソース間の diff は上記 (配列構築、配列ワードのログ出力、コメント、版数文字列) のみであることを確認した。

### 配列構築の生成コード確認 (逆アセンブル)

`build/e4av3/probe_e4a_c.o` の ce_entry (setup_areas はインライン化されている) を capstone で逆アセンブルし、v2 と比較した。配列領域へのストア列:

- v2: `[r0]=4, [r0+4]=10, [r0+8]=20, [r0+12]=30, [r0+16]=40, [r0+20]=50`
- v3: `[r0]=0, [r0+4]=4, [r0+8]=10, [r0+12]=20, [r0+16]=30, [r0+20]=40`

v3 の生成コードが word0=0、word1=長さ 4、word2..5=要素 10,20,30,40 を書いていることを実測で確認した。

## 検証 (静的実測)

- ツールチェーン: clang-19 → ld.lld-19 -r → pe-link47 → blr_build (確立済みチェーン)。
- PE: Machine 0x01C2 / Subsystem 9 (CE GUI) / ImageBase 0x10000 / Entry RVA 0x11E0 / 5 セクション (形式は v2 と同一)。
- 輸入: COREDLL.dll のみ 16 件・全て序数輸入。関数集合は v2 と同一 (pe-link47 の imports.json で突き合わせ。IAT アドレスはコード量の変化で一律にずれている)。
- 命令バイト走査 (exe 全体、v2 と同値): BXJ r12 = 2 件、JMCR 書込み = 2 件、JPR 書込み = 2 件、JIDR 読み = 1 件、JMCR 読取り = 0 件、JOSCR 読み/書き = 0 件、スタブプロローグ = 264 件。
- AppMain.blr は blr_build の verify: True。パッケージ収録の exe/blr はビルド出力とバイト一致、index.din は v2 パッケージ収録分と同一。再ビルドで exe/blr とも同一ハッシュになることを確認。

## 期待値 (実機)

- e4a_ok: index 2 → 結果 30 で ireturn (status=0、result_candidate [r6-4] = 30)。
- e4a_oob: index 9 → 長さ 4 を超えるため +0x404 (idx 257、status=7) への配送。
- e4a_null: 不変 (idx 256、status=6)。

## 残っている問題

- 実機実行は未実施。仮説の成否は v3 の実機結果で初めて決まる。期待と違う結果になった場合の切り分け候補は、配列パラメータ (JPR=0x1200 の ARO / sADO) の解釈そのもので、子ログの E4a array[i] と HIT 記録 (mem[r6-8]=配列参照、mem[r6-4]=インデックス) が材料になる。
- 実行手順は従来通り「BER 登録 → 再起動を挟まず JzProbeE4av3 起動」で、README に変更点・仮説の由来・結果の読み方まで収録済み。
