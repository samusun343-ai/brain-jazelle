/* jz_extra_cases.h -- JzExtra v1 ケース表 (手書き。生成器は使わない)
 *
 * 各ケースは子プロセス 1 回の進入で完結する。列 (seq) はバイトコード
 * バッファ先頭にそのまま置かれ、残りは ireturn (0xAC) で満たされる。
 *
 * フィールド:
 *   id          summary / result で使うケース識別子
 *   target_op   分類の対象バイトコード。進入先 idx がこれと一致すれば
 *               HANDLER、256-263 なら SPECIAL、172 なら HW、それ以外は
 *               OTHER (JzSweep と同一の分類定義)
 *   array_kind  子が用意する配列オブジェクトの種類:
 *               0 = 標準 int 配列 (word0=0, word1=長さ4, word2..5=10,20,30,40)
 *                   E4a v3 で確定したレイアウト
 *               1 = 型判定用配列 (word0=0, word1=長さ16,
 *                   word2..5 = 0x11223344, 0x55667788, 0x99AABBCC, 0xDDEEFF00)
 *                   メモリバイト列 (LE): 44 33 22 11 | 88 77 66 55 |
 *                                       CC BB AA 99 | 00 FF EE DD
 *               2 = 負長さ int 配列 (word0=0, word1=0xFFFFFFFC (-4),
 *                   word2..5=10,20,30,40)
 *               3 = 参照用配列 (word0=0, word1=長さ4,
 *                   word2=配列自身, word3=バイトコード領域,
 *                   word4=ローカル領域, word5=0) 実行時にアドレスを埋める
 *   local0_null 1 のとき local0 (= aload_0 が積む値) を 0 (null) にする
 *   fp1         1 のとき JMCR=0x60000001 (JE=1, AP=1, FP=bit30=1)。
 *               0 のとき従来の JMCR=0x20000001 (FP=0)
 *   regdump     1 のとき記録した全ヒットのレジスタブロックを結果
 *               ファイルへ結果行に続けて書き、親が summary へ集約する
 *   seq/seq_len バイトコード列 (対象バイトコードを含む完全な列)
 */
typedef struct {
    const char *id;
    unsigned char target_op;
    unsigned char array_kind;
    unsigned char local0_null;
    unsigned char fp1;
    unsigned char regdump;
    unsigned char seq[20];
    unsigned char seq_len;
} ExtraCase;

#define XN 44
static const ExtraCase g_extra_cases[XN] = {
    /* 0: ウォームアップ (+0x410 吸収とハーネス健全性確認。JzSweep 踏襲) */
    { "warmup_nop",        0x00, 0, 0, 0, 0, { 0x00 }, 1 },
    /* ---- 項目1: ゼロ除算 (正常系を対照に含む) ---- */
    /* 42 / 0 */  { "idiv_zero", 0x6C, 0, 0, 0, 1, { 0x10, 0x2A, 0x03, 0x6C }, 4 },
    /* 42 / 3 = 14 */ { "idiv_norm", 0x6C, 0, 0, 0, 1, { 0x10, 0x2A, 0x06, 0x6C }, 4 },
    /* 47 % 0 */  { "irem_zero", 0x70, 0, 0, 0, 0, { 0x10, 0x2F, 0x03, 0x70 }, 4 },
    /* 47 % 3 = 2 */ { "irem_norm", 0x70, 0, 0, 0, 0, { 0x10, 0x2F, 0x06, 0x70 }, 4 },
    /* long 42 / 0 (long は word 対: 低位, 高位の順に積む) */
    { "ldiv_zero", 0x6D, 0, 0, 0, 0, { 0x10, 0x2A, 0x03, 0x03, 0x03, 0x6D }, 6 },
    /* long 42 / 3 = 14 */
    { "ldiv_norm", 0x6D, 0, 0, 0, 0, { 0x10, 0x2A, 0x03, 0x06, 0x03, 0x6D }, 6 },
    /* long 47 % 0 */
    { "lrem_zero", 0x71, 0, 0, 0, 0, { 0x10, 0x2F, 0x03, 0x03, 0x03, 0x71 }, 6 },
    /* long 47 % 3 = 2 */
    { "lrem_norm", 0x71, 0, 0, 0, 0, { 0x10, 0x2F, 0x03, 0x06, 0x03, 0x71 }, 6 },
    /* ---- 項目2: 配列まわり ---- */
    /* arraylength を null で (local0=0)。+0x400 へ入るかを見る */
    { "arraylength_null",  0xBE, 0, 1, 0, 1, { 0x2A, 0xBE }, 2 },
    /* arraylength 正常系: 返り値 4 が ireturn 時 r0 / スタックに残るはず */
    { "arraylength_norm",  0xBE, 0, 0, 0, 0, { 0x2A, 0xBE }, 2 },
    /* 型判定用配列での iaload (基準: word 単位オフセットの再確認) */
    { "iaload_typed_0",    0x2E, 1, 0, 0, 0, { 0x2A, 0x03, 0x2E }, 3 },
    { "iaload_typed_1",    0x2E, 1, 0, 0, 0, { 0x2A, 0x04, 0x2E }, 3 },
    /* baload: バイトオフセットと符号拡張を見る (idx4 のバイトは 0x88) */
    { "baload_0",          0x33, 1, 0, 0, 0, { 0x2A, 0x03, 0x33 }, 3 },
    { "baload_1",          0x33, 1, 0, 0, 0, { 0x2A, 0x04, 0x33 }, 3 },
    { "baload_4",          0x33, 1, 0, 0, 0, { 0x2A, 0x07, 0x33 }, 3 },
    /* caload: 半ワードオフセット (idx*2 か idx*4 か) を見る */
    { "caload_0",          0x34, 1, 0, 0, 0, { 0x2A, 0x03, 0x34 }, 3 },
    { "caload_1",          0x34, 1, 0, 0, 0, { 0x2A, 0x04, 0x34 }, 3 },
    { "caload_3",          0x34, 1, 0, 0, 0, { 0x2A, 0x06, 0x34 }, 3 },
    /* saload: 半ワード + 符号拡張 (idx6 の半ワードは 0xFF00) */
    { "saload_2",          0x35, 1, 0, 0, 0, { 0x2A, 0x05, 0x35 }, 3 },
    { "saload_6",          0x35, 1, 0, 0, 0, { 0x2A, 0x10, 0x06, 0x35 }, 4 },
    /* laload / daload: 8 バイト要素のオフセットと word 順を見る */
    { "laload_0",          0x2F, 1, 0, 0, 0, { 0x2A, 0x03, 0x2F }, 3 },
    { "laload_1",          0x2F, 1, 0, 0, 0, { 0x2A, 0x04, 0x2F }, 3 },
    /* faload: ワード要素のオフセットを見る (値はビットパターンとして記録) */
    { "faload_0",          0x30, 1, 0, 0, 0, { 0x2A, 0x03, 0x30 }, 3 },
    { "faload_1",          0x30, 1, 0, 0, 0, { 0x2A, 0x04, 0x30 }, 3 },
    { "daload_0",          0x31, 1, 0, 0, 0, { 0x2A, 0x03, 0x31 }, 3 },
    { "daload_1",          0x31, 1, 0, 0, 0, { 0x2A, 0x04, 0x31 }, 3 },
    /* aaload: 参照用配列 (要素は実アドレス)。ロードのみで参照解決はしない */
    { "aaload_0",          0x32, 3, 0, 0, 0, { 0x2A, 0x03, 0x32 }, 3 },
    { "aaload_1",          0x32, 3, 0, 0, 0, { 0x2A, 0x04, 0x32 }, 3 },
    /* 負の長さ: arraylength の返り値と iaload の範囲検査の挙動。
       インデックスは 0 と 3 のみ。検査を通過しても要素アドレスは
       配列バッファ (256 バイト) の内側 (word2 / word5) に収まる */
    { "neglen_arraylength", 0xBE, 2, 0, 0, 0, { 0x2A, 0xBE }, 2 },
    { "neglen_iaload_0",   0x2E, 2, 0, 0, 0, { 0x2A, 0x03, 0x2E }, 3 },
    { "neglen_iaload_3",   0x2E, 2, 0, 0, 0, { 0x2A, 0x06, 0x2E }, 3 },
    /* ---- 項目3: JMCR FP=1 (0x60000001) スポットチェック ----
       FP=0 の全域マップ (reports/sweep-full-map.md) との比較用。
       FP 系代表 + 整数系代表 + 制御 (nop) */
    { "fadd_fp1",          0x62, 0, 0, 1, 0, { 0x04, 0x05, 0x62 }, 3 },
    { "fdiv_fp1",          0x6E, 0, 0, 1, 0, { 0x04, 0x05, 0x6E }, 3 },
    { "i2f_fp1",           0x86, 0, 0, 1, 0, { 0x04, 0x86 }, 2 },
    { "fcmpl_fp1",         0x95, 0, 0, 1, 0, { 0x04, 0x05, 0x95 }, 3 },
    { "dadd_fp1",          0x63, 0, 0, 1, 0, { 0x04, 0x04, 0x04, 0x04, 0x63 }, 5 },
    { "iadd_fp1",          0x60, 0, 0, 1, 0, { 0x04, 0x05, 0x60 }, 3 },
    { "iaload_fp1",        0x2E, 0, 0, 1, 0, { 0x2A, 0x03, 0x2E }, 3 },
    { "nop_fp1",           0x00, 0, 0, 1, 0, { 0x00 }, 1 },
    /* ---- 項目4: ハンドラ配送時レジスタ記録 (regdump) ---- */
    { "reg_fadd",          0x62, 0, 0, 0, 1, { 0x04, 0x05, 0x62 }, 3 },
    { "reg_getfield",      0xB4, 0, 0, 0, 1, { 0x2A, 0xB4, 0x00, 0x00 }, 4 },
    { "reg_invokevirtual", 0xB6, 0, 0, 0, 1, { 0x2A, 0xB6, 0x00, 0x00 }, 4 },
    /* tableswitch: iconst_1; tableswitch (整列込み)。low=0, high=0 で
       値 1 は default へ。全オフセットは命令アドレス (位置1) 基準で
       着地点 (位置200) 向き = 199 */
    { "reg_tableswitch",   0xAA, 0, 0, 0, 1,
      { 0x04, 0xAA, 0x00, 0x00,
        0x00, 0x00, 0x00, 0xC7,
        0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0xC7 }, 20 },
};
