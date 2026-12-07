BerFault — BER 捕捉確認用 最小フォルトアプリ (PW-AJ2 実機用)
====================================================================

目的: BER (Brain Exception Reporter) が、通常のフォルト
(ヌル読み / 未定義命令) を捕捉してログに残せることを確認する。
このアプリ自身は例外捕捉を一切しません (VEH も SEH もなし)。
フォルト後は BER が捕捉する前提で作ってあります。

前提条件 (重要)
----------------
・BER (または Selector 等の登録型例外ハンドラ) が登録されて
  いる状態で実行してください。
・登録がない状態でフォルトすると、未処理例外を受けた既定の
  debugger の仕様でデバイスが再起動します (E3 系の実測で
  再現済み)。これは故障ではなく、この機体の仕様です。
・BER が PW-AJ2 で動作することは確認済みです。BER を既に
  導入済みの場合は、下の「BER の導入手順」は飛ばして
  「配置と実行」から読んでください。
・BER の登録は再起動後は維持されません。再起動したら、
  BerFault を実行する前に、必ず BER のインストールから
  やり直してください (再起動を挟まずに BER 登録 → BerFault
  実行の順で進めること)。BER の AppMain.exe はトグル動作
  なので、再起動後に起動して「uninstalled」と出た場合は、
  もう一度起動して「installed」にしてください。

BER の導入手順 (未導入の場合のみ)
----------------------------------
BER 本体はこのパッケージには含まれませんが、別パッケージ
(packages/BER、ber.zip) にビルド済みの BER 一式を用意して
あります (Sgch/ber、https://github.com/Sgch/ber、MIT、
原典無改造を CeGCC でビルドしたもの)。そちらを使って
ください。

1. BER の生成物 AppMain.exe, BER.exe, BERDebugger.exe,
   index.din を SD カードの「アプリ/BER」にコピーする。
2. Brain の追加アプリ一覧から BER を起動する。
3. 「BER installed successfully.」と出れば準備完了。
   (BERDebugger.exe と BER.exe が \Windows へコピーされ、
   JIT デバッガとして BERDebugger.exe が登録されます)
注意:
・BER の AppMain.exe はトグル動作です。登録済みの状態で
  再実行するとアンインストールになります (JIT デバッガは
  \Windows\MyJITDebugger.exe に戻され、\Windows の BER
  ファイルとレジストリ HKLM\SOFTWARE\BER が削除されます)。
・Selector (Nexhawks氏) など、例外ハンドラをシステムに登録
  するアプリと干渉します (BER の readme の警告)。併用する
  場合は登録状態が相互に上書きされる点に注意してください。
・再起動後に捕捉できなくなった場合は、まず BER のログが
  出るかで登録状態を確認してください (トグル動作のため、
  状態を確認せずに AppMain.exe を再実行しないこと)。

配置と実行
----------
1. zip を展開し、「アプリ」フォルダを SD カードへコピーする。
   (アプリ/BerFault/ に AppMain.exe, AppMain.blr, index.din)
2. Brain の追加アプリ一覧から BerFault を起動する。
3. ケースは ok (正常終了) → null (ヌル読み) → udf (未定義
   命令) の順に、別プロセスで自動実行されます。
   null / udf のたびに BER のビューア画面が表示されることが
   あります。ログファイルはビューア表示より前に書かれて
   いるので、画面は OK で閉じて構いません。
4. 終了後、以下のファイルを一緒に回収してください。
   - アプリ/BerFault フォルダの berfault_log.txt と
     ケース別ファイル (berfault_ok.txt / berfault_null.txt /
     berfault_udf.txt)
   - BER の例外ログ (次節)

BER のログの回収場所
--------------------
・例外ログ: SD カードルートの BER フォルダ (既定) に
  「yyyy-mm-dd_<プロセスID>.log」が作られます。
  保存先はレジストリ HKLM\SOFTWARE\BER\ExceptionLogPath で
  変更できます (変更している場合はそのフォルダ)。
・同フォルダの BER.log は BER 自身の動作エラーログです。
  例外ログが出ない場合はこちらも回収してください。

結果の読み方
------------
・ok: 親ログに「CASE END ok exit=0x00000000」、子ログに
  「CHILD END case=ok」が出れば正常 (対照ケース)。
・null / udf: BER の例外ログが作られ、その中の
  「Process:」が BerFault の AppMain.exe を指し、
  「Exception: 0x........」「Address: 0x........」と
  レジスタダンプが残っていれば、捕捉成功です。
  期待される例外コード (Windows 標準の値):
    null → 0xC0000005 (Access Violation)
    udf  → 0xC000001D (Illegal Instruction)
  親ログでは、BER が捕捉した場合、子の終了は
  「CASE END null exit=0x00000001」のように出る見込みです
  (BERDebugger がフォルトしたプロセスを終了コード 1 で
  終了させる実装のため)。
・子ログ (berfault_null.txt / berfault_udf.txt) は STEP 行
  (フォルト直前のマーカー) までで終わるのが正常です。
  「SURVIVED」と出ていたら、フォルトが起きなかったか、
  プロセス内で処理された異常ケースです。
・BER の例外ログが無く、デバイスが再起動した場合は、
  BER が登録されていない (または登録が外れている) 状態で
  実行された可能性が高いです。前提条件を確認してください。
