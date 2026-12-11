# ツールチェーン確立と E1/E3 プローブのビルド (フェーズ4)

作成: 2026-12-05

## 1. 採用方式と選択理由

**LLVM ＋ pe-link47（既存の自前 PE リンカ）** を採用した。

- repo 文書 reports/jvm-jazelle.md の 2026-11-30 訂正に基づき、brain-tools
  （samusun343-ai/brain-tools, public）に現存する pe-link47 を使用した。
  **再実装はしていない。** 当初フェーズ4では文書仕様からの再実装と
  CeGCC の検討を行ったが、ユーザー指摘（「brain-jazelleにリンカ無い？」）
  を受けた親の確認で現存が判明し、方針を訂正した。再実装しかけた自作
  リンカ草稿は破棄した。
- CeGCC は候補から外した（プローブのビルドに使われた実績が無く、言及は
  歴史的経緯のみ。なお現行の最新公式リリース自体も 0.59.1 / 2009 年で、
  現代的 fork はソース・Docker のみの配布であることを確認済み）。
- pe-link48 / pe-link56（後継、序数表内蔵方式）は差分確認のみ。文書の
  実績が pe-link47 中心のため pe-link47 を使った。

チェーン: clang-19 → ld.lld-19 -r → pe-link47.py --entry ce_entry →
blr_build.py。いずれも実機動作実績のある確立済み方式（repo 文書:
campaigns/CAMPAIGN-W.md、hw/campaigns/PROBE-DCP.md 等）。

## 2. ツールチェーンの版数と取得記録

詳細は toolchain/ACQUISITION.md。

| 項目 | 内容 |
|---|---|
| clang-19 | Ubuntu clang 19.1.1 (1ubuntu1~24.04.2)、ホスト導入済み |
| ld.lld-19 | Ubuntu LLD 19.1.1、ホスト導入済み |
| pe-link47.py | brain-tools `wince/braincon/pe-link47.py` (17,956 bytes)、sha256 `2c6f322fbd5e161119105cde3c3c8516962a3de0ccdf55bbbf96d85ba69285bd`。repo 文書の記録値 `2c6f322f…` と一致 |
| blr_build.py | brain-tools `wince/blr_build.py` (5,963 bytes)、sha256 `b49392b915e5268e51afab350620a0b82fcf86dabbd7e46b20f7be0c19391f25`。文書の記録値 `b49392b9…` と一致 |
| 取得元 | https://github.com/samusun343-ai/brain-tools (clone HEAD d341c68fb06c92a902291fa6b1c1eefd0bc362bd)。clone は toolchain/brain-tools-src/ に保持 |
| スクリプト確認 | 実行前に両方を通読。PE リンク / blr 生成のみで、ネットワーク送信等はない |
| 序数の補完 | pe-link47 のシード表に無い ExitThread=6、AddVectoredExceptionHandler=2546、RemoveVectoredExceptionHandler=2547 を static/coredll-exports.json で補完（出典は repo 文書の復元・台帳記録。ACQUISITION.md 参照）。他は全てシード表内 |

## 3. プローブ（新規作成、旧ツールのコードは不使用）

- src/probe.c（ランチャ＋子プロセス＋VEH 記録）、src/jz_asm.s
  （read_jidr / exec_udf）、src/wincedef.h（最小宣言）、src/build.sh。
- ケース: e1_jidr（E1）、e3a_udf / e3b_null / e3c_reserved（E3）。
  設計書の共通基盤（子プロセス分離、追記型ログ＋手順マーカー、例外の
  生値記録）を実装。例外捕捉はフレームベース SEH の代わりに、本機
  coredll が輸出する VEH（AddVectoredExceptionHandler）で
  EXCEPTION_RECORD と CONTEXT を生値記録し、CONTINUE_SEARCH で
  子の終了コードにも例外コードが残る形にした（設計書の「SEH で
  EXCEPTION_RECORD と CONTEXT を生値記録」という目的に対する実装上の
  置換であり、E3 自体がその配送可否の測定を兼ねる）。
- 安全規則: CP14 アクセスは JIDR 読取り 1 命令のみ。JMCR/JPR の
  読み書き・JOSCR・BXJ は含まない。E2 は今回ビルドしていない
  （E1/E3 の確実なビルドを優先したため。E2 は E1 の結果待ち）。

## 4. ビルドコマンド（src/build.sh に固定）

```
clang-19 -target armv5te-none-eabi -marm -fshort-wchar -ffreestanding \
  -fno-stack-protector -O2 -c src/probe.c  -o build/probe_c.o
clang-19 (同上) -c src/jz_asm.s -o build/jz_asm.o
ld.lld-19 -r -o build/probe.o build/probe_c.o build/jz_asm.o
python3 toolchain/pe-link47.py build/probe.o build/AppMain.exe --entry ce_entry
python3 toolchain/blr_build.py build/AppMain.exe build/AppMain.blr
```

## 5. 成果物と PE 検証（静的実測）

成果物: build/AppMain.exe = 9,216 バイト、
sha256 `6806f2afe9783855de7a6e393e0fc383402230ff695e034948c2f2f5f55275c0`

llvm-readobj-19 / 自前パーサによる実測:
- Machine: IMAGE_FILE_MACHINE_THUMB (0x1C2) — 実機アプリと同一
- ImageBase 0x10000、AddressOfEntryPoint RVA 0x1000（VA 0x11000。
  既存プローブ群の記録値と同一）、SectionAlignment 0x1000
- Subsystem: IMAGE_SUBSYSTEM_WINDOWS_CE_GUI (9)、
  MajorSubsystemVersion 6.0（実機純正アプリは 0.0 だが、これは
  pe-link47 の確立済みプロファイルであり実機動作実績がある）
- セクション: .text / .rdata / .data / .idata / .reloc の 5 つ
- 輸入: COREDLL.dll のみ 16 件、全て序数輸入。序数の実測:
  GetCommandLineW 1231、GetModuleFileNameW 537、ExitThread 6、
  CreateFileW 168、SetFilePointer 173、WriteFile 171、
  FlushFileBuffers 175、GetTickCount 535、AddVectoredExceptionHandler
  2546、VirtualAlloc 524、CloseHandle 553、CreateProcessW 493、
  WaitForSingleObject 497、TerminateProcess 544、
  GetExitCodeProcess 519、GetLastError 516
- 全バイト走査: JIDR 読取り `eef00e10` = 1 件、UDF `e7f000f0` = 1 件。
  JMCR 読取り `eef20e10` / JOSCR 読取り `eef10e10` / JOSCR 書込み
  `eee10e10` / JMCR 書込み `eee20e10` / JPR 書込み `eee30e10` /
  JPR 読取り `eef30e10` / BXJ `e12fff2c` は全て 0 件
- AppMain.blr: blr_build.py の gate inputs =
  size 9216、head_sum 24213、entry_off 1024、sb 59520、r8 6733。
  **verify: True**

## 6. パッケージ

packages/jzprobe-e1e3.zip (13,117 バイト、
sha256 `ef9325560e9cc3a6df1333f3df51c01930056132787867566e4d3ddcaae472f8`)
- アプリ/JzProbeE1E3/{AppMain.exe, AppMain.blr, index.din (0 バイト)}
- README-jzprobe-e1e3.txt（配置・実行・ログ回収・結果の読み方）
- src/（probe.c, jz_asm.s, wincedef.h, build.sh）
展開形は packages/JzProbeE1E3/ にも保持。

## 7. 未確認事項

1. **実機実行は未実施**（実行はユーザーが実機で行う前提）。PE が本機で
   起動し、VEH に例外が配送されるかは E3 の実機結果で初めて分かる。
2. QEMU バイナリの実行はユーザー承認がないため行っていない
   （本プローブは Jazelle を含まないが、E1 は QEMU では証拠にならない）。
3. E2（BXJ 進入）は未ビルド。E1 の結果（JIDR が読めるか）を見てから
   別パッケージで構築する。
4. VEH ハンドラ内でのファイル書込みは本機未検証（旧ラインの U2b 設計
   でも未実施のままだった領域）。ログが出ない場合は、VEH 記録を
   メモリ上に残して子終了後に親が回収する方式への変更が必要になる。
5. ストレージ整理: 本フェーズ開始時、サンドボックス内に再生成可能な
   大きな作業ファイルは無かった（空き 121G）。eMMC はサンドボックス内に
   1 つのみで、本フェーズでは読み取り専用参照のみ（PE 実測・文字列走査）。
