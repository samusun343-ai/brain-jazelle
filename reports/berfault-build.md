# BerFault ビルド報告 — 2026-12-06

BER (reports/ber-mechanism.md) と組み合わせる最小フォルトアプリ
のビルド・検証・パッケージ化の記録。

## 前提 (ユーザー情報 2026-12-06)

- BER は PW-AJ2 で動作することをユーザーが実機確認済み。
- 未処理例外で OS ごと落ちるのは、仕込まれている既定の
  debugger の仕様によるもので、Selector 等の登録型ハンドラが
  あると落ちなくなる、というユーザーの説明がある
  (reports/e3-v3-realdevice-results.md 追記)。したがって本
  アプリは **BER (または Selector 等の登録型例外ハンドラ) が
  登録されている状態で実行する**ことを前提に設計し、
  パッケージ README にも前提条件として明記した。

## 内容

- ソース: `src/fault.c` / `src/fault_asm.s` (新規。旧プローブの
  ランチャ/子プロセス分離とログ機構を流用し、例外捕捉の
  コードは一切含まない)。
- ケース (別プロセスで順に実行): ok (正常終了、対照) →
  null (ヌルポインタ読み) → udf (UDF 0xE7F000F0)。
- 子はケース専用ファイル `berfault_<case>.txt` に、実行ケース
  のマーカー行を書いてフラッシュしてからフォルトする。
  フォルト後は BER が捕捉する前提で、自前の捕捉・継続はしない。
- 親は子を30秒タイムアウト付きで待ち、終了コードを
  `berfault_log.txt` に記録し、子ログを埋め込む。

## ツールチェーン

確立済みチェーン (clang-19 → ld.lld-19 -r → pe-link47 →
blr_build)。clang/lld はサンドボックス内
`toolchain/toolchain19/` の shim 経由 (19.1.1)。

## 検証 (静的実測)

- AppMain.exe: 9,216 bytes、sha256
  `ba885484eda02e20a3f01e069ece1508fda422f6e7e2d421f84af61e5234678a`
- Machine 0x01C2 (ARM Thumb)、Subsystem 9 (CE GUI)、
  ImageBase 0x10000、Entry RVA 0x1000、セクション
  .text/.rdata/.data/.idata/.reloc (確立済みプローブと同一形式)
- 輸入は COREDLL.dll のみ 15 件・全て序数輸入
  (CreateFileW / WriteFile / ReadFile / FlushFileBuffers /
  CloseHandle / ExitThread / CreateProcessW /
  WaitForSingleObject / TerminateProcess / GetExitCodeProcess /
  GetLastError / GetModuleFileNameW / GetCommandLineW /
  SetFilePointer / GetTickCount)
- 全バイト走査: UDF (0xE7F000F0) 1件、JIDR 読み・BXJ・
  JMCR/JOSCR/JPR の読み書きは全て 0件
- AppMain.blr: gate inputs (size 9216, head_sum 35326,
  entry_off 1024, sb 56436, r8 6519)、**verify: True**
- 再ビルドで AppMain.exe / AppMain.blr とも同一 sha256 を確認

## パッケージ

`packages/berfault.zip` (12,222 bytes、sha256
`847b3de3321aba887d5adbed49f787133f5913572dd71df48a3dc32671459712`):
BerFault/README-berfault.txt +
アプリ/BerFault/{AppMain.exe, AppMain.blr, index.din} + src 一式。
README には前提条件 (登録型ハンドラ必須)、BER の導入手順
(ber の readme と installer.c の実装に基づく。トグル動作と
Selector 干渉の注意を含む)、実行手順、BER ログの回収場所
(既定 `\Storage Card\BER\yyyy-mm-dd_<PID>.log`)、結果の
読み方 (例外コード・アドレスが BER ログに残れば捕捉成功)
を含む。展開形は `packages/BerFault/` にもある。

## 残っている問題

- 実機実行は未実施 (ユーザーが実機で実行する前提)。
  BER 登録状態で null / udf が BER に捕捉され、デバイスが
  再起動せずに全ケース完走するかが、今回の実機確認項目。
- BER の JIT 登録 (IOCTL) が再起動を越えて保持されるかは
  ソースからは未確認 (ber-mechanism.md)。再起動後に捕捉
  できない場合は登録状態の確認が切り分けになる。
