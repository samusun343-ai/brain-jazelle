/* jz_extra_cases.h -- JzCvCheck v1 ケース表 (JzExtra と共有する
 * probe_jzextra.c が読むケース表の差し替え版。構造体定義は
 * src/jzextra/jz_extra_cases.h と同一)
 *
 * 目的は 1 点だけ: 「電源を切って入れ直した直後の初回進入で
 * +0x410 (Configuration Invalid, idx 260) を踏むか」。
 * nop (0x00) を 2 回 (別々の子プロセスで) 実行する。
 *   cv_run1_first_entry : このアプリ起動後の最初の進入。
 *                         電源サイクル直後に実行すれば、これが
 *                         電源投入後の初回進入になる。結果行の
 *                         cv410=1 / hits に 260 があれば +0x410 が
 *                         配送されたということ。
 *   cv_run2_second_entry: 同一セッション内 2 回目の進入 (対照)。
 *                         CV が持続するなら cv410=0 になるはず。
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

#define XN 2
static const ExtraCase g_extra_cases[XN] = {
    { "cv_run1_first_entry",  0x00, 0, 0, 0, 0, { 0x00 }, 1 },
    { "cv_run2_second_entry", 0x00, 0, 0, 0, 0, { 0x00 }, 1 },
};
