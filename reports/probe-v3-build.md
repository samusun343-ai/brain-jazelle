# プローブ v3 ビルド報告 (最小構成) — 2026-12-06

## 方針 (ユーザー判断 2026-12-06)

- 「そこまで細かくテストする必要はないと思う」を受け、v3 の細かい
  切り分け設計 (対照ケース e3a_nop、書き込み検証 e3a_verify、親
  ハートビート等) は**中止**。e3a の (i)/(ii) 区別は追わない。
  e3a は「実施済み・デバイスが再起動する」で締める
  (reports/e3-v2-realdevice-results.md にユーザーの観測とともに記録)。
- v3 は最小構成。作りかけの詳細版 v3 ソースは無く、破棄対象は無かった
  (本作業では最初から最小構成のみを作成)。

## ストレージ整理 (作業開始前)

サンドボックス内を確認: 再生成可能な大きな作業ファイルは無し
(内訳は emmc.img 6.2G = 必須の単一コピー、qemu/ 378M = 取得済み資産、
build/ 112K 等は小物)。削除は行わなかった。ホスト空き 124G。

## v3 の内容

- ケース (この順のみ): **e1_jidr → e3b_null → e3c_reserved → e1_jidr 再度**
  UDF ケースは含まない (exec_udf は jz_asm.s からも削除)。
- 目的は1点: データアボート系例外が VEH で捕捉できるかの確定。
- 仕掛けは v2 のまま (ケース別ファイル、親は子実行中はログを閉じ
  終了後に埋め込む、VEH はメモリ記録＋ctx->Pc を進めて継続実行、
  親は30秒タイムアウト付きで次へ進む)。新しい判別仕掛けは追加して
  いない (エラー表示抑止 API も追加していない)。
- ソース: `src/probe.c` / `src/jz_asm.s` (v3)。v2 ソースは `src/v2/` に保存。

## ツールチェーン

確立済みチェーン (clang-19 → ld.lld-19 -r → pe-link47 → blr_build) を使用。
ホストに clang-19 が無かったため、apt キャッシュの .deb (clang-19 /
lld-19 / libllvm19 等、19.1.1) をサンドボックス内
`toolchain/toolchain19/` へ dpkg-deb -x で展開し、shim 経由で使用した
(repo 文書にある従来の復旧方法と同一)。システムへのインストールはしていない。

## 検証 (静的実測)

- AppMain.exe: 11,264 bytes、sha256 `ab7333938deddedc80611dbee4eddb00d0c6bdf7a6595977e45a8fe0ca1de285`
- Machine 0x01C2 (ARM Thumb)、Subsystem 9 (CE GUI)、ImageBase 0x10000、
  Entry RVA 0x1000 (VA 0x11000)、セクション .text/.rdata/.data/.idata/.reloc
- 輸入は COREDLL.dll のみ 17 件・全て序数輸入 (v2 と同一の API 集合)
- 全バイト走査: JIDR 読み (0xEEF00E10) 1件、UDF (0xE7F000F0) 0件、
  JOSCR/JMCR/JPR の読み書き (各 EEF1/2/3・EEE1/2/3 0E10) 全て 0件、
  BXJ パターン 0件
- AppMain.blr: gate inputs (size 11264, head_sum 31405, entry_off 1024,
  sb 55875, r8 6849)、**verify: True**
- 再ビルドで AppMain.exe / AppMain.blr とも同一 sha256 を確認済み

## パッケージ

`packages/jzprobe-e1e3-v3.zip` (13,916 bytes、sha256
`fe255a1b10b60bbbcd638a3e457e253aaa8911ea9c02124a2d605f16130fa9b9`):
アプリ/JzProbeE1E3v3/{AppMain.exe, AppMain.blr, index.din} +
README (実行手順と e3b/e3c の読み方のみ) + src 一式。

## 残っている問題

- 実機実行は未実施 (ユーザーが実機で実行する前提)。データアボートの
  VEH 配送可否は e3b/e3c の実機結果で確定する。
- e3a の (i)/(ii) 区別と VEH の未定義命令配送可否は、ユーザー判断により
  追わない (未確定のまま締める)。
