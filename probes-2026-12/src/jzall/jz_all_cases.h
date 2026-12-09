/* jz_all_cases.h -- JzAll v1 追加ケース表 (手書き。スイープ 512 件とは別枠)
 *
 * 各ケースは子プロセス 1 回で完結する。列 (seq) はバイトコード
 * バッファ先頭にそのまま置かれ、残りは ireturn (0xAC) で満たされる。
 * 基盤は JzExtra v1 のケース表 (jz_extra_cases.h) で、JzAll では
 * 次を追加した: 除算オーバーフロー、iaload/aastore の null/範囲外、
 * 各型ロードの null/範囲外、caload の判別用高値ケース、長さ 0 の
 * 配列、負のインデックス、全ストア型の書込みレイアウト、
 * CP14 アクセス (kind=1)、書込み順序、起動直後チェック。
 * JzExtra の FP=1 スポットチェックと regdump 代表ケースは、JzAll
 * では FP=1 全域スイープと「全ケース HIT ブロック記録」に吸収
 * されるため、この表には含めない。
 *
 * フィールド:
 *   id          summary / result で使うケース識別子
 *   kind        0 = 通常の Jazelle 進入ケース
 *               1 = CP14 アクセスケース (cp14_op で内容を指定)
 *   target_op   分類の対象バイトコード (JzSweep と同一の分類定義)
 *   array_kind  0 = 標準 int 配列 (word0=0, word1=長さ4, word2..5=10,20,30,40)
 *               1 = 型判定用配列 (word0=0, word1=長さ16,
 *                   word2..5 = 0x11223344, 0x55667788, 0x99AABBCC, 0xDDEEFF00)
 *                   メモリバイト列 (LE): 44 33 22 11 | 88 77 66 55 |
 *                                       CC BB AA 99 | 00 FF EE DD
 *               2 = 負長さ int 配列 (word0=0, word1=0xFFFFFFFC (-4),
 *                   word2..5=10,20,30,40)
 *               3 = 参照用配列 (word0=0, word1=長さ4,
 *                   word2=配列自身, word3=バイトコード領域,
 *                   word4=ローカル領域, word5=0) 実行時にアドレスを埋める
 *               4 = 長さ 0 の配列 (word0=0, word1=0,
 *                   word2..5 は型判定用と同じパターン)
 *   local0_null 1 のとき local0 (= aload_0 が積む値) を 0 (null) にする
 *   order       1 のとき設定書込みを JMCR -> JPR の順にする
 *               (0 は標準の JPR -> JMCR)
 *   regdump     1 のとき記録した全ヒットのレジスタブロックを結果
 *               ファイルへ結果行に続けて書き、親が summary へ集約する
 *   dump_array  1 のとき実行後の配列バッファ先頭 16 ワードを
 *               ARRAY 行として結果ファイルへ書き足す (ストア系の
 *               書込み先レイアウト判定用)
 *   cp14_op     kind=1 のとき: 0=JIDR 読取り (対照、成功が既知)
 *               1=JMCR 読取り (事前に JMCR=0x20000001 を書く)
 *               2=JPR 読取り (事前に JPR=0x1200 を書く)
 *               3=JOSCR 読取り
 *               4=JOSCR へ 0 を書込み、その後 seq で通常進入する
 *   seq/seq_len バイトコード列 (対象バイトコードを含む完全な列)
 */
typedef struct {
    const char *id;
    unsigned char kind;
    unsigned char target_op;
    unsigned char array_kind;
    unsigned char local0_null;
    unsigned char order;
    unsigned char regdump;
    unsigned char dump_array;
    unsigned char cp14_op;
    unsigned char seq[24];
    unsigned char seq_len;
} AllCase;

#define XN 75
static const AllCase g_all_cases[XN] = {
    /* ---- 起動直後チェック (計画の先頭。親が最初に起動する 2 件) ----
       どちらも新規子プロセスでの初回進入。結果行の cv410= が
       「そのプロセスの初回進入で +0x410 を踏んだか」を示す。
       電源投入直後に実行すれば、電源サイクルを跨いだ CV の状態が
       1 件目と 2 件目の対比で分かる。JIDR は detail に記録される */
    { "startup_first_entry",  0, 0x00, 0, 0, 0, 0, 0, 0, { 0x00 }, 1 },
    { "startup_second_entry", 0, 0x00, 0, 0, 0, 0, 0, 0, { 0x00 }, 1 },
    /* ---- 除算: ゼロ除算 (JzExtra 踏襲、正常系が対照) ---- */
    /* 42 / 0 */  { "idiv_zero", 0, 0x6C, 0, 0, 0, 1, 0, 0, { 0x10, 0x2A, 0x03, 0x6C }, 4 },
    /* 42 / 3 */  { "idiv_norm", 0, 0x6C, 0, 0, 0, 1, 0, 0, { 0x10, 0x2A, 0x06, 0x6C }, 4 },
    /* 47 % 0 */  { "irem_zero", 0, 0x70, 0, 0, 0, 0, 0, 0, { 0x10, 0x2F, 0x03, 0x70 }, 4 },
    /* 47 % 3 */  { "irem_norm", 0, 0x70, 0, 0, 0, 0, 0, 0, { 0x10, 0x2F, 0x06, 0x70 }, 4 },
    { "ldiv_zero", 0, 0x6D, 0, 0, 0, 0, 0, 0, { 0x10, 0x2A, 0x03, 0x03, 0x03, 0x6D }, 6 },
    { "ldiv_norm", 0, 0x6D, 0, 0, 0, 0, 0, 0, { 0x10, 0x2A, 0x03, 0x06, 0x03, 0x6D }, 6 },
    { "lrem_zero", 0, 0x71, 0, 0, 0, 0, 0, 0, { 0x10, 0x2F, 0x03, 0x03, 0x03, 0x71 }, 6 },
    { "lrem_norm", 0, 0x71, 0, 0, 0, 0, 0, 0, { 0x10, 0x2F, 0x03, 0x06, 0x03, 0x71 }, 6 },
    /* ---- 除算オーバーフロー (新規) ----
       INT_MIN は iconst_m1 << 31、LONG_MIN は (long)-1 << 63 で作る */
    /* INT_MIN / -1 */ { "idiv_ovf", 0, 0x6C, 0, 0, 0, 1, 0, 0,
      { 0x02, 0x10, 0x1F, 0x78, 0x02, 0x6C }, 6 },
    /* INT_MIN % -1 */ { "irem_ovf", 0, 0x70, 0, 0, 0, 1, 0, 0,
      { 0x02, 0x10, 0x1F, 0x78, 0x02, 0x70 }, 6 },
    /* LONG_MIN / -1 */ { "ldiv_ovf", 0, 0x6D, 0, 0, 0, 1, 0, 0,
      { 0x02, 0x85, 0x10, 0x3F, 0x79, 0x02, 0x85, 0x6D }, 8 },
    /* LONG_MIN % -1 */ { "lrem_ovf", 0, 0x71, 0, 0, 0, 1, 0, 0,
      { 0x02, 0x85, 0x10, 0x3F, 0x79, 0x02, 0x85, 0x71 }, 8 },
    /* ---- 専用エントリ・例外条件 (全件 regdump: 項目9 の横断記録) ---- */
    /* arraylength の null (local0=0) */
    { "arraylength_null", 0, 0xBE, 0, 1, 0, 1, 0, 0, { 0x2A, 0xBE }, 2 },
    /* iaload の null / 範囲外 (範囲外は長さ4の配列に idx 9) */
    { "iaload_null", 0, 0x2E, 0, 0, 0, 1, 0, 0, { 0x01, 0x03, 0x2E }, 3 },
    { "iaload_oob",  0, 0x2E, 0, 0, 0, 1, 0, 0, { 0x2A, 0x10, 0x09, 0x2E }, 4 },
    /* aastore の null / 範囲外 (aastore はハンドラ配送 opcode。
       ハード側の事前検査があるかを見る) */
    { "aastore_null", 0, 0x53, 0, 0, 0, 1, 0, 0, { 0x01, 0x03, 0x2A, 0x53 }, 4 },
    { "aastore_oob",  0, 0x53, 3, 0, 0, 1, 0, 0, { 0x2A, 0x10, 0x09, 0x2A, 0x53 }, 5 },
    /* 各型ロードの null (aconst_null, iconst_0, xaload) */
    { "baload_null", 0, 0x33, 0, 0, 0, 1, 0, 0, { 0x01, 0x03, 0x33 }, 3 },
    { "caload_null", 0, 0x34, 0, 0, 0, 1, 0, 0, { 0x01, 0x03, 0x34 }, 3 },
    { "saload_null", 0, 0x35, 0, 0, 0, 1, 0, 0, { 0x01, 0x03, 0x35 }, 3 },
    { "laload_null", 0, 0x2F, 0, 0, 0, 1, 0, 0, { 0x01, 0x03, 0x2F }, 3 },
    { "faload_null", 0, 0x30, 0, 0, 0, 1, 0, 0, { 0x01, 0x03, 0x30 }, 3 },
    { "daload_null", 0, 0x31, 0, 0, 0, 1, 0, 0, { 0x01, 0x03, 0x31 }, 3 },
    { "aaload_null", 0, 0x32, 0, 0, 0, 1, 0, 0, { 0x01, 0x03, 0x32 }, 3 },
    /* 各型ロードの範囲外 (長さ4の標準配列に idx 9。範囲検査を
       通過しても要素アドレスは配列バッファ 256 バイトの内側) */
    { "baload_oob", 0, 0x33, 0, 0, 0, 1, 0, 0, { 0x2A, 0x10, 0x09, 0x33 }, 4 },
    { "caload_oob", 0, 0x34, 0, 0, 0, 1, 0, 0, { 0x2A, 0x10, 0x09, 0x34 }, 4 },
    { "saload_oob", 0, 0x35, 0, 0, 0, 1, 0, 0, { 0x2A, 0x10, 0x09, 0x35 }, 4 },
    { "laload_oob", 0, 0x2F, 0, 0, 0, 1, 0, 0, { 0x2A, 0x10, 0x09, 0x2F }, 4 },
    { "faload_oob", 0, 0x30, 0, 0, 0, 1, 0, 0, { 0x2A, 0x10, 0x09, 0x30 }, 4 },
    { "daload_oob", 0, 0x31, 0, 0, 0, 1, 0, 0, { 0x2A, 0x10, 0x09, 0x31 }, 4 },
    { "aaload_oob", 0, 0x32, 0, 0, 0, 1, 0, 0, { 0x2A, 0x10, 0x09, 0x32 }, 4 },
    /* ---- 配列レイアウト: ロード系 (JzExtra 踏襲 + caload 判別追加) ---- */
    { "arraylength_norm",  0, 0xBE, 0, 0, 0, 0, 0, 0, { 0x2A, 0xBE }, 2 },
    { "iaload_typed_0",    0, 0x2E, 1, 0, 0, 0, 0, 0, { 0x2A, 0x03, 0x2E }, 3 },
    { "iaload_typed_1",    0, 0x2E, 1, 0, 0, 0, 0, 0, { 0x2A, 0x04, 0x2E }, 3 },
    { "baload_0",          0, 0x33, 1, 0, 0, 0, 0, 0, { 0x2A, 0x03, 0x33 }, 3 },
    { "baload_1",          0, 0x33, 1, 0, 0, 0, 0, 0, { 0x2A, 0x04, 0x33 }, 3 },
    { "baload_4",          0, 0x33, 1, 0, 0, 0, 0, 0, { 0x2A, 0x07, 0x33 }, 3 },
    { "caload_0",          0, 0x34, 1, 0, 0, 0, 0, 0, { 0x2A, 0x03, 0x34 }, 3 },
    { "caload_1",          0, 0x34, 1, 0, 0, 0, 0, 0, { 0x2A, 0x04, 0x34 }, 3 },
    { "caload_3",          0, 0x34, 1, 0, 0, 0, 0, 0, { 0x2A, 0x06, 0x34 }, 3 },
    /* caload の拡張方式の判別用 (新規): 半ワードが 0x8000 以上。
       idx5 = 0x99AA、idx7 = 0xDDEE。ゼロ拡張なら 0x000099AA /
       0x0000DDEE、符号拡張なら 0xFFFF99AA / 0xFFFFDDEE */
    { "caload_5",          0, 0x34, 1, 0, 0, 0, 0, 0, { 0x2A, 0x08, 0x34 }, 3 },
    { "caload_7",          0, 0x34, 1, 0, 0, 0, 0, 0, { 0x2A, 0x10, 0x07, 0x34 }, 4 },
    { "saload_2",          0, 0x35, 1, 0, 0, 0, 0, 0, { 0x2A, 0x05, 0x35 }, 3 },
    { "saload_6",          0, 0x35, 1, 0, 0, 0, 0, 0, { 0x2A, 0x10, 0x06, 0x35 }, 4 },
    { "laload_0",          0, 0x2F, 1, 0, 0, 0, 0, 0, { 0x2A, 0x03, 0x2F }, 3 },
    { "laload_1",          0, 0x2F, 1, 0, 0, 0, 0, 0, { 0x2A, 0x04, 0x2F }, 3 },
    { "faload_0",          0, 0x30, 1, 0, 0, 0, 0, 0, { 0x2A, 0x03, 0x30 }, 3 },
    { "faload_1",          0, 0x30, 1, 0, 0, 0, 0, 0, { 0x2A, 0x04, 0x30 }, 3 },
    { "daload_0",          0, 0x31, 1, 0, 0, 0, 0, 0, { 0x2A, 0x03, 0x31 }, 3 },
    { "daload_1",          0, 0x31, 1, 0, 0, 0, 0, 0, { 0x2A, 0x04, 0x31 }, 3 },
    { "aaload_0",          0, 0x32, 3, 0, 0, 0, 0, 0, { 0x2A, 0x03, 0x32 }, 3 },
    { "aaload_1",          0, 0x32, 3, 0, 0, 0, 0, 0, { 0x2A, 0x04, 0x32 }, 3 },
    /* 負の長さ (JzExtra 踏襲) */
    { "neglen_arraylength", 0, 0xBE, 2, 0, 0, 0, 0, 0, { 0x2A, 0xBE }, 2 },
    { "neglen_iaload_0",   0, 0x2E, 2, 0, 0, 0, 0, 0, { 0x2A, 0x03, 0x2E }, 3 },
    { "neglen_iaload_3",   0, 0x2E, 2, 0, 0, 0, 0, 0, { 0x2A, 0x06, 0x2E }, 3 },
    /* 長さ 0 の配列 (新規) */
    { "arraylength_zero",  0, 0xBE, 4, 0, 0, 0, 0, 0, { 0x2A, 0xBE }, 2 },
    { "iaload_zerolen",    0, 0x2E, 4, 0, 0, 1, 0, 0, { 0x2A, 0x03, 0x2E }, 3 },
    /* 負のインデックス (新規)。符号付き検査なら +0x404、検査を
       通過しても要素アドレスは配列バッファの内側 (word1 / 先頭付近) */
    { "iaload_negidx",     0, 0x2E, 0, 0, 0, 1, 0, 0, { 0x2A, 0x10, 0xFF, 0x2E }, 4 },
    { "baload_negidx",     0, 0x33, 0, 0, 0, 1, 0, 0, { 0x2A, 0x10, 0xFF, 0x33 }, 4 },
    /* ---- 配列レイアウト: ストア系 (新規。全件 dump_array) ----
       型判定用配列 (word2..5 = 11223344 55667788 99AABBCC DDEEFF00、
       長さ16) に対して書き込み、実行後のメモリ像で書込み先を見る */
    /* idx1 へ int 42: word3 が 0x0000002A になるはず */
    { "iastore_idx1", 0, 0x4F, 1, 0, 0, 0, 1, 0, { 0x2A, 0x04, 0x10, 0x2A, 0x4F }, 5 },
    /* idx1 へ long 42: word3=42, word4=0 になるはず */
    { "lastore_idx1", 0, 0x50, 1, 0, 0, 0, 1, 0, { 0x2A, 0x04, 0x10, 0x2A, 0x85, 0x50 }, 6 },
    /* idx4 へ byte 0x42: データ先頭+4 バイト = word3 の最下位バイト。
       word3 が 0x55667742 になるはず */
    { "bastore_idx4", 0, 0x54, 1, 0, 0, 0, 1, 0, { 0x2A, 0x07, 0x10, 0x42, 0x54 }, 5 },
    /* idx1 へ char 0xBEEF: 半ワード idx1 = word2 の上位半分。
       word2 が 0xBEEF3344 になるはず */
    { "castore_idx1", 0, 0x55, 1, 0, 0, 0, 1, 0, { 0x2A, 0x04, 0x11, 0xBE, 0xEF, 0x55 }, 6 },
    /* idx1 へ short 0xBEEF: castore と同じ位置のはず */
    { "sastore_idx1", 0, 0x56, 1, 0, 0, 0, 1, 0, { 0x2A, 0x04, 0x11, 0xBE, 0xEF, 0x56 }, 6 },
    /* idx1 へ float 1.0 (0x3F800000): word3 が 0x3F800000 になるはず */
    { "fastore_idx1", 0, 0x51, 1, 0, 0, 0, 1, 0, { 0x2A, 0x04, 0x0C, 0x51 }, 4 },
    /* idx1 へ double 0.0: word4/word5 が 0 になるはず */
    { "dastore_idx1", 0, 0x52, 1, 0, 0, 0, 1, 0, { 0x2A, 0x04, 0x0E, 0x52 }, 4 },
    /* ---- CP14 ユーザーモードアクセス (kind=1) ---- */
    { "cp14_read_jidr",  1, 0x00, 0, 0, 0, 0, 0, 0, { 0 }, 0 },
    { "cp14_read_jmcr",  1, 0x00, 0, 0, 0, 0, 0, 1, { 0 }, 0 },
    { "cp14_read_jpr",   1, 0x00, 0, 0, 0, 0, 0, 2, { 0 }, 0 },
    { "cp14_read_joscr", 1, 0x00, 0, 0, 0, 0, 0, 3, { 0 }, 0 },
    /* JOSCR へ 0 を書いた後、通常進入 (nop) まで到達するかを見る。
       書込みで例外になれば子は例外コードで終了し親が FAULT を記録。
       到達すれば結果行の cv410= で CV が消えたかどうかも分かる */
    { "cp14_write_joscr", 1, 0x00, 0, 0, 0, 0, 0, 4, { 0x00 }, 1 },
    /* ---- 書込み順序 ---- */
    { "order_std_jpr_jmcr", 0, 0x00, 0, 0, 0, 0, 0, 0, { 0x00 }, 1 },
    { "order_rev_jmcr_jpr", 0, 0x00, 0, 0, 1, 0, 0, 0, { 0x00 }, 1 },
};
