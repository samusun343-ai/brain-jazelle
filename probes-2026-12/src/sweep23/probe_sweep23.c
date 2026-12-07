/* probe_sweep23.c -- JzSweep v2.3: JVM バイトコードスイープ (残り 0xFF のみ)
 * (WinCE 6.0 / ARM926EJ-S, PW-AJ2)
 *
 * v2.3 での変更 (v2.2 の実機実行で 0x00-0xFE が確定し、最後の
 * 0xFF (impdep2) だけが未測定として残った件を受けた最小版。
 * 統合判定は reports/sweep-full-map.md):
 *   0. 対象範囲を未測定の op 0xFF (1 ケース) のみに変更した。
 *      ウォームアップ (op=0x00) と合わせて全 2 ケースで、数十秒で
 *      終わる想定。ケース表・生成器・進入 asm は v2.2 とバイト同一
 *      (prep の変更は無し)。CASE 進捗行・STAGE マーカー・固定名
 *      3 ファイル方式は v2.2 をそのまま踏襲する。
 *      v2.2 実行では 0xFF の子は config 書込み直後 (BXJ 進入直前)
 *      まで到達した記録が残ったが結果行は得られず、ユーザーが
 *      画面フリーズのため手動終了した。0xFF の class / entry は
 *      未測定であり、本版で改めて測定する。
 *
 * v2.2 での変更 (v2.1 の実機実行が op=0x97 で止まった件を受けた残範囲版。
 * 判定は reports/sweep-v21-realdevice-results.md):
 *   0. 対象範囲を未確定の op 0x97-0xFF (105 ケース) のみに変更した。
 *      全 256 ケースのスタック準備監査 (同報告) で不足ケースはゼロ
 *      だったため、prep・ケース表・生成器は v2.1 と無変更 (バイト同一)。
 *      0x97 dcmpl は必要 4 スロット / prep 4 スロットで充足しており、
 *      v2 の 0x5B で起きた prep 不足の機序は 0x97 には当てはまらない。
 *      ウォームアップ (op=0x00)・CASE 進捗行・STAGE マーカー・固定名
 *      3 ファイル方式は v2.1 をそのまま踏襲する。0x97 は最初の対象
 *      ケースとして再試行される。
 *
 * v2.1 での変更 (v2 の実機実行が最初のケース op=0x5B で止まった件への
 * 対処。分析は reports/sweep-v2-failure-analysis.md):
 *   1. dup_x2 (0x5B) のスタック準備を I2 から I3 に修正した
 *      (jz_sweep_gen.py 側。dup_x2 は最低3スロット必要で、v2 の2スロット
 *      では jstack 基底の下にアクセスが届きうる設計欠陥があった)。
 *   2. 先頭にウォームアップとして v1 で実証済みの op=0x00 (nop) を
 *      1ケース実行する。+0x410 の吸収と、ハーネス全体 (config 書込み
 *      -> BXJ -> 結果書込み -> 親の記録) の健全性確認を兼ね、対象
 *      ケース固有の問題と切り分けられるようにする。ウォームアップの
 *      ケース行も summary に記録される (op=0x00 の権威ある測定は v1)。
 *   3. 親は各ケースの子を起動する前に summary へ進捗行
 *      (CASE op=0xNN ... launching) を書く。親が待ちの途中で止まって
 *      も、どのケースの実行中だったかが summary に残る。
 *   4. 子は config 書込み直後と exec_jazelle 復帰直後に、結果ファイル
 *      (固定名) へ段階マーカー (STAGE 行) を書く。子が BXJ の中で
 *      戻れなくなっても、result の内容で到達段階を区別できる。
 *      親は NORESULT の記録時に result の内容を raw= として summary
 *      に併記する。
 * 進入ハーネス・分類方法・ケース行の形式は v2 (および v1) と同一。
 *
 * v1 (probe_sweep.c) との関係: v1 は実機で op 0x00-0x5A の 91 ケースまで
 * 完了したが、子プロセスがケースごとに詳細ログ (jzsw_cNNN.txt) と
 * 結果ファイル (jzsw_rNNN.txt) を新規作成する設計 (合計 500 超ファイル)
 * のため、SD カード (exFAT) のアプリフォルダのディレクトリエントリに
 * 破損が発生して実行が止まった (reports/sweep-v1-realdevice-results.md)。
 * v2 は未実行の op 0x5B-0xFF の 165 ケースだけを対象に、ファイル数を
 * 最小化した作り直しである。v2.1 はその 0x5B-0x96 の 60 ケースまでを
 * 実機確定させた (残りは 0x97 の停止のため未確定)。v2.2 は未確定の
 * 0x97-0xFF を対象にし、0xFE まで確定させた (0xFF は結果行が得られ
 * なかった)。v2.3 は未測定の 0xFF だけを対象にする。進入ハーネス・
 * ケース定義・分類方法・ summary の行形式は v1 と同一 (各版の結果行を
 * op 順に結合して全域マップにできる)。
 *
 * ファイル最小化の設計 (v2 の要点):
 *   - ケースごとのファイルは作らない。実行全体で SD 上に新規作成する
 *     ファイルは次の 3 つだけ:
 *       jzsw_summary.txt  親が書く集約ログ (v1 と同じ名前・形式)
 *       jzsw_result.txt   子の結果 1 行。固定名を毎ケース上書き
 *       jzsw_detail.txt   子の詳細ログ。固定名を毎ケース上書き
 *   - 子の結果伝達は「固定名の単一結果ファイルを毎回上書き」方式。
 *     親は子を起動する前に結果ファイルへセンチネル ("PENDING") を
 *     書き込み、子終了後に読み取る。内容がセンチネルのまま、または
 *     op が対象ケースと一致しなければ NORESULT として記録する
 *     (前ケースの残り物を誤読しない)。
 *   - 詳細ログも固定名への上書き (ローテーション) のみ。最後に実行
 *     したケースの詳細だけが残る (summary が結果の本体)。
 *   - 既存ファイルへの上書きはディレクトリエントリを作り直さない
 *     ため、エントリの増減は実行開始時の 3 件だけに留まる。
 *
 * 目的 (ユーザーの方針変更 2026-12-07: 実機テストは1回で多数の問いを
 * まとめて測るキャンペーン方式): 最後の未測定である 0xFF (impdep2)
 * について「ハードウェア実行か / ハンドラ配送か / 専用エントリ配送か /
 * 例外か」を測定し、v1 の 0x00-0x5A、v2.1 の 0x5B-0x96、v2.2 の
 * 0x97-0xFE と合わせて Jazelle の配送マップ全域を完成させる。
 *
 * 土台は E4a v3 で実機確定した進入ハーネス (src/e4av3/):
 *   - 進入シーケンス (仕様書 §5): JIDR 確認 -> ハンドラ表構築 ->
 *     JPR=0x1200 -> JMCR=0x20000001 -> lr にバイトコードアドレス -> BXJ
 *   - ハンドラ表のエントリは生成スタブのアドレスそのもの
 *     (CPU は配送時にエントリのワードを PC にロードする、フェーズ15実測)
 *   - +0x410 (idx 260, Configuration Invalid) は asm 側で BXJ 再試行
 *   - バイトコードアドレスは lr (E2 v2 実機確定)
 *   - 配列レイアウトは v3 確定分 (word0=ダミー, word1=長さ, word2=データ)
 *   - 記録方式は E4a v2 のワード単位メモリ採取 (mem_mask / not_captured)
 *   - 例外の捕捉は BER (JIT デバッガ登録経路) に委任し、プロセス内
 *     VEH は使わない。フォルトしたケースは子の終了コードが例外コード
 *     になる (BerFault 実測) ので、親が summary に FAULT として記録する。
 *
 * 前提 (ユーザーが述べた事実, 2026-12-06): 「winceにはjazelle対応が
 * 一切ないです」。有効化と観測は全てプローブ側で完結させる。JMCR 設定
 * から BXJ までの区間にはシステムコール・スリープ・ログ書き込みを
 * 挟まない (子のメインスレッドがそのまま実行する)。
 *
 * ケース設計 (jz_sweep_gen.py が生成する jz_sweep_cases.h。v1 と同一の
 * 生成器・同一の表を使う):
 *   - v2.3 の対象は op 0xFF の 1 ケース (表自体は全 256 件を持ち、
 *     ランチャが開始位置を 0xFF に制限する。0x00-0xFE は v1 / v2.1 /
 *     v2.2 で確定済みのため再実行しない)。ケースごとに子プロセスを
 *     分け、進入は各 1 回だけ試行する (CV はプロセスを跨いで持続する
 *     ことが E2 v2 で実測済みで、+0x410 は最初のケースで asm が
 *     吸収する)。
 *   - 列は「カテゴリ別の最小スタック準備 + 対象バイトコード 1 つ」を
 *     バイトコードバッファ先頭に置く。バッファの残りは全て ireturn
 *     (0xAC) で満たす (着地点 PAD_OFF=200 も含む)。
 *   - 分岐オフセットは全て着地点を指す。分岐が取られても取られなくても
 *     (フォールスルー先も 0xAC)、必ず自前の ireturn に落ちる。後方分岐は
 *     作らないのでループにはならない。
 *   - ret (0xA9) はローカル変数1 に着地点アドレスを置き、飛び先を
 *     自前の範囲に閉じる。
 *   - 配列参照は自前の配列か null のみ。除算は割る数 0 を避ける。
 *     範囲外アクセスは起こさない (専用エントリの測定は E4a の担当で、
 *     ここでは athrow / monitorenter 等の null 参照で +0x400 系が
 *     出るかどうかは分類として記録される)。
 *
 * 分類 (子が結果ファイルに 1 行で書き、親が summary に集約する):
 *   HANDLER : 対象バイトコード自身のエントリ (idx = opcode) へ配送された
 *   HW      : 対象は踏まれず ireturn (idx 172) まで到達した
 *             = ハードウェア実行された
 *   SPECIAL : 専用エントリ (idx 256-263) へ配送された
 *   OTHER   : それ以外のエントリ (準備バイトコード等) へ配送された
 *   NOHIT   : どのエントリも踏まずに退出した (status で判別)
 *   FAULT   : 子が例外で終了した (親が終了コードから記録)
 *   TIMEOUT : 子が制限時間内に終わらなかった (親が記録)
 *   NORESULT: 子は正常終了したが結果ファイルが無い (異常系)
 *
 * ログ:
 *   jzsw_summary.txt  親が書く集約ログ (ケースごとに 1 行、逐次 flush。
 *                     途中停止してもそこまでの結果が残る)
 *   jzsw_result.txt   子の結果 1 行 (固定名。毎ケース上書きされ、
 *                     親が summary へ取り込む)
 *   jzsw_detail.txt   子の詳細ログ (固定名。毎ケース上書きされる
 *                     ローテーションで、最後のケース分だけが残る)
 */
#include "wincedef.h"

DWORD read_jidr(void);
void write_jmcr(DWORD v);
void write_jpr(DWORD v);
DWORD exec_jazelle(void);
void jz_arm_exit_stub(void);
extern DWORD jz_stub_addrs[264];

#include "jz_sweep_cases.h"

#define SW_PAD_OFF 200
#define SW_CASE_TIMEOUT_MS 20000
/* v2.3 の対象範囲: op 0xFF (1 ケース)。表の添字 = op 値。 */
#define SW_FIRST_OP 0xFF
#define SW_NUM_CASES 1
/* 固定名ファイル (ケース別ファイルは作らない) */
#define SW_SUMMARY_NAME "jzsw_summary.txt"
#define SW_RESULT_NAME "jzsw_result.txt"
#define SW_DETAIL_NAME "jzsw_detail.txt"

/* ---------------- asm と共有するグローバル (名称は asm と一致) -------- */
DWORD g_e2_arm_sp = 0;
DWORD g_e2_hstack_top = 0;
DWORD g_e2_table = 0;
DWORD g_e2_jstack = 0;
DWORD g_e2_locals = 0;
DWORD g_e2_form_operand = 0;
DWORD g_e2_form_lr = 0;
DWORD g_e2_status = 0;
DWORD g_e2_local0 = 0;
DWORD g_e2_last_idx = 0;
DWORD g_e2_hit_count[264];

/* ---------------- 進入記録 (E4a v2 と同一方式) ---------------- */
#define E2_MAX_DETAIL 24
typedef struct {
    DWORD idx, lr, cpsr;
    DWORD r[13];
    DWORD saved_lr;
    DWORD mem_valid;
    DWORD mem_mask;
    DWORD mem_m8, mem_m4, mem_0, mem_p4;
} E2Hit;
static E2Hit g_hits[E2_MAX_DETAIL];
static DWORD g_hit_detail = 0;
static DWORD g_hit_total = 0;
static DWORD g_jstack_lo = 0, g_jstack_hi = 0;

void jz_record_hit(DWORD idx, DWORD java_pc, DWORD *saved, DWORD cpsr) {
    DWORD i;
    g_e2_last_idx = idx;
    if (idx < 264) g_e2_hit_count[idx]++;
    g_hit_total++;
    if (g_hit_detail < E2_MAX_DETAIL) {
        E2Hit *h = &g_hits[g_hit_detail++];
        h->idx = idx; h->lr = java_pc; h->cpsr = cpsr;
        for (i = 0; i < 13; i++) h->r[i] = saved[i];
        h->saved_lr = saved[13];
        h->mem_valid = 0;
        h->mem_mask = 0;
        h->mem_m8 = h->mem_m4 = h->mem_0 = h->mem_p4 = 0;
        if (idx == 172 || idx == 256 || idx == 257) {
            DWORD sp = saved[6]; /* r6 = Java SP */
            if (sp >= g_jstack_lo + 8 && sp - 8 <= g_jstack_hi - 4) {
                h->mem_m8 = *(DWORD *)(sp - 8); h->mem_mask |= 1;
            }
            if (sp >= g_jstack_lo + 4 && sp - 4 <= g_jstack_hi - 4) {
                h->mem_m4 = *(DWORD *)(sp - 4); h->mem_mask |= 2;
            }
            if (sp >= g_jstack_lo && sp <= g_jstack_hi - 4) {
                h->mem_0  = *(DWORD *)(sp);     h->mem_mask |= 4;
            }
            if (sp >= g_jstack_lo && sp <= g_jstack_hi - 8) {
                h->mem_p4 = *(DWORD *)(sp + 4); h->mem_mask |= 8;
            }
            h->mem_valid = h->mem_mask ? 1 : 0;
        }
    }
}

/* ---------------- ログ共通 ---------------- */
static HANDLE g_log = (HANDLE)0;
static WCHAR g_dir[260];

static void mem_zero(void *p, DWORD n) {
    volatile unsigned char *c = (volatile unsigned char *)p;
    DWORD i; for (i = 0; i < n; i++) c[i] = 0;
}
static void make_path(WCHAR *out, const char *name) {
    DWORD k = 0, j = 0;
    while (g_dir[k]) { out[k] = g_dir[k]; k++; }
    while (name[j]) { out[k++] = (WCHAR)(unsigned char)name[j]; j++; }
    out[k] = 0;
}
static void log_open_path(const WCHAR *path, int truncate) {
    g_log = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                        (void *)0, truncate ? CREATE_ALWAYS : OPEN_ALWAYS,
                        FILE_ATTRIBUTE_NORMAL, (HANDLE)0);
    if (g_log != INVALID_HANDLE_VALUE && !truncate)
        SetFilePointer(g_log, 0, (long *)0, FILE_END);
}
static void log_close(void) {
    if (g_log && g_log != INVALID_HANDLE_VALUE) CloseHandle(g_log);
    g_log = (HANDLE)0;
}
static void log_raw(const char *s, DWORD n) {
    DWORD wr = 0; if (g_log && g_log != INVALID_HANDLE_VALUE) { WriteFile(g_log, s, n, &wr, (void *)0); FlushFileBuffers(g_log); }
}
static void log_str(const char *s) { DWORD n = 0; while (s[n]) n++; log_raw(s, n); }
static void log_hex32(DWORD v) {
    char buf[8]; int i;
    for (i = 0; i < 8; i++) { DWORD nib = (v >> ((7 - i) * 4)) & 0xF; buf[i] = (char)(nib < 10 ? '0' + nib : 'A' + (nib - 10)); }
    log_raw(buf, 8);
}
static void log_hex8(DWORD v) {
    char buf[2]; int i;
    for (i = 0; i < 2; i++) { DWORD nib = (v >> ((1 - i) * 4)) & 0xF; buf[i] = (char)(nib < 10 ? '0' + nib : 'A' + (nib - 10)); }
    log_raw(buf, 2);
}
static void log_dec(DWORD v) {
    char buf[10]; int n = 0;
    if (v == 0) { log_raw("0", 1); return; }
    while (v) { buf[n++] = (char)('0' + (v % 10)); v /= 10; }
    while (n) { char c = buf[--n]; log_raw(&c, 1); }
}
static void log_kv_hex(const char *key, DWORD v) { log_str(key); log_str("=0x"); log_hex32(v); log_str("\r\n"); }
static void log_kv_dec(const char *key, DWORD v) { log_str(key); log_str("="); log_dec(v); log_str("\r\n"); }

/* ---------------- 実行領域 ---------------- */
static DWORD g_bytecode = 0;
static DWORD g_array = 0;

static int setup_areas(void) {
    DWORD i;
    DWORD table = (DWORD)VirtualAlloc((void *)0, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    DWORD jstack = (DWORD)VirtualAlloc((void *)0, 1024, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    DWORD locals = (DWORD)VirtualAlloc((void *)0, 256, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    DWORD hstack = (DWORD)VirtualAlloc((void *)0, 8192, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    DWORD bcode = (DWORD)VirtualAlloc((void *)0, 256, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    DWORD array = (DWORD)VirtualAlloc((void *)0, 256, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!table || !jstack || !locals || !hstack || !bcode || !array) return 0;
    mem_zero((void *)jstack, 1024);
    mem_zero((void *)locals, 256);
    mem_zero((void *)bcode, 256);
    mem_zero((void *)array, 256);
    /* 配列オブジェクト (E4a v3 で確定したレイアウト):
       word0=0 (ダミー), word1=長さ 4, word2..5=要素 10,20,30,40 */
    { DWORD *aw = (DWORD *)array;
      aw[0] = 0; aw[1] = 4; aw[2] = 10; aw[3] = 20; aw[4] = 30; aw[5] = 40; }
    g_array = array;
    /* ハンドラ表: 各エントリに生成スタブのアドレスそのものを書く */
    for (i = 0; i < 264; i++) {
        ((DWORD *)table)[i] = jz_stub_addrs[i];
    }
    g_e2_table = table;
    g_e2_jstack = jstack;
    g_e2_locals = locals;
    g_e2_hstack_top = hstack + 8192;
    g_bytecode = bcode;
    g_jstack_lo = jstack; g_jstack_hi = jstack + 1024;
    return 1;
}

static void put32be(unsigned char *b, DWORD *pos, DWORD v) {
    b[(*pos)++] = (unsigned char)((v >> 24) & 0xFF);
    b[(*pos)++] = (unsigned char)((v >> 16) & 0xFF);
    b[(*pos)++] = (unsigned char)((v >> 8) & 0xFF);
    b[(*pos)++] = (unsigned char)(v & 0xFF);
}

/* バイトコード列を構築する。バッファ全体を ireturn (0xAC) で満たしてから
   先頭に列を書く。戻り値は列の長さ。 */
static DWORD build_sequence(const SweepCase *c) {
    unsigned char *b = (unsigned char *)g_bytecode;
    DWORD i, pos = 0, op_pos;
    for (i = 0; i < 256; i++) b[i] = 0xAC;
    for (i = 0; i < c->prep_len; i++) b[pos++] = c->prep[i];
    op_pos = pos;
    b[pos++] = c->op;
    switch (c->okind) {
    case 1: /* lit */
        for (i = 0; i < c->lit_len; i++) b[pos++] = c->lit[i];
        break;
    case 2: { /* 2 バイト分岐: オフセットは命令アドレス基準, BE */
        DWORD off = (DWORD)((long)SW_PAD_OFF - (long)op_pos);
        b[pos++] = (unsigned char)((off >> 8) & 0xFF);
        b[pos++] = (unsigned char)(off & 0xFF);
        } break;
    case 3: /* 4 バイト分岐 */
        put32be(b, &pos, (DWORD)((long)SW_PAD_OFF - (long)op_pos));
        break;
    case 4: { /* tableswitch: 整列後 default, low, high, case0。
                 全オフセットは tableswitch 命令アドレス基準で着地点向き */
        DWORD pad = (4 - ((op_pos + 1) & 3)) & 3, k;
        DWORD tgt = (DWORD)((long)SW_PAD_OFF - (long)op_pos);
        for (k = 0; k < pad; k++) b[pos++] = 0;
        put32be(b, &pos, tgt); /* default */
        put32be(b, &pos, 0);   /* low */
        put32be(b, &pos, 0);   /* high */
        put32be(b, &pos, tgt); /* case 0 */
        } break;
    case 5: { /* lookupswitch: 整列後 default, npairs=1, match=0, offset */
        DWORD pad = (4 - ((op_pos + 1) & 3)) & 3, k;
        DWORD tgt = (DWORD)((long)SW_PAD_OFF - (long)op_pos);
        for (k = 0; k < pad; k++) b[pos++] = 0;
        put32be(b, &pos, tgt); /* default */
        put32be(b, &pos, 1);   /* npairs */
        put32be(b, &pos, 0);   /* match 0 */
        put32be(b, &pos, tgt); /* offset */
        } break;
    default:
        break;
    }
    return pos;
}

static void reset_records(void) {
    DWORD i;
    for (i = 0; i < 264; i++) g_e2_hit_count[i] = 0;
    g_hit_detail = 0; g_hit_total = 0; g_e2_status = 0xFF;
}

static void dump_records(void) {
    DWORD i, k;
    log_str("Sweep records\r\n");
    log_kv_dec(" hits_total", g_hit_total);
    for (i = 0; i < 264; i++) {
        if (g_e2_hit_count[i]) {
            log_str(" HITCOUNT idx="); log_dec(i);
            log_str(" off=0x"); log_hex32(i * 4);
            log_kv_dec(" count", g_e2_hit_count[i]);
        }
    }
    for (k = 0; k < g_hit_detail; k++) {
        E2Hit *h = &g_hits[k];
        log_str(" HIT idx="); log_dec(h->idx);
        log_str(" off=0x"); log_hex32(h->idx * 4); log_str("\r\n");
        log_kv_hex("  lr(java_pc)", h->lr);
        log_kv_hex("  cpsr_at_entry", h->cpsr);
        log_kv_hex("  saved_lr", h->saved_lr);
        for (i = 0; i < 13; i++) {
            log_str("  r"); log_dec(i); log_str("=0x"); log_hex32(h->r[i]); log_str("\r\n");
        }
        if (h->idx == 172 || h->idx == 256 || h->idx == 257) {
            log_kv_hex("  mem_mask", h->mem_mask);
            if (h->mem_mask & 1) log_kv_hex("  mem[r6-8]", h->mem_m8);
            else log_str("  mem[r6-8]=not_captured\r\n");
            if (h->mem_mask & 2) log_kv_hex("  mem[r6-4]", h->mem_m4);
            else log_str("  mem[r6-4]=not_captured\r\n");
            if (h->mem_mask & 4) log_kv_hex("  mem[r6]", h->mem_0);
            else log_str("  mem[r6]=not_captured\r\n");
            if (h->mem_mask & 8) log_kv_hex("  mem[r6+4]", h->mem_p4);
            else log_str("  mem[r6+4]=not_captured\r\n");
        }
    }
}

/* 分類: 詳細記録 (時系列順) の +0x410 以外の最初のヒットで決める。
   class は文字列リテラルを指す。entry は決め手になった idx (無ければ -1)。 */
static const char *classify(const SweepCase *c, long *entry_out) {
    DWORD k;
    *entry_out = -1;
    for (k = 0; k < g_hit_detail; k++) {
        DWORD idx = g_hits[k].idx;
        if (idx == 260) continue; /* Configuration Invalid は分類に入れない */
        if (idx == (DWORD)c->op) { *entry_out = (long)idx; return "HANDLER"; }
        if (idx >= 256)          { *entry_out = (long)idx; return "SPECIAL"; }
        if (idx == 172)          { return "HW"; }
        *entry_out = (long)idx; return "OTHER";
    }
    return "NOHIT";
}

/* 結果 1 行を組み立てる (子ログと結果ファイルで共用する形式):
   op=0xNN name=<name> class=<CLASS> entry=<dec|-> status=<dec> hits=<csv|-> */
static void log_result_line(const SweepCase *c, const char *cls, long entry, DWORD st) {
    DWORD i; int first = 1;
    log_str("op=0x"); log_hex8(c->op);
    log_str(" name="); log_str(c->name);
    log_str(" class="); log_str(cls);
    log_str(" entry=");
    if (entry >= 0) log_dec((DWORD)entry); else log_str("-");
    log_str(" status="); log_dec(st);
    log_str(" hits=");
    for (i = 0; i < 264; i++) {
        if (g_e2_hit_count[i]) {
            if (!first) log_str(",");
            log_dec(i);
            first = 0;
        }
    }
    if (first) log_str("-");
}

/* ---------------- 子プロセス ---------------- */
/* 段階マーカー (v2.1 追加): 結果ファイル (固定名) に子の到達段階を
   上書きする。子が BXJ の中で戻れなくなっても、result の内容
   (PENDING のまま / STAGE config_written / STAGE returned / 結果行)
   で到達段階を区別できるようにする。マーカー行は result_line_valid
   を満たさないため、子が途中で終われば親は NORESULT として記録し、
   その際に raw= としてマーカー内容が summary に残る。最終結果が
   書かれればマーカーは結果行に上書きされる。 */
static void child_write_stage(DWORD ci, const char *stage, DWORD st) {
    const SweepCase *c = &g_sweep_cases[ci];
    WCHAR path[300];
    log_close();
    make_path(path, SW_RESULT_NAME);
    log_open_path(path, 1);
    log_str("STAGE op=0x"); log_hex8(c->op);
    log_str(" "); log_str(stage);
    log_str(" status="); log_dec(st);
    log_str("\r\n");
    log_close();
    make_path(path, SW_DETAIL_NAME);
    log_open_path(path, 0);
}

static void run_case(DWORD ci) {
    const SweepCase *c = &g_sweep_cases[ci];
    DWORD jidr, st, seqlen, i;
    const char *cls; long entry;
    if (!setup_areas()) { log_str("Sweep setup_areas FAILED (VirtualAlloc)\r\n"); return; }
    seqlen = build_sequence(c);
    /* ローカル変数: local0 は常に自前の配列。local1 は ret 用に
       着地点アドレス (flags bit0) か 0。 */
    *(DWORD *)g_e2_locals = g_array;
    *(DWORD *)(g_e2_locals + 4) = (c->flags & 1) ? (g_bytecode + SW_PAD_OFF) : 0;
    g_e2_local0 = g_array;
    log_kv_hex("Sweep table", g_e2_table);
    log_kv_hex("Sweep jstack", g_e2_jstack);
    log_kv_hex("Sweep locals", g_e2_locals);
    log_kv_hex("Sweep bytecode_addr", g_bytecode);
    log_kv_hex("Sweep array_addr", g_array);
    log_kv_hex("Sweep local1", *(DWORD *)(g_e2_locals + 4));
    log_str("Sweep seq len="); log_dec(seqlen); log_str(" bytes=");
    { unsigned char *b = (unsigned char *)g_bytecode;
      for (i = 0; i < seqlen; i++) { if (i) log_str(" "); log_hex8(b[i]); } }
    log_str("\r\n");
    jidr = read_jidr();
    log_kv_hex("E1 jidr", jidr);
    reset_records();
    g_e2_form_operand = g_bytecode;
    g_e2_form_lr = g_bytecode;
    log_str("STEP: write JPR=0x1200, JMCR=0x20000001\r\n");
    write_jpr(0x1200);
    write_jmcr(0x20000001);
    log_str("STEP: config written, before BXJ\r\n");
    child_write_stage(ci, "config_written", 0xFF);
    /* ここから BXJ まで (exec_jazelle 内) システムコール・スリープなし */
    st = exec_jazelle();
    log_str("STEP: returned from exec_jazelle\r\n");
    log_kv_hex("Sweep status", st);
    log_kv_hex("Sweep status_global", g_e2_status);
    child_write_stage(ci, "returned", st);
    dump_records();
    cls = classify(c, &entry);
    log_str("SWEEP_RESULT ");
    log_result_line(c, cls, entry, st);
    log_str("\r\n");
    write_jmcr(0);
    write_jpr(0);
    log_str("STEP: restored JMCR=0 JPR=0\r\n");
    /* 結果ファイル (固定名。親が summary に取り込む 1 行) を上書きで
       書いたら、子の詳細ログ (固定名) へ戻って CHILD END を書ける
       ように開き直す */
    {
        WCHAR path[300];
        make_path(path, SW_RESULT_NAME);
        log_close();
        log_open_path(path, 1);
        log_result_line(c, cls, entry, st);
        log_str("\r\n");
        log_close();
        make_path(path, SW_DETAIL_NAME);
        log_open_path(path, 0);
    }
}

static void child_main(DWORD ci) {
    WCHAR path[300];
    make_path(path, SW_DETAIL_NAME);
    log_open_path(path, 1);
    log_str("CHILD START op=0x"); log_hex8(g_sweep_cases[ci].op);
    log_str(" name="); log_str(g_sweep_cases[ci].name);
    log_str(" (jzsweep v2.3)\r\n");
    log_kv_hex("CHILD tick", GetTickCount());
    run_case(ci);
    log_str("CHILD END op=0x"); log_hex8(g_sweep_cases[ci].op); log_str("\r\n");
    log_close();
    ExitThread(0);
}

/* ---------------- ランチャ (親) ---------------- */
static int str_contains(const char *hay, const char *needle) {
    DWORD i, j;
    for (i = 0; hay[i]; i++) {
        for (j = 0; needle[j]; j++) {
            if (hay[i + j] != needle[j]) break;
        }
        if (!needle[j]) return 1;
    }
    return 0;
}

/* 結果ファイル (固定名) にセンチネルを書く。子を起動する前に親が
   呼ぶことで、子が結果を書けなかった場合に前ケースの結果行を
   誤って取り込むことを防ぐ。 */
static void parent_write_sentinel(void) {
    static const char sentinel[] = "PENDING\r\n";
    WCHAR path[300]; HANDLE f; DWORD wr = 0;
    make_path(path, SW_RESULT_NAME);
    f = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                    (void *)0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, (HANDLE)0);
    if (f == INVALID_HANDLE_VALUE) return;
    WriteFile(f, sentinel, (DWORD)(sizeof(sentinel) - 1), &wr, (void *)0);
    FlushFileBuffers(f);
    CloseHandle(f);
}

static int hexval(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    return -1;
}

/* 読み取った結果行が対象ケースのものか検証する
   ("op=0xNN" の NN が op と一致し、" class=" を含むこと)。
   センチネル ("PENDING") のままなら不一致になる。 */
static int result_line_valid(const char *buf, DWORD op) {
    int hi, lo;
    if (!(buf[0] == 'o' && buf[1] == 'p' && buf[2] == '=' &&
          buf[3] == '0' && buf[4] == 'x')) return 0;
    hi = hexval(buf[5]); lo = hexval(buf[6]);
    if (hi < 0 || lo < 0) return 0;
    if ((DWORD)(hi * 16 + lo) != op) return 0;
    return str_contains(buf, " class=");
}

/* 結果ファイル (固定名) を読み、summary に 1 行追記する。戻り値は分類の内部番号:
   0=HANDLER 1=HW 2=SPECIAL 3=OTHER 4=NOHIT 5=FAULT 6=TIMEOUT 7=NORESULT */
static int parent_record_result(DWORD ci, DWORD exitcode, int timed_out) {
    const SweepCase *c = &g_sweep_cases[ci];
    WCHAR path[300]; HANDLE f;
    char buf[512]; DWORD rd = 0, n = 0;
    if (timed_out) {
        log_str("op=0x"); log_hex8(c->op);
        log_str(" name="); log_str(c->name);
        log_str(" class=TIMEOUT entry=- status=- hits=-");
        log_kv_hex(" exit", exitcode);
        return 6;
    }
    if (exitcode != 0) {
        log_str("op=0x"); log_hex8(c->op);
        log_str(" name="); log_str(c->name);
        log_str(" class=FAULT entry=- status=- hits=-");
        log_kv_hex(" exit", exitcode);
        return 5;
    }
    make_path(path, SW_RESULT_NAME);
    f = CreateFileW(path, 0x80000000UL, FILE_SHARE_READ | FILE_SHARE_WRITE,
                    (void *)0, 3, FILE_ATTRIBUTE_NORMAL, (HANDLE)0);
    if (f == INVALID_HANDLE_VALUE) {
        log_str("op=0x"); log_hex8(c->op);
        log_str(" name="); log_str(c->name);
        log_str(" class=NORESULT entry=- status=- hits=-");
        log_kv_hex(" exit", exitcode);
        return 7;
    }
    if (ReadFile(f, buf, 511, &rd, (void *)0)) n = rd;
    CloseHandle(f);
    buf[n] = 0;
    /* 末尾の CR/LF を落として 1 行化する */
    while (n > 0 && (buf[n - 1] == '\r' || buf[n - 1] == '\n')) buf[--n] = 0;
    /* 空、センチネルのまま、または対象ケースの結果行でない場合は
       NORESULT (前ケースの残り物の誤読防止) */
    if (n == 0 || !result_line_valid(buf, c->op)) {
        log_str("op=0x"); log_hex8(c->op);
        log_str(" name="); log_str(c->name);
        log_str(" class=NORESULT entry=- status=- hits=-");
        /* v2.1 追加: 結果ファイルの内容 (センチネル PENDING や子の
           段階マーカー STAGE 行) を raw= として併記し、子がどの段階で
           止まったかを summary から読み取れるようにする */
        if (n > 0) {
            DWORD m = n > 48 ? 48 : n, t;
            log_str(" raw=");
            for (t = 0; t < m; t++) {
                char ch = buf[t];
                if (ch < 0x20 || ch > 0x7E) ch = '.';
                log_raw(&ch, 1);
            }
        }
        log_kv_hex(" exit", exitcode);
        return 7;
    }
    log_raw(buf, n);
    log_kv_hex(" exit", exitcode);
    if (str_contains(buf, "class=HANDLER")) return 0;
    if (str_contains(buf, "class=SPECIAL")) return 2;
    if (str_contains(buf, "class=OTHER")) return 3;
    if (str_contains(buf, "class=NOHIT")) return 4;
    if (str_contains(buf, "class=HW")) return 1;
    return 7;
}

static void launcher(void) {
    WCHAR exe[260]; DWORD i, seqno; WCHAR sumlog[300];
    DWORD tally[8];
    for (i = 0; i < 8; i++) tally[i] = 0;
    make_path(sumlog, SW_SUMMARY_NAME);
    log_open_path(sumlog, 1); /* 実行のたびに作り直す (行は逐次 flush) */
    log_str("==== JzSweep v2.3 START ====\r\n");
    log_str("cases=1 ops=0xFF warmup=op0x00 timeout_ms="); log_dec(SW_CASE_TIMEOUT_MS); log_str("\r\n");
    log_kv_hex("LAUNCH tick", GetTickCount());
    if (!GetModuleFileNameW((void *)0, exe, 260)) { log_str("LAUNCH GetModuleFileNameW failed\r\n"); }
    /* v2.3: seqno 0 = ウォームアップ (op=0x00、v1 で実証済み)、
       seqno 1 = 対象範囲 op 0xFF の 1 件のみ。TALLY はウォームアップを
       含む 2 件分になる (全域マップ結合時は op=0x00 行を v1 の行で
       置き換えること) */
    for (seqno = 0; seqno <= (DWORD)SW_NUM_CASES; seqno++) {
        i = (seqno == 0) ? 0 : (SW_FIRST_OP + seqno - 1);
        WCHAR cmd[300]; DWORD k = 0, j; DWORD waitres, exitcode = 0;
        char arg[8];
        STARTUPINFOW si; PROCESS_INFORMATION pi;
        int cls;
        arg[0] = 's';
        arg[1] = (char)('0' + (i / 100) % 10);
        arg[2] = (char)('0' + (i / 10) % 10);
        arg[3] = (char)('0' + i % 10);
        arg[4] = 0;
        cmd[k++] = '"';
        for (j = 0; exe[j]; j++) cmd[k++] = exe[j];
        cmd[k++] = '"'; cmd[k++] = ' ';
        for (j = 0; arg[j]; j++) cmd[k++] = (WCHAR)(unsigned char)arg[j];
        cmd[k] = 0;
        mem_zero(&si, sizeof(si)); si.cb = sizeof(si);
        mem_zero(&pi, sizeof(pi));
        /* v2.1 追加: 進捗行。子を起動する前に summary へ書く (log は
           書込みごとに flush する)。親が待ちの途中で止まっても、
           どのケースの実行中だったかが summary に残る */
        log_str("CASE op=0x"); log_hex8(g_sweep_cases[i].op);
        log_str(" name="); log_str(g_sweep_cases[i].name);
        log_str(" launching");
        log_kv_hex(" tick", GetTickCount());
        /* 結果ファイル (固定名) にセンチネルを書いてから子を起動する */
        parent_write_sentinel();
        if (!CreateProcessW(exe, cmd, (void *)0, (void *)0, FALSE, 0, (void *)0, (const WCHAR *)0, &si, &pi)) {
            log_str("op=0x"); log_hex8(g_sweep_cases[i].op);
            log_str(" name="); log_str(g_sweep_cases[i].name);
            log_str(" class=NORESULT spawn_failed");
            log_kv_hex(" gle", GetLastError());
            tally[7]++;
            continue;
        }
        waitres = WaitForSingleObject(pi.hProcess, SW_CASE_TIMEOUT_MS);
        if (waitres == WAIT_TIMEOUT) {
            TerminateProcess(pi.hProcess, 0xDEAD0001);
            WaitForSingleObject(pi.hProcess, 5000);
        }
        GetExitCodeProcess(pi.hProcess, &exitcode);
        CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
        cls = parent_record_result(i, exitcode, waitres == WAIT_TIMEOUT);
        tally[cls]++;
    }
    log_str("==== JzSweep v2.3 DONE ====\r\n");
    log_str("TALLY HANDLER="); log_dec(tally[0]);
    log_str(" HW="); log_dec(tally[1]);
    log_str(" SPECIAL="); log_dec(tally[2]);
    log_str(" OTHER="); log_dec(tally[3]);
    log_str(" NOHIT="); log_dec(tally[4]);
    log_str(" FAULT="); log_dec(tally[5]);
    log_str(" TIMEOUT="); log_dec(tally[6]);
    log_str(" NORESULT="); log_dec(tally[7]);
    log_str("\r\n");
    log_close();
    ExitThread(0);
}

/* ---------------- エントリ (pe-link47 --entry ce_entry) ---------------- */
void ce_entry(void) {
    LPWSTR cmd = GetCommandLineW();
    DWORD i = 0; char name[32]; DWORD n = 0;
    {
        WCHAR exe[260]; DWORD k = 0, last = 0;
        if (GetModuleFileNameW((void *)0, exe, 260)) {
            while (exe[k]) { if (exe[k] == '\\') last = k + 1; k++; }
            k = 0; while (k < last) { g_dir[k] = exe[k]; k++; }
            g_dir[k] = 0;
        }
    }
    if (cmd) {
        if (cmd[i] == '"') { i++; while (cmd[i] && cmd[i] != '"') i++; if (cmd[i] == '"') i++; }
        else { while (cmd[i] && cmd[i] != ' ' && cmd[i] != '\t') i++; }
        while (cmd[i] == ' ' || cmd[i] == '\t') i++;
        while (cmd[i] && cmd[i] != ' ' && cmd[i] != '\t' && n < 31) {
            name[n++] = (char)(cmd[i] & 0xFF); i++;
        }
    }
    name[n] = 0;
    if (n == 4 && name[0] == 's' &&
        name[1] >= '0' && name[1] <= '9' &&
        name[2] >= '0' && name[2] <= '9' &&
        name[3] >= '0' && name[3] <= '9') {
        DWORD ci = (DWORD)(name[1] - '0') * 100 + (DWORD)(name[2] - '0') * 10 + (DWORD)(name[3] - '0');
        if (ci == 0 || (ci >= SW_FIRST_OP && ci < 256)) { child_main(ci); ExitThread(0); }
    }
    launcher();
    ExitThread(0);
}
