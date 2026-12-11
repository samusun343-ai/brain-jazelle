# 調査計画: WinCE 側から Jazelle 例外を捕まえられるか

作成: 2026-12-05 / フェーズ1
方針: 根拠は web 検索で得た一次資料 (ARM 公式文書、Microsoft 公式文書等) のみとする。既存 repo 資料の主張は根拠に使わない (言及する場合は二次資料と明記する)。推測は「推測」と明示する。
注意: Brain 実機の SoC / CPU コアの同定は本計画では未実測であり、下記の ARM 資料がそのまま Brain に当てはまるかは実測で確認する必要がある。

## 1. 一次資料と、そこから言えること・言えないこと

### A. ARM 公式: Jazelle の状態と例外の基本形

1. ARM Cortex-A8 TRM — BXJ と trivial 実装
   - URL: https://developer.arm.com/documentation/ddi0344/b/program-flow-prediction/nonpredicted-instructions?lang=en
   - 言えること: 実装によっては "trivial Jazelle extension" があり、その場合 BXJ は BX と同一に振る舞う。つまり BXJ を実行しても Jazelle 状態に入らない実装が存在する。
   - 言えないこと: Brain の CPU が trivial か否か。この資料だけでは決まらない。

2. ARM Architecture Reference Manual ARMv7-A/R — JOSCR (Jazelle OS Control Register)
   - URL: https://support.arm.com/documentation/ddi0406/cb/System-Level-Architecture/System-Control-Registers-in-a-PMSA-implementation/PMSA-System-control-registers-descriptions--in-register-order/JOSCR--Jazelle-OS-Control-Register--PMSA?lang=en
   - 言えること:
     - JOSCR は OS がプロセス/スレッド単位で Jazelle 利用を制御するためのレジスタで、PL1 以上でのみアクセス可能。通常 JMCR.JE と併用される。
     - trivial 実装では JOSCR は RAZ/WI か、読み書きできても効果を無視する形で実装されうる。
     - JOSCR.CD=1 等の条件では、ユーザーモードからの Jazelle レジスタアクセスが Undefined Instruction 例外になる。
     - JOSCR.CV=0 で Jazelle 状態へ入ろうとすると configuration invalid に関わる制御が働く。
   - 言えないこと: WinCE カーネルが JOSCR をどう初期化・運用しているか (この資料はアーキテクチャ定義であり、特定 OS の実装ではない)。

3. ARM Cortex-A9 TRM — JOSCR / JMCR のビット定義
   - URL: https://support.arm.com/documentation/ddi0388/f/Jazelle-DBX-registers/CP14-Jazelle-register-descriptions/Jazelle-Operating-System-Control-Register?lang=en
   - URL (JMCR, Cortex-A5 TRM): https://developer.arm.com/documentation/ddi0434/c/non-debug-use-of-cp14/cp14-jazelle-register-descriptions/jazelle-main-configuration-register
   - 言えること:
     - JMCR.JE=0 のとき BXJ は BX として振る舞い、CPSR の J ビットを立てる操作は "Jazelle-Disabled Jazelle exception" を発生させる。
     - JMCR.JE=1 のとき BXJ は Jazelle 状態へ入り、CPSR の J ビット設定で Jazelle 状態へ入る。
     - JOSCR.CV=0 かつ Jazelle 有効な状態で Jazelle 状態へ入ろうとすると "configuration invalid Jazelle exception" が発生し、CV が自動的に 1 にセットされる。CV は例外発生時に自動クリアされる。
     - Jazelle レジスタは CP14 経由: JIDR は `MRC p14,7,<Rd>,c0,c0,0`、JOSCR は c1、JMCR は c2。
     - JMCR/JOSCR は特権モードでのみアクセス可能 (Usage constraints)。
   - 言えないこと: 「Jazelle exception」が ARM のどの例外ベクタ (Undefined Instruction / Prefetch Abort 等) を経由して OS に届くかの最終形は、コア世代・実装 (ARMv5TEJ 系の ARM926EJ-S と ARMv7 系では扱いが異なりうる) に依存する。本資料群だけでは Brain 実機での届き方は断定できない。

4. ARM ARMv7 — Jazelle レジスタ総覧
   - URL: https://support.arm.com/documentation/ddi0406/cb/Application-Level-Architecture/Application-Level-Programmers--Model/Jazelle-direct-bytecode-execution-support/Application-level-configuration-and-control-of-the-Jazelle-extension?lang=en
   - 言えること: 建築的に定義された Jazelle レジスタは JIDR/JOSCR/JMCR で CP14 (opc1=7) 経由。非特権実行で PL1 以上限定のアクセスを行うと undefined になる。
   - 言えないこと: サブアーキテクチャ定義レジスタの有無・内容 (実装依存と明記されている)。

5. (参考・一次資料ではない) QEMU メーリングリストのパッチ説明 — ARM ARM Issue I の Jazelle 章の要約を含む
   - URL: https://lists.gnu.org/archive/html/qemu-arm/2016-11/msg00017.html
   - 位置づけ: 一次資料 (ARM DDI 0100I) への引用を含む二次的な説明。根拠としては弱いので、計画の補助にのみ使う。
   - 拾える事実 (要・原典確認): trivial 実装では JIDR/JMCR/JOSCR が RAZ/WI になりうること、テストプログラムが CP14 アクセス失敗を SIGILL ハンドラで拾う手法を使っていること。

### B. Microsoft 公式: WinCE の例外の受け口

6. EXCEPTION_RECORD (Windows CE 3.0), Microsoft Learn
   - URL: https://learn.microsoft.com/en-us/previous-versions/ms960575(v=msdn.10)
   - 言えること:
     - WinCE でも例外は EXCEPTION_RECORD (ExceptionCode / ExceptionAddress / NumberParameters / ExceptionInformation) で記述される。Windows CE 1.0 以降が対象と明記。
     - 違法命令は EXCEPTION_ILLEGAL_INSTRUCTION としてコード表に載っている。不正な命令を実行したスレッドにこの例外が立つ、という枠組み自体は WinCE に存在する。
   - 言えないこと: Jazelle 起因の例外がこのコードにマッピングされるか。資料には Jazelle の記載はない。

7. RaiseException のディスパッチ順序 (Windows CE 対応が QuickInfo に明記された MSDN 写し)
   - URL: https://techshelps.github.io/MSDN/WINBASE/devdoc/live/pdwbase/structex_2ylq.htm
   - 位置づけ: MSDN の写し (一次資料の転載)。原典での再確認が望ましい。
   - 言えること: 例外ディスパッチは (1) デバッガへの通知 → (2) フレームベース SEH ハンドラのスタック探索 → (3) デバッガへの再通知 → (4) 既定処理 (多くの場合は ExitProcess) の順。Windows CE 1.0 以降対応と記載。
   - 言えないこと: ハードウェア例外 (未定義命令等) がカーネルからユーザーモード SEH に届く際の変換規則の詳細。

8. CeGCC — Windows CE の例外処理 (プロジェクト文書、一次資料ではないが実装経験の記録)
   - URL: https://cegcc.sourceforge.net/docs/exception.html
   - 言えること (実装記録として): WinCE デバイスでは、アプリが例外ハンドラを入れておかないと例外時にアプリが黙って終了する。ハンドラ関数は (EXCEPTION_RECORD*, EstablisherFrame, CONTEXT*, DISPATCHER_CONTEXT*) の4引数形式で、EXCEPTION_EXECUTE_HANDLER 等を返す。
   - 言えないこと: これが SHARP Brain の WinCE ビルドでも同じか (ツールチェーン・ランタイム依存の記述を含む)。

9. Windows on ARM の SEH 一般論 (Microsoft Learn、デスクトップ Windows on ARM 向け)
   - URL: https://learn.microsoft.com/en-gb/cpp/build/arm-exception-handling?view=msvc-170
   - 言えること: Windows の ARM SEH は .pdata/.xdata と unwind code を使う枠組みである、という一般形。
   - 言えないこと: WinCE (Windows Embedded CE) への適用可否。この資料は WinCE 向けではないため、Brain の WinCE にそのまま当てはめてはいけない。

10. Mannheim 大学 TR-2008-003 — Windows CE カーネルのシステムコール機構 (学術論文)
    - URL: https://madoc.bib.uni-mannheim.de/1933/1/TR_2008_003.pdf
    - 言えること: WinCE on ARM ではユーザ→カーネル遷移が SWI ではなく「カーネルトラップ領域 (ARM では 0xF0008000–0xF0010000) への不正アドレスジャンプ→例外ディスパッチャがシステムコールとして判定」という方式である、と論文は述べる。つまり WinCE の例外ディスパッチャは、ハードウェア例外の一部をまずカーネル側で解釈する位置にある。
    - 言えないこと: Jazelle 例外がこのディスパッチャでどう分類されるか。論文の対象範囲外。

## 2. 一次資料から組み立てられる仮説の構造 (推測を含む)

以下はすべて「推測」または「未検証の作業仮説」であり、結論ではない。

- 経路の候補は大きく3つある (推測):
  1. **未定義命令経路**: JOSCR.CD 等の条件、または非特権での CP14 Jazelle レジスタアクセスが Undefined Instruction 例外になり (資料2・3)、WinCE カーネルがそれを EXCEPTION_ILLEGAL_INSTRUCTION 等としてユーザーモード SEH に配送するなら、WinCE アプリ側の SEH (資料6・8) で捕まえられる可能性がある。
  2. **Jazelle 固有例外経路**: configuration invalid / Jazelle-disabled の "Jazelle exception" (資料3) は、JVM 向けのソフトウェアハンドラ機構に届く設計であり、通常の ARM 例外ベクタ→WinCE SEH の経路にそのまま乗るとは一次資料からは言えない。OS (WinCE) が Jazelle を前提に設計されていない場合、カーネルの未定義命令ハンドラがどう処理するかは実測対象。
  3. **trivial 実装経路**: Brain の CPU が trivial 実装なら BXJ は BX として動き、例外自体が発生しない (資料1)。この場合は「例外を捕まえる」以前に、JIDR 等の読み値で trivial か否かを切り分けるのが先になる。ただし JIDR 読み自体が特権・CD 条件で例外になりうる (資料2・3) ため、読み取り実験そのものが例外実験になる。

- 捕捉手段の候補 (WinCE 側、資料6・7・8に基づく):
  - アプリにフレームベース SEH ハンドラ (4引数形式) を入れ、EXCEPTION_RECORD.ExceptionCode / ExceptionAddress と CONTEXT を記録する。
  - デバッガ経路 (first-chance / second-chance) は資料7の順序から候補になるが、Brain 実機で使えるデバッグ接続があるかは未確認。
  - SetUnhandledExceptionFilter 系は、WinCE での利用可否を一次資料で確認できていない (デスクトップ Windows の資料のみ確認)。候補からは外さないが、前提にしない。

## 3. 実験計画 (次フェーズ以降、各実験は「何が分かれば何が言えるか」を先に固定する)

前提確認 (実測が必須、資料では決まらない):
- P0: Brain の CPU コア同定。eMMC 内の WinCE イメージの静的解析と、QEMU (pw-sh6/pw-aj2 マシン) 起動時の CPU 情報から、ARM コア世代 (ARMv5TEJ 系か ARMv7 系か等) を実測で確定する。これが決まらないと資料2・3と資料 (ARM926EJ-S 世代) のどちらを主に引くべきか決まらない。

実験 (いずれも新規に書く最小プローブで行う。既存 repo のツールは使用しない):
- E1: ユーザーモードから CP14 Jazelle レジスタ読み (JIDR) を SEH で囲んで実行する。
  - 観測: 例外が立つか / 立つなら ExceptionCode と ExceptionAddress / 立たないなら読み値。
  - 解釈: 読み値が 0 固定なら trivial 実装の可能性 (資料5の要約、要原典確認)。Undefined になれば経路1の実在がその条件で確認できる。
- E2: BXJ を SEH で囲んで実行する (飛び先は通常の ARM コードとして安全なアドレスに設定)。
  - 観測: BX 相当で戻るか / 例外が立つか / Jazelle 状態に入った痕跡があるか。
  - 解釈: JE の状態 (カーネル初期値) に依存するため、E1 の結果と組み合わせて初めて意味を持つ。単独では結論を出さない。
- E3: 意図的な未定義命令を SEH で囲む対照実験。
  - 目的: 「Jazelle と無関係な未定義命令が WinCE SEH に届くか」という土台の確認。E3 で届かない環境では、E1/E2 で例外が捕まらなくても Jazelle 固有の話とは言えない。
- E4: 特権側の観測可能性の調査。JOSCR/JMCR は特権モード専用 (資料2・3) のため、ユーザーモードアプリからは直接読めない。WinCE カーネル側 (ドライバ / カーネルモードコード) から読む経路が Brain で用意できるかは未確認事項として分離する。

記録ルール:
- 各実験は、実行環境 (実機 / QEMU のマシン名と QEMU バージョン)、入力、観測された ExceptionCode/ExceptionAddress/CONTEXT の生値をそのまま記録する。
- QEMU 上の結果は実機結果と分けて記録する。QEMU の Jazelle 実装が実機と同一である保証は一次資料にない (資料5は trivial 実装のパッチであり、QEMU 側の扱いは別途確認が必要)。

## 4. 言えないこと (現時点で結論にできないもの)

- Brain の CPU が Jazelle DBX を非 trivial に実装しているか。
- WinCE カーネル (Brain 搭載ビルド) が Jazelle を有効化しているか、JOSCR/JMCR をどう設定しているか。
- Jazelle exception が WinCE のどの例外コードにマッピングされるか、そもそもユーザーモードに配送されるか。
- 既存 repo 資料 (二次資料) にある例外関連の主張の真偽。本計画では根拠に使っていない。

## 5. 参照した一次資料一覧 (URL は検索結果のものをそのまま記載)

- ARM Cortex-A8 TRM (BXJ / trivial): https://developer.arm.com/documentation/ddi0344/b/program-flow-prediction/nonpredicted-instructions?lang=en
- ARM ARMv7 JOSCR: https://support.arm.com/documentation/ddi0406/cb/System-Level-Architecture/System-Control-Registers-in-a-PMSA-implementation/PMSA-System-control-registers-descriptions--in-register-order/JOSCR--Jazelle-OS-Control-Register--PMSA?lang=en
- ARM Cortex-A9 TRM JOSCR: https://support.arm.com/documentation/ddi0388/f/Jazelle-DBX-registers/CP14-Jazelle-register-descriptions/Jazelle-Operating-System-Control-Register?lang=en
- ARM Cortex-A5 TRM JMCR: https://developer.arm.com/documentation/ddi0434/c/non-debug-use-of-cp14/cp14-jazelle-register-descriptions/jazelle-main-configuration-register
- ARM ARMv7 Jazelle レジスタ総覧: https://support.arm.com/documentation/ddi0406/cb/Application-Level-Architecture/Application-Level-Programmers--Model/Jazelle-direct-bytecode-execution-support/Application-level-configuration-and-control-of-the-Jazelle-extension?lang=en
- Microsoft EXCEPTION_RECORD (Windows CE 3.0): https://learn.microsoft.com/en-us/previous-versions/ms960575(v=msdn.10)
- MSDN RaiseException (WinCE 対応記載のある転載): https://techshelps.github.io/MSDN/WINBASE/devdoc/live/pdwbase/structex_2ylq.htm
- CeGCC Exception Handling: https://cegcc.sourceforge.net/docs/exception.html
- Microsoft Windows on ARM Exception Handling (WinCE 向けではない): https://learn.microsoft.com/en-gb/cpp/build/arm-exception-handling?view=msvc-170
- Mannheim TR-2008-003 (WinCE カーネル): https://madoc.bib.uni-mannheim.de/1933/1/TR_2008_003.pdf
- QEMU list (ARM DDI 0100I への引用を含む二次説明): https://lists.gnu.org/archive/html/qemu-arm/2016-11/msg00017.html
