# probes-2026-12 — 2026-12 再測定のテストソース一式

2026-12-05〜12-08 に SHARP Brain PW-AJ2 (ARM926EJ-S / WinCE 6.0) 実機で
行った Jazelle 再測定のために新規作成したプローブとツールのソース。
旧 `probes/` / `hw/probes/` は削除され、本ディレクトリに置き換わった。
測定結果と判定は仕様書に反映されている。現行の正本は
`specs/latest/jazelle-scrapbox-fixed.txt`、
共有版は `specs/share/jazelle-spec.md` (いずれも 2026-12-09 版)。

## 構成

| パス | 内容 |
|---|---|
| `src/` | プローブ本体のソース (C / アセンブリ / テーブル生成器 / ビルドスクリプト) |
| `src/v1/`, `src/v2/`, `src/probe.c` | E1 (JIDR 読取り) / E3 (例外配送) プローブの版数別ソース。現行は v3 構成 (ルートの `probe.c` + `jz_asm.s` + `build.sh`) |
| `src/fault.c`, `src/fault_asm.s`, `src/build_fault.sh` | BerFault: BER と組み合わせる最小フォルトアプリ (ヌル参照読み / 未定義命令) |
| `src/e2/`, `src/e2v2/` | E2: Jazelle 進入プローブ。v1 はハンドラ表エントリに分岐命令を書いた誤構成 (失敗の実測が仕様書 §4.1 の根拠)、v2 がアドレス形式の確定版 |
| `src/e4a/`, `src/e4av2/`, `src/e4av3/` | E4a: Jazelle 状態の配列アクセスと専用エントリ (+0x400 / +0x404) の測定。v3 の配列レイアウトが確定形 |
| `src/sweep/`, `src/sweep2/`, `src/sweep21/`, `src/sweep22/`, `src/sweep23/` | JzSweep: バイトコード全256件の配送スイープ (v1 / v2 / v2.1 / v2.2 / v2.3) |
| `src/jzff/` | JzFF: バイトコード 0xFF (impdep2) の停止機序切り分け用 (モニタースレッド + ハートビート + コンテキスト採取)。**実機が固まりリセットが必要になる前提の実験用** |
| `src/jzff2/` | JzFF v2: v1 の段階変数を単調フラグ化し、捕捉発動条件を「進入済み・未復帰が3秒継続」に変更した改訂版。捕捉は不発で、フラグが進入直後に立つ異常が再現した |
| `src/jzextra/` | JzExtra: 残件の一括測定 (ゼロ除算、各型ロード/ストアの要素レイアウト、arraylength、負の長さ、FP=1 スポットチェック、ハンドラ進入時レジスタ記録) |
| `src/jzcv/` | JzCvCheck: 電源入れ直し直後の初回進入で +0x410 が発火するかだけを確認する最小構成。本体は `src/jzextra/probe_jzextra.c` を共有し、ケース表とファイル名だけを差し替える |
| `src/jzall/` | JzAll: 全項目を1アプリで測り直す統合版 (590ケース: 起動直後チェック、FP=0 / FP=1 の全256スイープ、例外条件、配列レイアウト、CP14 読書き、書込み順序、0xFF 機序を最後尾に配置) |
| `src/jzall2/` | JzAll2: JzAll v1 実機実行で未実施だった分だけを測る修正版 (331ケース: FP=1 スイープ 0x00–0xFE (0xFF はスイープから除外)、追加66、書込み順序、CP14 読書きを 0xFF 機序の直前に配置、0xFF 機序を最後尾に配置。ログのバッファ化で高速化し、親タイムアウトを確実化) |
| `src/common/` | 複数プローブで byte 一致していた共通部品 (`jz_table_gen.py`: ハンドラ表スタブ生成器、`jz_sweep_asm.s`: スイープ用進入アセンブリ)。各 `build_*.sh` はここを参照する。e2 の `jz_table_gen.py` は当時のコメントが異なるため各配置のまま残してある。`wincedef.h` は版ごとに宣言が異なるため共通化していない |
| `tools/` | 解析用スクリプト (スタック準備監査 `audit_stack_prep.py`、スイープ結果統合 `merge_sweep.py`、exe 検証 `verify_sweep_exe.py`) と統合結果表 `sweep_merged.tsv` |
| `readme/` | 各実機パッケージの README (配置・実行手順・結果の読み方) |

ビルド済みバイナリ (exe / blr / zip) は再生成可能なため収録していない。
生成ファイル (`jz_stubs_gen.s` と、スイープ系 / JzAll の `jz_sweep_cases.h`) も
各 `build_*.sh` がビルド時に生成器から再生成するため収録していない
(JzFF v1 / v2 の `jz_sweep_cases.h` は生成器で再生成しないため収録している)。

## ツールチェーン (リポには含めない)

- clang-19 / ld.lld-19 (ホストの LLVM 19)
- pe-link47.py と blr_build.py: GitHub の `samusun343-ai/brain-tools`
  (`wince/braincon/pe-link47.py`, `wince/blr_build.py`) から取得する。
  チェーンは clang-19 → ld.lld-19 -r → pe-link47.py (entry `ce_entry`)
  → blr_build.py。各 `build_*.sh` がこの手順を固定している。
- 輸入は coredll の序数のみ。

## BER について

例外捕捉に使った BER (Brain Exception Reporter) は Sgch 氏の作で、
本リポには含めない。入手と仕組みは https://github.com/Sgch/ber を
参照 (ビルドには brain-hackers/cegcc-build の CeGCC を使用し、
原典ソース無改造でビルドした)。BER の登録方式と限界は仕様書
§7.2 にまとめてある。
