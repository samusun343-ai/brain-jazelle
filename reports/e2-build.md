# E2 ビルド報告 (フェーズ14, 2026-12-06)

## 前提

- ユーザーが述べた事実 (2026-12-06): 「winceにはjazelle対応が一切ないです」。サンドボックス内 MEMORY.md に記録済み。
- 設計への反映 (詳細は reports/e1-e4-design.md §9 補遺):
  1. 有効化と観測は全てプローブ側で完結させる (カーネルの Jazelle 初期化・状態保存は前提にしない)。
  2. JMCR 設定から BXJ までの区間にはシステムコール・スリープ・ログ書き込みを挟まず、単一スレッドの子プロセスで短く実行する (設定書込み→BXJ は単一の asm 関数 exec_jazelle 内。マーカーのフラッシュは BXJ 直前まで)。
  3. Jazelle 状態でのフォルトはカーネルが通常の ARM 例外として処理するはずであり、BER で捕捉できる場合も観測は ARM 側の文脈 (例外コード、PC、レジスタ、PSR) まで、と README の「結果の読み方」に明記した。
  4. 傍証として、フェーズ2 の eMMC 実測で NK イメージ内に "Jazelle" 文字列が 0 件だったことを併記した。
- BER (JIT デバッガ登録経路) でユーザモードの未定義命令例外を再起動なしに捕捉できることは AJ2 実機で確定済み (reports/berfault-realdevice-results.md)。E2 は BER 登録状態での実行を前提とする。
- 入り方は仕様書 §5 の確定シーケンス (ユーザーが確定とした範囲)。

## 実装 (src/e2/)

- probe_e2.c: ランチャ＋子プロセス。ケースは e2_main (基本形: オペランド・lr 双方にバイトコード列) / e2_lr (lr のみバイトコード列、オペランドは ARM 復帰先) / e2_op (オペランドのみバイトコード列、lr は ARM 復帰先)。各ケースで進入を2回試行し、+0x410 (Configuration Invalid) の試行間持続 (CV) を観測する。
- バイトコード列: iconst_2, iconst_2, iadd, ireturn (0x05, 0x05, 0x60, 0xAC)。バイトコード列・Java スタック・ローカル変数・ハンドラ表・ハンドラ専用スタックは全て VirtualAlloc のコミット済みメモリ。
- ハンドラ表: VirtualAlloc の 1024 バイト整列領域に実行時構築し、各エントリ (256 バイトコード分＋専用 8) に生成スタブへの分岐命令を書く方式にした (リンク時配置の整列に依存しない)。
- jz_table_gen.py → jz_stubs_gen.s: 264 本の記録スタブを生成。スタブは進入時レジスタ (r0–r12, lr) と CPSR をハンドラ専用スタックへ保存し、jz_record_hit (C) でメモリへ記録してから jz_handler_act へ進む。
- jz_handler_act (jz_e2_asm.s): idx 260 (+0x410) は保存レジスタとフォームを復元して BXJ 再試行 (上限4回)。idx 172 (ireturn) は status=0 で退出し、結果はフラッシュ済みメモリスタック [r6-4] を result_candidate として回収する。その他は status=1 (予期しないハンドラ進入) で退出。退出 (jz_exit) は JMCR=0 / JPR=0 を書いてから ARM 側の保存スタックを復元する。
- status の意味: 0=ireturn 退出 / 1=予期しないハンドラ進入 / 3=BXJ が BX 相当で ARM スタブへ復帰 (JE 不成立側) / 4=+0x410 再試行上限 / 5=BXJ 直後への復帰。
- プロセス内 VEH は使わない (E1/E3 実機で配送が確認できなかったため)。例外の捕捉は BER に委ね、プロセス内観測はハンドラ記録とマーカーに限る。

## 検証 (静的実測)

- ツールチェーン: clang-19 → ld.lld-19 -r → pe-link47 → blr_build (確立済みチェーン)。
- AppMain.exe: 20,992 bytes、sha256 `2103876fa0b00d06dcd580ec9fd486587a3a8f8d19ca8c4ceaf2eb39a3ae3495`
- AppMain.blr: sha256 `236e7eca13c1798a8edbaae897f88a550be150a76b6b500058a73202f9746597`、blr_build の **verify: True**。パッケージ収録 blr とビルド出力のバイト一致も確認済み。
- PE: Machine 0x01C2、Subsystem 9 (CE GUI)、ImageBase 0x10000、Entry RVA 0x1164、セクション 5。
- 輸入: COREDLL.dll のみ 16 件・全て序数輸入 (CreateFileW, WriteFile, ReadFile, FlushFileBuffers, CloseHandle, SetFilePointer, CreateProcessW, WaitForSingleObject, TerminateProcess, GetExitCodeProcess, GetLastError, GetModuleFileNameW, GetCommandLineW, GetTickCount, VirtualAlloc, ExitThread)。
- 命令バイト走査 (exe 全体):
  - BXJ r12 (0xE12FFF2C): **2件** (exec_jazelle、本体と +0x410 再試行)
  - JMCR 書込み (0xEEE20E10): **2件** (write_jmcr、jz_exit の復元)
  - JPR 書込み (0xEEE30E10): **2件** (write_jpr、jz_exit の復元)
  - JIDR 読み (0xEEF00E10): **1件**
  - JMCR 読取り (0xEEF20E10): **0件** / JOSCR 読取り (0xEEF10E10): **0件** / JOSCR 書込み (0xEEE10E10): **0件**
  - ハンドラスタブのプロローグ (stmfd sp!, {r0-r12, lr} = 0xE92D5FFF): **264件** (全エントリ分のスタブが exe 内に存在)
- 再ビルドで AppMain.exe / AppMain.blr とも同一ハッシュになることを確認済み。

## パッケージ

- packages/JzProbeE2/ (展開形) と packages/jzprobe-e2.zip (sha256 `8773d5073ee7f0dec0c2ad55c3120e5d23a9652b5e9abcfbd15eff55806f6049`)
- 内容: README-jzprobe-e2.txt (BER 前提・手順・結果の読み方・PSR の J ビットの読み分け)、アプリ/JzProbeE2/{AppMain.exe, AppMain.blr, index.din}、src/ 一式 (probe_e2.c, jz_e2_asm.s, jz_stubs_gen.s, jz_table_gen.py, wincedef.h, build_e2.sh)。

## 残っている問題

- 実機実行は未実施 (ユーザーが BER 登録状態で実行する前提)。進入の成否・+0x410 経由・CV 持続・結果値 4 の回収可否は実機結果で初めて確定する。
- null ケースの BER ログ (BerFault 分) は未回収のまま (本フェーズの対象外。E2 の判定には影響しない)。
- e2_main (基本形) は、JE が立たなかった場合に BXJ がバイトコード列へ ARM 命令として分岐するリスクが残る。これは仕様書 §5 の確定シーケンスそのままの形であり、切り分けは変種2件 (e2_lr / e2_op) で行う設計。ケース順は main → lr → op。
- ハンドラは「記録して退出」であり、ireturn 以外のエントリに入った場合は計算を継続しない (観測優先の設計。ハンドラでバイトコードをエミュレーションして継続する設計は、進入の成立が確認できてから別途検討する)。
- +0x410 再試行時は、進入時 lr ではなくフォーム値 (g_e2_form_lr / g_e2_form_operand) を使って BXJ を再実行する。進入時 lr がバイトコード先頭を指すかは、基本形と変種の結果比較で検証される。
- BER が子を終了させた試行では、プロセス内ログは "before BXJ" マーカーまでしか残らない (設計通り。観測は BER ログへ移る)。
- ストレージ整理: サンドボックス内に再生成可能な大きな作業ファイルは無く (emmc.img は必須の単一コピー、build/ は小さな中間生成物のみ)、削除は行わなかった。ホスト空き 123G。
