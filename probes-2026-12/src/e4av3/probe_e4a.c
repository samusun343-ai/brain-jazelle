/* probe_e2.c -- JzProbe E4a (WinCE 6.0 / ARM926EJ-S, PW-AJ2) -- E2 v2 のコードを土台にケースと専用エントリの扱いを変更
 *
 * E2: 仕様書 §5 の確定シーケンスで Jazelle へ進入する実験
 * (reports/e1-e4-design.md の E2 設計に従う)。
 *
 * v2 の変更点 (v1 からの差分はこの1点のみ):
 *   ハンドラ表のエントリ形式。v1 は各エントリに生成スタブへの
 *   分岐命令を書いたが、フェーズ15実測 (reports/e2-realdevice-results.md)
 *   で、CPU はハンドラ配送時にエントリのワードをそのまま PC に
 *   ロードすることが確定した (命令ワード自体が PC になり AV)。
 *   v2 では各エントリに生成スタブのアドレスそのもの
 *   (jz_stub_addrs[i]) を書く。進入条件 (JPR=0x1200、
 *   JMCR=0x20000001、レジスタ規約、ケース構成・順序・試行回数) は
 *   v1 と同一に保つ。
 *
 * 前提 (ユーザーが述べた事実, 2026-12-06):
 *   「winceにはjazelle対応が一切ないです」
 *   - カーネルは Jazelle 状態の保存/復元や有効化を一切しない。
 *     有効化と観測は全てこのプローブ側で完結させる。
 *   - スレッド切替で CP14 の Jazelle 設定が保持される保証がない前提で、
 *     JMCR 設定から BXJ までの区間にはシステムコールやスリープを
 *     挟まず、単一スレッドの子プロセスで短く実行する (この子の
 *     メインスレッドがそのまま実行し、区間内はログ書き込みもしない)。
 *   - Jazelle 状態でフォルトした場合、カーネルは Jazelle を意識せず
 *     通常の ARM 例外として処理するはずであり、捕捉は BER
 *     (JIT デバッガ登録経路) に委ねる。プロセス内 VEH は使わない
 *     (E1/E3 実機で配送が確認できなかったため)。
 *
 * ケース (各ケースは子プロセス、ケース内で進入を2回試行する):
 *   e2_main  基本形: BXJ オペランド・lr の双方にバイトコード列アドレス
 *   e2_lr    変種: lr のみにバイトコード列、オペランドは ARM 側復帰先
 *   e2_op    変種: オペランドのみにバイトコード列、lr は ARM 側復帰先
 *
 * バイトコード列は最小構成: iconst_2, iconst_2, iadd, ireturn
 * (0x05, 0x05, 0x60, 0xAC)。
 *
 * ハンドラ表: VirtualAlloc の 1024 バイト整列領域に実行時構築する。
 * 各エントリには生成スタブのアドレスそのものを書く。スタブは進入を記録し、
 *   +0x410 (idx 260, Configuration Invalid) -> BXJ 再試行 (上限4回)
 *   ireturn (idx 172)                        -> 結果を記録して退出
 *   その他                                    -> 記録して退出
 * 退出時は JMCR=0 / JPR=0 を書いて復元する (jz_e2_asm.s の jz_exit)。
 *
 * 安全規則 (設計書 §3): 設定レジスタは JIDR 以外を読まない。
 * JOSCR には触らない。JMCR/JPR への書込みと BXJ のみを含む。
 *
 * E4a v2 の変更点 (E4a v1 からの差分はこの1点のみ):
 *   jz_record_hit のメモリスタック採取ゲート。v1 (および E2 v2) は
 *   単一ゲート (sp >= jstack 基底+8 かつ sp+8 <= 上限) で4ワードを
 *   一括採取していたため、配送時に r6 = 基底+4 だと [r6-4] すら
 *   採取できなかった。v2 ではワード単位に有効性を判定する:
 *   [r6-8] は sp >= 基底+8 のとき、[r6-4] は sp >= 基底+4 のとき、
 *   [r6] / [r6+4] はワード全体が上限の範囲内に収まるときに採取する。
 *   各ワードは全体が [基底, 上限) に収まるときだけ読み、基底より下・
 *   上限より上は絶対に読まない。採取できなかったワードはログに
 *   not_captured と明示し、採取ビットは mem_mask に残す。
 *   対象エントリ (172/256/257)、status の付け方、進入条件、
 *   ケース構成は v1 と完全同一。
 *
 * E4a v3 の変更点 (E4a v2 からの差分はこの1点のみ):
 *   配列オブジェクトのレイアウト。v2 は仕様書 §2.5 の解釈で
 *   word0=長さ 4、word1..4=要素 10,20,30,40 と構築したが、実機結果は
 *   e4a_ok が結果 40 (期待 30 ではない)、e4a_oob (index 9) が
 *   +0x404 へ行かず結果 0 で ireturn した。作業仮説: JPR=0x1200 の
 *   配列パラメータにより、ハードウェアは「長さフィールドは word1、
 *   データ開始は word2」と解釈する (この仮説では ok の index 2 は
 *   word4=40、oob の index 9 は長さ 10 (word1) 未満で範囲内となり
 *   word11=0 を読む。どちらも v2 実測と一致する)。
 *   v3 では配列を word0=0 (ダミー)、word1=長さ 4、
 *   word2..5=要素 10,20,30,40 と構築し直し、仮説を検証する。
 *   期待値: e4a_ok は結果 30、e4a_oob は +0x404 (idx 257) 配送。
 *   構築した配列の全ワードは子ログに出力して証跡として残す。
 *   進入条件、ケース構成、バイトコード列、status、記録方式、
 *   採取ゲートは v2 と完全同一。
 */
#include "wincedef.h"

DWORD read_jidr(void);
void write_jmcr(DWORD v);
void write_jpr(DWORD v);
DWORD exec_jazelle(void);
void jz_arm_exit_stub(void);
extern DWORD jz_stub_addrs[264];

/* ---------------- asm と共有するグローバル ---------------- */
DWORD g_e2_arm_sp = 0;
DWORD g_e2_hstack_top = 0;
DWORD g_e2_table = 0;
DWORD g_e2_jstack = 0;
DWORD g_e2_locals = 0;
DWORD g_e2_form_operand = 0;
DWORD g_e2_form_lr = 0;
DWORD g_e2_status = 0;
DWORD g_e2_local0 = 0;   /* E4a: ローカル変数0 の値 (r4 の初期値) */
DWORD g_e2_last_idx = 0;
DWORD g_e2_hit_count[264];

/* ---------------- 進入記録 ---------------- */
#define E2_MAX_DETAIL 24
typedef struct {
    DWORD idx, lr, cpsr;
    DWORD r[13];
    DWORD saved_lr;
    DWORD mem_valid;       /* r6 周辺ワードを1つでも採取したか (mem_mask != 0) */
    DWORD mem_mask;        /* v2: ワード単位の採取ビット (bit0=[r6-8], bit1=[r6-4], bit2=[r6], bit3=[r6+4]) */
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
        if (idx == 172 || idx == 256 || idx == 257) { /* ireturn / 専用エントリ: メモリスタックを読む */
            DWORD sp = saved[6]; /* r6 = Java SP */
            /* v2: ワード単位の採取ゲート。各ワードは全体が
               [g_jstack_lo, g_jstack_hi) に収まるときだけ読む。
               [r6-8]: sp >= 基底+8 かつ ワード末尾 (sp-4) が上限以内
               [r6-4]: sp >= 基底+4 かつ ワード末尾 (sp)   が上限以内
               [r6]  : 基底 <= sp     かつ ワード末尾 (sp+4) が上限以内
               [r6+4]: 基底 <= sp     かつ ワード末尾 (sp+8) が上限以内
               (上限側は「末尾アドレス <= 上限-4」の形で判定し、
                sp への加算による桁あふれを避ける) */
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

/* ---------------- 共通 (v3 と同じ骨格) ---------------- */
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
static void log_dec(DWORD v) {
    char buf[10]; int n = 0;
    if (v == 0) { log_raw("0", 1); return; }
    while (v) { buf[n++] = (char)('0' + (v % 10)); v /= 10; }
    while (n) { char c = buf[--n]; log_raw(&c, 1); }
}
static void log_kv_hex(const char *key, DWORD v) { log_str(key); log_str("=0x"); log_hex32(v); log_str("\r\n"); }
static void log_kv_dec(const char *key, DWORD v) { log_str(key); log_str("="); log_dec(v); log_str("\r\n"); }

/* ---------------- E2 実行領域 ---------------- */
static DWORD g_bytecode = 0;
static DWORD g_array = 0;
/* E4a ケース定義 (reports/e1-e4-design.md の E4a):
 *   e4a_ok   : aload_0, iconst_2, iaload, ireturn
 *              配列は v3 レイアウト (word0=0 ダミー, word1=長さ 4,
 *              word2..5=要素 10,20,30,40)
 *              -> 仮説が正しければ ireturn で要素 [2] = 30 が返るはず
 *   e4a_null : aconst_null, iconst_0, iaload, ireturn
 *              -> 専用エントリ +0x400 (idx 256) への配送を観測する
 *   e4a_oob  : aload_0, bipush 9, iaload, ireturn  (長さ 4 に対して範囲外)
 *              -> 専用エントリ +0x404 (idx 257) への配送を観測する */
typedef struct { const char *name; unsigned char bc[8]; DWORD use_array; } E4aCase;
static const E4aCase g_case_defs[3] = {
    { "e4a_ok",   { 0x2A, 0x05, 0x2E, 0xAC, 0, 0, 0, 0 }, 1 },
    { "e4a_null", { 0x01, 0x03, 0x2E, 0xAC, 0, 0, 0, 0 }, 0 },
    { "e4a_oob",  { 0x2A, 0x10, 0x09, 0x2E, 0xAC, 0, 0, 0 }, 1 },
};
static const E4aCase *g_cur_case = 0;
static int name_eq(const char *a, const char *b) {
    DWORD i = 0; while (a[i] && b[i]) { if (a[i] != b[i]) return 0; i++; }
    return a[i] == b[i];
}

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
    /* 配列オブジェクト (v3 レイアウト): word0=0 (ダミー),
       word1=長さ, word2..=要素。v2 実測 (ok=40, oob が範囲内扱いで 0)
       から立てた「長さは word1、データ開始は word2」仮説の検証用 */
    { DWORD *aw = (DWORD *)array;
      aw[0] = 0; aw[1] = 4; aw[2] = 10; aw[3] = 20; aw[4] = 30; aw[5] = 40; }
    g_array = array;
    /* ハンドラ表: 各エントリに生成スタブのアドレスそのものを書く。
       CPU はハンドラ配送時にエントリのワードをそのまま PC にロード
       する (フェーズ15実測)。分岐命令は書かない (v1 の全滅原因)。 */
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

static void reset_records(void) {
    DWORD i;
    for (i = 0; i < 264; i++) g_e2_hit_count[i] = 0;
    g_hit_detail = 0; g_hit_total = 0; g_e2_status = 0xFF;
}

static void dump_records(DWORD attempt) {
    DWORD i, k;
    log_str("E4a attempt "); log_dec(attempt); log_str(" records\r\n");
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
            /* v2: 採取できたワードは値、できなかったワードは
               not_captured と明示する (対象エントリでは常に出す) */
            log_kv_hex("  mem_mask", h->mem_mask);
            if (h->mem_mask & 1) log_kv_hex("  mem[r6-8]", h->mem_m8);
            else log_str("  mem[r6-8]=not_captured\r\n");
            if (h->mem_mask & 2) log_kv_hex("  mem[r6-4]", h->mem_m4);
            else log_str("  mem[r6-4]=not_captured\r\n");
            if (h->mem_mask & 4) log_kv_hex("  mem[r6]", h->mem_0);
            else log_str("  mem[r6]=not_captured\r\n");
            if (h->mem_mask & 8) log_kv_hex("  mem[r6+4]", h->mem_p4);
            else log_str("  mem[r6+4]=not_captured\r\n");
            if (h->mem_mask & 2) log_kv_hex("  E2 result_candidate [r6-4]", h->mem_m4);
            else log_str("  E2 result_candidate [r6-4]=not_captured\r\n");
        }
    }
}

static void run_attempt(const char *name, DWORD attempt) {
    DWORD st;
    reset_records();
    /* E4a: バイトコードアドレスは lr (E2 v2 実機確定)。オペランドにも
       同じ値を置く基本形で統一する。 */
    g_e2_form_operand = g_bytecode;
    g_e2_form_lr = g_bytecode;
    log_str("STEP attempt "); log_dec(attempt); log_str(": write JPR=0x1200, JMCR=0x20000001\r\n");
    write_jpr(0x1200);
    write_jmcr(0x20000001);
    log_str("STEP attempt "); log_dec(attempt); log_str(": config written, before BXJ\r\n");
    /* ここから BXJ まで (exec_jazelle 内) システムコール・スリープなし */
    st = exec_jazelle();
    log_str("STEP attempt "); log_dec(attempt); log_str(": returned from exec_jazelle\r\n");
    log_kv_hex("E4a status", st);
    log_kv_hex("E4a status_global", g_e2_status);
    dump_records(attempt);
    write_jmcr(0);
    write_jpr(0);
    log_str("STEP attempt "); log_dec(attempt); log_str(": restored JMCR=0 JPR=0\r\n");
}

/* ---------------- 子プロセス ---------------- */
static void run_case(const char *name) {
    DWORD jidr, att, ci;
    if (!setup_areas()) { log_str("E4a setup_areas FAILED (VirtualAlloc)\r\n"); return; }
    for (ci = 0; ci < 3; ci++) if (name_eq(name, g_case_defs[ci].name)) g_cur_case = &g_case_defs[ci];
    if (!g_cur_case) { log_str("E4a unknown case\r\n"); return; }
    { DWORD i; for (i = 0; i < 8; i++) ((unsigned char *)g_bytecode)[i] = g_cur_case->bc[i]; }
    if (g_cur_case->use_array) {
        *(DWORD *)g_e2_locals = g_array;
        g_e2_local0 = g_array;
    } else {
        *(DWORD *)g_e2_locals = 0;
        g_e2_local0 = 0;
    }
    log_kv_hex("E4a table", g_e2_table);
    log_kv_hex("E4a jstack", g_e2_jstack);
    log_kv_hex("E4a locals", g_e2_locals);
    log_kv_hex("E4a bytecode_addr", g_bytecode);
    log_kv_hex("E4a array_addr", g_array);
    /* v3: 構築した配列の全ワードを証跡として子ログに残す */
    { DWORD i; DWORD *aw = (DWORD *)g_array;
      for (i = 0; i < 6; i++) {
          log_str("E4a array["); log_dec(i); log_str("]=0x"); log_hex32(aw[i]); log_str("\r\n");
      } }
    log_kv_hex("E4a local0", g_e2_local0);
    jidr = read_jidr();
    log_kv_hex("E1 jidr", jidr);
    for (att = 1; att <= 2; att++) run_attempt(name, att);
}
static void child_main(const char *name) {
    WCHAR path[300]; char fn[40]; DWORD k = 0, j;
    { const char *a = "jze4a_"; while (a[k]) { fn[k] = a[k]; k++; } }
    for (j = 0; name[j]; j++) fn[k++] = name[j];
    { const char *b = ".txt"; for (j = 0; b[j]; j++) fn[k++] = b[j]; }
    fn[k] = 0;
    make_path(path, fn);
    log_open_path(path, 1);
    log_str("CHILD START case=");
    log_str(name);
    log_str(" (e4av3)\r\n");
    log_kv_hex("CHILD tick", GetTickCount());
    run_case(name);
    log_str("CHILD END case=");
    log_str(name);
    log_str("\r\n");
    log_close();
    ExitThread(0);
}

/* ---------------- ランチャ ---------------- */
static const char *g_cases[3] = { "e4a_ok", "e4a_null", "e4a_oob" };

static void embed_child_log(const char *name) {
    WCHAR path[300]; char fn[40]; DWORD k = 0, j; HANDLE f;
    { const char *a = "jze4a_"; while (a[k]) { fn[k] = a[k]; k++; } }
    for (j = 0; name[j]; j++) fn[k++] = name[j];
    { const char *b = ".txt"; for (j = 0; b[j]; j++) fn[k++] = b[j]; }
    fn[k] = 0;
    make_path(path, fn);
    log_str("----- child log ");
    log_str(name);
    log_str(" -----\r\n");
    f = CreateFileW(path, 0x80000000UL, FILE_SHARE_READ | FILE_SHARE_WRITE,
                    (void *)0, 3, FILE_ATTRIBUTE_NORMAL, (HANDLE)0);
    if (f == INVALID_HANDLE_VALUE) { log_str("(child log missing)\r\n"); return; }
    { char buf[512]; DWORD rd = 0;
      while (ReadFile(f, buf, 512, &rd, (void *)0) && rd > 0) log_raw(buf, rd); }
    CloseHandle(f);
    log_str("----- end child log -----\r\n");
}

static void launcher(void) {
    WCHAR exe[260]; DWORD i; WCHAR mainlog[300];
    make_path(mainlog, "jze2_log.txt");
    log_open_path(mainlog, 0);
    log_str("\r\n==== JzProbeE4a v3 START ====\r\n");
    log_kv_hex("LAUNCH tick", GetTickCount());
    if (!GetModuleFileNameW((void *)0, exe, 260)) { log_str("LAUNCH GetModuleFileNameW failed\r\n"); }
    for (i = 0; i < 3; i++) {
        WCHAR cmd[300]; DWORD k = 0, j; DWORD waitres, exitcode = 0;
        STARTUPINFOW si; PROCESS_INFORMATION pi;
        log_str("CASE BEGIN "); log_str(g_cases[i]); log_str("\r\n");
        log_close();
        cmd[k++] = '"';
        for (j = 0; exe[j]; j++) cmd[k++] = exe[j];
        cmd[k++] = '"'; cmd[k++] = ' ';
        for (j = 0; g_cases[i][j]; j++) cmd[k++] = (WCHAR)(unsigned char)g_cases[i][j];
        cmd[k] = 0;
        mem_zero(&si, sizeof(si)); si.cb = sizeof(si);
        mem_zero(&pi, sizeof(pi));
        if (!CreateProcessW(exe, cmd, (void *)0, (void *)0, FALSE, 0, (void *)0, (const WCHAR *)0, &si, &pi)) {
            log_open_path(mainlog, 0);
            log_kv_hex("CASE CreateProcessW gle", GetLastError());
            log_str("CASE END "); log_str(g_cases[i]); log_str(" spawn_failed\r\n");
            continue;
        }
        waitres = WaitForSingleObject(pi.hProcess, 30000);
        if (waitres == WAIT_TIMEOUT) {
            TerminateProcess(pi.hProcess, 0xDEAD0001);
            WaitForSingleObject(pi.hProcess, 5000);
        }
        GetExitCodeProcess(pi.hProcess, &exitcode);
        CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
        log_open_path(mainlog, 0);
        if (waitres == WAIT_TIMEOUT) log_str("CASE TIMEOUT (30s), child terminated\r\n");
        log_str("CASE END "); log_str(g_cases[i]);
        log_kv_hex(" exit", exitcode);
        embed_child_log(g_cases[i]);
    }
    log_str("==== JzProbeE4a v3 DONE ====\r\n");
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
    if (n > 0) {
        DWORD t;
        for (t = 0; t < 3; t++) {
            const char *c = g_cases[t]; DWORD m = 0; int eq = 1;
            while (c[m]) { if (name[m] != c[m]) { eq = 0; break; } m++; }
            if (eq && name[m] == 0) { child_main(name); ExitThread(0); }
        }
    }
    launcher();
    ExitThread(0);
}
