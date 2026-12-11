# E2 v2 ビルド報告 (フェーズ16, 2026-12-06)

## 前提

- フェーズ15判定 (reports/e2-realdevice-results.md) で実測確定した事項:
  - Jazelle 進入は AJ2 で成立する (e2_lr で iconst_2, iconst_2, iadd がハードウェア実行され R0=4、ireturn が表エントリ idx 172 へ配送された)。
  - v1 全滅の単一原因はハンドラ表エントリの形式誤り: エントリには分岐命令ではなくハンドラのアドレスが入らなければならない (CPU は配送時にエントリのワードを PC にロードする)。
  - バイトコードアドレスは BXJ オペランドではなく lr。初回進入では +0x410 (Configuration Invalid, idx 260) 配送が起きる。表ポインタは R5[31:10] で v1 の設定は正しかった。
  - JPR (CP14 c3) は Jazelle Parameters Register であり表ポインタではない。v1 が書いた 0x1200 は無害だった。
- BER 登録状態での実行が前提 (v1 と同じ)。

## 変更点 (v1 からの差分はこの1点のみ)

- 対象: `src/e2v2/probe_e2.c` の `setup_areas()` の表構築ループ。
  - v1: `((DWORD *)table)[i] = 0xEA000000UL | (((dest - (entry + 8)) >> 2) & 0x00FFFFFFUL);` (分岐命令を合成)
  - v2: `((DWORD *)table)[i] = jz_stub_addrs[i];` (生成スタブのアドレスそのもの)
- これ以外の進入条件は v1 と同一に保った: JPR=0x1200、JMCR=0x20000001、レジスタ規約 (exec_jazelle / jz_handler_act は無変更)、ケース構成 main/lr/op、ケース順、試行回数 (各2回)。
- 併せて行った非機能変更: ソース内コメントの追随修正、ログの版数文字列 (e2v1→e2v2、START/DONE の v1→v2)、`jz_table_gen.py` の docstring の記述修正 (生成されるスタブコード自体は無変更で、jz_stubs_gen.s は v1 と同一)。
- ソースは `src/e2v2/` に分離し、`src/e2/` (v1) は記録として無変更で保持。ビルドスクリプトは `src/e2v2/build_e2v2.sh`、出力は `build/e2v2/`。

### 表構築がアドレス形式であることの確認 (ソースと生成コードの両方)

- ソース: 上記ループが `jz_stub_addrs[i]` をそのまま格納していること、`0xEA000000` の合成コードが v2 ソース内に存在しないことを確認した。
- 生成コード (probe_e2_c.o の逆アセンブル、setup_areas は ce_entry へインライン展開されている):
  - v2 の表構築ループ: `ldr r2, [r3, -r1, lsl #2]` (r3 はリテラルプール経由の jz_stub_addrs) → `str r2, [r7, -r1, lsl #2]` (表へそのまま格納) の単純コピー。分岐オフセット計算も 0xEA000000 の OR も存在しない。
  - 対照 (v1 の同ループ): `(dest - (entry+8)) >> 2` の計算の後 `orr r3, r3, #-369098752` (= 0xEA000000) で分岐命令ワードを合成して格納していた。

### ハンドラ記録のフラッシュ

- v2 ではアドレス形式により実際にスタブが実行される。スタブが `jz_record_hit` でメモリへ記録した内容 (エントリ番号、進入時レジスタ r0–r12/lr、CPSR、ireturn の result_candidate) は、退出経路 (`run_attempt` が `exec_jazelle` から戻った直後に `dump_records` を呼ぶ) で子のログへ書き出される。ログ書込み (`log_raw`) は毎回 WriteFile + FlushFileBuffers を行うため、記録は退出時点で確実にフラッシュされる。

## 検証 (静的実測)

- ツールチェーン: clang-19 → ld.lld-19 -r → pe-link47 → blr_build (確立済みチェーン)。
- AppMain.exe: 20,992 bytes、sha256 `8bfa4b4182c6353ad5ead29abf593fbcdeb306062d3269cd7766cbdf885eec0a`
- AppMain.blr: sha256 `95df882b5f6f1748f83c9bead3f89b0dddde71dc3587bf856f11e7833d86fc3d`、blr_build の **verify: True**。パッケージ収録の exe/blr とビルド出力のバイト一致も確認済み。
- PE: Machine 0x01C2、Subsystem 9 (CE GUI)、ImageBase 0x10000、Entry RVA 0x1164、セクション 5 (いずれも v1 と同一)。
- 輸入: COREDLL.dll のみ 16 件・全て序数輸入 (v1 と同一の関数集合)。
- 命令バイト走査 (exe 全体):
  - BXJ r12 (0xE12FFF2C): **2件** (exec_jazelle 本体と +0x410 再試行)
  - JMCR 書込み (0xEEE20E10): **2件** / JPR 書込み (0xEEE30E10): **2件**
  - JIDR 読み (0xEEF00E10): **1件**
  - JMCR 読取り (0xEEF20E10): **0件** / JOSCR 読取り (0xEEF10E10): **0件** / JOSCR 書込み (0xEEE10E10): **0件**
  - ハンドラスタブのプロローグ (stmfd sp!, {r0-r12, lr} = 0xE92D5FFF): **264件** (全エントリ分)
- 再ビルドで AppMain.exe / AppMain.blr とも同一ハッシュになることを確認済み。

## パッケージ

- packages/JzProbeE2v2/ (展開形) と packages/jzprobe-e2-v2.zip (sha256 `2a197f502be3a6aaa9ce5bc92a1f1dab13a569cd242592367dfb4884624ccf13`)
- 内容: README-jzprobe-e2-v2.txt (v1 からの変更点、BER 前提の実行手順、結果の読み方、CV 持続の見方)、アプリ/JzProbeE2v2/{AppMain.exe, AppMain.blr, index.din}、src/ 一式 (probe_e2.c, jz_e2_asm.s, jz_stubs_gen.s, jz_table_gen.py, wincedef.h, build_e2v2.sh)。

## 次に切り分ける候補 (今回は変更していない)

Hackspire / jazelle-wii の成功構成との残りの差異 (フェーズ15報告 §4.4)。v2 の実機結果を見て必要なら順に切り分ける:

1. **JMCR の値**: 成功構成は 1 (JE のみ)。当方は 0x20000001 (JE + AP ビット [29]) のまま。今回のバイトコードでは無関係のはずだが、差異として残っている。
2. **CV の立て方**: 成功構成は JOSCR (c1) に 2 (CV=1) を直接書く。当方は仕様書 §5 の確定範囲に従い JOSCR に触らず、+0x410 配送経由で立てる方式のまま (実測ではこの経路も機能した)。
3. **c3 (JPR) を書かない**: 成功構成は c3 に触らない。当方は 0x1200 を書くまま (配列パラメータとして無害と判定済み)。

## 残っている問題

- 実機実行は未実施。アドレス形式に直した後のハンドラ実挙動 (+0x410 再試行の成否、ireturn ハンドラでの結果回収 = status 0 かつ result_candidate 4 が返るか) は実機結果で初めて確定する。
- CV のプロセス跨ぎ持続はフェーズ15時点の解釈 (推定) のまま。v2 ではケース順の HITCOUNT の見方を README に明記したので、実機結果から読み分けられる。
- ハンドラは「記録して退出」であり、ireturn 以外のエントリに入った場合は計算を継続しない (観測優先の設計、v1 と同一)。
- +0x410 再試行時は進入時 lr ではなくフォーム値 (g_e2_form_lr / g_e2_form_operand) を使う (v1 と同一)。
- BER が子を終了させた試行では、プロセス内ログは "before BXJ" マーカーまでしか残らない (設計通り。観測は BER ログへ移る)。
- ストレージ整理: サンドボックス内に再生成可能な大きな作業ファイルは無く (emmc.img は必須の単一コピー、build/ は小さな中間生成物のみ)、削除は行わなかった。ホスト空き 123G。
