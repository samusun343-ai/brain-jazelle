# BER ビルド報告 (フェーズ10、2026-12-06)

## 結論

Sgch/ber を原典無改造のまま、brain-hackers/cegcc-build の CeGCC で
ビルドできた。clang+pelink への移植は不要だった。
実機投入パッケージは packages/BER/ (zip: packages/ber.zip)。

## 前提の訂正 (ユーザー 2026-12-06)

- 「berは手元にないよ」— ユーザーは BER のバイナリを持っておらず、
  「AJ2 で動いた」は動作実績の話だった。よってビルドが必要になった。
- 「再起動後は維持されないから (そもそも再起動後は多分維持されない
  のでは? / わからんけど)」— JIT 登録は再起動後に維持されないという
  ユーザーの認識 (留保つき)。ber-mechanism.md に追記済み。
  手順書は「再起動したら BER のインストールからやり直す」前提で
  書き、再起動を挟まずに BER 登録 → BerFault 実行の順序を明記した。

## ストレージ整理

作業開始前に確認: サンドボックス内に再生成可能な大きな作業ファイルは
なし (emmc.img は必須の単一コピー、qemu/ と toolchain/ は取得済み資産)。
削除は行っていない。ホスト空き 124G。

## ビルド方式

- 第一候補の CeGCC 経路がそのまま使えた。
- 取得: brain-hackers/cegcc-build の Latest リリース
  2026-04-14-154823、cegcc-x86_64 版 zip (74,925,015 bytes、
  sha256 3bcc5728ba1cc9c4d8cfabaed5c55650e0eacf2c3cf2b620d5739e99293ebb63)。
  詳細は toolchain/CEGCC-ACQUISITION.md。
- コンパイラ実測: arm-mingw32ce-gcc (GCC) 9.3.0。
- ビルド: research/ber の clone は汚さず、ソース一式を build/ber-src/
  へコピーし、`make PREFIX=<サンドボックス>/toolchain/cegcc` を実行。
  Makefile・ソースとも無改造 (PREFIX の指定のみが原典の想定する
  /opt/cegcc からの差分であり、Makefile 自身の `PREFIX ?=` による
  正規の指定方法)。
- 原典との差分: なし (ビルド成果物の PE タイムスタンプを除く。
  後述の通り再ビルドでハッシュは変わる)。

## 成果物と検証 (静的実測)

Makefile の OUTPUTS 一式が揃った:

| ファイル | サイズ | sha256 (パッケージ版) |
|---|---|---|
| AppMain.exe | 11,264 | 842e3044a8bfadb399d7ce0ca00365f9eeb4145d43e3c161ab6d70c6b29ff9af |
| BERDebugger.exe | 10,752 | b763b4cbae38b3624eddb3454a1cf34a373013eb61274e9e02d3fe84a64a6f4e |
| BER.exe | 10,240 | 4ce4cb14e48a45865ec8fba844a9096de8475ddda4594e680dac57281585b054 |
| index.din | 0 | (空) |
| AppMain.cfg | 0 | (空) |

PE 検証 (3 exe 共通): Machine 0x01C0 (ARM)、Subsystem 9、
ImageBase 0x100000、Entry RVA 0x1000、セクション5個、
輸入は COREDLL.dll のみ (名前輸入。BERDebugger.exe は
DebugActiveProcess / WaitForDebugEvent / ContinueDebugEvent /
GetThreadContext / TerminateProcess 等を含む47件)。
file format は pei-arm-wince-little。

再現性についての注意: `make clean` 後の再ビルドで exe の sha256 は
初回と変わった (PE ヘッダのタイムスタンプによるもの。サイズ・
構造は同一)。上表のハッシュはパッケージに収めたビルドのものである。

## パッケージ

- packages/BER/: アプリ/BER/ に AppMain.exe / BER.exe /
  BERDebugger.exe / index.din / AppMain.cfg (ber の readme の手順
  通り SD の「アプリ/BER」に置く形)、README-ber.txt (日本語手順書)、
  LICENSE.txt (BER の MIT ライセンス。無改造のため再配布可能)。
- packages/ber.zip: sha256 d4cde5fecb520508a4be9fb60ed649c28f6026798e67143f07c5aaed973c651f
- 手順書の要点: インストールは BER を1回起動するトグル動作。
  再起動後は登録が維持されないので再インストールが必要
  (= 再起動を挟まず BER 登録 → BerFault 実行)。Selector 等との
  干渉 (JIT パスは1つ)。アンインストールは再度起動。ログ保存先は
  \Storage Card\BER\。
- BerFault 側 README (packages/BerFault/README-berfault.txt) にも
  再起動の注意と実施順序を追記し、berfault.zip を再作成した
  (sha256 2b1411ca135d662844ec4bfc8ff548d6bc525e5bb8d52139d7f5cdc96684d3b3)。
  あわせて同 README の「BER 本体は含まれない」記述を、BER
  パッケージを別途用意した現状に合わせて更新した。

## 残っている問題

- 実機実行は未実施。ユーザー側で BER インストール → BerFault 実行 →
  \Storage Card\BER\ のログ回収、という順序で確認する段階。
- BER の JIT 登録が再起動を越えて保持されるかは、ユーザーの認識
  (維持されない) を前提に手順を組んだ。実測での確定はしていない。

## 起動エラーの修正 (2026-12-06、フェーズ11)

ユーザーの実機報告: BER の exe を起動しようとしたら「このアプリは
本機では使用できません」と表示された。

### 原因

フェーズ10のパッケージには AppMain.blr が入っていなかった。Brain の
ランチャは AppMain.exe と対の AppMain.blr (exe のサイズ・ヘッダ等から
作るゲート情報) で起動可否を判定する。当方のプローブ群 (jzprobe /
BerFault) が PW-AJ2 で実際に起動できた構成はすべて AppMain.exe +
AppMain.blr + index.din であり、blr 欠落はこの表示と整合する。
ユーザーの推測 (「exe 1つに対して blr が一つ」) の通りだった。

### AppMain.cfg の正体

build/ber-src/Makefile の生成ルールは `AppMain.cfg: touch $@` であり、
cfg は 0 バイトのプレースホルダファイルにすぎない (index.din も同じく
`touch` で 0 バイト)。BER のソース (installer.c / debugger.c /
viewer.c / common.c) のどこにも cfg を読むコードはない。原典 readme の
配置手順にも cfg は含まれていない (AppMain.exe / BER.exe /
BERDebugger.exe / index.din の4点のみ)。
判断: cfg は AJ2 の起動には不要だが、原典のビルド成果物 (OUTPUTS) に
含まれるプレースホルダで、併置しても無害なため、パッケージには
残す (README-ber.txt に「空ファイル・読むコードはない」と明記した)。

### index.din の確認

BER 側の index.din は 0 バイトの空ファイルであり、当方の動作実績の
あるプローブパッケージ (jzprobe 群、BerFault) の index.din も同じく
0 バイト。同形式であることを確認した。

### BER.exe / BERDebugger.exe に blr が不要な根拠

- BERDebugger.exe: ランチャ経由ではなく、カーネルが JIT デバッガ
  として直接起動する。パスは installer が KernelLibIoControl
  (IOCTL_KLIB_SETJITDBGRPATH) で `\Windows\BERDebugger.exe` を登録し
  (installer.c の SetJITDebuggerPath、common.h の DEBUGGER_DST_PATH)、
  installer が同ファイルを \Windows へコピーする。
- BER.exe (ビューア): BERDebugger が ShellExecuteEx で
  `\Windows\BER.exe` を直接起動する (debugger.c:148-168)。
- また blr の形式自体、ファイル内に "APPMAIN.EXE" という名前を固定で
  埋め込むものであり、AppMain.exe 以外の exe には作れない。
よって blr は AppMain.exe の分だけでよい。

### 修正と検証

- toolchain/blr_build.py (brain-tools 由来) でパッケージ収録の
  AppMain.exe (11,264 B、sha256 842e3044…) に対する AppMain.blr を
  生成し、verify: True を確認した。
  ゲート値: size=11264、head_sum=17050 (0x429A)、entry_off=1024
  (0x400)、sb=53453 (0xD0CD)、r8=13423 (0x346F)、pdata_raw=0。
  AppMain.blr は 1,024 B、sha256
  0b45a9e3b2f0bea209564ff0bb31583904d1a6e04d4d0e899fdc4bd1be714f4d。
  生成物は build/ber-blr/AppMain.blr にも保管。
- パッケージを作り直した: アプリ/BER/ に AppMain.exe + AppMain.blr +
  BERDebugger.exe + BER.exe + index.din + AppMain.cfg (上記の判断で
  残置)。README-ber.txt を更新し、ber.zip を再作成した
  (sha256 933de717148f29372a1ab59c95c5b178588922ffc344d956b5584f08e51930e6)。
- 残っている確認は実機での起動 (BER を起動して
  「BER installed successfully.」が出ること) のみ。

## 追記 (2026-12-06 ユーザー実機報告)
- BER の AppMain.exe 起動時に「このファイルは本機では使用できません」と出た件は、ユーザーがデバイスをリセットしたら治り、BER のインストールができた。
- 原因についてユーザーの見解: 「多分何かが干渉してただけ」。干渉の正体は特定されていない(記録はここまで。こちらの blr 不一致説は、パッケージ内 blr が exe とバイト単位で一致することを実測したため、原因ではなかった)。
