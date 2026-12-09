# キャンペーン J-B: Jazelle の Avian 統合ミニマム (段階 (b))

> **位置づけ注記 (2026-12-08)**: 本書は旧ラインの作業記録であり、本文は当時の記録のまま残してある。仕様レベルの結論については、2026-12-05〜12-08 に PW-AJ2 実機で取り直した再測定が優先する。現行の確定事項は 正本 `specs/latest/jazelle-scrapbox-fixed.txt` と `specs/share/jazelle-spec.md` による。再測定で置き換わった主な点: (1) 全バイトコード集計は ハード実行 136 / ハンドラ 119 / 停止 1 (impdep2)。impdep1 は HANDLER/254、impdep2 は BXJ 進入後に復帰・配送なく停止 (機序は未確定)。(2) バイトコードアドレスは BXJ のオペランドではなく lr に置く。(3) ハンドラ表のエントリはハンドラのアドレスを格納する (分岐命令ではない)。(4) 「JMCR 読取りで再起動」は再測定では未確認 (再測定のプローブは読取り自体を行っていない)。未処理例外の捕捉は BER (JIT デバッガ経路) で実測確認した。(5) Jazelle 状態データアボートの扱いは再測定では未測定 (旧ラインのハング記録は未確認として扱う)。(6) ハンドラ系バイトコードの null 条件、負の長さの配列、FP=1 での分類は再測定では未測定。


開始: 2026-11-30。担当: Jazelle 統合ライン (作業領域は本フォルダ
`work-avian-jazelle/` のみ。`work-avian/` 本体・`reports/jvm-avian.md`・
`reports/jvm-ownbuild.md` には触らない)。
親報告書への記録は `reports/jvm-jazelle.md` の新節 (§16) に書く。

## 0. 目的と完了条件

Avian のインタプリタ実行経路に Jazelle パス (第3の実行経路) を追加する。
対象は **整数演算のみのメソッド** に限定し、適格判定は実測対応表
(`reports/jazelle-bytecode-table.md`) を根拠に機械的に行う。

完了条件 (本キャンペーンの範囲):
1. 有効化シーケンス・ハンドラ表・メソッド出入りアダプタの設計と実装。
2. ビルドが通り、Jazelle を使わない通常経路が従来どおり動くこと
   (回帰確認の範囲と方法は §8)。
3. 実機検証用パッケージ (統合版 Avian + 整数のみテストメソッド群 +
   自己検証の仕組み) と実機実行手順書。
4. §15.6 の制約 (+0x400/+0x404 進入時にオペランド未フラッシュ) を
   ハンドラ設計へ反映すること。

固定条件 (親報告書 §8.5/§12/§15 で確定済み):
- JMCR = 0x20000001 (JE=1, AP=1)、JPR = 0x1200、単一プロセス・固定設定。
- 設定レジスタは JIDR 以外を絶対に読まない (実機で読むと再起動)。
  JOSCR には書かない (CV は config-invalid 経路で自動設定)。
  設定値はメモリ上のシャドウで保持する。

## 1. ビルド構成の決定: process=interpret を対象とする

- Avian の CE ビルドは2構成ある: interpret (avian.exe、段階1/2) と
  compile/JIT+AOT (avian-jit.exe / avian-aot.exe、段階3以降)。
  compile 構成は interpret.cpp を含まない (compile.cpp に置換される)
  ため、インタプリタへのフックは interpret 構成でのみ意味を持つ。
- Jazelle の位置付け自体が「JIT 前・コールドコード・省メモリ運用の
  インタプリタ高速化」(親報告書 §6) であり、段階 (b) の最小形は
  interpret 構成に置くのが整合する。JIT/AOT 構成は本キャンペーンでは
  変更しない (並行するウェッジ調査ラインの領域でもある)。
- 成果物名は区別のため `avian-jz.exe` とする (中身は interpret 構成 +
  Jazelle 統合)。

## 2. 全体構造

新規ファイル (avian-work/src/):
- `jazelle.h` — 文脈構造体・結果コード・C インタフェース宣言。
- `jazelle.cpp` — 有効化/復元、適格判定スキャン (抽象解釈を含む)、
  アダプタの C 側 (フレーム像の組立て/復元、結果の接続)。
- `jazelle-arm.S` — CP14 アクセサ (JIDR 読取り、JMCR/JPR 書込みのみ)、
  ハンドラ表のスタブ群、BXJ 実行部 (jzExec)。プローブDで実機実証済みの
  jz_sweep.s の設計を転用する (r10 = 文脈ポインタを BXJ 前に設定し、
  ハンドラ進入後も保持される実証済みの方式)。

変更ファイル:
- `interpret.cpp` — `invoke:` ディスパッチ点にフックを追加 (下記 §5)。
  それ以外の変更はしない。
- `main.cpp` 等の他ファイルは変更しない。復元 (JMCR=0/JPR=0) は
  glue の atexit が使える場合は jzInit から登録し、使えない場合は
  「プロセス終了で設定はリセットされる (実測: 電源再投入でリセット値)」
  ことを明記した上で、通常終了経路 (main の戻り) での明示呼出しを
  interpret 側の終了処理に置く。実装時に確定し本書に記録する。

## 3. 有効化シーケンス (jazelle.cpp: jzInit)

- **既定は無効**。システムプロパティ `avian.jazelle` が "true" のときだけ
  有効化を試みる。それ以外では CP14 に一切触れない。
  - 理由: QEMU の ARM926 モデルは JIDR 読取りで未定義命令例外となり
    セッションが固着する (親報告書 §8.4)。通常経路の回帰 (QEMU ゲスト)
    を無傷に保つため、オプトイン方式が必須である。
- 初回の適格メソッド呼出し時に遅延初期化する (状態: 未試行/有効/不可)。
  初期化はスレッド安全な一回限り実行 (アトミックな状態遷移) とする。
- 手順: ①JIDR 読取り → implementor=0x41 かつ SArchMajor=0 (V1) で
  なければ不可として以後 Jazelle を使わない。②ハンドラ表を構築
  (1024 バイト整列、malloc した 8KB から整列位置を取る。表自体は
  プロセス内で1つ、全スレッド共有・初期化後は不変)。③JPR=0x1200 を
  書く。④JMCR=0x20000001 を書く (順序はプローブD2 の実証順)。
  ⑤シャドウ値 (jzShadowJPR/jzShadowJMCR) を保持する。
- 復元: プロセス終了時に JMCR=0、JPR=0 を書く (プローブD2 の復元順と
  同型)。CV はコア側状態で JMCR=0 では消えない (実測 §15.7) が、
  JE=0 の下では BXJ は通常分岐に戻るため実害はない。

## 4. ハンドラ表とスタブ (jazelle-arm.S)

表の配置はプローブと同型: 先頭 256 エントリ (バイトコード別) +
専用エントリ +0x400〜+0x41C。

- バイトコード別エントリ (256件全て) → 共通スタブ `jzStubDefault`。
  進入時、lr が当該バイトコードを指し (プローブで実測)、スタックは
  メモリへフラッシュ済み (r5 下位 = 0、実測 §15.6)。スタブは進入状態
  (r0–r3, r5, r6, lr, r7) を文脈へ捕捉し、メモリスタック像と
  ローカル像を文脈へコピーして、アダプタへ復帰する。C 側がバイト
  コードを見て分岐する:
  - ireturn/lreturn/return → 結果として確定 (§6 の復帰処理)。
  - それ以外 → ベイル (その pc からインタプリタで再開、§6)。
- ireturn (0xAC) も同じ共通スタブで処理する (プローブでは分類のため
  別スタブにしたが、機能的には lr のバイトで判別でき同一でよい)。
- +0x400 (Null) → 専用スタブ: 結果コード THROW_NPE で復帰。
- +0x404 (範囲外) → 専用スタブ: 結果コード THROW_AIOOBE で復帰。
- +0x408 (用途未解明) → 共通スタブ扱い (ベイル)。発火回数を文脈に
  記録する (武装して記録する、という §15.9 の方針)。
- +0x40C (JE=0 進入) → 結果コード FALLBACK (メソッド先頭から解釈)。
- +0x410 (Config Invalid) → 再試行スタブ (プローブと同型): 状態を
  再ロードして BXJ を1回だけ再試行し、再び入ったら FALLBACK。
  CV は進入時にハードが自動で 1 にする (実測 §12)。
- +0x414 (プリフェッチアボート) / +0x418 / +0x41C → 共通スタブ扱い
  (ベイル)。いずれも全264テストで未発火。

スタブの規約 (プローブで実証済み):
- ハンドラ進入時、r9–r11 は Jazelle 状態の対象外で値を保持する。
  BXJ 直前に r10 = 文脈ポインタ、r9 = 表基底を設定する。
- スタブは ARM スタックを使わずに捕捉を済ませ、jzExec の退出経路へ
  分岐する (プローブの sw_capture → sw_exit と同型)。

## 5. フック点 (interpret.cpp の `invoke:` ラベル)

Avian インタプリタはフレーム連結リスト型で、`invoke:` ラベルが
全 invoke バイトコードの共通ディスパッチ点である。ここでは解決済み
メソッド `method` が決まり、引数は呼出側オペランドスタック上にあり、
t->ip は呼出側の復帰アドレスを指す (pushFrame がそれを保存する)。

フック (ACC_NATIVE の分岐の次に挿入):
```
invoke : {
  if (method->flags() & ACC_NATIVE) {
    invokeNative(t, method);
  } else if (jzTryInvoke(t, method)) {
    // Jazelle 経路で完結した (復帰値の push / フレーム像の再開 /
    // 例外の設定と throw_ への合流は jzTryInvoke 側で処理済み。
    // ただし throw の場合は goto throw_ が必要なので結果コードで分岐)
  } else {
    checkStack(t, method);
    pushFrame(t, method);
  }
}
  goto loop;
```
実装上の正確な形は、結果コード (DONE / RESUMED / THROW / FALLBACK)
を返す関数として interpret.cpp 内に置き、THROW のときだけ
`goto throw_` する。FALLBACK は従来どおり pushFrame へ落ちる。

ルートメソッド (main 等、interpret3 の初回フレーム) にはフックを
掛けない。テストドライバの main から invokestatic/invokevirtual で
呼ばれるテストメソッドが対象になる (段階 (b) の実証には十分)。

## 6. アダプタ (メソッド単位の出入り)

状態の正本はメモリ上のフレーム像 (親報告書 §8.5 (3))。

進入 (jzTryInvoke、引数は呼出側スタック上に残したまま):
1. 適格判定 (§7)。不適格なら即 FALLBACK。
2. 文脈を初期化する: ローカル像 = 引数スロット (呼出側スタックの
   値ワードをコピー。タグは署名から既知)、残りのローカルは 0。
   オペランドスタック像は空。
3. jzExec (アセンブリ): レジスタ規約を組む (r5 = 表基底 (スタック
   レジスタ数 0)、r6 = スタック領域基底、r7 = ローカル領域、
   r4 = ローカル0、r8 = 0、r0–r3 = 0、lr = バイトコード先頭、
   r12 = フォールバック先、r10 = 文脈、r9 = 表基底) して BXJ。

復帰 (結果コード別):
- RETURNED: 呼出側の sp を引数分戻し、結果を push する
  (ireturn → pushInt、lreturn → pushLong、return → 何もしない)。
  これはインタプリタ自身の ireturn 処理 (popFrame + pushInt) と
  等価な観測になるよう揃える。フレームは作らない。
- BAIL (pc, ローカル像, スタック像, スタック深さ): フレームを像から
  生成する専用関数 jzPushFrameFromImage で pushFrame 相当の配置を
  行い (base は通常どおり sp − parameterFootprint)、タグは適格判定
  スキャンが当該 pc について記録した型スナップショットから復元
  する。t->ip = pc として `goto loop` で解釈を継続する。
  これにより「ハード実行された接頭辞は再実行されず、その pc の
  バイトコードからソフトウェア意味論で続行する」が成立する。
- THROW_NPE / THROW_AIOOBE (pc): BAIL と同じフレーム生成を行い、
  t->exception に makeThrowable で生成した例外を設定して
  `goto throw_` する。例外ハンドラ探索は被呼出側フレームから
  始まる (適格メソッドは例外表を持たない方針 (§7) のため、実際は
  即座に呼出側へ巻き戻るが、機構として正しい順序を取る)。
- FALLBACK: 何もせず従来経路 (pushFrame で pc=0 から解釈)。

## 7. 適格判定 (機械的、対応表が根拠)

判定は呼出しごとに実行する (結果はキャッシュしない。理由: Avian の
GC は実行時ロードされたクラスを移動し得るため、生ポインタを鍵に
した側表は危険。スキャンは小さなメソッドでは軽く、不適格メソッドは
最初の不適格バイトコードで即棄却される。キャッシュは段階 (c) の
課題として MethodRuntimeData への格納を検討する)。

事前フィルタ (署名・フラグ):
- ACC_NATIVE / ACC_ABSTRACT / ACC_SYNCHRONIZED でないこと。
  code を持ち、例外ハンドラ表が無い (空の) こと。
- 戻り型が int 系 (byte/boolean/char/short/int)、long、void の
  いずれか。引数は int 系・long・参照のみ (float/double 引数は不可)。
- maxLocals ≤ 32、maxStack ≤ 32、コード長 ≤ 4096。

バイトコード走査 (全数):
- ハード実行集合は `reports/jazelle-bytecode-table.md` の判定列から
  機械生成したビットマップを正とする (生成スクリプトを残す)。
- 集合に含まれるバイトコードだけを許可する。加えて以下の方針除外
  (集合に含まれていても本キャンペーンでは不適格):
  - 浮動小数点カテゴリ全て (fconst/fload/fstore/faload/fastore/fneg
    等。実測でハード実行のものも含め「整数演算のみ」の範囲を守る)。
  - jsr / jsr_w / ret (戻りアドレス型の追跡を避ける)。
  - dconst_0 (double。dconst_1 は元々ハンドラ)。
- 終端として ireturn / lreturn / return を許可する (これらは
  ハンドラエントリで捕捉されるのが設計。戻り型との対応も検証)。
- 走査と同時に抽象解釈で型状態 (ローカル型・スタック型) を全 pc に
  ついて確定させる: 型は I (int 系)、L (long、2スロット)、R (参照)、
  U (未初期化) の4種。このスナップショットが BAIL 時のタグ復元の
  根拠になる。
  - 訂正 (実装時): 当初案の「分岐先での型状態は完全一致を要求」は
    ループ内で初めて代入される一時変数を持つ通常のメソッド (例:
    フィボナッチの作業変数) を不適格にしてしまうため、検証器の
    標準規則である join (U ⊔ T = T、異なる値型同士は不適格、拡大
    したら再処理) に変更した。join 後の型で読みが起きる箇所は
    javac の確定代入により全経路で代入済みであり、未書込みの
    ローカルは Avian のフレーム初期値 (0) と一致するため、BAIL
    再開時のタグ復元は健全である。
- 配列バイトコード (iaload 等) は、配列参照・索引が型どおりに
  スタックに載っていることを抽象解釈で確認した場合に限り適格
  (配列自体の実在・範囲はハードが検査し、+0x400/+0x404 に接続)。

## 8. §15.6 制約の反映

実測: +0x400/+0x404 進入時、オペランドはレジスタスタック側に残り
メモリへフラッシュされていない (r5l ≠ 0)。一方、通常のハンドラ
進入 (バイトコード別エントリ) と return 系では全件フラッシュ済み。

本設計の反映:
- THROW 経路ではオペランドスタック像を一切参照しない (例外は
  フレームを巻き戻すため、スタック内容は意味論上不要。正しく
  必要なのは pc とローカル像のみで、ローカルは常にメモリ常駐
  (r7) のため回収できる)。専用スタブは捕捉した r0–r3/r5 を文脈に
  診断用として記録するに留める。
- BAIL 経路はフラッシュ済みが実測で保証されたエントリだけを使う。
- 将来、適格メソッド内に例外ハンドラを持たせる段階では、専用
  エントリでのレジスタスタック回収 (r5 符号化: bits[4:2] = レジスタ
  内ワード数、bits[1:0] = 最上位レジスタ位置) が必要になることを
  本書に明記し、本キャンペーンでは実装しない。

## 9. GC・スレッド・セーフポイントの整理

- アダプタ実行中、このスレッドは VM オブジェクトを一切割当てない。
  Jazelle 実行が触るのは既存オブジェクト (配列) の読み書きのみ。
- GC のルート走査: Jazelle 実行中の被呼出側フレームはインタプリタの
  フレーム連鎖に存在しないが、呼出側フレームの引数スロットが同じ
  参照を保持しており (進入時に呼出側スタックを変更しない設計)、
  ルートとしてはそちらから辿れる。ローカル像・スタック像の作業
  バッファは VM ヒープ外 (malloc) で、GC からは見えない代わりに
  移動の影響も受けない。ただし他スレッドが GC を起こす場合、
  Avian の GC は全スレッドの協力を待つ設計であり、Jazelle 実行中の
  スレッドはセーフポイントに到達しないため GC はその間進まない
  (長時間の Jazelle ループは GC を遅延させる。到達限界として明記)。
  これは invokeNative (fast 経路) が IdleState へ入らずにネイティブ
  呼出しを行う既存の振る舞いと同種の制約である。
- 複数スレッドが同時に Jazelle を使う場合も、文脈は呼出しごとに
  独立 (malloc) で、共有するのは不変のハンドラ表と固定設定のみ。
  設定レジスタがプロセス全域で共有される点は固定条件 (単一・固定
  設定) により安全である。

## 10. 検証計画

1. **ビルド基盤の再現**: 未改変のソースで interpret 構成を本ラインの
   ツールチェーン (ホスト clang-19、pelink_map、eMMC から再抽出した
   def 群) でビルドし、出荷済み avian.exe と輸入・サイズ・エントリを
   比較する。これが通れば基盤は再現できたと判定する。
2. **ホスト回帰**: x86_64 ホストビルド (process=interpret) に同じ
   interpret.cpp 変更を入れ (Jazelle 本体は ARM 限定で、ホストでは
   常時 FALLBACK になる)、Hello と テストスイート (JzTest) を実行し、
   変更前後で結果が一致することを確認する。適格判定スキャンと
   フックの配線が通常経路を壊していないことの確認になる。
3. **CE ビルドの静的検証**: 統合版 avian-jz.exe について、輸入が
   ベースラインと同一であること、CP14 アクセスのエンコーディングが
   jazelle TU 内にのみ存在し、かつ読取りは JIDR のみであること、
   BXJ が存在すること、プロパティ無しでは jzInit に到達しないことを
   逆アセンブル/経路確認で検証する。
4. **ゲスト QEMU 回帰**: 本ラインのサンドボックス内には QEMU が
   無く、旧スクリプトの参照先 (旧 Brain サンドボックス) は消滅して
   いるため、本ラインからは実行できない。ゲスト回帰用の SD 構成と
   手順は用意し、実施可否は親へ報告する (制約の明記)。
   なお QEMU では Jazelle 経路自体は検証不能 (ARM926 モデルが
   Jazelle を実装せず、CP14 アクセスは未定義命令例外になる) ため、
   ゲストでは必ずプロパティ無しで実行する。
5. **実機検証**: ユーザーが実施する。パッケージ (§11) には自己検証
   (Jazelle 結果と通常経路の期待値の照合) を内蔵する。

## 11. 実機検証パッケージ

`pkg-jb/アプリ/JzAvian/` (プローブ群と同形式):
- `AppMain.exe` — ランチャ (プローブと同じビルド方式)。同じフォルダ
  の avian-jz.exe を固定コマンドラインで起動し、終了を待つ。
- `AppMain.blr` / `index.din` — blr_build.py で生成 (verify: True)。
- `avian-jz.exe` — 統合版 Avian (interpret 構成、埋め込み classpath)。
- `jztest.jar` — テストスイート (整数のみのメソッド群 + ドライバ)。
- 手順書 (README) — 配置、実行、結果ファイルの読み方、想定時間、
  ハング時の扱い (マーカー方式: テストケースごとに開始マーカーを
  結果ファイルへ書いて flush する)。

テストスイート (JzTest) の設計:
- ドライバ (main) は適格外 (invoke・文字列・ファイル I/O を含む)
  のため通常経路で動き、テストメソッドだけが Jazelle に回る。
- テストメソッドは適格条件に沿った整数演算のみ: 算術 (add/sub/mul/
  shift/and/or/xor/neg/inc)、long 演算、ループ (累算・フィボナッチ)、
  分岐、int 配列の読み書き・arraylength、再帰でない範囲の制御。
  除算・剰余はハンドラ行きのため適格外になることの確認ケース
  (フォールバックで正しく動くこと) も1件入れる。
- 自己検証: 各ケースについて、ドライバ側が通常の Java 演算で期待値
  を計算し (ドライバは解釈実行されるため通常経路の値)、テスト
  メソッドの戻り値と照合して PASS/FAIL を結果ファイルに記録する。
  Jazelle 有効 (プロパティ有り) と無効の2回分を実行し、両ファイルが
  全 PASS で内容一致することを最終判定とする (手順書に明記)。
- 例外ケース: null 配列への iaload (NPE)、範囲外 iastore
  (AIOOBE) を try/catch で受けるケースを含め、+0x400/+0x404 経路の
  実機確認とする。ただし適格メソッドに例外表は無い方針のため、
  catch は呼出側 (ドライバ) に置く。

## 12. 未達・到達限界 (開始時点の見通し。最終版は §13)

- FP バイトコード全般、invoke 連携 (Jazelle からの呼出し)、
  フィールドアクセス (getfield 等は未測定でハンドラ前提)、
  割当て (new/newarray)、例外表を持つメソッド、同期メソッドは
  本キャンペーンの対象外 (全て従来経路で正しく動く)。
- 適格判定のキャッシュ無し (呼出しごとのスキャン) は性能上の
  到達限界として明記する。
- Jazelle 経路自体の検証は実機でのみ可能。ホスト/QEMU で確認
  できるのは通常経路の無事と配線の正しさまでである。

## 進捗ログ

- 2026-11-30: キャンペーン開始。ストレージ確認 (空き 101G、削除
  対象なし)。前提資料 (§8.5/§9/§12/§15、対応表、jvm-avian.md) を
  実読。work-avian → work-avian-jazelle のコピー完了 (15,973
  ファイル、主要ファイルの sha256 一致を確認。所有権メタデータの
  保存のみ失敗し内容は完全)。ビルド基盤の棚卸し: 旧スクリプトは
  削除済み SDK サンドボックスと旧パスを参照しており再構築が必要。
  def 群は eMMC 内 coredll.dll/ws2.dll の輸出表から再抽出する方針を
  確定。設計を本書に確定。
- 2026-11-30: def 群の復元完了。wince-imgs (blobless clone) から
  モジュールメモリ像 c0_coredll.dll.virt / c0_ws2.dll.virt を単一
  ファイル取得し、輸出名ポインタ表を走査で特定 (coredll 1794件、
  ws2 82件)。coredll の序数 = 表添字 + 2 (プローブ既知の6組で検証)、
  ws2 の基底 = 1 (輸入多重集合の照合で決定)。検証: 旧オブジェ
  クト群 (ce/obj) の外部未定義 154 記号が全て解決し、出荷済み
  avian.exe の輸入序数多重集合と完全一致 (coredll 130 / ws2 24)。
  生成器は ce-jb/gen_defs.py、def は ce-jb/def/ に配置。
- 2026-11-30: ベースライン再現。ce-jb/build-jb.sh 等を新設
  (ツールチェーンはサンドボックス内の toolchain19 = clang 19、
  スタブヘッダは work-jvmown/build/stub のコピー、compiler-rt と
  zlib のオブジェクトは出荷時と同一物を流用)。未改変ソースの
  interpret 構成が全31 TU エラー0件でビルド・リンク成功
  (1,585,152 バイト)。出荷済み (1,583,104 バイト) との差異は
  coredll 輸入 +2 件のみで、原因は同定済み: 現行ツリーの
  system/wince/signal.cpp は段階3 (JIT) 用に VEH 版へ更新されて
  おり、出荷時 interpret 版 (no-op) とは異なる。追加輸入
  (AddVectoredExceptionHandler / RemoveVectoredExceptionHandler)
  は interpret 構成では登録されず死コード。以後の比較基準は
  本ラインのベースラインとする。
- 2026-11-30: 実装完了。追加・変更ファイル:
  - avian-work/src/jazelle.h / jazelle.cpp (有効化・適格走査・
    実行・終了復元・実績カウンタ・trace)
  - avian-work/src/jazelle-arm.S (CP14 アクセサ3種、jzExec、
    捕捉、スタブ群。cfginv はレジスタ保存のまま再 BXJ)
  - avian-work/src/jazelle-table.h (生成物。ce-jb/gen_jz_table.py
    が対応表 + Avian constants.h から生成。適格 105 件 =
    ハード実行 136 − 方針除外 31 (FP 29 + jsr + ret))
  - avian-work/src/interpret.cpp (invoke: フック + jzTryInvoke)
  - avian-work/src/ce 側: ce/glue/ce-glue.c の exit/_exit/入口
    復帰に jzShutdownAtExit を接続
  - avian-work/makefile (ホストビルドの vm-sources に jazelle.cpp)
  - 実測で確定した要点: Avian の long スロット順は (高位, 低位)、
    Jazelle 像は (低位, 高位) のためアダプタでワード交換する。
    istore_0 の結果がメモリ L0 に反映されることも実測再確認
    (ローカルは完全メモリ常駐、r4 は読みキャッシュ)。
- 2026-11-30: 静的検証 (CE 統合版 avian-jz.exe、1,595,904 バイト)。
  輸入はベースラインと完全一致。CP14 符号走査: JIDR 読取り
  (eef00e10) 1回、JMCR 書込み (eee20e10) 1回、JPR 書込み
  (eee30e10) 1回、禁止符号 (JMCR 読取り eef20e10 / JOSCR 読取り
  eef10e10 / JOSCR 書込み eee10e10) は全体で 0 件。BXJ は2箇所
  (jzExec と cfginv リトライ)。jazelle-arm.o の逆アセンブルで
  文脈オフセット・捕捉順序を目視確認。
- 2026-11-30: ホスト回帰 (x86_64、process=interpret)。3条件
  (改変前バイナリ / 改変後プロパティ無し / 改変後プロパティ有り)
  で JzTest を実行し、結果ファイルが3条件とも完全一致・全15
  ケース PASS・failures=0。trace で適格判定も確認: JzTest の
  テストメソッド13件中12件が適格 (fib は join 導入後に適格化)、
  div (idiv) と main は不適格で通常経路。プロパティ有りの実行は
  起動時含め全 invoke でスキャンが走り、異常なし。
- 2026-11-30: 実機検証パッケージ完成 (pkg-jb/)。ランチャ
  (jz_launcher.c) は off/on の2回を自動実行 (各 300 秒タイム
  アウト)。AppMain.blr は verify: True。手順書は pkg-jb/README.md。
  実機実行はユーザー待ち。
- ゲスト QEMU 回帰は本ラインからは未実施 (§10-4 の制約どおり。
  サンドボックス隔離のため他サンドボックスの QEMU を実行せず、
  代替確認としてベースライン比較 + ホスト回帰 + 静的検証を
  実施した)。

## 13. 未達・到達限界 (最終)

- Jazelle 経路そのものの動作は実機検証待ち (QEMU の ARM926
  モデルに Jazelle が無く、ゲスト検証は構造的に不可能)。
  ホスト・静的検証で確認できたのは通常経路の無事と配線・符号の
  正しさまでであり、BXJ 実行・ハンドラ進入・専用エントリの
  実挙動は「実装済み・未検証」として区別する。
- BAIL (途中再開) は実装済みだが、実機で発生させる決定的手段が
  無く未検証。発生条件は「対応表と異なる文脈依存のハンドラ進入」
  等で、JzTest の想定結果には含まれない (bail=0 が期待値)。
- cfginv のレジスタ保存リトライはプローブの実証方式 (入口状態の
  再ロード) からの意図的な変更 (メソッド途中では再ロードが状態を
  壊すため)。入口での config-invalid はプローブCで実証済みの
  パターンであり、本方式でも等価に解決する想定だが、統合版での
  実機確認は未了。
- 対象外 (全て従来経路で正しく動く): FP バイトコード全般、
  ハンドラ行きバイトコードを含むメソッド全体 (idiv/ldiv/irem、
  lshl/lshr/lushr、tableswitch、ldc、invoke、フィールドアクセス、
  new/newarray、aastore 等)、例外表を持つメソッド、同期メソッド、
  参照戻り値のメソッド、コード長 4096 超・ローカル/スタック
  32 超のメソッド、dup2_x2 の第4形式 (cat1/long/cat1)。
- 適格判定は呼出しごとの全走査 (キャッシュ無し)。性能上の
  到達限界であり、段階 (c) の課題。
- GC 遅延: Jazelle 実行中はセーフポイントに到達しない (§9)。
- 終了時復元は CE glue の exit/_exit/入口復帰に接続済み。ただし
  プロセス終了でアドレス空間ごと消えるため、復元の実効性確認は
  実機では観測しにくい (シャドウ値と書込み順序は静的に確認済み)。

## MEMORY 追記案 (親がサンドボックス MEMORY.md へ統合する用)

- キャンペーン J-B (Jazelle の Avian 統合ミニマム) を実施し、
  実装・ビルド・ホスト回帰・静的検証・実機パッケージまで完了。
  実機実行はユーザー待ち (パッケージ: work-avian-jazelle/pkg-jb/、
  手順書は同 README.md、報告書は reports/jvm-jazelle.md §16、
  進捗は work-avian-jazelle/CAMPAIGN-JB.md)。
- 統合の要点: 対象は process=interpret 構成。プロパティ
  avian.jazelle=true で opt-in (無しでは CP14 に一切触れない)。
  固定設定 JMCR=0x20000001 / JPR=0x1200。適格は実測対応表から
  機械生成した 105 バイトコード + 戻り終端のみで構成される
  メソッド (抽象解釈で判定、join 規則採用)。適格外はメソッド
  全体が従来経路。+0x400/+0x404 は例外化、BAIL はフレーム
  実体化して再開 (未検証)。
- ビルド基盤を work-avian-jazelle/ce-jb/ に再構築した (def 群は
  wince-imgs のモジュールメモリ像から復元・検証済み、生成器
  gen_defs.py)。ベースライン (未改変 interpret) = 1,585,152
  バイト、統合版 avian-jz.exe = 1,595,904 バイト、輸入は同一。
  出荷済み avian.exe との +2 輸入差は signal.cpp の段階3更新が
  原因と同定済み。
- ホスト回帰: 改変前/プロパティ無し/有りの3条件で JzTest
  全15ケース PASS・完全一致。Jazelle 経路自体は実機でのみ
  検証可能という制約は従来どおり。

---

## 実機第1回 (2026-12-01): ランチャ起動失敗と v2 修正

### 事象

pkg-jb (v1) の実機実行結果 (`pkg-jb/jz-launcher-result-2026-12-01.txt`):
off/on 両方とも `createprocess_failed gle=2` で、avian-jz.exe の
CreateProcess 自体が失敗。Jazelle 経路の検証以前の問題。

### 原因特定

- **主因: ランチャの固定パスとパッケージ配置の不一致。**
  v1 ランチャ (pkg-jb/jz_launcher.c) は EXEPATH として
  `\Storage Card\avian-jz.exe` (SD ルート) を固定で CreateProcessW に
  渡していた。しかしパッケージ配置では avian-jz.exe / jztest.jar は
  `アプリ/JzAvian/` の中であり、ルートで起動できるのは README に
  書かれた「ルートにもコピーする」という手作業ステップを踏んだ場合
  のみだった。gle=2 (ERROR_FILE_NOT_FOUND) が両 run で即返ること、
  ランチャ自体は正常に動き SD ルートへログを書けていること
  (＝ `\Storage Card\` のマウント名は正しい) と整合する。
  なおユーザーの SD 実物は確認できないため「ルートコピーが無かった」
  こと自体は直接証拠がないが、以下のバイナリ側検証で他の候補を
  潰してある。
- **バイナリ側は問題なし (検証で棄却):**
  - avian-jz.exe の輸入を PE 走査し、実機 coredll 台帳
    (ce-jb/def/coredll.def、モジュールメモリ像から復元) と照合:
    coredll 132 件 + ws2 24 件が全て解決する。
  - 出荷済み avian.exe (実機動作実績あり) との輸入差分は
    coredll 序数 2546/2547 の2件のみ = AddVectoredExceptionHandler /
    RemoveVectoredExceptionHandler で、両方とも台帳に存在する
    (段階3 signal.cpp の VEH 化分、同定済みの差分)。
  - PE ヘッダ (machine 0x1c2、subsystem 9、配置、OS バージョン) は
    出荷済み avian.exe と同型。ローダを弾く要素は見つからなかった。
    また WinCE で輸入解決失敗は通常 gle=126 系であり、gle=2 は
    イメージファイル自体の不在を示す点も主因と整合する。
- index.din は 0 バイトで v1 から変更なし (他の実績パッケージと同形式)。

### v2 修正 (pkg-jb-v2/、zip: jzavian-jb-v2.zip)

- ランチャを jz_launcher2.c に差し替え。GetModuleFileNameW で
  自モジュールのフォルダを求め、候補を順に試す:
  (1) moddir = 自分のフォルダ (通常 `\Storage Card\アプリ\JzAvian\`)
  (2) root = `\Storage Card\` (v1 形式コピーの互換)
  (3) apphard = `\Storage Card\アプリ\JzAvian\` (固定パス)
  jar も選択された候補フォルダから相対で指定する。SD ルートへの
  手作業コピーは不要になった。
- ログ改善: 候補ごとにタグ + GetFileAttributesW 結果 + CreateProcess
  の gle を記録し、採用候補は `using <tag> pid=`、全滅時は
  `all_candidates_failed` を出す。gmfn_len / moddir_ok も記録する。
- 検証: AppMain.exe 7,168 バイト、輸入 13 件 (v1 の 11 件 +
  GetModuleFileNameW @537 + GetFileAttributesW @166、どちらも
  台帳・pe-link47 種表に既存)、AppMain.blr verify: True。
  avian-jz.exe は v1 パッケージとバイト同一 (md5 814b7560…)。
  DIR_APP の UTF-16 リテラルがバイナリ内に正しく入っていること、
  旧ルート固定パスが消えていることをバイト走査で確認。
- zip: work-avian-jazelle/jzavian-jb-v2.zip、551,691 バイト、
  sha256 1570ff155e93eb3c5dfa7a4f0f07c5032538b8f1e8d4d21d13804569443ffc8b。
- **残件: ユーザーの実機実行待ち。** 結果 (jz-launcher.txt /
  jz-result-off.txt / jz-result-on.txt / avian-stderr.log) が戻れば
  Jazelle 経路の実挙動判定に進む。

## MEMORY 追記案 (v2 分、親が統合する用)

- J-B 実機第1回 (2026-12-01): v1 パッケージは off/on とも
  createprocess_failed gle=2 で起動せず。原因はランチャの固定パス
  `\Storage Card\avian-jz.exe` とパッケージ配置 (アプリ/JzAvian 内)
  の不一致 (ルートへの手作業コピーが前提になっていた)。
  avian-jz.exe の輸入132+24件は実機 coredll 台帳で全解決し、
  出荷済み avian.exe との差分は VEH 序数 2546/2547 のみで、
  バイナリ側の原因は棄却済み。
- v2 パッケージ (jzavian-jb-v2.zip、sha256 1570ff15…) を作成:
  ランチャが GetModuleFileNameW で自フォルダを基点に候補3通りを
  試行し、全試行をログに残す。AppMain.blr verify: True。
  実機再実行待ち。

## 14. 実機検証結果 (2026-12-01) とキャンペーンの締め

- v2 パッケージが実機で実行され、証拠が pkg-jb-v2/realdevice-2026-12-01/
  に回収された。
  - avian.log: `-Davian.jazelle=true` で起動、classpath は自フォルダ
    解決された `\Storage Card\アプリ\JzAvian\jztest.jar`、
    `M3 main returned 0` で正常終了。
  - avian-stderr.log: `jazelle: runs=253 returned=251 bail=0 npe=1
    aioobe=1 cfginv=1 entry408=0`。検算 251+1+1=253 で閉じる。
    npe/aioobe/bail/entry408 は期待値どおり。cfginv=1 はプローブ
    C/E の初回進入時の既知現象と整合し、統合版のレジスタ保存
    リトライが実機で機能した。
  - jz-launcher のログファイルは全バイト NUL で戻った (内容復元
    不能。結論への影響なし)。
- 証明された範囲: JVM 呼出し経路内での BXJ 実行、ハンドラ進入と
  通常復帰、+0x400→NPE、+0x404→AIOOBE の例外化、cfginv リトライ。
  詳細は報告書 §17。
- 未検証のまま残るもの: BAIL (今回も 0 件で発生せず)、
  jz-result-on/off のバイト比較 (結果ファイル未回収のため、
  ケース別 PASS の実物確認は残件)。
- **キャンペーン J-B は完了として締める。** 上記2件は未検証として
  明記済みで、段階 (c) 以降の課題とする。

## MEMORY 追記案 (J-B 完了分、親が統合する用)

- J-B 実機検証成功 (2026-12-01): v2 パッケージで avian-jz.exe が
  `-Davian.jazelle=true` で起動し正常終了 (main returned 0)。
  証跡行 `jazelle: runs=253 returned=251 bail=0 npe=1 aioobe=1
  cfginv=1 entry408=0`、検算 251+1+1=253 で閉じる。BXJ 実行・
  ハンドラ進入・+0x400→NPE・+0x404→AIOOBE の例外化・cfginv
  リトライが実機の JVM 内で機能したことを確認した。証拠は
  work-avian-jazelle/pkg-jb-v2/realdevice-2026-12-01/、報告書
  §17。BAIL は 0 件で未検証のまま、jz-result のバイト比較は
  未回収。キャンペーン J-B は完了。

## 15. フォローアップ (2026-12-01): 速度測定 + BAIL 発動確認パッケージ

ユーザー指示「順に続けて」の第1弾として、(A) Jazelle の速度測定と
(B) BAIL 発動確認のパッケージを作成した。報告書は §18。

- (B) の条件特定: 通常設定では適格メソッドがバイトコード別エントリ
  (jzStubDefault → JzBail) に入る決定的手段はない。JMCR の nAR
  ビット (bit 31、全配列操作をハンドラ表へ強制) を使うのが決定打で、
  テスト専用プロパティ `avian.jazelle.nar=true` の opt-in として
  jazelle.cpp の jzInitOnce に追加した (既定は JMCR=0x20000001 の
  まま、プロパティ時のみ 0xA0000001)。再開の根拠は §15.6 の実測
  (通常ハンドラ進入は全件フラッシュ済み)。
- BAIL 対象: bailMix (iaload が BAIL 点、再開スタック深さ2) と
  bailStore (iastore が BAIL 点、深さ3・Ref 含む) を計3回呼ぶ。
  期待値は bail=3、判定基準は bail>=3 + 全ケース PASS + 完走。
- (A) のベンチ: JzBench の適格メソッド4件 (intLoop 1M回、
  longLoop 600K回、arraySumLoop / byteLoop は 4096要素×250周)、
  各5 rep を Java 側 currentTimeMillis で計測し value= チェック
  サムを併記。longLoop は ldc2_w のため当初不適格で、乗数を int
  ローカル経由 (i2l) に変えて適格化した (trace で6件全件確認)。
- ホスト確認: JzBench の全条件 (off/on/nar/bail モード) で結果
  一致・全 PASS。JzTest 回帰は改変後 off/on と改変前ベースラインで
  バイト一致。CE バイナリ (avian-jzb.exe、1,596,416 バイト、
  sha256 74d77405…) は輸入多重集合が §17 のバイナリと完全一致、
  CP14 符号は許可3種が各1回・禁止符号0件、nar 分岐の生成コード
  (既定 0x20000001 / nar 時 0xA0000001) を逆アセンブルで確認。
- bail>0 そのものはホスト・QEMU では構造的に観測できない
  (x86 では常時 FALLBACK、QEMU の Jazelle は trivial)。実機 nar 回
  の証跡行でのみ判定する (報告書 §18.5 に明記)。
- パッケージ: pkg-jb-v3/ (ランチャ v3 は off/on/nar の3回実行 +
  各回の stderr・生ログを CopyFileW で退避)。AppMain.blr
  verify: True。配布 zip は jzavian-jb-v3.zip (552,182 バイト、
  sha256 8bf6fc4c…)。実機実行はユーザー待ち。

## MEMORY 追記案 (フォローアップ分、親が統合する用)

- J-B フォローアップ第1弾 (2026-12-01): 速度測定 + BAIL 発動確認の
  実機パッケージ pkg-jb-v3 / jzavian-jb-v3.zip (sha256 8bf6fc4c…)
  を作成し、実機実行待ち。BAIL の決定的発動手段として JMCR の
  nAR ビット (bit 31) を特定し、テスト専用プロパティ
  avian.jazelle.nar=true (既定 OFF、ON 時のみ JMCR=0xA0000001)
  として jazelle.cpp に追加。CE バイナリ avian-jzb.exe は輸入・
  CP14 符号が §17 の検証済みバイナリと同一であることを静的検証
  済み。ベンチは JzBench の適格4メソッド×5 rep (Java 側計測、
  value チェックサム併記)、BAIL 対象は bailMix/bailStore の3
  呼出しで期待値 bail=3。ホストでは適格 trace・結果一致・JzTest
  回帰まで確認済みで、bail>0 と速度差の実測は実機結果待ち
  (報告書 §18、判定基準は §18.6)。

## 16. フォローアップ2 (2026-12-01): 未測定 19 バイトコードの JVM 文脈測定パッケージ

ユーザー指示「順に続けて」の第2弾として、未測定のまま残った
19 バイトコードのうち 17 件を実 JVM の文脈で測るための測定専用
ビルドと実機パッケージを作成した。報告書は §19。

- 対象外の判断: impdep1/impdep2 (0xFE/0xFF) はロード可能な
  クラスファイルに現れ得ず「JVM の文脈で測る」前提が成立しない
  ため、障壁を明記して未測定のまま残した (§19.1)。
- 測定電池 (ce-jb/jzmeasure/): JzMeasure は v51.0 の class を
  Python エミッタで手組み (測定対象はメソッドごとに1つ、周囲は
  測定済みコードのみ)。21 メソッド、ドライバは26ケースを
  BEGIN/RESULT 逐次記録で実行。ホスト Avian で全ケース PASS を
  改変前に確認 (JDK でも indy は PASS、モニタのみ HotSpot の
  構造化ロック検証で FAIL になることを切り分け済み)。
- invokedynamic の BSM は自前実装が Avian の Lookup API 不足
  (methodType(Class,Class) と findStatic が NoSuchMethodError)
  で到達不能と実測し、LambdaMetafactory に切り替えた。indy 名は
  SAM 名でなければならないことも実測で確認 (当初ミスで JDK は
  AbstractMethodError、Avian は異常終了)。
- VM 計装 (jazelle.cpp / jazelle-arm.S): プロパティ
  avian.jazelle.measure=true + クラス名 JzMeasure の二重ゲート
  でのみ適格を実験拡大。スキャナは CP を解決してスタック効果を
  決定 (GC 対策に PROTECT ハンドル + 解決ごとのコード再取得)。
  専用エントリ +0x40C/414/418/41C には measure 時のみ記録スタブ
  (capDed に書いて BAIL) を差し、r8 は measure 時のみ 64KB の
  ガード領域を指す。jzRun は呼出しごとに jzmeas 証跡行を出す。
  固定設定 JMCR=0x20000001 / JPR=0x1200 は不変、JzPlan の
  レイアウト不変、interpret.cpp は無変更。
- 判定基準 (§19.4): returned + 結果一致 = ハード実行、bail で
  pc/op が測定対象一致 + ded=0 = バイトコード別ハンドラ、
  NPE/AIOOBE の pc 一致または ded 非0 = 専用エントリ。それ以外は
  異常として生証跡を記録し推測で分類しない。
- ホスト確認: 改変後の JzTest off/on が基準とバイト一致。電池は
  off/on/measure で結果バイト一致かつ改変前基準とも一致
  (failures=0)。trace で measure 時に JzMeasure 21 メソッド全件
  適格、無しでは0件を確認。
- CE バイナリ (avian-jzm.exe、1,604,096 バイト、sha256
  098b5bfe…): 輸入多重集合が §17 の avian-jz.exe と完全一致
  (156 件)、CP14 は許可3種が各1回・禁止0件・BXJ 2箇所
  (検証は ce-jb/jzmeasure/verify_pe.py)。
- パッケージ: pkg-jb-v4/ (ランチャ v4 は off/on/measure の3回
  実行 + 各回の stderr・生ログ退避、measure 回は trace 併用)。
  AppMain.blr verify: True。配布 zip は jzavian-jb-v4.zip
  (558,444 バイト、sha256 672d5fbc…)。実機判定は結果ファイル
  待ち (報告書 §19.6)。

## MEMORY 追記案 (フォローアップ2分、親が統合する用)

- J-B フォローアップ第2弾 (2026-12-01): 未測定 19 バイトコードの
  うち 17 件 (フィールド系・invoke 系・indy・new 系・checkcast/
  instanceof・モニタ・ldc2_w) を実 JVM 文脈で測る測定専用ビルドと
  実機パッケージ pkg-jb-v4 / jzavian-jb-v4.zip (sha256 672d5fbc…)
  を作成し、実機判定待ち。impdep1/2 はロード可能なクラスに現れ
  得ないため障壁明記のうえ未測定のまま。計装はプロパティ
  avian.jazelle.measure=true + クラス名 JzMeasure の二重ゲート
  のみで有効 (スキャナの CP 解決による適格拡大、専用エントリ
  +0x40C/414/418/41C の記録スタブ、r8 ガード領域、jzmeas 証跡行)。
  CE バイナリ avian-jzm.exe は輸入・CP14 が §17 バイナリと同一を
  静的検証済み。ホストでは電池26ケース全 PASS・回帰バイト一致・
  適格 trace 21/21 まで確認済み。分類の実機判定は結果ファイル
  待ち (報告書 §19、判定基準は §19.4)。

## 17. 統合パッケージ JzAll (2026-12-01): 3パッケージを1回の実行に集約

ユーザーが「一個一個実行してやるの面倒」と言ったため、実機
パッケージ3点 (JzBench v3、JzMeasure v4、DcpProbe2) を
1つのアプリフォルダ `アプリ/JzAll` に統合した。JzAll を
1回起動すれば全7回が順に走り、結果は SD ルートの単一
ファイル `\Storage Card\jz-all-results.txt` にセクション
見出し付きで逐次追記 (各チャンク後に flush) される。
途中でハングしても、そこまでの結果はその1ファイルに残る。
送り返しはこの1ファイルだけでよい (個別の結果ファイル
jzbench-*.txt / jzmeasure-*.txt / dcpprobe2.txt と stderr・
生ログの退避コピーも元の場所に残る)。

- マスターランチャ (pkg-jb-all/jz_launcher_all.c、新規構築):
  自フォルダを GetModuleFileNameW で解決し (候補は moddir →
  SD ルート → アプリ/JzAll ハードコード、v3/v4 と同じ方式)、
  CreateProcess + 終了待ち (各5分タイムアウト、超過時は
  TerminateProcess して次へ) で以下を順に実行する。
  コマンドラインは jz_launcher3.c / jz_launcher4.c から実読
  して候補ごとに再構成した (クラスパスは exe のある候補
  ディレクトリで組み立てる)。
  1. avian-jzb.exe + jzbench.jar、JzBench、off
  2. 同、-Davian.jazelle=true、on
  3. 同、+ -Davian.jazelle.nar=true、引数 bail、nar
  4. avian-jzm.exe + jzmeasure.jar、JzMeasureMain、off
  5. 同、-Davian.jazelle=true、on
  6. 同、+ -Davian.jazelle.measure=true
     + -Davian.jazelle.trace=true、measure
  7. dcpprobe2.exe (引数なし。結果は自前の dcpprobe2.txt)
  各 avian 実行後は avian-stderr.log / avian.log を回別名
  (jz-stderr-bench-*.txt 等、bench と measure で衝突しない
  名前) へ退避してから集約ファイルへ取り込む。
- 同梱バイナリは全て検証済みパッケージからバイト同一で
  コピーし、md5 で確認した (zip 展開後の往復でも再確認):
  avian-jzb.exe = pkg-jb-v3 の avian-jz.exe (md5 5923290b…)、
  avian-jzm.exe = pkg-jb-v4 の avian-jz.exe (md5 f8080df0…)、
  jzbench.jar (86b23602…)、jzmeasure.jar (4f5980b4…)、
  dcpprobe2.exe = work-dcp/pkg2 の AppMain.exe (35aff589…)。
- マスターランチャ AppMain.exe: 12,288 バイト、sha256
  7b1a346c…、輸入 coredll のみ 16 件 (CreateFileW / WriteFile /
  ReadFile / FlushFileBuffers / CloseHandle / CreateProcessW /
  WaitForSingleObject / GetExitCodeProcess / TerminateProcess /
  GetLastError / GetTickCount / Sleep / ExitThread /
  GetModuleFileNameW / GetFileAttributesW / CopyFileW、全て
  台帳 ce-jb/def/coredll.def で解決可能を確認)、
  AppMain.blr verify: True。
- 配布 zip: work-avian-jazelle/jzall.zip、1,112,810 バイト、
  sha256 fc18c337…。形式は v3/v4 と同じ (UTF-8 フラグ付きで
  `アプリ/JzAll/` を zip 直下に配置、README は
  JzAll-README.md として直下)。初回に Info-ZIP で作った版は
  日本語名が cp437化けしたため Python zipfile で作り直した。
- 実機判定は jz-all-results.txt 待ち。戻れば §15/§16 と
  PROBE-DCP.md 第2弾節の判定をこの1ファイルから行う。

## MEMORY 追記案 (統合パッケージ分、親が統合する用)

- **統合パッケージ JzAll 構築完了 (2026-12-01)、実機実行待ち**:
  JzBench v3 / JzMeasure v4 / DcpProbe2 の3パッケージを
  アプリ/JzAll 1つに統合 (ユーザー指示「一個一個実行するのが
  面倒」への対応)。マスターランチャが全7回 (bench off/on/nar、
  measure off/on/measure、DcpProbe2) を自動実行し、結果・
  stderr・生ログを SD 直下の単一ファイル jz-all-results.txt へ
  セクション付きで逐次追記・flush する。送り返しはこの
  1ファイルのみでよい。同梱バイナリは検証済みの各パッケージ
  からバイト同一 (md5 確認済み)。マスターランチャ AppMain.exe
  は 12,288B、輸入 coredll 16件のみ、blr verify: True。
  zip は work-avian-jazelle/jzall.zip (1,112,810B、sha256
  fc18c337…)。記録は CAMPAIGN-JB.md §17。

## 18. JzAll 実機結果の判定 (2026-12-02): 1/7 で停止し3判定とも材料なし

### 戻った証拠 (pkg-jb-all/realdevice-2026-12-02/ に保管)

- jz-all-results.txt (206 バイト、sha256 `6c501692…`): 全文7行。
  「jz-all master launcher start」「runs: bench off/on/nar, measure
  off/on/measure, dcp」「gmfn_len=35」「moddir_ok=1」
  「===== [1/7] bench off (avian-jzb, interpreter) =====」
  「cand moddir attr=128」「using moddir pid=75038798」で終了。
- avian-69cbaaba.log (191 バイト、sha256 `69cbaaba…`): bench off の
  子 avian のログ。`M1 ce_entry reached` → 引数列
  (`-Xmx24m`、`-cp \Storage Card\アプリ\JzAll\jzbench.jar`、
  `JzBench`、`\Storage Card\jzbench-off.txt` — 組み立てどおり) →
  `M2 before main` で終了。main 完了の記録は無い。
- jzbench-off.txt (1,198 バイト、sha256 `a8df38ed…`):
  全バイト NUL (非 NUL バイト数 0)。結果データは含まれていない。

### 停止点の分析 (jz_launcher_all.c の設計と突き合わせ)

- マスターランチャは子起動後 wait_child(300000) に入り、戻れば必ず
  `wait_result=` と `exit_code=` (正常時) または
  `terminating stuck process` (タイムアウト時) と `elapsed_ms=` を
  集約ファイルへ書く。**そのいずれも存在しない**ため、wait_child は
  戻っておらず、300 秒タイムアウトの強制終了経路も発火していない。
- すなわち停止は 1/7 開始から 300 秒以内に、ランチャ以上のレベルで
  起きた (ランチャプロセスの終了・凍結、機器のリセット/電源断、
  あるいは最初の待機中にファイルが回収された、等)。戻った3ファイル
  からは原因を特定できない。子の avian がその後も実行中だったかも
  本証拠からは分からない。推測での断定はしない。

### 判定 (事前登録した基準どおり)

1. **ベンチ+BAIL (基準 §18.6)**: 評価不能。BENCH 行は0件で、off/on の
   value 一致も ms 比較 (中央値) も材料が無い。nar 回 (3/7) は
   開始されておらず bail 数は存在しない (期待値 >=3 との比較自体が
   不能)。基準への不合格ではなく材料未生成の記録。記録先 §18.7。
2. **未測定17件 (基準 §19.4)**: 分類0件。measure 回 (4/7〜6/7) は
   開始されず、jzmeas 証跡行は0件。(a)/(b)/(c) のいずれにも
   割り当てない。専用エントリ +0x40C/+0x414/+0x418/+0x41C の
   記録スタブについても発火の証拠は無い (不発火の証拠でもない)。
   対応表 (jazelle-bytecode-table.md) は変更しない。記録先 §19.7。
3. **DCP プローブ第2弾 (基準 PROBE-DCP.md 第2弾節)**: 7/7 の
   DcpProbe2 は開始されず、dcpprobe2.txt は戻っていない。
   フェーズ1・フェーズ2とも未実施で、PASS/FAIL/NO_PROGRESS の
   いずれも付けられない。記録先 PROBE-DCP.md 第2弾節の実測記録。

- 次の手: JzAll の再実行 (または個別パッケージの実行) で結果が
  戻れば、各基準で判定して §18.7 / §19.7 / PROBE-DCP.md へ追記する。

## MEMORY 追記・訂正案 (JzAll 実機結果分、親が統合する用)

- **JzAll 実機実行 (2026-12-02): 1/7 で停止し、3判定とも材料なし**:
  戻った集約ファイル jz-all-results.txt (206B、sha256 6c501692…) は
  1/7 (bench off) の「using moddir pid=75038798」で終わっており、
  ランチャの wait 結果行 (wait_result=/exit_code=/elapsed_ms=) が
  無く、300 秒タイムアウト経路も発火していない。停止は 1/7 開始から
  300 秒以内にランチャ以上のレベルで起きたとしか言えず、原因は
  戻ったファイル (jzbench-off.txt は全 NUL 1,198B、子の avian ログは
  M2 before main まで) からは特定できない。したがって §18.6 の
  ベンチ+BAIL 判定 (ms 比較・bail 数とも)、§19.4 の未測定17件の
  分類 (0件、対応表は変更なし)、DCP 第2弾のフェーズ1/2 判定は
  全て未実施のまま。再実行待ち。証拠は
  work-avian-jazelle/pkg-jb-all/realdevice-2026-12-02/、記録は
  reports/jvm-jazelle.md §18.7・§19.7、PROBE-DCP.md 第2弾節、
  CAMPAIGN-JB.md §18。
- 訂正: 既存の「JzAll パッケージ完成 (2026-12-01)、実機実行待ち」
  の項目は「実機実行済み (2026-12-02) だが 1/7 で停止し判定不能、
  再実行待ち」に読み替えること。

## 19. JzAll 初回実行時の画面異常の調査 (2026-12-02、ホスト側静的調査のみ)

ユーザー報告: JzAll 実行中、画面に変な拡大・画質の劣化・左側にバーの
ような表示が出た。追加観測: 異常は **再起動で正常に戻った**。プロセス
終了だけで戻ったのか、終了を待たず再起動したのかは未確認。
本節は実機を使わない静的調査の記録で、[証拠] と [推測] を分ける。
パッケージの作り直しはしていない。

### (a) 表示を切り替える処理の実在と発動条件

- [証拠] CE プラットフォーム層の入口 ce_entry (ce/glue/ce-glue.c) は
  ログファイル作成・stderr 設定・TLS 登録・コマンドライン解析の後に
  main を呼ぶだけで、表示・GDI 系の呼び出しは一切無い。
- [証拠] AWT ネイティブ層 (ce/glue/ce-awt.cpp、全810行を実読) にある
  表示関連 API は GetSystemMetrics (画面サイズの読み取りのみ) だけ。
  描画は BitBlt の等倍コピー (SRCCOPY) で、StretchBlt 等の拡大処理は
  無い。ChangeDisplaySettingsEx / SetDisplayMode / GAPI (gx.dll) /
  DirectDraw / ExtEscape は、ce/ と avian-src/src/ の全域 grep でも
  **存在しない**。Java 側にも GraphicsDevice.getDisplayMode() の
  読み取り (Harmony の ToolkitImpl) があるだけで、モード変更の
  呼び出しは無い。
- [証拠] AWT のネイティブ初期化 (CENative_init: ウィンドウクラス登録
  + 非表示の 1x1 ウェイク用ウィンドウ) は CEWTK のコンストラクタ
  からのみ呼ばれ、CEWTK は AWT ツールキットが最初に生成される時
  (最初の GUI 利用時) にだけ実体化する。JzBench は AWT を一切使わ
  ないため、この初期化は bench off では走らない。仮に走っても
  表示モードは変えない (変える API 自体が無い)。
- 結論 (a): **我々のバイナリには、起動時・VM 初期化時・実行時の
  いずれでも LCD の表示モード・拡大・解像度を切り替える処理は
  存在しない。** 画面異常の発生源は、静的証拠の範囲では我々の
  コードの外にある。

### (b) §17 で実機完走した v2 バイナリとの差分

- [証拠] 輸入: v3 の avian-jzb.exe は §18.4 の静的検証で §17 の
  avian-jz.exe と輸入多重集合が完全一致 (156件)。
- [証拠] 文字列: 両バイナリの可読文字列集合を全数比較した結果、
  v3 側の追加は 'avian.jazelle.nar' と
  'jazelle: nar=1 (array ops forced to handlers)' の2件のみで、
  v2 にあって v3 に無い文字列は0件。表示関連の文字列は両者とも
  'getDisplayName' (Java メソッド名) だけ。
- [証拠] ソース差分も jazelle.cpp の jzInitOnce の nAR 分岐のみ
  (§18.3)。表示初期化まわりの差分は無い。
- 結論 (b): **v2 と v3 の間に表示まわりの差分は存在しない。**
  §17 の v2 実行で画面異常の報告が無かったことと合わせると、
  異常は v3/JzAll で新規に入った変更が原因とは言えない
  (ただし §17 の実行は短時間で、ユーザーが画面を見ていたかは
  未確認 — 報告が無かったことは弱い傍証に留まる)。

### (c) ファイル証拠・再起動の事実と整合する説明

- [証拠] マスターランチャ (pkg-jb-all/jz_launcher_all.c と
  AppMain.exe の輸入表16件) はファイル・プロセス・時刻の API
  のみで、GDI・ウィンドウ・表示の呼び出しは無い。index.din は
  v2/v3/JzAll の全パッケージで空 (0バイト) かつ同一であり、
  アプリ枠組み側の表示メタデータの差分も無い。
- [証拠] bench off の所要時間の設計見積もり (§18.2): ホストで
  1 rep = 31–53ms、実機インタプリタでは1 rep が秒オーダーの
  想定。全20 rep (4ベンチ×5) + VM 起動・クラス読み込みで、
  **数分以内**のオーダー。ランチャの子タイムアウト 300 秒には
  収まる設計だった。
- [整合する説明] 集約ファイルが「using moddir pid=」で終わり
  wait_result 行が無いことは、「子が最初の 300 秒以内にまだ
  実行中で、ランチャの待機が戻る前に (再起動等で) 遮断された」
  形と整合する。子の avian ログが M2 before main で終わるのも、
  M3 が main 復帰時にしか書かれないため実行中でも同じ形になる。
  jzbench-off.txt が全 NUL なのも、結果がフラッシュされる前の
  急な再起動とは矛盾しない (矛盾しない、であって証明ではない)。
- [再起動の事実の切り分け] 「再起動で直った」だけでは、
  「表示状態が壊れてリセットまで残る」説と「プロセス生存中だけ
  異常で、再起動はそのプロセスを終わらせただけ」説の **どちら
  とも整合し、切り分けられない**。集約ファイルの形 (遮断時点
  でランチャはまだ待機中だった公算が高い) からは、ユーザーが
  再起動した時点でプロセスはまだ生きていた可能性が高く、
  その場合は後者でも説明が付く。一方 (a) のとおり、我々の
  プロセスが表示モードを保持する経路自体が存在しないので、
  「我々のプロセスがモードを切り替えて保持した」形の前者は
  証拠の裏付けが無い。異常の発生源として残るのは機器側
  (シェル/アプリ枠組みの表示処理、表示ドライバ・パネル状態)
  だが、これは [推測] であり実機なしには確定できない。

### (d) 次に実機で試すなら

1. **事前告知**: 実行中は画面表示が通常と違って見える場合が
   あること、それ自体は判定材料ではないことを先に伝える。
   終了まで再起動せず、ホーム画面に戻ってからファイルを回収
   してもらう (JzAll 全体で少なくとも10分程度は待つ)。
2. **切り分け観測 (1点だけ)**: 異常が出たままアプリが自然に
   終了した時、画面が **自動で元に戻るか** を見てもらう。
   戻れば「実行中だけの現象」、戻らなければ「リセットまで残る
   状態」で、この1観測で (c) の2説が切り分けられる。
3. **既知良品での対照**: §17 で完走実績のある v2 (JzAvian) を
   再度実行し、その間画面を観察してもらう。同じ異常が出れば
   v3/JzAll 固有の問題ではなく機器/枠組み側の振る舞いで、
   出なければ実行時間の差 (長時間表示され続けたか) が焦点に
   なる。
4. 表示初期化を避ける起動方法は不要 (避けるべき初期化が
   存在しない)。子プロセスは元々ウィンドウを持たない。

## MEMORY 追記案 (画面異常調査分、親が統合する用)

- **JzAll 初回実行時の画面異常 (2026-12-02、ホスト側静的調査)**:
  ユーザー報告の拡大・画質劣化・左バーの表示について、我々の
  バイナリには表示モード/拡大/解像度を切り替える処理が存在
  しないことを静的に確認した。根拠: ce_entry と ce-awt.cpp の
  実読 (表示関連は GetSystemMetrics の読み取りのみ、描画は
  BitBlt 等倍)、ce/ と avian-src/src/ 全域でモード変更 API
  (ChangeDisplaySettingsEx 等) が0件、AWT 初期化は GUI 初回
  利用時のみで JzBench では走らない、v2 (§17 完走) と v3 の
  文字列差分は nAR 関連2件のみで表示差分なし、マスターランチャ
  の輸入16件に表示系なし、index.din は全パッケージで空かつ同一。
  異常は再起動で解消したが、プロセス終了だけで戻るかは未確認で、
  「リセットまで残る状態」と「実行中だけの現象」の切り分けは
  未了。発生源は静的証拠の範囲では我々のコードの外 (機器側が
  推測)。次の実機実行では「自然終了後に画面が自動で戻るか」の
  1点観測で切り分ける。記録は CAMPAIGN-JB.md §19。

## 20. 軽量パッケージ JzLight (2026-12-02): ベンチを取りやめ、残り3項目だけを集約

### 20.1 ベンチ取りやめの決定と §18.6 の扱い

- JzAll の初回実機実行は、長時間のベンチ実行 (1/7 bench off)
  の途中で画面異常・電池消費の報告を受けて中断され、3判定
  とも材料なしで終わった (§18)。その後ユーザーから
  「ベンチをやる必要ないのでは」との判断があり、**速度ベンチは
  2026-12-02 に取りやめ**となった。
- これに伴い、報告書 §18.6 に事前登録したベンチ判定基準
  (off/on の ms 比較) は、**実測を行わないまま「未実施で終了」
  として閉じる。失敗ではない** (測定自体をユーザーが不要と
  判断したためであり、Jazelle 経路の速度差は未測定のまま
  残る、という事実だけが残る)。
- 残りの未判定項目は BAIL 発動確認・未測定17バイトコードの
  分類・DCP プローブ第2弾の3つで、いずれも短時間で終わる
  ものだけが残ったため、それだけを集めた軽量パッケージ
  JzLight を作った。

### 20.2 JzLight の設計と収録内容

- アプリフォルダ1つ `アプリ/JzLight`。マスターランチャ
  (pkg-jb-light/jz_launcher_light.c、新規構築。JzAll の
  ランチャを土台に実行列と集約先を変更したもの) が以下を
  順に自動実行し、結果・stderr・生ログを SD 直下の単一
  ファイル `\Storage Card\jz-light-results.txt` にセクション
  見出し付きで逐次追記・flush する (JzAll と同じ方式)。
  送り返しはこの1ファイルだけでよい。
  1. avian-jzm.exe + jzmeasure.jar、JzMeasureMain、off
  2. 同、-Davian.jazelle=true、on
  3. 同、+ -Davian.jazelle.measure=true
     + -Davian.jazelle.trace=true、measure
  4. avian-jzb.exe + jzbench.jar、JzBench、引数 bail、
     -Davian.jazelle=true + -Davian.jazelle.nar=true
     (**BAIL のみ**。JzBench.main は引数 `bail` のとき
     bailMix×2 + bailStore の3呼出しだけを実行し、BENCH
     計測ループには入らない設計 (§15) なので、jar は
     新規作成せず v3 のものをバイト同一で流用した。
     呼出し構成と期待値は §18 の設計どおり bail=3)
  5. dcpprobe2.exe (引数なし。結果は自前の dcpprobe2.txt)
- タイムアウトは各サブ実行 **120秒** (JzAll は300秒だった)。
  根拠: 収録ワークロードは全て数回のメソッド呼出し
  (測定26ケース、BAIL 3呼出し) かレジスタ読み書きのみで、
  コストの大半は VM 起動 (§17 の実機実行では1セッションで
  253回の Jazelle 呼出しが完走) であり、120秒は十分な
  余裕がある。全て固まっても全体の上限は 5×120秒に
  抑えられる。
- 同梱バイナリは全て検証済みパッケージからバイト同一で
  コピーし、md5 で確認した (zip 展開後の往復でも再確認):
  avian-jzb.exe = pkg-jb-v3 の avian-jz.exe (md5 5923290b…)、
  avian-jzm.exe = pkg-jb-v4 の avian-jz.exe (md5 f8080df0…)、
  jzbench.jar (86b23602…)、jzmeasure.jar (4f5980b4…)、
  dcpprobe2.exe = work-dcp/pkg2 の AppMain.exe (35aff589…)。
  新規に作ったのはランチャのみで、jar は1つも作り直して
  いない。
- マスターランチャ AppMain.exe: 11,776 バイト、sha256
  e8bc15ca…、輸入 coredll のみ 16 件 (JzAll と同一集合、
  全て台帳 ce-jb/def/coredll.def で解決可能を確認)、
  AppMain.blr verify: True。
- ホスト確認 (pkg-jb-light/host-check/ に保存):
  - BAIL ケース: 同梱 jar をホスト Avian で bail モード実行し、
    CASE bailMix.a / bailMix.b / bailStore の全件 PASS、
    failures=0。なお bail>0 そのものはホストでは構造的に
    観測できない (x86 では常時 FALLBACK) という従来の留保は
    そのまま。実機 nar 回の stderr 集計行でのみ判定する。
  - JzMeasure 回帰: off / on / measure の3条件とも結果が
    改変前基準 (ce-jb/jzmeasure/result-host-prechange.txt) と
    バイト一致 (FAIL 0件)。
- 配布 zip: work-avian-jazelle/jzlight.zip、1,112,781 バイト、
  sha256 369ad66c…。形式は JzAll と同じ (Python zipfile、
  UTF-8 フラグ付きで `アプリ/JzLight/` を zip 直下に配置、
  README は JzLight-README.md として直下)。
- **実機判定は jz-light-results.txt 待ち。** 戻れば §19.4 の
  基準で17件を分類し、§18 の BAIL 判定 (bail>=3 + 全ケース
  PASS + 完走) と PROBE-DCP.md 第2弾節の判定
  (P1_result / P2_result) をこの1ファイルから行う。

## MEMORY 追記案 (JzLight 分、親が統合する用)

- **軽量パッケージ JzLight 構築完了 (2026-12-02)、実機実行
  待ち**: JzAll 初回実行が長時間ベンチ中に画面異常・電池
  消費で中断されたことを受け、ユーザーが速度ベンチの
  取りやめを決定 (2026-12-02)。報告書 §18.6 のベンチ判定
  基準は「未実施のまま終了 (失敗ではない)」として閉じた
  (Jazelle 経路の速度差は未測定のまま残る)。残りの未判定
  3項目 (測定17件の分類、BAIL 発動確認、DCP プローブ第2弾)
  だけを集めた JzLight (work-avian-jazelle/jzlight.zip、
  1,112,781B、sha256 369ad66c…、アプリ/JzLight) を構築。
  全5回 (measure off/on/measure、BAIL のみ nar、
  DcpProbe2) を自動実行し、結果は SD 直下の単一ファイル
  jz-light-results.txt に集約 (送り返しはこの1ファイル
  のみ)。各サブ実行のタイムアウトは120秒 (根拠: ワーク
  ロードは数回の呼出しのみでコストの大半は VM 起動)。
  BAIL 回は JzBench の引数 bail モード (bailMix/bailStore
  の3呼出しのみ、BENCH ループなし) を使い、jar は新規
  作成なし。同梱バイナリは全て検証済みパッケージと
  バイト同一 (md5 確認済み)。ランチャ AppMain.exe は
  11,776B、輸入 coredll 16件のみ、blr verify: True。
  ホスト確認: bail ケース全 PASS (failures=0)、JzMeasure
  回帰は3条件とも改変前基準とバイト一致。記録は
  CAMPAIGN-JB.md §20。

## 21. JzLight 実機結果の判定 (2026-12-03): BAIL 確定、17件中12件を分類、DCP は LockPages で失敗

- 提出物: ユーザーから log.zip で16ファイルが戻った。証拠は
  `pkg-jb-light/realdevice-2026-12-03/` に保管。正本の集約
  jz-light-results.txt (67,162B、sha256 e243c424…) には
  全5回のランチャ記録が揃っている (1/5 off: exit 0・1528ms、
  2/5 on: exit 0・1857ms、3/5 measure: タイムアウト
  120030ms、4/5 bail: exit 0・1069ms、5/5 DCP: exit 0・
  296ms)。JzAll の初回 (1/7 で停止) と違い、今回は全回が
  起動し、判定材料が生成された。
- **BAIL (§18.8 に記録): 実機確定。** nar 回の集計行
  `runs=126 returned=123 bail=3 npe=0 aioobe=0 cfginv=0
  entry408=0` (検算 123+3=126)、bail=3 は期待値どおり、
  jzbail-nar.txt は全3ケース PASS・failures=0。§17 以来の
  残件だった BAIL 経路 (materialize → インタプリタ再開) が
  実機で閉じた。ベンチ基準 (§18.6 の (1)(2)(3)(5)) は
  ユーザー決定で閉鎖済みのため判定対象外。
- **未測定17件 (§19.8 に記録): 12件を (b) ハンドラと
  分類、5件は未測定のまま。** off/on はバイト同一・
  全23ケース PASS・failures=0。measure 回は120秒
  タイムアウトで打ち切られ、13ケース目 (anewarray) まで
  完走・全 PASS、14ケース目以降は未実行。jzmeas 証跡
  (全516行、ded 常時 0、e408 常時 0、raw=3/4 は0行) から、
  到達した ldc2_w / getstatic / putstatic / getfield /
  putfield / invokevirtual / invokespecial / invokestatic /
  invokeinterface / invokedynamic / new / anewarray の
  12件は全て §19.4 の (b) (raw=2、pc/op 一致、ded=0、
  ケース PASS)。checkcast / instanceof / monitorenter /
  monitorexit / multianewarray の5件は measure 回が到達
  せず未測定のまま (対応表の行は変更なし)。+0x40C /
  +0x414 / +0x418 / +0x41C の記録スタブは実行範囲では
  不発火。集計は ハード実行 136 / ハンドラ 101→113 /
  未測定 19→7 に更新し、対応表へ反映済み。打ち切りの
  原因は戻ったファイルからは特定できない。
- **DCP プローブ第2弾 (PROBE-DCP.md 実測節に記録):
  フェーズ1失敗、フェーズ2未実施。** LockPages /
  UnlockPages / EdMmMapIoSpace の実行時解決までは成功
  したが、`LockPages(buf, 8192, pfn, READ|WRITE)` が
  戻り値 0・gle=0x00000006 で失敗し
  `P1_result=FAIL_LOCKPAGES_CALL`。PFN は得られず
  スケーリング照合には未到達。フェーズ2は設計どおり
  スキップ (未実施であり NO_PROGRESS ではない)。
  実装済みの候補経路は尽き、第二の関門 (物理アドレス
  取得) は未達成のまま残る。
- 報告書の push: jvm-jazelle.md と jazelle-bytecode-table.md
  は wince-imgs へ push する。本ファイル (CAMPAIGN-JB.md)
  と PROBE-DCP.md は従来どおり wince-imgs の追跡対象外で、
  サンドボックス内記録のみ。

## MEMORY 追記・訂正案 (JzLight 実機結果分、親が統合する用)

- **JzLight 実機結果の判定完了 (2026-12-03)**: 証拠は
  work-avian-jazelle/pkg-jb-light/realdevice-2026-12-03/。
  (1) **BAIL は実機確定**: nar 回で runs=126 / returned=123 /
  bail=3 (期待値どおり)、全ケース PASS・failures=0。
  §17 以来の残件が閉じた。記録は jvm-jazelle.md §18.8。
  (2) **未測定17件のうち12件を (b) バイトコード別ハンドラ
  と分類**: ldc2_w、get/putstatic、get/putfield、
  invokevirtual/special/static/interface、invokedynamic、
  new、anewarray は全て raw=2・pc/op 一致・ded=0。
  measure 回が120秒タイムアウトで13ケース目までに
  留まったため、checkcast / instanceof / monitorenter /
  monitorexit / multianewarray の5件は未測定のまま。
  集計は ハード実行 136 / ハンドラ 113 / 未測定 7
  (残5件 + impdep1/2) に更新。記録は §19.8 と
  jazelle-bytecode-table.md。+0x40C/+0x414/+0x418/+0x41C
  は実行範囲で不発火。
  (3) **DCP 第2弾はフェーズ1で失敗**: LockPages の呼出し
  自体が戻り値 0・gle=0x06 で失敗 (FAIL_LOCKPAGES_CALL)、
  PFN は得られずフェーズ2は未実施 (スキップ)。
  物理アドレス取得の実装済み候補は尽き、第二の関門は
  未達成のまま。記録は PROBE-DCP.md 実測節 (2026-12-03)。
  既存の JzLight エントリの「実機実行待ち」は本判定で
  解消済みに読み替えること。

## 22. 残り5件の再測定パッケージ JzMeasure5 (2026-12-03): 対象ケースだけの小電池で再実行

- 経緯: §21 で measure 回が120秒タイムアウトにより13ケース目
  (anewarray) までに留まり、checkcast / instanceof /
  monitorenter / monitorexit / multianewarray の5件と、
  帰属確認用の null ケース群が未測定のまま残った。
  ユーザーが5件の実施を決定した (2026-12-03) ため、
  対象ケースだけの小さな再実行パッケージを作った。
- 電池 (ce-jb/jzmeasure5/): 測定の仕組みは v4 と同一
  (プロパティ avian.jazelle.measure=true + クラス名
  JzMeasure の二重ゲート、jzmeas: 証跡行、判定基準は
  §19.4)。JzMeasure クラスは手組みエミッタ
  (gen_measure_class.py を jzmeasure/ から複製) で再生成し、
  **JzMeasure.class は v4 電池とバイト同一** (md5
  2693ad75…、補助クラス JzTarget/JzBase/JzIface/JzImpl も
  全て一致) を確認した。変えたのはドライバだけで、新規
  JzMeasure5Main が対象ケースだけを選択・実行する。
  ケース本体と期待値は JzMeasureMain から逐語複製。
- 収録ケース (全10件、この順序): 対象5件を先頭に —
  checkcast、checkcast_wrong、instanceof、instanceof_no、
  monitors (monitorenter + monitorexit)、multianewarray。
  multianewarray は対象5件の中で最後に置いた (前回の進行が
  ちょうどその境界で止まったため、同じ停滞が再発しても
  他の4件は分類済みになる)。続いて null 帰属群 —
  checkcast_null、instanceof_null、getfield_null、
  monitorenter_null (null オペランドが専用エントリ +0x400
  へ行くか、バイトコード別ハンドラで処理されるかの帰属
  確認)。既に分類済みの12件は含まない。
- ホスト確認: 改変前 Avian (work-avian の
  linux-x86_64-interpret) で全10ケース PASS・failures=0、
  各 got= は改変前基準 (ce-jb/jzmeasure/
  result-host-prechange.txt) の対応ケースと全て一致
  (記録は ce-jb/jzmeasure5/result-host-prechange5.txt)。
  改変後ホストビルドでも結果ファイルがバイト一致した。
- タイムアウトの根拠: off/on は、JzLight 実機で23ケース
  電池が 1528ms / 1857ms だった実績から 120秒 (>60倍の
  余裕) を据え置き。measure 回は jzmeas 証跡出力が支配的
  で、前回は 13ケース/120秒 (≈9.2秒/ケース) だったため、
  10ケースで ≈92秒の見込みに対し上限を **240秒**
  (≈2.6倍) に拡大した。全体の見込みは約2分。全回ハングの
  最悪でも 120+120+240=480秒で打ち切られ、逐次 flush で
  部分結果が集約ファイルに残る。
- パッケージ: pkg-jb-measure5/ (アプリ/JzMeasure5)。
  ランチャが off / on / measure の3回を自動実行し、結果は
  SD 直下の単一ファイル jz-measure5-results.txt に集約
  (送り返しはこの1ファイルのみ)。マスターランチャ
  AppMain.exe は 10,240B、**AppMain.blr verify: True**、
  輸入は coredll のみ16件 (JzLight ランチャと同一集合、
  全件 ce-jb/def/coredll.def で解決可能を確認)。
  avian-jzm.exe は pkg-jb-v4 とバイト同一 (md5
  f8080df0…)。配布 zip は jzmeasure5.zip (557,754B、
  sha256 e8d70b22…)、zip 往復の md5 も確認済み。
- **実機判定は jz-measure5-results.txt 待ち**。戻れば
  §19.4 の基準で5件を分類し、対応表
  (jazelle-bytecode-table.md) の未測定行と集計 (現在
  ハード実行 136 / ハンドラ 113 / 未測定 7) を更新する。
  null 群の結果は +0x400 帰属の追加証拠になる。

## MEMORY 追記案 (残り5件再測定分、親が統合する用)

- **残り5件の再測定パッケージ JzMeasure5 が完成
  (2026-12-03)、実機実行待ち**: JzLight の measure 回が
  120秒で打ち切られ未測定に残った checkcast /
  instanceof / monitorenter / monitorexit /
  multianewarray の5件と、帰属確認用の null ケース群
  (checkcast_null / instanceof_null / getfield_null /
  monitorenter_null) の全10ケースだけを測る小電池。
  測定の仕組みと判定基準 (§19.4) は v4 と同一で、
  JzMeasure.class は v4 電池とバイト同一 (md5
  2693ad75…)、変えたのはドライバ (JzMeasure5Main) の
  ケース選択と順序だけ。ホスト確認: 改変前 Avian で
  全10ケース PASS・failures=0、got= は改変前基準と一致。
  measure 回の上限は前回の反省で 240秒に拡大 (根拠は
  CAMPAIGN-JB.md §22)。配布 zip は
  work-avian-jazelle/jzmeasure5.zip (557,754B、sha256
  e8d70b22…、アプリ名 JzMeasure5)、結果は SD 直下の
  jz-measure5-results.txt の1ファイルに集約される。
  実機判定は結果ファイル待ち。

## 23. 統合パッケージ JzFinal (2026-12-03): 残り2件 (JzMeasure5 + DcpProbe3) を1つに集約

- 経緯: 実機実行待ちが2件 (JzMeasure5 §22、DCP プローブ
  第3弾 PROBE-DCP.md 第3弾節) 残っていたところへ、
  ユーザーが「1つにして」と指示した (2026-12-03)。
  JzAll / JzLight と同じ流儀で、1回起動で全部が自動実行
  され、結果が SD 直下の単一ファイルに集約される統合
  パッケージを作った。個別パッケージ2つは本パッケージに
  置き換えられ、実機実行は本パッケージ1回で済む。
- 構成 (この順序で自動実行、全4回):
  1-3. JzMeasure5 の off / on / measure (avian-jzm.exe +
  jzmeasure5.jar、JzMeasure5 パッケージとバイト同一)。
  4. DcpProbe3 (引数なしで1回起動、経路A→B は exe 内で
  自動実行)。
- タイムアウト: 測定3回は JzMeasure5 の設計どおり
  (off/on 120秒、measure 240秒)。DcpProbe3 は 120秒 —
  根拠は probe_dcp3.c のソース確認: 経路A は小さな
  LockPages 試行5変種と 512KiB のキャッシュ排出走査のみ、
  経路B の唯一の待ちは記述子ステータスのポーリングで、
  **3,000,000 回を上限とする有界ループ** (volatile な
  OCRAM ワードの読みのみ、Sleep なし、レジスタ読みは
  疎なチェックポイントのみ)。悲観的に見積もっても数秒
  オーダーであり 120秒は十分な余裕。全回ハングの最悪
  でも 120+120+240+120=600秒で打ち切られ、逐次 flush で
  部分結果が集約ファイルに残る。
- 集約: 単一ファイル **\Storage Card\jz-final-results.txt**。
  各サブ実行のセクションヘッダと終了コード・経過時間を
  書き、都度 flush する (JzLight のマスタランチャの作法を
  踏襲)。DcpProbe3 は結果を自分で dcpprobe3.txt に書く
  ため、ランチャは実行前に旧 dcpprobe3.txt (SD 直下と
  フォールバック先の両方) を削除して鮮度を担保し、完了
  後にその内容を集約ファイルへ取り込む (主パス→
  フォールバックパスの順に探し、どちらも無ければその旨
  が集約ファイルに記録される)。ユーザーが送り返すのは
  この1ファイルで全判定ができる。
- パッケージ: pkg-jb-final/ (アプリ/JzFinal)。マスタ
  ランチャは jz_launcher_final.c (measure5 ランチャを基に
  plain 子プロセス実行と DCP 結果取り込みを追加)。
  AppMain.exe は 11,264B、**AppMain.blr verify: True**、
  輸入は coredll のみ17件 (measure5 の16件 + DeleteFileW、
  全件 ce-jb/def/coredll.def で解決可能を確認)。
  同梱物の md5: avian-jzm.exe f8080df0… (JzMeasure5
  パッケージと一致)、jzmeasure5.jar dbe97b7d… (同)、
  dcpprobe3.exe 6d6b633f… (work-dcp/pkg3 の AppMain.exe
  および dcpprobe3.zip 内の AppMain.exe と一致)。
  配布 zip は jzfinal.zip (567,713B、sha256 67b440c2…)、
  zip 往復の md5 も確認済み。
- **実機判定は jz-final-results.txt 待ち**。戻れば測定5件は
  §19.4 の基準で分類して対応表と集計 (現在 ハード実行
  136 / ハンドラ 113 / 未測定 7) を更新し、DCP 第3弾は
  PROBE-DCP.md の判定基準で経路A の変種別成否と経路B の
  PASS/FAIL/NO_PROGRESS を記録する。

## MEMORY 追記案 (JzFinal 統合分、親が統合する用)

- **統合パッケージ JzFinal が完成 (2026-12-03)、実機
  実行待ち**: 実機待ちの2件 (JzMeasure5 の残り5件測定と
  DCP プローブ第3弾) をユーザーの指示で1つに統合。
  work-avian-jazelle/jzfinal.zip (567,713B、sha256
  67b440c2…、アプリ名 JzFinal)。1回起動で測定 off/on/
  measure と DcpProbe3 の全4回を自動実行し、結果は
  SD 直下の jz-final-results.txt の1ファイルに集約
  (DcpProbe3 が自分で書く dcpprobe3.txt も実行前に旧
  ファイルを消してから取り込む)。タイムアウトは測定が
  120/120/240秒、DCP はポーリング上限 (3,000,000回、
  Sleep なし) のソース確認に基づき 120秒。同梱バイナリ
  は全て検証済みのものと md5 バイト同一 (zip 往復でも
  確認)。記録は CAMPAIGN-JB.md §23。個別パッケージ
  (jzmeasure5.zip / dcpprobe3.zip) の実機実行は不要に
  なった。

## 24. JzFinal 実機結果の判定 (2026-12-03): 残り5件を全て (b) と分類し対応表は到達可能な範囲を完了、DCP 第3弾は経路A 全変種失敗・経路B ジョブ完走

- 実行形態: 統合パッケージ JzFinal (§23) の全4回が完走し、2026-12-03 に結果が戻った。証拠は `pkg-jb-final/realdevice-2026-12-03/` に保管: jz-final-results.txt (38,472B、sha256 90b9eb89…)、jzmeasure5-off/on/measure.txt (各 581B、sha256 f8e88150… で3ファイルとも同一)、jz-stderr-measure5.txt (31,367B、sha256 9b91039f…)、dcpprobe3.txt (2,905B、sha256 17b46dd5…)。
- **測定5件 (jvm-jazelle.md §19.9 に記録)**: checkcast / instanceof / monitorenter / monitorexit / multianewarray の5件全てを §19.4 の基準で **(b) バイトコード別ハンドラ** と分類した (いずれも raw=2、pc/op 一致、ded=0、ケース PASS)。null 帰属群4件 (checkcast_null / instanceof_null / getfield_null / monitorenter_null) も全て自前ハンドラ進入で、+0x400 帰属の追加証拠は無し (むしろハンドラ系は null を自前処理するというプローブE の aastore 所見と同方向の証拠)。集計行との突き合わせも閉じた (runs=268 = returned 257 + bail 11、bail 11件はハンドラ進入11件と1対1)。集計は **ハード実行 136 / ハンドラ 118 / 未測定 2** に更新し、未測定は impdep1 / impdep2 のみ (ロード可能なクラスファイルに現れ得ず前提不成立、§19.1 の障壁明記)。対応表は到達可能な範囲を完了した。記録スタブ (+0x40C/+0x414/+0x418/+0x41C) と +0x408 は今回の全268行でも不発火。
- **DCP プローブ第3弾 (PROBE-DCP.md 第3弾節の実測節に記録)**: 経路A は fOptions の5変種全てが gle=0x00000006 で失敗し `FAIL_ALL_VARIANTS` — 第2弾の「フラグ値の誤り」説は棄却され、LockPages はフラグに依存しない層で失敗している (それ以上の原因はファイルから特定できない)。経路B はジョブが完走し (ポーリング初回で完了、desc status=1)、**DCP のバスマスタが OCRAM へ到達することが確定**した。形式判定は `FAIL_DIGEST_MISMATCH` (完全一致でもワード反転でもない) だが、書き戻された32バイトは SHA-256("abc") の**全体バイト反転と完全一致**する (ホスト計算で照合済み) — DCP は正しいハッシュを計算し OCRAM へ DMA 書込みまで完了しており、不一致は出力バイト順の規約が事前登録した2照合のどちらでもなかった点にのみある。判定基準に無い変換を PASS に読み替えることはせず、形式判定と生事実を区別して記録した。OCRAM は復元済み (restore_ok=1)。
- 変更した報告書類のうち jvm-jazelle.md (§19.9 追記) と jazelle-bytecode-table.md (5行 + 集計) は wince-imgs へ push する。CAMPAIGN-JB.md と PROBE-DCP.md は従来どおり wince-imgs の追跡対象外で、サンドボックス内記録のみ。

## MEMORY 追記・訂正案 (JzFinal 実機結果分、親が統合する用)

- Jazelle: **残り5件の分類が完了し、対応表は到達可能な範囲を完了 (2026-12-03、JzFinal 経由)**: checkcast、instanceof、monitorenter、monitorexit、multianewarray の5件全てが (b) バイトコード別ハンドラ (raw=2・pc/op 一致・ded=0・ケース PASS)。null 帰属群4件も全て自前ハンドラで +0x400 帰属なし。集計は **ハード実行 136 / ハンドラ 118 / 未測定 2** (impdep1/impdep2 のみ、クラスファイルに現れ得ず前提不成立として障壁明記の上で残置)。記録は jvm-jazelle.md §19.9 と対応表 (push 対象)。証拠は work-avian-jazelle/pkg-jb-final/realdevice-2026-12-03/。
- ハード活用: **DCP プローブ第3弾は実測済み (2026-12-03、JzFinal 経由)**: 経路A (LockPages) は fOptions の5変種 (対照 0x30、修正 0x05、0x01、0x00、0x07) が**全て gle=0x00000006 で失敗**し、第2弾失敗の「フラグ値の誤り」説は棄却。LockPages 経由の PA 取得は未達成のまま。経路B (OCRAM 迂回) は**ジョブ完走**: DCP のバスマスタが OCRAM へ到達することが確定し、書き戻されたダイジェストは SHA-256("abc") の全体バイト反転と完全一致 (ホスト照合済み)。形式判定は事前登録した2照合 (完全一致/ワード反転) のどちらでもないため FAIL_DIGEST_MISMATCH と記録し、バイト反転の事実と区別した。ユーザモードから OCRAM 経由で DCP SHA-256 ジョブを実行できることは実測で示された (統合時は読み取り時にバイト順を戻す)。記録は PROBE-DCP.md 第3弾節の実測節。
- 実機実行待ちの残件は無くなった (JzMeasure5 / DcpProbe3 の個別実行は不要のまま)。J-B ラインの残る未検証は jz-result-on.txt のバイト比較 (未回収) のみ。

## 25. 仕様書3本の最終版まとめ (2026-12-03): Jazelle / DCP / OCRAM をクリーンな規範仕様として書き出し

- ユーザーの体裁指定 (2度の訂正を含む) に従い、仕様書を「対象そのものの仕様」に徹する規範文書として仕上げた。書くのは「どうプログラムするか」(レジスタ・ビットフィールド・規約・配置・手順・制約) のみで、プローブの経緯・判定・結果報告の叙述と、ユーザーのソフトウェア側の都合 (Avian 統合、プローブ実装) は入れない。実測値は「このプラットフォームではこの値・この挙動である」という仕様パラメータとしてのみ記した。証跡と判定経緯は報告書側 (jvm-jazelle.md、PROBE-DCP.md、本ファイル) に残る。
- **reports/jazelle-spec.md (30,779B)**: 全編を書き直して最終版化。構成は 概要 / 設定レジスタ (JIDR・JOSCR・JMCR・JPR のビット表、固定設定 JMCR=0x20000001・JPR=0x1200 とその解釈) / レジスタ規約 / ハンドラ表 (専用エントリの意味と進入時の状態 — フラッシュされない事実等はハードウェアの挙動として記載) / 有効化シーケンス / バイトコード分類 (最終集計 ハード実行136・ハンドラ118・定めない2=impdep1/2、§19 確定の17件は全てハンドラ、null 帰属と負長さの挙動を含む) / プラットフォーム制約 / 未確定事項 / 付録。未確定事項は本当に残るものだけに絞った (+0x408・+0x40C・+0x414・+0x418・+0x41C の用途、r8 の役割、公称138との差2件の帰属、JCOTTR 実装有無、JIDR 低位分割、プリエンプション、データアボート)。旧版にあった「法的地位と仮想化」の節は仕様の体裁に合わないため落とした (出典の調査報告書は research_notes 側に残る)。
- **reports/dcp-spec.md (11,834B、新規)**: DCP そのものの仕様。到達方法はプラットフォームのアクセス方法として最小限 (物理基底 0x80028000、EdMmMapIoSpace / VMCopy IOCTL 0x80002007 が唯一の経路、coredll に MmMapIoSpace 無し)。レジスタマップと実測値、CAPABILITY1 デコード (AES-128、SHA-1/SHA-256)、記述子形式 (control0=0x3043、control1=SHA256=0x00020000)、SHA-256 ジョブ手順、バッファ配置の制約 (物理アドレス既知の OCRAM に置く、配置例つき)、ダイジェストは全体バイト反転で書き戻される規約、到達限界 (VirtualCopy PAGE_PHYSICAL 失敗、LockPages 全変種失敗 gle=0x06 で通常 RAM の PA 取得は未達成)。
- **reports/ocram-spec.md (5,737B、新規)**: OCRAM そのものの仕様。物理 0x00000000・128KB (オフセット=物理アドレス)、到達方法は EdMmMapIoSpace、DMA バッファとしての性質と DCP ジョブ配置例、退避・復元の作法、制約。
- 3本とも wince-imgs (報告書・仕様/brain解析報告書/) へ push 済み: コミット `c9cd808`。リモートのファイルサイズがローカルと一致することを確認した (30,779 / 11,834 / 5,737 バイト)。CAMPAIGN-JB.md と PROBE-DCP.md は従来どおり wince-imgs の追跡対象外。

## MEMORY 追記案 (仕様書まとめ分、親が統合する用)

- 仕様書: **Jazelle / DCP / OCRAM の仕様書3本を最終版として書き出し (2026-12-03)**: いずれも対象そのものの規範仕様 (どうプログラムするか) に徹し、経緯・判定叙述と Avian・プローブ実装の話は入れていない。reports/jazelle-spec.md (30,779B、全面書き直し。分類の最終集計 136/118/2 と未確定事項の絞り込みを含む。旧版の法的地位・仮想化の節は体裁に合わず落とした)、reports/dcp-spec.md (11,834B、新規。OCRAM 経由のエンドツーエンド手順とダイジェスト全体バイト反転の規約、LockPages 死路の明記を含む)、reports/ocram-spec.md (5,737B、新規)。3本とも wince-imgs へ push 済み (コミットは CAMPAIGN-JB.md §25 に記録)。

## 26. 仕様書の共有版作成・全表埋め込み・完全性監査と補完 (2026-12-03)

- **共有版を作成**: reports/share/ に jazelle-spec.md / dcp-spec.md / ocram-spec.md の独立版を置いた。プロジェクト名・パス・リポジトリ名・内部報告書への相互参照・プローブや自作ソフトの名前と経緯・コミットハッシュを全て除き、単体で完結する形にした。DCP/OCRAM のアクセス手段は中立な一文 (物理アドレスへの MMIO マッピング) に置き換え、ハードウェア事実 (物理ベースアドレス等) のみ残した。Jazelle は対象を「ARM926EJ-S 実装 (JIDR=0x64100004) の Jazelle DBX」と明記し、設定レジスタ読取りの再起動の注意は環境名を一般化して残した。grep 検証で除去対象語 (wince-imgs、samusun、Avian、プローブ、サンドボックス、jvm-jazelle、PROBE-DCP、CAMPAIGN、実機、ED-AJ2、SHARP、WinCE、SharpLib、VMCopy、IOCTL、LockPages、coredll、XLDR、EBOOT) の残存なしを確認 (「コミット済みメモリ」の技術用語のみ該当し、これは残してよい)。共有版は push しない (共有はユーザーが行う)。
- **全256件の個別分類表を両版の §6.4 に埋め込み**: 正本は jazelle-bytecode-table.md の統合対応表 (256行、op 0x00〜0xFF の連続性まで検証)。内部版は根拠欄 (テスト別 path) をそのまま収録し、共有版は注記欄を中立化した (専用エントリへの進入条件、aastore・ret・ireturn・checkcast 等の実質的注記のみ)。内部版 §6 の「個別分類は被覆表が持つ」という参照文は削除し「§6.4 の表に示す」に置き換えた。
- **位置づけ**: バイトコード分類の正本は今後仕様書 (jazelle-spec.md §6.4) 側に置く。jazelle-bytecode-table.md は従来どおり被覆表として残すが、位置づけは測定記録 (テスト別結果の付録を含む一次記録) とする。仕様書と二重持ちになるが、齟齬が出た場合は仕様書を正とする。
- **完全性監査 (根拠資料との突き合わせ) と補完**: Jazelle は jvm-jazelle.md §1〜§19.9・jazelle-probe-e.md・対応表、DCP/OCRAM は PROBE-DCP.md 第1〜3弾と突き合わせ、次を両版に補った:
  - Jazelle: (1) §6.3 に「ハードウェアは配列参照の型検査をしない (非配列でも配列として解釈して実行する)」を追加。(2) §6.2 の除算・剰余の項にオーバーフロー (最小値 ÷ −1) も自前ハンドラに入ることを明記。(3) §5 手順7に、CV 持続によりリセットを挟まない再実行では Config Invalid を経由しないことを追加。レジスタビット表・ハンドラ表レイアウト・進入時状態・安全制約・未確定事項の列挙は現行の確定状況と一致しており追加なし。
  - DCP: (1) §3.1 に「チャネルは0〜3の4つ、チャネル別レジスタは 0x40 間隔 [公開コミュニティ]。動作確認はチャネル0のみ」を追加し、§8 にチャネル1〜3未検証を明記 (実測範囲と公開文書の範囲の区別)。(2) §4 に status センチネルの実測値 0xDEADBEEF (任意の値でよい) を追加。AES/SHA-1 は能力の存在のみ確定・手順は未検証という区別は §8 に既にあり維持。
  - OCRAM: 付録にオフセット 0x10000 のワード = 0 (空) の観測値を追加 (§4 の配置例の根拠)。アドレス配置・容量・アクセス特性・退避復元の作法は漏れなし。
- 補完後のサイズ: 内部版 jazelle-spec.md 48,336B / dcp-spec.md 12,490B / ocram-spec.md 5,884B、共有版 41,252B / 11,055B / 4,905B。埋め込み表の行数は両版とも 256 行を確認。
- 内部版3本は wince-imgs へ再 push 済み: コミット `20fb222`、リモートサイズがローカルと一致することを確認した。

## MEMORY 追記案 (仕様書共有版・全表埋め込み・監査分、親が統合する用)

- 仕様書: **共有版と完全版への補完 (2026-12-03)**: reports/share/ にコミュニティ共有用の独立版3本を作成 (こちら側の情報・内部参照を全除去、grep 検証済み、push はしない)。両版の Jazelle 仕様書 §6.4 に全256件の個別分類表を埋め込み、バイトコード分類の正本は仕様書側へ移した (jazelle-bytecode-table.md は測定記録として残置)。根拠資料との完全性監査で Jazelle (型検査なし・除算オーバーフロー・CV 持続の再実行挙動)、DCP (チャネル0〜3と未検証の区別、status センチネル 0xDEADBEEF)、OCRAM (オフセット 0x10000 が空という観測) を両版に補完。内部版は wince-imgs へ再 push 済み (20fb222、サイズ一致確認)。
