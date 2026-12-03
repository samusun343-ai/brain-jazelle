DCP/PXP/OCRAM 物理メモリマップ可否プローブ (DcpProbe)
=====================================================

目的
----
Brain (ED-AJ2 / WinCE / i.MX28) のファームウェア未使用ブロック
DCP (暗号コプロセッサ) と PXP (ピクセルパイプライン)、および
ブート後未使用の内蔵 SRAM (OCRAM) を、自作アプリから使えるかは
「ユーザモードから物理メモリをマップできるか」にかかっています。
このプローブはその可否と、どの経路で通るかを判定します。

手順
----
1. この zip の「アプリ」フォルダを SD カードへコピーする。
2. Brain の追加アプリ一覧から「DcpProbe」を起動する。
3. 終了したら、SD カード直下の dcpprobe.txt を送り返してください。
   (途中で固まった場合は数分待ってリセットし、そのままの
    dcpprobe.txt を送ってください。最後の "step:" 行が、
    どこで止まったかを示します)

安全設計
--------
- DCP / PXP のレジスタは読み取りのみ。書込みは一切しません。
- 書込みは OCRAM 末尾 64 バイトの可逆テストだけです
  (原値を保存 → パターン書込み → 読み戻し照合 → 原値復元 → 照合)。
- 各試行の直前に開始マーカーをファイルへ書いて flush します。

結果ファイル (dcpprobe.txt) の読み方
-----------------------------------
各ターゲット (DCP / PXP / OCRAM) ごとに、マップ経路を順に試します。

  M1  coredll の MmMapIoSpace (実行時解決)
      ※ この機体の coredll 輸出台帳には MmMapIoSpace 自体が
        無いことが判明済みのため、M1 は解決段階で
        NOT_EXPORTED になる見込みです。それも記録されます。
  M2  VirtualAlloc + VirtualCopy (PAGE_PHYSICAL)
  M3  SharpLib.dll の休眠輸出 EdMmMapIoSpace
      (VMCopy ドライバ経由。この機体で実働が確認済みの経路)

  DCP_method= / PXP_method= / OCRAM_method= に、通った経路の
  番号 (1/2/3) が出ます。全部失敗すると map=ALL_FAILED です。
  DCP_CTRL= / DCP_STAT= / DCP_CAPABILITY0= / DCP_CAPABILITY1=、
  PXP_CTRL= / PXP_VERSION_cand_0x0F0= にレジスタの生値、
  OCRAM_write_test_ok= / OCRAM_restore_ok= に可逆テストの成否が
  出ます。最後に DCPPROBE DONE があれば全行程完了です。
