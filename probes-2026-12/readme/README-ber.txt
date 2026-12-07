BER (Brain Exception Reporter) 実機パッケージ
=============================================

これは Sgch 氏の BER (Brain Exception Reporter, https://github.com/Sgch/ber,
MIT ライセンス) を、原典のまま (ソース無改造) ビルドしたものです。
ビルドには Brain Hackers の CeGCC 配布 (brain-hackers/cegcc-build) を
使いました。同梱の LICENSE.txt が BER のライセンスです。無改造のため、
この形のまま再配布が可能です。

中身 (SD カードの「アプリ」フォルダへそのまま置く形):
  アプリ/BER/AppMain.exe     インストーラ/アンインストーラ (トグル)
  アプリ/BER/AppMain.blr     AppMain.exe 対のゲート情報 (ランチャ起動に必須)
  アプリ/BER/BERDebugger.exe JIT デバッガ本体
  アプリ/BER/BER.exe         クラッシュダンプのビューア
  アプリ/BER/index.din       (空ファイル)
  アプリ/BER/AppMain.cfg     (空ファイル。原典のビルド成果物に含まれる
                             プレースホルダで、中身を読むコードはない)

注意: AppMain.blr が無いと、ランチャで「このアプリは本機では
使用できません」と表示されて起動できません (2026-12-06 実機報告を
受けて修正済み)。BER.exe と BERDebugger.exe はランチャ経由ではなく
カーネル (JIT デバッガ) と BERDebugger から直接起動されるため、
blr は AppMain.exe の分だけで構いません。

インストール手順
----------------
1. このパッケージの「アプリ」フォルダの中身が SD カード直下の
   「アプリ」フォルダに来るようにコピーする (SD:\アプリ\BER\...)。
2. Brain のランチャから BER を1回起動する。
   「BER installed successfully.」と出ればインストール完了。
   (起動するたびに install / uninstall が切り替わるトグル動作です)

重要な注意: 再起動後は登録が維持されません
------------------------------------------
BER の登録 (JIT デバッガパスの設定) は、再起動すると維持されません
(ユーザーの認識: 「再起動後は多分維持されない」— 少なくとも再起動を
挟んだ場合は、登録し直しが前提です)。
したがって実験は必ず次の順序で、再起動を挟まずに進めてください:

  再起動した → BER を起動してインストール → そのまま BerFault を実行

逆に、再起動後に BER を登録し直さずにフォルト系アプリを実行すると、
既定の debugger の仕様で OS ごと再起動します (E3 系の実測)。

干渉について
------------
JIT デバッガパスはシステムに1つしかありません。Selector など、
JIT デバッガを登録する他のアプリとは相互に上書きし合います。
同時に使わないでください。

ログの保存先
------------
例外が発生すると、BERDebugger がまずログを書きます:
  \Storage Card\BER\yyyy-mm-dd_<PID>.log  (UTF-16LE)
内容は、プロセスパス / PID・TID / 例外コードと名前 / 例外アドレス /
R0-R12・SP・LR・PC・PSR のダンプです。
保存先はレジストリ HKLM\SOFTWARE\BER\ExceptionLogPath で変更できます。

アンインストール
----------------
BER をもう一度起動すると「BER uninstalled successfully.」と出て
アンインストールされます。JIT デバッガパスは \Windows\MyJITDebugger.exe
に戻ります (BER の実装で固定であり、以前のパスは保存されません)。

BerFault との実施順序
--------------------
1. (再起動した直後なら) BER を起動してインストールする
2. BerFault を実行する (packages/berfault.zip 側の README 参照)
3. \Storage Card\BER\ のログを回収する
