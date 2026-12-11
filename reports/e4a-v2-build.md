# E4a v2 パッケージ ビルド報告

作成: 2026-12-07
前提: E4a v1 (`reports/e4a-build.md`)。v1 の `jz_record_hit` は E2 v2 と同じ単一ゲート (`sp >= jstack 基底+8` かつ `sp + 8 <= 上限`) で [r6-8]/[r6-4]/[r6]/[r6+4] を一括採取していたため、配送時に r6 = 基底+4 だと何も採取できなかった (E2 v2 で [r6-4] が未採取になった制限と同一)。v2 はこの記録採取ゲートのみを修正する。

## 成果物

- パッケージ: `packages/jzprobe-e4a-v2.zip` (sha256 `2ce37c05…44dc`、展開形 `packages/JzProbeE4av2/`、README-jzprobe-e4a-v2.txt + アプリ/JzProbeE4av2/{AppMain.exe, AppMain.blr, index.din} + src 一式)
- AppMain.exe: 23,040 bytes、sha256 `39ac7bb9…ea5b` (v1 は 22,016 bytes。差分は採取・ログ出力コードの増加分)
- AppMain.blr: sha256 `093c5d32…f673`

## 変更点 (v1 からの差分はこの1点のみ)

対象: `src/e4av2/probe_e4a.c` の `jz_record_hit` の採取条件と、`dump_records` の該当表示。ソースは `src/e4av2/` に分離し、`src/e4a/` (v1) は無変更で保持。ビルドスクリプトは `src/e4av2/build_e4av2.sh`、出力は `build/e4av2/`。

- 採取をワード単位の有効性に分けた。各ワードは全体が [jstack 基底, 上限) に収まるときだけ読む (基底より下・上限より上は絶対に読まない):
  - [r6-8]: `sp >= 基底+8` かつ `sp-8 <= 上限-4`
  - [r6-4]: `sp >= 基底+4` かつ `sp-4 <= 上限-4`
  - [r6]: `sp >= 基底` かつ `sp <= 上限-4`
  - [r6+4]: `sp >= 基底` かつ `sp <= 上限-8`
  - 上限側は「末尾アドレス <= 上限-4」の形で判定し、sp への加算による桁あふれを避けている。
- 採取ビットを新フィールド `mem_mask` (bit0=[r6-8], bit1=[r6-4], bit2=[r6], bit3=[r6+4]) に残す。`mem_valid` は `mem_mask != 0` の意味に再定義 (構造体の他のレイアウト・記録項目は不変)。
- ログ表示: 対象エントリ (idx 172/256/257) では mem_mask と4ワードを常に出し、採取できたワードは値、できなかったワードは `not_captured` と明示する。`result_candidate [r6-4]` も [r6-4] が採取できた場合のみ値で出す。
- それ以外は v1 と完全同一: 対象エントリ、status の付け方 (172→0、256→6、257→7、260→再試行/4、その他→1 等)、進入条件 (JPR=0x1200、JMCR=0x20000001、レジスタ規約、表はアドレス形式)、ケース構成 (e4a_ok / e4a_null / e4a_oob、各2試行)、子プロセス分離、BER 委任。非機能変更はコメント追随とログの版数文字列 (e4a→e4av2、START/DONE の v2 表記) のみ。`jz_e4a_asm.s` / `jz_table_gen.py` / `wincedef.h` は v1 と同一で、生成される `jz_stubs_gen.s` も v1 とバイト一致を確認した。
- ソース間の diff は上記 (採取ブロック、表示ブロック、構造体への mem_mask 追加、コメント、版数文字列) のみであることを確認した。

### ゲート修正の生成コード確認 (逆アセンブル)

`build/e4av2/probe_e4a_c.o` の `jz_record_hit` を capstone 5.0.7 (サンドボックス内 `toolchain/pylibs/` へ導入) で逆アセンブルし、v1 (`build/e4a/probe_e4a_c.o`) と比較した:

- v1: ゲートは1箇所に融合している (lo+8 との比較で `blo` 脱出、sp+8 と上限の比較で `pophi` 脱出)。その内側で4ワードの `ldr` が無条件に並び、mem_valid=1 を書く。
- v2: ワードごとに独立したゲートになっている:
  - [r6-8]: `cmp sp, lo+8; blo skip` + `cmp sp-8, hi-4; ldrls` で採取し mask に 1 を立てる (mem_m8 へ格納)
  - [r6-4]: `cmp sp, lo+4; blo skip` + `cmp sp-4, hi-4; ldrls` で採取し mask に 2 を加える
  - [r6]: `cmp sp, lo; blo skip` + `cmp sp, hi-4; ldrls` で採取し mask に 4 を加える
  - [r6+4]: 直前の [r6] ゲートで `sp >= lo` が成立した流れのまま `cmp sp, hi-8; bhi skip` で判定し `ldr [sp+4]`、mask に 8 を加える (コンパイラが下限チェックを共通化したもので、意味はソース通り)
  - 末尾で mem_valid = (mask != 0) を書く。
- 以上により、r6 = 基底+4 の場合でも [r6-4] (mask bit1) と [r6] / [r6+4] (上限内なら) が採取され、[r6-8] だけが not_captured になることが生成コード上も確認できた。

## 検証 (静的実測)

- ツールチェーン: clang-19 → ld.lld-19 -r → pe-link47 → blr_build (確立済みチェーン)。
- PE: Machine 0x01C2 / Subsystem 9 (CE GUI) / ImageBase 0x10000 / 5 セクション / Entry RVA 0x11E0 (形式は v1 と同一、サイズとエントリのみ採取コード増加で変化)。
- 輸入: COREDLL.dll のみ 16 件・全て序数輸入。関数集合は v1 と同一 (pe-link47 の imports.json で突き合わせ)。
- 命令バイト走査 (exe 全体、v1 と同値): BXJ r12 = 2 件、JMCR 書込み = 2 件、JPR 書込み = 2 件、JIDR 読み = 1 件、JMCR 読取り = 0 件、JOSCR 読み/書き = 0 件、スタブプロローグ = 264 件。
- AppMain.blr は blr_build の verify: True。パッケージ収録の exe/blr はビルド出力とバイト一致。再ビルドで exe/blr とも同一ハッシュになることを確認。index.din は v1 パッケージ収録分と同一。

## 残っている問題

- 実機実行は未実施。採取ゲート修正の実挙動 (r6 = 基底+4 での配送時に [r6-4] が採取できるか) は実機で初めて確定する。
- E4a 本来の未確定事項 (iaload のハードウェア実行か idx 46 配送か、null / 範囲外が +0x400 / +0x404 へ配送されるか、配列レイアウト解釈) は v1 報告の通りで、本 v2 では変更していない。
