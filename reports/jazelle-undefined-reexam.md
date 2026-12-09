# Jazelle「未定義」再検証 — 文献/Web 視点からの裏付け・反証・新仮説

> **位置づけ注記 (2026-12-08)**: 本書は旧ラインの作業記録であり、本文は当時の記録のまま残してある。仕様レベルの結論については、2026-12-05〜12-08 に PW-AJ2 実機で取り直した再測定が優先する。現行の確定事項は 正本 `specs/latest/jazelle-scrapbox-fixed.txt` と `specs/share/jazelle-spec.md` による。再測定で置き換わった主な点: (1) 全バイトコード集計は ハード実行 136 / ハンドラ 119 / 停止 1 (impdep2)。impdep1 は HANDLER/254、impdep2 は BXJ 進入後に復帰・配送なく停止 (機序は未確定)。(2) バイトコードアドレスは BXJ のオペランドではなく lr に置く。(3) ハンドラ表のエントリはハンドラのアドレスを格納する (分岐命令ではない)。(4) 「JMCR 読取りで再起動」は再測定では未確認 (再測定のプローブは読取り自体を行っていない)。未処理例外の捕捉は BER (JIT デバッガ経路) で実測確認した。(5) Jazelle 状態データアボートの扱いは再測定では未測定 (旧ラインのハング記録は未確認として扱う)。(6) ハンドラ系バイトコードの null 条件、負の長さの配列、FP=1 での分類は再測定では未測定。


作成: 2026-12-03。位置づけ: 実機測定ライン (CAMPAIGN-JU.md) への**文献側の供給資料**。本書は実測ではない。他人の未検証な解析は「仮説・伝聞」として出所付きで扱い、事実としては書かない。我々の現行確定は `reports/jazelle-spec.md` (§6 分類、§8 未確定事項)、`reports/jazelle-bytecode-table.md`、`reports/jvm-jazelle.md` (§9、§13〜§15、§19) による。

## 出典の信頼度区分

| 区分 | 例 | 扱い |
|---|---|---|
| ARM 一次文書 | ARM ARM (DDI 0406)、Cortex-A9/A5 TRM、ARM1176JZF-S TRM、Cortex-A5 エラッタ (ARM-EPM-025157) | ただし A9/A5/1176 は**後世代コアの文書**であり、926 への適用は類推である点を各所で明記する |
| ARM 特許 | US7089539B2 (= 公開公報 US 2004/0015896 A1、Dornan & Rose)、US6907515B2 (Seal & Dornan) | Jazelle の設計思想の一次資料。ただし特許の実施例がそのまま 926 のシリコンとは限らない |
| JVM 仕様 | The Java Virtual Machine Specification §6.2 | バイトコード側の意味論の正本 |
| 実機リバース記録 | Hackspire (TI-Nspire / ARM926EJ-S 実機) | 926 世代で唯一の外部実機記録。我々の測定と独立 |
| 実装者コード | neuschaefer/jzvm (Codeberg)、SonoSooS/libjz (GitHub、対象 ARM11 MPCore / JIDR 0x74100064) | コメント・テストは著者の仮説や未完 TODO を含む。事実と混ぜない |
| 二次記事 | Embedded.com の ARM 執筆記事、Maemo 開発者メーリングリスト (2006–2007) | 当時の一次情報に近いが転記・要約を含む |

## 要点 (今回新たに得たもの)

1. **0xCB–0xFD は「未定義」ではなく ARM の用語では configurable opcodes (設定可能オプコード)**。Cortex-A9/A5 TRM は JCOTTR を「0xCB–0xFD の範囲の設定可能オプコードと Jazelle ハードウェアが提供する操作との間の変換を提供するレジスタ」と明文定義する。ARM 特許はこの範囲を **quick 形式バイトコードのための programmable bindings** と説明する。我々の「全てハンドラ」という実測は「変換表が未設定 (デフォルト) の状態での挙動」として再解釈できる。
2. **impdep1/impdep2 には Jazelle が固定バインディングを指定している**と ARM 特許 (US7089539B2 の FIG.7 解説) が明記する。内容は非公開だが、「何も起きない/素通り」ではない可能性が高い。
3. **jzvm のテストコードは 0xFE と 0xFF を扱い分けている**: 0xCB–0xFE は「オプコード別ハンドラに入る」ことを期待する実働テストがある一方、0xFF (impdep2) は「SIGTRAP を起こすか確認する」という未実装 TODO (#[ignore]) として分離されている。著者の仮説段階だが、FE と FF を分けて測るべき根拠になる。
4. **公称ハード実行件数は資料間で一致しない**: ARM 執筆の Embedded.com 記事は ARM926EJ-S で **134** とし、Maemo リストが引用する ARM 資料は **138** とする。我々の実測 136 はこの揺れの範囲内であり、「差2件の帰属」は公称側の定義がそもそも一枚岩でない可能性が上がった。
5. **+0x40C の新しい発火経路候補**: Cortex-A9 TRM の JMCR.JE=0 の説明に「CPSR の J ビットを設定すると Jazelle-Disabled Jazelle 例外が発生する」とある。BXJ 経由 (JE=0 では通常の BX になる) とは別の進入経路であり、我々が棄却したのは BXJ 経路だけである。
6. **+0x414 の機構詳細が特許で裏付けられた**: オペランドバイトがページ境界を跨いでプリフェッチアボートした場合、ハードウェアはアボートを**抑制**し、専用のプリフェッチアボート用コードフラグメント (= ハンドラ表の専用エントリ) を起動してそのバイトコードをエミュレーションさせる。Hackspire の割当て (+414) と機構が一致する。
7. **JCOTTR のエントリ数仮説が具体化した**: 特許は変換表 (CAM 形式) のエントリ数について「例では8件、4件だけの場合も、10件が適切な場合もある」と述べる。他コアの JIDR 実値 (A5: TrTbleSz=10、A9: TrTbleSz=40 と読める) と合わせると、本個体の JIDR 低位 4 は「変換表エントリ数 4」と読む仮説に一定の整合性がある (後述、未確定のまま)。

---

## 1. 未定義オプコード 0xCB–0xFD と breakpoint 0xCA

| 事項 | 我々の現行確定 | 文献側の記述 (出典) | 一致/矛盾/新規仮説 | 実機で切り分け可能か・方法の骨子 |
|---|---|---|---|---|
| 0xCB–0xFD の分類 (デフォルト状態) | 全51件がバイトコード別ハンドラ (path=3、eoff=op×4)。トラップや暴走なし [実測 D2a] | jzvm の実働テスト `test_cb_unknown_opcodes` は 0xCB–0xFE の全件について「オプコード別ハンドラ (OpcodeHandler(op)) で退出する」ことを期待し、926 実機系で運用されている (jzvm, tests/exec/opcodes.rs) | **一致 (補強)**。独立した実装者の実機テストが我々の D2a と同じ結論 | 済み (再測不要)。ただし次項の「変換表を設定したら変わるか」が未検証として残る |
| 0xCB–0xFD の位置づけ | 仕様書 §6.2 で「未定義オプコード」と呼称 | A9/A5 TRM: この範囲は JCOTTR で変換を設定できる **configurable opcodes** (出典: Cortex-A9 TRM r4p1, JCOTTR 節 https://developer.arm.com/documentation/100511/latest/jazelle-dbx-registers/cp14-jazelle-register-descriptions/jazelle-configurable-opcode-translation-table-register ／ Cortex-A5 TRM r0p1, 同節 https://support.arm.com/documentation/ddi0434/c/non-debug-use-of-cp14/cp14-jazelle-register-descriptions/jazelle-configurable-opcode-translation-table-register )。特許: 203–253 (0xCB–0xFD) は quick 形式バイトコードのための programmable bindings (US7089539B2, FIG.7 解説 http://www.retrosearch.org/browse?url=https://patents.google.com/patent/US7089539B2/en ) | **新規仮説**。呼称の問題だけでなく、「未設定だからハンドラ」という条件付きの確定に格下げすべき。変換を設定できれば一部がハード実行に変わる可能性がある | 可能だが JCOTTR 書込みの可否 (§4) が前提。変換設定後に同じ 0xCB–0xFD 電池を再実行し、path が 3→1 に変わる件があるかを見る |
| 「未定義バイトコード」の扱い一般 | ハンドラ表の該当エントリへ退出 (実測) | ARM 執筆記事: バイトコードは directly executed / emulated / **undefined** の3級に分かれ、undefined に遭遇するとプロセッサは Java 状態を離れ VMZ 内の例外ハンドラへ戻る (Embedded.com, "Use ARM DBX hardware extensions to accelerate Java in space-constrained embedded apps" https://www.embedded.com/use-arm-dbx-hardware-extensions-to-accelerate-java-in-space-constrained-embedded-apps/ ) | **概ね一致**。記事の「例外ハンドラへ戻る」は我々の「バイトコード別ハンドラ進入」と同じ退出機構を指すと読める (記事は表の構造に踏み込まない)。用語としては undefined = ハンドラ行き、が ARM 側の公式用法でもある | 済み |
| breakpoint 0xCA | ハンドラ (path=3) [実測 D2a] | JVM 仕様 §6.2: breakpoint はデバッガがブレークポイントを実装するために予約されたオプコードで、クラスファイルには現れ得ない (The Java Virtual Machine Specification, §6.2 Reserved Opcodes https://docs.oracle.com/javase/specs/jvms/se7/html/jvms-6.html )。jzvm はテストの終端マーカーとして breakpoint を多用し、ハンドラ進入で捕捉している (jzvm, tests/exec/opcodes.rs) | **一致**。Jazelle 固有の特別扱い (デバッグ例外への直行等) を示す記述は見つからなかった | 済み。デバッガ不在の本プラットフォームでは追加の切り分け材料なし |
| ハード実行件数の公称値 | ARM 公称 138、実測 136、差2件は帰属不能 [仕様書 §8] | 同じ ARM 発の資料でも **134** (Embedded.com 記事) と **138** (Maemo リスト引用の ARM 資料 https://www.mail-archive.com/maemo-developers@maemo.org/msg11121.html ) が併存する | **矛盾 (公称側の内部不一致)**。差2件は「数え方の違い (FP 構成・quick 形式の扱い等) 」で説明できる範囲であり、特定の2オプコードの取りこぼしと決めつけられない | 実機では切り分け不能 (公称側の集計条件が非公開)。文献上はこれ以上詰められない |

## 2. impdep1 (0xFE) / impdep2 (0xFF)

| 事項 | 我々の現行確定 | 文献側の記述 (出典) | 一致/矛盾/新規仮説 | 実機で切り分け可能か・方法の骨子 |
|---|---|---|---|---|
| JVM 仕様上の位置づけ | ロード可能なクラスファイルに現れ得ず未測定 [仕様書 §6.1] | JVM 仕様 §6.2: impdep1 はソフトウェア実装向け、impdep2 は**ハードウェア実装向け**の「back door / trap」として予約。いずれも JVM 実装内部でのみ使用可 (JVMS §6.2, 同上 URL) | **補強＋方向付け**。仕様自体が impdep2 をハードウェア側のトラップと位置づけており、Jazelle が何らかの特別扱いをする候補として impdep2 の方が濃い | — |
| Jazelle でのバインディング | 不明 (分類を定めない) | ARM 特許: 「254 と 255 は実装定義とされる。…**Jazelle はこれらのバイトコードに固定バインディングを指定する**」(US7089539B2, FIG.7 解説、同上 URL)。固定バインディングの内容は特許にも非開示 | **新規仮説 (重要)**。「未定義だから素通り/ハンドラ」という前提は特許と矛盾する。何らかの決まった動作 (ハンドラ進入とは限らない) が割り当てられている可能性がある | 可能。直接イメージ方式で 0xFE / 0xFF を単独実行し、path (ハード完走 / 自前ハンドラ / 専用エントリ / それ以外=プロセス例外等) を観測する。CAMPAIGN-JU の直接イメージ経路がそのまま使える |
| jzvm の扱い | (我々は未測定) | jzvm テスト: 0xFE は 0xCB–0xFD と同じ「ハンドラ進入」期待のループ (0xCB..=0xFE) に含まれる。一方 0xFF は分離され、`test_ff_impdep2_sigtrap` という **未実装・#[ignore] の TODO テスト**で「SIGTRAP を起こすか確認する」とだけ書かれている (jzvm, tests/exec/opcodes.rs) | **仮説 (未検証の伝聞として扱う)**。著者は 0xFF が通常のハンドラ進入と違う経路 (シグナル=ネイティブ例外) になる可能性を疑っているが、検証はしていない。我々の §13.2 でも「jzvm が 0xFF の SIGTRAP 可能性を指摘」と記録済みの件の原文確認が取れた | 可能だが注意: もし 0xFF がネイティブ例外経路なら、本プラットフォームではプロセス終了〜再起動級の結果になり得る。**0xFE と 0xFF は別ケースに分け、0xFF はマーカー方式で「どこで止まったか」が残る設計で最後に単独実行**すべき |
| libjz の扱い | — | libjz の jzVector は Handler[256] 全件を通常ハンドラとして扱い、0xFE/0xFF への特別な言及は jz.h / jz.S / jz.c の範囲では**見つからなかった** (GitHub: SonoSooS/libjz https://github.com/SonoSooS/libjz ) | 中立。特別扱いの否定にも肯定にもならない | — |

## 3. 専用エントリ +0x408 / +0x40C / +0x414 / +0x418 / +0x41C

| 事項 | 我々の現行確定 | 文献側の記述 (出典) | 一致/矛盾/新規仮説 | 実機で切り分け可能か・方法の骨子 |
|---|---|---|---|---|
| +0x400 / +0x404 (参考: 確定済み) | null / 配列範囲で発火を実測 | Cortex-A5 エラッタ 730105 の題名が「Array Bounds と Null Pointer の VM Implementation Table エントリ」を概念として裏付ける (ARM-EPM-025157)。Hackspire・jzvm・libjz の3者とも同じ割当て | 一致 (既報の再確認) | 済み |
| +0x408 | 全資料で無名、580件超で不発火。算術例外説は棄却済み [仕様書 §8] | 今回再洗い出しした範囲 (ARM ARM、A9/A5/1176 TRM、特許 US7089539B2 / US6907515B2、Hackspire、jzvm、libjz) でも **+0x408 に名前・用途を与える記述は見つからなかった**。特許本文に "arithmetic" の語自体が現れないことも確認した。jzvm は +0x408 に専用スタブを置かず canary 値のままにしている (jzvm, src/exec/arm.rs: 設置するのは +0x400/+0x404/+0x40C/+0x410/+0x414 のみ) | **一致 (「無名」が文献側でも再確認された)**。新たな発火条件候補は得られなかった | 文献からは切り分け不能のまま。実機側は「記録スタブを武装して他電池の副産物として待つ」以上の手段なし (現行方針の継続が妥当) |
| +0x40C | 「JE=0 で BXJ」説は実測棄却 (JE=0 の BXJ は通常の BX)。用途は未解明 [仕様書 §4.2] | Hackspire の割当ては「Jazelle mode entered with JE = 0」(https://www.hackspire.org/Jazelle/ )。jzvm は同スロットのラベルを "Jazelle disabled" とし (src/exec/arm.rs の `409:` ラベル)、Cortex-A9 TRM の JMCR.JE=0 の説明には「BXJ は BX と同じ動作」に加えて「**CPSR の J ビットを設定すると Jazelle-Disabled Jazelle 例外が発生する**」とある (Cortex-A9 TRM r4p1, JMCR 節) | **新規仮説**。+0x40C の発火条件は BXJ ではなく「JE=0 の状態で何らかの方法により J ビットが立ち Jazelle 状態へ入ろうとした場合」かもしれない。我々が棄却したのは BXJ 経路のみで、この経路は未検証。ただし A9 世代の記述であり 926 への適用は類推 | 困難だが候補はある: 例外復帰 (SPSR の J ビットを立てた復帰) や CPSR 書込みで J ビットを立てる経路は、ユーザモード WinCE では通常取れない。特権経路が無い限り実機切り分けは**ほぼ不能**と評価する。優先度は下げるのが妥当 |
| +0x414 | 割当て (命令途中プリフェッチアボート) は Hackspire 由来。本プラットフォームでの発火条件は未確定 [仕様書 §8] | 特許 US7089539B2 の FIG.12–16: 可変長バイトコードの**オペランドバイト**が次ページに跨り、そのページのフェッチがプリフェッチアボートした場合、HW はアボートを抑制し、バイトコード例外生成器が専用のプリフェッチアボート処理コードフラグメントを起動して当該バイトコードを ARM コードでエミュレーションさせる。バイトコード自体がアボートした場合は通常のプリフェッチアボート例外になる (同特許 FIG.13/16 解説)。Hackspire の r5 bit5 の注記「バイトコードを読む前にプリフェッチ/データアボートが起きた場合のみ bit5 がクリアされない」も同じ機構と整合する (Hackspire) | **一致＋機構の裏付け (重要)**。割当ては Hackspire 単独ではなく特許の機構説明と一致する。発火条件も具体化した: 「複数バイト命令がページ境界を跨ぎ、後半ページが未マップ (またはアボート) の場合」に限定される | 可能だが高リスク: バイトコード列をページ境界に意図的に配置し、複数バイト命令 (例: sipush、iload の wide 形等) のオペランドが未マップページに落ちる配置を作る必要がある。本プラットフォームでは Jazelle 状態のアボートはハング級 (§7.3) のため、**子プロセス隔離＋マーカー方式でも再起動/ハングの覚悟が要る**。特許どおりならアボートは抑制され +0x414 に入るはずで、入れば機構ごと確定する |
| +0x418 / +0x41C | スロットの存在のみ libjz が示唆、用途不明、記録スタブでも不発火 [仕様書 §8] | libjz の `jzVector` は `Handler[256]` の後に `ErrHandler[8]` を置くが、そのコメントは `// ???` であり用途は書かれていない (libjz, src/jz.h)。jzvm の HandlerTable は [u32; 0x200] (表全体 0x800 バイト) を canary で埋める実装だが、専用スタブを設置するのは +0x414 までで、+0x418 以降に意味を与えていない (jzvm, src/exec/arm.rs)。ARM 文書・特許にも両スロットへの言及は**見つからなかった** | **「存在すら未確定」に近い**。8スロット説の根拠は libjz の構造体設計のみで、著者自身が未解明と明記している。我々の仕様書の「8スロットある」は [公開コミュニティ] 由来の伝聞として格下げが妥当 | 実機では「発火を待つ」以外の切り分けなし。表の外 (+0x420 以降) にスタブを置く現行の武装範囲で十分 |
| ハンドラ表の外形 (参考) | 256 エントリ＋専用エントリ、1024 バイト整列 [実測] | ARM1176JZF-S TRM も「複雑なバイトコードはソフトウェア実行で、ハンドラ表は ARM レジスタでアクセスする」とだけ述べ、完全な対応表は非公開の Jazelle V1 Architecture Reference Manual (DDI 0225) に委ねている (https://developer.arm.com/documentation/ddi0301/h/ch01s04s03 ) | 一致 (非公開であること自体が一次文書で再確認された) | — |

## 4. JCOTTR と JIDR 低位フィールド

| 事項 | 我々の現行確定 | 文献側の記述 (出典) | 一致/矛盾/新規仮説 | 実機で切り分け可能か・方法の骨子 |
|---|---|---|---|---|
| JCOTTR の機能 | 後世代コアの追加、本個体での実装有無は未確認 [仕様書 §2] | A9/A5 TRM: JCOTTR (CP14 c4、書込み専用) は 0xCB–0xFD の設定可能オプコードへの変換を保持する。書式: bits[15:10] = オプコードの下位ビット、bits[3:0] = 操作コード 0x0–0x9 (A9/A5 TRM, JCOTTR 節、同上 URL)。特許: 変換表は CAM 形式で、書込みのたびに末尾へ追加され、未登録のオプコードはソフトウェアへ落ちる (US7089539B2, FIG.8/10 解説) | 機能の定義は確定 (後世代では)。926 での実装有無は依然未確認 | §下行参照 |
| JCOTTR のアクセス権 | 未確認 | A9 TRM: JCOTTR は「**特権モードでのみアクセス可能**」。JMCR/JPR のような CD によるユーザモード書込み許可の枠組みは JCOTTR には書かれていない (A9 TRM, JCOTTR 節)。対照的に Cortex-A8 TRM は JMCR を「ユーザモードでは書込み専用 (WO)」と明記しており、レジスタごとに扱いが違う | **重要 (リスク)**。本プラットフォームのユーザモードから MCR c4 を書くと未定義命令例外になる可能性が高い。この WinCE では設定レジスタ読取りの未定義命令例外が**デバイス再起動**に至った実績があるため、JCOTTR 書込みの試行は「再起動を許容する単独・子プロセス・マーカー方式」でない限り実施すべきでない | 可能だが**最高リスク区分**。やるなら: (1) 子プロセスでマーカーを flush してから1回だけ書く、(2) 書込みが通ったら 0xCB の1件だけ変換を設定し path の変化を見る、(3) 再起動しても他の測定を巻き込まない単独パッケージにする |
| JIDR 低位の分割 | [11:8] SArchMinor / [6] TrTbleFrm / [5:0] TrTbleSz という分割は A9/A5 世代の表によるもので 926 では未確定 [仕様書 §2.1 注記] | 他コアの JIDR 実値: Cortex-A5 = 0xF410014A → 低位 0x14A (SArchMinor=1, TrTbleFrm=1, TrTbleSz=10)、Cortex-A9 = 0xF4100168 → 低位 0x168 (SArchMinor=1, TrTbleFrm=1, TrTbleSz=40) (A5 TRM のレジスタ要約 https://developer.arm.com/documentation/ddi0434/c/non-debug-use-of-cp14/cp14-jazelle-register-summary?lang=en 、A9 TRM JIDR 節)。本個体は 0x…004 → 同じ分割なら SArchMinor=0, TrTbleFrm=0, TrTbleSz=4 | **仮説の補強**。分割自体は A5/A9 で実値と整合する。TrTbleSz については特許の「変換表エントリ数は 4 件だけの場合も、10 件が適切な場合もある」という記述と、A5 の値 10 が符合する。本個体の 4 は「エントリ数 4」と読める。ただし TrTbleFrm=0 (926) と =1 (A5/A9) の**形式の違い**が何を意味するかは資料がなく、926 の表が CAM 形式でない可能性も残る | 文献では確定できない。実機側は JCOTTR 書込み可否の結果とセットで初めて意味を持つ (書けなければ分割の真偽によらず実務上無関係) |
| 926 世代に JCOTTR があるか | 未確認 | ARM926EJ-S TRM (DDI 0198) の公開範囲に CP14 Jazelle レジスタの記述は**見つからなかった** (同 TRM は Jazelle の詳細を DDI 0225 へ委ねる構造)。Hackspire の設定レジスタ一覧も c0–c3 までで、**c4 への言及がない** (Hackspire)。jzvm / libjz のコードにも JCOTTR への言及は**見つからなかった** | 弱い反証 (不在の証拠): 926 で JCOTTR を使った記録は公開範囲に存在しない。ただし Hackspire は c4 を試していない可能性もあり、断定はできない | 上記の高リスク試行でのみ切り分け可能 |

## 5. 「未定義」とされがちな挙動一般 (設定レジスタ例外 / アボート / プリエンプション)

| 事項 | 我々の現行確定 | 文献側の記述 (出典) | 一致/矛盾/新規仮説 | 実機で切り分け可能か・方法の骨子 |
|---|---|---|---|---|
| 設定レジスタアクセスの未定義命令例外の範囲 | CD=0 のユーザモード: JIDR 読取り可、他レジスタの読取りは未定義命令例外、JMCR/JPR への書込みは成功 [仕様書 §2.6、実測] | ARM ARM (DDI 0406): CD=1 ではユーザモードの全 Jazelle レジスタアクセスが未定義命令例外。CD の規定自体はアーキテクチャ側 (ARM ARM, Jazelle direct bytecode execution 節 https://developer.arm.com/documentation/ddi0406/b/System-Level-Architecture/The-System-Level-Programmers--Model/Execution-environment-support/Jazelle-direct-bytecode-execution )。CD=0 時の読取り/書込みの非対称性は A9/A5 TRM のアクセス表による (既報どおり)。Cortex-A8 TRM は JMCR=ユーザモード WO と明記 | **一致**。今回の再調査で範囲を広げる記述は見つからなかった。未確定として残るのは JCOTTR (c4) と、未使用 CRn (c5 以降) へのアクセスの扱いのみ | c5 以降へのアクセスは得るものがなくリスクだけがあるため、**試行しないことを推奨** |
| Jazelle 状態で未定義命令例外は起きるか | (仕様書に直接の記載なし) | ARM ARM: 「未定義命令例外は、trivial 実装の場合を除き、Jazelle 状態の実行中に取られてはならない」。コプロセッサ拡張が通常なら未定義命令例外を出す条件でも、Jazelle 状態ではそれを避けなければならない (ARM ARM, 同上、Undefined Instruction exceptions) | **補強 (新規の明文)**。Jazelle 状態で遭遇する「未定義」は全てハンドラ表経由で処理される設計であることがアーキテクチャ文書で裏付けられた。我々の 0xCB–0xFD 全件ハンドラという実測と整合する | 済み (実測と一致) |
| データアボート時の扱い | 復帰意味論は直接観測できていない。本プラットフォームでは致命的フォルトはハングに至る [仕様書 §7.3、§8] | ARM ARM: データアボート時の LR_abt は「フォルト状態/アドレスレジスタを読んで原因を直し、SUBS PC, LR, #8 で戻る」ことを可能にしなければならない。アボートしたバイトコードの処理列は**冪等**であるか、HW または EJVM ハンドラによる是正で再実行可能な状態が再構成されなければならない (ARM ARM, Data Abort exceptions 節)。特許側も、エミュレーション用 ARM コードフラグメント実行中のデータアボートは既存の ARM 機構で処理されるとする (US7089539B2, FIG.13 解説) | **一致 (アーキテクチャ要件として)**。ただしこれは「正しく書かれた OS のアボートハンドラ」の下での話であり、本プラットフォームの WinCE が Jazelle 状態のアボートをそのように処理する保証はない (実測のハングがそれを示す)。文献と実測の差は OS 側に帰属する | 本プラットフォームでは切り分け不能のままが妥当 (誘発 = ハング級。再挑戦の利益なし) |
| プリフェッチアボート時の扱い | 未確定 [仕様書 §8] | ARM ARM: LR_abt−4 がアボートした命令の先頭を指すこと。複数バイト命令がページを跨ぐ場合の扱いは subarchitecture defined だが、プリフェッチアボートで処理する場合は LR_abt−4 がそのバイトコードの先頭バイトを指さなければならない。IFAR がない実装向けに「両ページを順にマップして再試行する」OS 側手順まで提示されている (ARM ARM, Prefetch Abort exceptions 節)。機構の詳細は §3 の +0x414 行 (特許) を参照 | **補強**。+0x414 ハンドラ説と ARM ARM の OS 向け規定は矛盾しない (前者は EJVM 内の処理、後者は OS の例外処理で、層が違う) | +0x414 行と同一 (高リスク) |
| プリエンプション (割込み) 時の扱い | カーネルに Jazelle 文脈保存はなく、実挙動は未確定 [仕様書 §8] | ARM ARM: IRQ/FIQ で中断される時点で、HW は (a) バイトコード境界に到達している、(b) 処理列が冪等、(c) HW/EJVM ハンドラによる是正、のいずれかを保証しなければならない。LR は次/現在/中断されたバイトコードのアドレス+4 のいずれか (ARM ARM, Interrupts 節)。SVC/SMC は Jazelle 状態では取られず、ソフトウェアハンドラへ退出してから実行される (同) | **一致 (要件の明文)**。本プラットフォームでの実挙動 (WinCE の割込み処理がこの要件を満たすか) は文献では分からない | 実機では割込みタイミングを制御できず、切り分けは事実上不能のまま |

## 6. 見つからなかった事項 (無いことを埋めない)

- +0x408 の名前・用途・発火条件を与える記述: ARM 文書、特許2件、Hackspire、jzvm、libjz のいずれにも**見つからなかった**。
- +0x418 / +0x41C の用途: **見つからなかった** (存在の示唆は libjz の構造体のみ)。
- impdep1/impdep2 に対する Jazelle の固定バインディングの**内容**: 特許は存在を示すのみで内容は**見つからなかった**。
- JCOTTR の操作コード 0x0–0x9 がそれぞれどの操作 (ロード/ストア/演算等) に対応するかの表: A9/A5 TRM はコード範囲だけを示し、対応表は**見つからなかった** (DDI 0225 側と推定される)。
- ARM926EJ-S で JCOTTR を使った第三者の実機記録: **見つからなかった**。
- r8 の役割を確定させる記述: Hackspire は「constant pool? (haven't checked)」、libjz は `MOV r8, #0 ; Debug const ptr???` と、いずれも未確認のまま。Maemo リストでも定数プールポインタは「??」扱い (https://www.mail-archive.com/maemo-developers@maemo.org/msg10736.html )。**新しい裏付けは見つからなかった** (我々の「HW は r8 を書かない・依存しない」という実測以上のものは文献にない)。

## 7. 実機ライン (CAMPAIGN-JU.md) へ渡す仮説リスト (優先度順)

1. **[最優先・低〜中リスク] impdep1 (0xFE) と impdep2 (0xFF) を分けて直接イメージで測る。** 根拠: JVM 仕様が impdep2 をハードウェア向けトラップと定義し、ARM 特許が両者に Jazelle の固定バインディングの存在を明言し、jzvm が 0xFE=ハンドラ期待 / 0xFF=SIGTRAP 仮説と扱い分けている。期待分岐: FE が path=3 なら jzvm と一致して分類表が 255/256 に進む。FF は結果がプロセス例外級になる可能性を前提に、**単独ケース・マーカー flush・最後尾**で実行すること。
2. **[高優先・解釈の更新] 0xCB–0xFD の確定を「変換表未設定時のデフォルト挙動」として記録し直す。** 実測自体は jzvm の実働テストと一致して堅い。ただし ARM の用語では configurable であり、「本当に未定義なのか」への答えは「未定義ではなく、未設定」になる。
3. **[最高リスク・単独実施] JCOTTR (c4) 書込みの可否を1回だけ試す。** 通れば 0xCB–0xFD の再分類 (変換設定→ハード実行化) という大きな未開地が開く。通らなければ (未定義命令例外) JCOTTR はこの個体/この権限では使えないと確定する。A9 TRM の「特権専用」記述と本プラットフォームの再起動実績から、**再起動を許容する単独パッケージ・子プロセス隔離でのみ**実施し、他の電池と絶対に混ぜないこと。JIDR の TrTbleSz=4 は「エントリ数4」の仮説として、設定を試す件数の上限の目安になる。
4. **[高リスク・機構確定価値あり] +0x414 のページ跨ぎプリフェッチアボート誘発。** 特許の機構 (オペランドが次ページでアボート → アボート抑制 → 専用ハンドラでエミュレーション) が本個体でも成立するかを見る。成立すれば +0x414 の割当てと発火条件が同時に確定する。配置制御とハング耐性 (子プロセス＋マーカー) が前提。
5. **[低優先] +0x40C の CPSR J ビット経由説。** 文献上の経路は示せたが、ユーザモード WinCE から J ビットを立てる手段がなく、実機切り分けはほぼ不能。仮説として記録に留め、専用電池は組まない。
6. **[据え置き] +0x408 / +0x418 / +0x41C、r8、データアボート復帰、プリエンプション。** 文献側から新しい発火条件・裏付けは得られなかった。現行方針 (記録スタブの武装、r8 は前提にしない、アボート誘発はしない) の継続が妥当。

---

### 出典一覧

- ARM Architecture Reference Manual ARMv7-A and ARMv7-R edition (DDI 0406), "Jazelle direct bytecode execution" — https://developer.arm.com/documentation/ddi0406/b/System-Level-Architecture/The-System-Level-Programmers--Model/Execution-environment-support/Jazelle-direct-bytecode-execution
- Cortex-A9 Technical Reference Manual r4p1 (DDI 0388 / 100511), JCOTTR 節・JMCR 節・JIDR 節 — https://developer.arm.com/documentation/100511/latest/jazelle-dbx-registers/cp14-jazelle-register-descriptions/jazelle-configurable-opcode-translation-table-register
- Cortex-A5 MPCore Technical Reference Manual r0p1 (DDI 0434), CP14 Jazelle レジスタ要約・JCOTTR 節 — https://developer.arm.com/documentation/ddi0434/c/non-debug-use-of-cp14/cp14-jazelle-register-summary?lang=en
- Cortex-A5 Technical Reference Manual r0p1 (DDI 0433), JIDR 節 — https://support.arm.com/documentation/ddi0433/c/non-debug-use-of-cp14/cp14-jazelle-register-descriptions/jazelle-identity-and-miscellaneous-functions-register
- Cortex-A5 Software Developers Errata Notice, ARM-EPM-025157 (errata 730105) — https://documentation-service.arm.com/static/5fa29f76b209f547eebd3605?token=
- ARM1176JZF-S Technical Reference Manual r0p7 (DDI 0301), "Java bytecodes" — https://developer.arm.com/documentation/ddi0301/h/ch01s04s03
- US7089539B2 / US 2004/0015896 A1, "Program instruction interpretation" (Dornan & Rose) — http://www.retrosearch.org/browse?url=https://patents.google.com/patent/US7089539B2/en ／ PDF: https://patentimages.storage.googleapis.com/81/ec/a8/fecb534436e1a0/US20040015896A1.pdf
- US6907515B2, "Configuration control within data processing systems" (Seal & Dornan) — https://waps.l3s.uni-hannover.de/live/https://patents.google.com/patent/US6907515B2/en
- The Java Virtual Machine Specification, §6.2 Reserved Opcodes — https://docs.oracle.com/javase/specs/jvms/se7/html/jvms-6.html
- Hackspire, "Jazelle" — https://www.hackspire.org/Jazelle/
- neuschaefer/jzvm (src/exec/arm.rs, tests/exec/opcodes.rs, docs/NOTES.md) — https://codeberg.org/neuschaefer/jzvm
- SonoSooS/libjz (src/jz.h, src/jz.c, data/jz.S) — https://github.com/SonoSooS/libjz
- Embedded.com, "Use ARM DBX hardware extensions to accelerate Java in space-constrained embedded apps" (ARM 執筆記事) — https://www.embedded.com/use-arm-dbx-hardware-extensions-to-accelerate-java-in-space-constrained-embedded-apps/
- Maemo developers mailing list, "Java acceleration/Jazelle" スレッド (2006–2007) — https://www.mail-archive.com/maemo-developers@maemo.org/msg10736.html 、 https://www.mail-archive.com/maemo-developers@maemo.org/msg11121.html
- QEMU trivial Jazelle 実装パッチ投稿 (JIDR/JOSCR/JMCR の最小構成の整理として参照) — https://lists.gnu.org/archive/html/qemu-arm/2016-11/msg00017.html
