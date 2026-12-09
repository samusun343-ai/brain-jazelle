/* probe_jzff.c -- JzFF v2: バイトコード 0xFF (impdep2) の停止機序
 * 切り分け、捕捉再挑戦版 (WinCE 6.0 / ARM926EJ-S, PW-AJ2)
 *
 * v1 の実機判定 (reports/jzff-realdevice-results.md) で確定した
 * 「捕捉が不発だった理由」への対策版:
 *   (1) 発動条件が stage 変数 (0=進入前 / 1=進入中 / 2=復帰済) に
 *       依存していた。0xFF 実行下では stage は正常復帰の経路を経ずに
 *       「復帰済み」の値へ遷移しうることが実証され、stage==1 は両
 *       ケースとも一度もサンプルされなかった。
 *       -> v2 は多値の段階変数を廃止し、単調フラグ 2 本にする:
 *          g_ff_entered  (0->1 を BXJ 進入直前に立てる)
 *          g_ff_returned (0->1 を exec_jazelle 復帰直後に立てる)
 *          発動条件は「entered=1 かつ returned=0 のまま進入 tick から
 *          3 秒経過」のみ。フラグと tick 以外の状態には依存しない。
 *   (2) モニターループが早期に終了した。WaitForSingleObject(worker)
 *       が、GetExitCodeThread では STILL_ACTIVE のワーカーに対して
 *       WAIT_OBJECT_0 を返し、ループが beat 2-3 で終わっていた。
 *       -> v2 は WAIT_OBJECT_0 を鵜呑みにせず GetExitCodeThread で
 *          裏を取り、STILL_ACTIVE なら「見かけの復帰」として記録して
 *          ループを継続する。あわせてモニターに上限 25 秒 (親の
 *          タイムアウト 30 秒より短い) を設け、上限到達でも終了
 *          行を残す。捕捉後もモニターは heartbeat を続け、子の終了は
 *          親に委ねる。
 *   (3) ExitProcess / GetCurrentProcess の名前解決が失敗し 0 だった。
 *       -> v2 の子は自力終了を一切試みない (設計要件)。解決する
 *          API は v1 で解決成功した 4 件 (CreateThread /
 *          SuspendThread / GetThreadContext / GetExitCodeThread) と
 *          同じ方式 (GetProcAddressW による実行時解決) に、捕捉の
 *          2 回サンプリングに要る ResumeThread を加えた 5 件。
 *          解決失敗した API があっても記録して継続し、捕捉必須の
 *          4 件 (CreateThread / SuspendThread / ResumeThread /
 *          GetThreadContext) が欠けた場合のみモニター無しの単一
 *          スレッド動作へフォールバックする。
 *
 * 捕捉は 2 回サンプリングする: SuspendThread -> GetThreadContext
 * (全レジスタ記録) -> ResumeThread を行い、400ms 空けて再度同じ
 * サンプリングを行う。2 回の PC の一致/不一致が「同じ場所で止まって
 * いるか、動いているか」の材料になる。捕捉 API の成否・戻り値・
 * GetLastError は全て記録する (GLE は SetLastError(0) で初期化して
 * から読む)。
 *
 * 0xFF の停止自体は通算 4 回再現済み (JzSweep v2.2 / v2.3、JzFF v1
 * case 1 / case 2) で、プロセス局所の停止であることも確定している
 * (reports/jzff-realdevice-results.md)。本プローブの対象は 0xFF の
 * 機序のみ (Jazelle 状態データアボート一般 = E4b 領域への拡張は
 * しない)。
 *
 * ケース (子プロセス単位で分離、親が順に起動):
 *   case 0: 制御ケース。0xFE 単独 (HANDLER/254 で戻るはずの再確認)
 *   case 1: 本命。0xFF 単独 (v2.2/v2.3 / v1 と同一条件)
 *   case 2: 変形。HW バイトコード iconst_0..3 (0x03..0x06) の後に 0xFF
 *
 * ファイル (実行全体で新規作成はこの 4 つだけ。固定名方式、v1 と同名):
 *   jzff_summary.txt  親が書く集約ログ (逐次 flush)
 *   jzff_result.txt   子の結果 1 行 (固定名、毎ケース上書き)
 *   jzff_detail.txt   子の詳細ログ (固定名、毎ケース上書き)
 *   jzff_hb.txt       ハートビート (固定名、全ケース分を追記)
 * 親のタイムアウトはケースあたり 30 秒。
 *
 * 進入ハーネス・ケース表・分類方法は JzSweep (E4a v3 由来) と同一。
 * 前提 (ユーザーが述べた事実, 2026-12-06): 「winceにはjazelle対応が
 * 一切ないです」。有効化と観測は全てプローブ側で完結させる。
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
#define FF_CASE_TIMEOUT_MS 30000
#define FF_CAPTURE_DELAY_MS 3000
#define FF_CAPTURE_SAMPLE_GAP_MS 400
#define FF_MONITOR_CAP_MS 25000
#define FF_HB_INTERVAL_MS 250
/* 固定名ファイル (ケース別ファイルは作らない) */
#define FF_SUMMARY_NAME "jzff_summary.txt"
#define FF_RESULT_NAME "jzff_result.txt"
#define FF_DETAIL_NAME "jzff_detail.txt"
#define FF_HB_NAME "jzff_hb.txt"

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

/* ---------------- 進入記録 (JzSweep と同一方式) ---------------- */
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

/* ---------------- ログ共通 (JzSweep と同一) ---------------- */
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

/* ---------------- 実行領域 (JzSweep と同一) ---------------- */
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

/* バイトコード列を構築する (JzSweep の build_sequence と同一) */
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
    case 2: { /* 2 バイト分岐 */
        DWORD off = (DWORD)((long)SW_PAD_OFF - (long)op_pos);
        b[pos++] = (unsigned char)((off >> 8) & 0xFF);
        b[pos++] = (unsigned char)(off & 0xFF);
        } break;
    case 3: /* 4 バイト分岐 */
        put32be(b, &pos, (DWORD)((long)SW_PAD_OFF - (long)op_pos));
        break;
    case 4: { /* tableswitch */
        DWORD pad = (4 - ((op_pos + 1) & 3)) & 3, k;
        DWORD tgt = (DWORD)((long)SW_PAD_OFF - (long)op_pos);
        for (k = 0; k < pad; k++) b[pos++] = 0;
        put32be(b, &pos, tgt);
        put32be(b, &pos, 0);
        put32be(b, &pos, 0);
        put32be(b, &pos, tgt);
        } break;
    case 5: { /* lookupswitch */
        DWORD pad = (4 - ((op_pos + 1) & 3)) & 3, k;
        DWORD tgt = (DWORD)((long)SW_PAD_OFF - (long)op_pos);
        for (k = 0; k < pad; k++) b[pos++] = 0;
        put32be(b, &pos, tgt);
        put32be(b, &pos, 1);
        put32be(b, &pos, 0);
        put32be(b, &pos, tgt);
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

/* 分類 (JzSweep と同一) */
static const char *classify(const SweepCase *c, long *entry_out) {
    DWORD k;
    *entry_out = -1;
    for (k = 0; k < g_hit_detail; k++) {
        DWORD idx = g_hits[k].idx;
        if (idx == 260) continue;
        if (idx == (DWORD)c->op) { *entry_out = (long)idx; return "HANDLER"; }
        if (idx >= 256)          { *entry_out = (long)idx; return "SPECIAL"; }
        if (idx == 172)          { return "HW"; }
        *entry_out = (long)idx; return "OTHER";
    }
    return "NOHIT";
}

/* 結果 1 行 (JzSweep と同一形式):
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

/* ---------------- JzFF ケース定義 (v1 と同一) ----------------
 * 表の添字 = 子の引数 (s000..s002)。実体は JzSweep のケース表から
 * 対象エントリを複写して作る (case 2 は prep を差し替える)。 */
#define FF_NUM_CASES 3
static SweepCase g_ff_cases[FF_NUM_CASES];
static const char *g_ff_desc[FF_NUM_CASES] = {
    "control_fe", "ff_only", "ff_after_hw"
};

static void ff_init_cases(void) {
    DWORD i;
    for (i = 0; i < FF_NUM_CASES; i++) g_ff_cases[i] = g_sweep_cases[0xFE + (i ? 1 : 0)];
    /* case 0: 0xFE そのまま。case 1: 0xFF そのまま。
       case 2: 0xFF の前に iconst_0..3 (0x03..0x06) を置く */
    g_ff_cases[2].prep[0] = 0x03;
    g_ff_cases[2].prep[1] = 0x04;
    g_ff_cases[2].prep[2] = 0x05;
    g_ff_cases[2].prep[3] = 0x06;
    g_ff_cases[2].prep_len = 4;
    g_ff_cases[2].name = "impdep2_after_hw";
}

/* ---------------- スレッド系 API の実行時解決 ----------------
 * v1 と同じ方式 (シード表で実機検証済みの GetModuleHandleW /
 * GetProcAddressW で解決)。解決対象は 5 件: v1 で解決成功した
 * CreateThread / SuspendThread / GetThreadContext /
 * GetExitCodeThread に、2 回サンプリング用の ResumeThread を追加。
 * ExitProcess / GetCurrentProcess は v2 では解決も使用もしない
 * (子は自力終了しない設計)。解決失敗は記録して継続する。 */
typedef HANDLE (*PFN_CreateThread)(void *, DWORD, void *, void *, DWORD, DWORD *);
typedef DWORD (*PFN_SuspendThread)(HANDLE);
typedef DWORD (*PFN_ResumeThread)(HANDLE);
typedef BOOL (*PFN_GetThreadContext)(HANDLE, FF_CONTEXT *);
typedef BOOL (*PFN_GetExitCodeThread)(HANDLE, DWORD *);

static PFN_CreateThread pCreateThread = (PFN_CreateThread)0;
static PFN_SuspendThread pSuspendThread = (PFN_SuspendThread)0;
static PFN_ResumeThread pResumeThread = (PFN_ResumeThread)0;
static PFN_GetThreadContext pGetThreadContext = (PFN_GetThreadContext)0;
static PFN_GetExitCodeThread pGetExitCodeThread = (PFN_GetExitCodeThread)0;

static void *resolve_one(HANDLE hmod, const char *name) {
    WCHAR w[32]; DWORD i = 0;
    while (name[i] && i < 31) { w[i] = (WCHAR)(unsigned char)name[i]; i++; }
    w[i] = 0;
    return GetProcAddressW(hmod, w);
}

/* 解決したアドレスを detail に記録する。捕捉必須の 4 件
   (CreateThread / SuspendThread / ResumeThread / GetThreadContext)
   が揃えば 1。GetExitCodeThread は任意 (欠けても記録して継続)。 */
static int resolve_apis(void) {
    HANDLE hmod = GetModuleHandleW(L"coredll.dll");
    log_kv_hex("FF coredll_handle", (DWORD)hmod);
    if (!hmod) return 0;
    pCreateThread = (PFN_CreateThread)resolve_one(hmod, "CreateThread");
    pSuspendThread = (PFN_SuspendThread)resolve_one(hmod, "SuspendThread");
    pResumeThread = (PFN_ResumeThread)resolve_one(hmod, "ResumeThread");
    pGetThreadContext = (PFN_GetThreadContext)resolve_one(hmod, "GetThreadContext");
    pGetExitCodeThread = (PFN_GetExitCodeThread)resolve_one(hmod, "GetExitCodeThread");
    log_kv_hex("FF api_CreateThread", (DWORD)pCreateThread);
    log_kv_hex("FF api_SuspendThread", (DWORD)pSuspendThread);
    log_kv_hex("FF api_ResumeThread", (DWORD)pResumeThread);
    log_kv_hex("FF api_GetThreadContext", (DWORD)pGetThreadContext);
    log_kv_hex("FF api_GetExitCodeThread", (DWORD)pGetExitCodeThread);
    log_str("FF api_ExitProcess=not_resolved_by_design (v2 child never self-terminates)\r\n");
    return (pCreateThread && pSuspendThread && pResumeThread && pGetThreadContext) ? 1 : 0;
}

/* ---------------- ワーカー / モニター共有状態 ----------------
 * v2 は単調フラグ 2 本のみ (v1 の多値 stage は廃止):
 *   g_ff_entered:  0 -> 1 を BXJ 進入直前 (config 書込み完了後) に立てる
 *   g_ff_returned: 0 -> 1 を exec_jazelle 復帰直後に立てる
 * どちらも 1 になったら戻らない。ワーカーが書き、モニターが読む。
 * 単一ワードの読み書きのみで同期する。 */
static volatile DWORD g_ff_entered = 0;
static volatile DWORD g_ff_returned = 0;
static volatile DWORD g_ff_enter_tick = 0;
static DWORD g_ff_worker_status = 0;

/* 段階マーカー (JzSweep v2.1 以降と同方式): 結果ファイル (固定名) に
   到達段階を上書きする。最終結果が書かれれば結果行に上書きされる。 */
static void child_write_stage(DWORD ci, const char *stage, DWORD st) {
    const SweepCase *c = &g_ff_cases[ci];
    WCHAR path[300];
    log_close();
    make_path(path, FF_RESULT_NAME);
    log_open_path(path, 1);
    log_str("STAGE op=0x"); log_hex8(c->op);
    log_str(" "); log_str(stage);
    log_str(" status="); log_dec(st);
    log_str("\r\n");
    log_close();
    make_path(path, FF_DETAIL_NAME);
    log_open_path(path, 0);
}

/* 結果ファイル (固定名) に結果 1 行を書く */
static void child_write_result(DWORD ci, const char *cls, long entry, DWORD st) {
    const SweepCase *c = &g_ff_cases[ci];
    WCHAR path[300];
    log_close();
    make_path(path, FF_RESULT_NAME);
    log_open_path(path, 1);
    log_result_line(c, cls, entry, st);
    log_str("\r\n");
    log_close();
    make_path(path, FF_DETAIL_NAME);
    log_open_path(path, 0);
}

/* ワーカー本体: JzSweep の run_case と同じ進入手順。setup はメイン側で
   済ませてある前提。結果ファイルと detail への記録まで行う。 */
static void worker_run(DWORD ci) {
    const SweepCase *c = &g_ff_cases[ci];
    DWORD st;
    const char *cls; long entry;
    log_str("STEP: write JPR=0x1200, JMCR=0x20000001\r\n");
    write_jpr(0x1200);
    write_jmcr(0x20000001);
    log_str("STEP: config written, before BXJ\r\n");
    child_write_stage(ci, "config_written", 0xFF);
    /* ここから BXJ まで (exec_jazelle 内) システムコール・スリープなし。
       entered フラグと enter_tick はメモリ書き込みのみで立てる
       (GetTickCount はメモリ読み相当の軽量呼び出しで v1 と同一位置) */
    g_ff_enter_tick = GetTickCount();
    g_ff_entered = 1;
    st = exec_jazelle();
    g_ff_returned = 1;
    log_str("STEP: returned from exec_jazelle\r\n");
    log_kv_hex("Sweep status", st);
    log_kv_hex("Sweep status_global", g_e2_status);
    dump_records();
    cls = classify(c, &entry);
    log_str("SWEEP_RESULT ");
    log_result_line(c, cls, entry, st);
    log_str("\r\n");
    write_jmcr(0);
    write_jpr(0);
    log_str("STEP: restored JMCR=0 JPR=0\r\n");
    g_ff_worker_status = st;
    child_write_stage(ci, "returned", st);
    child_write_result(ci, cls, entry, st);
}

static DWORD worker_proc(void *param) {
    worker_run((DWORD)param);
    return 0;
}

/* セットアップとログ (メインスレッド側、ワーカー生成前に行う) */
static int child_setup(DWORD ci) {
    const SweepCase *c = &g_ff_cases[ci];
    DWORD jidr, seqlen, i;
    if (!setup_areas()) { log_str("FF setup_areas FAILED (VirtualAlloc)\r\n"); return 0; }
    seqlen = build_sequence(c);
    *(DWORD *)g_e2_locals = g_array;
    *(DWORD *)(g_e2_locals + 4) = (c->flags & 1) ? (g_bytecode + SW_PAD_OFF) : 0;
    g_e2_local0 = g_array;
    log_kv_hex("FF table", g_e2_table);
    log_kv_hex("FF jstack", g_e2_jstack);
    log_kv_hex("FF locals", g_e2_locals);
    log_kv_hex("FF bytecode_addr", g_bytecode);
    log_kv_hex("FF bytecode_end", g_bytecode + 256);
    log_kv_hex("FF array_addr", g_array);
    /* 停止時 PC の所属判定用にスタブ領域の範囲を記録する */
    log_kv_hex("FF stub_first_addr", jz_stub_addrs[0]);
    log_kv_hex("FF stub255_addr", jz_stub_addrs[255]);
    log_kv_hex("FF stub_last_addr", jz_stub_addrs[263]);
    log_kv_hex("FF exec_jazelle_addr", (DWORD)&exec_jazelle);
    log_kv_hex("FF local1", *(DWORD *)(g_e2_locals + 4));
    log_str("FF seq len="); log_dec(seqlen); log_str(" bytes=");
    { unsigned char *b = (unsigned char *)g_bytecode;
      for (i = 0; i < seqlen; i++) { if (i) log_str(" "); log_hex8(b[i]); } }
    log_str("\r\n");
    jidr = read_jidr();
    log_kv_hex("E1 jidr", jidr);
    reset_records();
    g_e2_form_operand = g_bytecode;
    g_e2_form_lr = g_bytecode;
    return 1;
}

/* ---------------- ハートビート ----------------
 * 1 行: HB case=N tick=0x........ entered=E returned=R beats=B
 * v1 の stage= の代わりに単調フラグ 2 本を記録する。 */
static HANDLE g_hb = (HANDLE)0;
static void hb_open(void) {
    WCHAR path[300];
    make_path(path, FF_HB_NAME);
    g_hb = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                       (void *)0, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, (HANDLE)0);
    if (g_hb != INVALID_HANDLE_VALUE)
        SetFilePointer(g_hb, 0, (long *)0, FILE_END);
}
static void hb_close(void) {
    if (g_hb && g_hb != INVALID_HANDLE_VALUE) CloseHandle(g_hb);
    g_hb = (HANDLE)0;
}
static void hb_line(DWORD ci, DWORD beats) {
    char buf[128]; DWORD n = 0, wr = 0, v, i;
    const char *pfx = "HB case=";
    while (*pfx) buf[n++] = *pfx++;
    buf[n++] = (char)('0' + (ci % 10));
    pfx = " tick=0x"; while (*pfx) buf[n++] = *pfx++;
    v = GetTickCount();
    for (i = 0; i < 8; i++) { DWORD nib = (v >> ((7 - i) * 4)) & 0xF; buf[n++] = (char)(nib < 10 ? '0' + nib : 'A' + (nib - 10)); }
    pfx = " entered="; while (*pfx) buf[n++] = *pfx++;
    buf[n++] = (char)('0' + (g_ff_entered ? 1 : 0));
    pfx = " returned="; while (*pfx) buf[n++] = *pfx++;
    buf[n++] = (char)('0' + (g_ff_returned ? 1 : 0));
    pfx = " beats="; while (*pfx) buf[n++] = *pfx++;
    { char tmp[10]; DWORD tn = 0; v = beats;
      if (v == 0) tmp[tn++] = '0';
      while (v) { tmp[tn++] = (char)('0' + (v % 10)); v /= 10; }
      while (tn) buf[n++] = tmp[--tn]; }
    buf[n++] = '\r'; buf[n++] = '\n';
    if (g_hb && g_hb != INVALID_HANDLE_VALUE) { WriteFile(g_hb, buf, n, &wr, (void *)0); FlushFileBuffers(g_hb); }
}

/* ---------------- モニターの捕捉処理 (v2: 2 回サンプリング) ----------------
 * entered=1 / returned=0 のまま FF_CAPTURE_DELAY_MS 経過したら 1 回だけ
 * 呼ばれる。各サンプルは SuspendThread -> GetThreadContext -> ResumeThread
 * の順で、成否・戻り値・GLE を全て記録する。捕捉後、子は自力終了せず
 * モニターへ戻る (子の終了は親の TerminateProcess に委ねる)。 */
typedef struct {
    DWORD tick;
    DWORD suspend_ok;    /* SuspendThread が失敗しなかった */
    DWORD suspend_prev;  /* SuspendThread の戻り値 (前回 suspend count) */
    DWORD suspend_gle;
    DWORD gtc_ok;        /* GetThreadContext が成功した */
    DWORD gtc_flags;     /* 成功/最終試行に使った ContextFlags */
    DWORD gtc_gle;
    DWORD resume_ok;
    DWORD resume_prev;   /* ResumeThread の戻り値 (残り suspend count) */
    DWORD resume_gle;
    DWORD pc, psr, sp, lr;
    DWORD r[13];
} FFSample;

static DWORD g_ff_ctx_buf[160]; /* FF_CONTEXT (244 バイト) + 余裕 */

static void capture_sample(HANDLE hworker, FFSample *s) {
    FF_CONTEXT *ctx = (FF_CONTEXT *)g_ff_ctx_buf;
    DWORD prev, attempt;
    mem_zero(s, sizeof(*s));
    s->tick = GetTickCount();
    /* --- Suspend --- */
    SetLastError(0);
    prev = pSuspendThread(hworker);
    s->suspend_gle = GetLastError();
    if (prev == 0xFFFFFFFFUL) {
        s->suspend_ok = 0;
        return; /* suspend できていないので resume はしない */
    }
    s->suspend_ok = 1;
    s->suspend_prev = prev;
    /* --- GetThreadContext: BER (実機動作確認済み) と同じ
           CONTEXT_FULL=0x47 を第一に試し、失敗したら 0x3 でも試す --- */
    for (attempt = 0; attempt < 2 && !s->gtc_ok; attempt++) {
        DWORD fl = (attempt == 0) ? FF_CONTEXT_FULL : 0x3UL;
        mem_zero(g_ff_ctx_buf, sizeof(g_ff_ctx_buf));
        ctx->ContextFlags = fl;
        SetLastError(0);
        s->gtc_ok = pGetThreadContext(hworker, ctx) ? 1 : 0;
        s->gtc_gle = GetLastError();
        s->gtc_flags = fl;
    }
    if (s->gtc_ok) {
        DWORD i;
        s->pc = ctx->Pc; s->psr = ctx->Psr;
        s->sp = ctx->Sp; s->lr = ctx->Lr;
        for (i = 0; i < 13; i++) s->r[i] = (&ctx->R0)[i];
    }
    /* --- Resume (suspend と対にする) --- */
    SetLastError(0);
    prev = pResumeThread(hworker);
    s->resume_gle = GetLastError();
    if (prev == 0xFFFFFFFFUL) {
        s->resume_ok = 0;
    } else {
        s->resume_ok = 1;
        s->resume_prev = prev;
    }
}

static void log_sample(DWORD n, const FFSample *s) {
    DWORD i;
    log_str("CAPTURE sample"); log_dec(n); log_str("\r\n");
    log_kv_hex("CAPTURE s_tick", s->tick);
    if (s->suspend_ok) {
        log_kv_dec("CAPTURE s_suspend_prev", s->suspend_prev);
    } else {
        log_str("CAPTURE s_suspend FAILED\r\n");
    }
    log_kv_hex("CAPTURE s_suspend_gle", s->suspend_gle);
    if (s->suspend_ok) {
        log_str("CAPTURE s_gtc "); log_str(s->gtc_ok ? "OK\r\n" : "FAILED\r\n");
        log_str("CAPTURE s_gtc_flags=0x"); log_hex32(s->gtc_flags); log_str("\r\n");
        log_kv_hex("CAPTURE s_gtc_gle", s->gtc_gle);
        if (s->gtc_ok) {
            log_kv_hex("CAPTURE s_pc", s->pc);
            log_kv_hex("CAPTURE s_psr", s->psr);
            log_kv_dec("CAPTURE s_jbit", (s->psr >> 24) & 1);
            log_kv_hex("CAPTURE s_sp", s->sp);
            log_kv_hex("CAPTURE s_lr", s->lr);
            for (i = 0; i < 13; i++) {
                log_str("CAPTURE s_r"); log_dec(i); log_str("=0x"); log_hex32(s->r[i]); log_str("\r\n");
            }
        }
        if (s->resume_ok) {
            log_kv_dec("CAPTURE s_resume_prev", s->resume_prev);
        } else {
            log_str("CAPTURE s_resume FAILED\r\n");
        }
        log_kv_hex("CAPTURE s_resume_gle", s->resume_gle);
    }
}

/* 捕捉結果を結果ファイルへ書く (親の検証を通る通常形式 + 捕捉項目) */
static void capture_write_result(DWORD ci, const FFSample *s1, const FFSample *s2) {
    const SweepCase *c = &g_ff_cases[ci];
    WCHAR path[300];
    const FFSample *rep = s1->gtc_ok ? s1 : s2; /* 代表サンプル */
    log_close();
    make_path(path, FF_RESULT_NAME);
    log_open_path(path, 1);
    log_str("op=0x"); log_hex8(c->op);
    log_str(" name="); log_str(c->name);
    if (s1->gtc_ok || s2->gtc_ok) {
        log_str(" class=CAPTURED entry=- status=-");
        log_str(" pc=0x"); log_hex32(rep->pc);
        log_str(" psr=0x"); log_hex32(rep->psr);
        log_str(" jbit="); log_dec((rep->psr >> 24) & 1);
        log_str(" sp=0x"); log_hex32(rep->sp);
        log_str(" lr=0x"); log_hex32(rep->lr);
        if (s1->gtc_ok && s2->gtc_ok) {
            log_str(" s1_pc=0x"); log_hex32(s1->pc);
            log_str(" s2_pc=0x"); log_hex32(s2->pc);
            log_str(" pc_same="); log_dec(s1->pc == s2->pc ? 1 : 0);
            log_str(" psr_same="); log_dec(s1->psr == s2->psr ? 1 : 0);
        } else {
            log_str(" samples_ok="); log_dec((s1->gtc_ok ? 1 : 0) + (s2->gtc_ok ? 1 : 0));
        }
        log_str(" suspend_prev="); log_dec(rep->suspend_prev);
        log_str(" gtc_flags=0x"); log_hex32(rep->gtc_flags);
    } else {
        log_str(" class=CAPTURE_FAIL entry=- status=-");
        log_str(" s1_suspend_ok="); log_dec(s1->suspend_ok);
        log_str(" s1_suspend_gle=0x"); log_hex32(s1->suspend_gle);
        log_str(" s1_gtc_gle=0x"); log_hex32(s1->gtc_gle);
        log_str(" s2_suspend_ok="); log_dec(s2->suspend_ok);
        log_str(" s2_suspend_gle=0x"); log_hex32(s2->suspend_gle);
        log_str(" s2_gtc_gle=0x"); log_hex32(s2->gtc_gle);
    }
    log_str("\r\n");
    log_close();
    make_path(path, FF_DETAIL_NAME);
    log_open_path(path, 0);
}

static void monitor_capture(DWORD ci, HANDLE hworker) {
    FFSample s1, s2;
    log_str("CAPTURE begin\r\n");
    log_kv_hex("CAPTURE tick", GetTickCount());
    log_kv_hex("CAPTURE enter_tick", g_ff_enter_tick);
    log_kv_dec("CAPTURE elapsed_ms", (DWORD)(GetTickCount() - g_ff_enter_tick));
    capture_sample(hworker, &s1);
    log_sample(1, &s1);
    Sleep(FF_CAPTURE_SAMPLE_GAP_MS);
    capture_sample(hworker, &s2);
    log_sample(2, &s2);
    if (s1.gtc_ok && s2.gtc_ok) {
        log_kv_dec("CAPTURE pc_same", s1.pc == s2.pc ? 1 : 0);
        log_kv_dec("CAPTURE psr_same", s1.psr == s2.psr ? 1 : 0);
        log_kv_hex("CAPTURE pc_s1", s1.pc);
        log_kv_hex("CAPTURE pc_s2", s2.pc);
    }
    capture_write_result(ci, &s1, &s2);
    log_str("CAPTURE end (child stays alive; parent terminates)\r\n");
}

/* ---------------- 子プロセス ---------------- */
static void child_main(DWORD ci) {
    const SweepCase *c = &g_ff_cases[ci];
    WCHAR path[300];
    int apis_ok;
    make_path(path, FF_DETAIL_NAME);
    log_open_path(path, 1);
    log_str("CHILD START case="); log_dec(ci);
    log_str(" op=0x"); log_hex8(c->op);
    log_str(" name="); log_str(c->name);
    log_str(" desc="); log_str(g_ff_desc[ci]);
    log_str(" (jzff v2)\r\n");
    log_str("FF design=v2 flags=entered/returned(no stage) capture=unconditional_after_delay samples=2 child_never_self_terminates\r\n");
    log_kv_hex("CHILD tick", GetTickCount());
    apis_ok = resolve_apis();
    if (!child_setup(ci)) { log_close(); ExitThread(3); }
    hb_open();
    { /* ハートビート開始行 */
        char hdr[64]; DWORD n = 0, wr = 0; const char *p = "HB START case=";
        while (*p) hdr[n++] = *p++;
        hdr[n++] = (char)('0' + (ci % 10));
        p = " op=0x"; while (*p) hdr[n++] = *p++;
        { DWORD v = c->op; DWORD nib;
          nib = (v >> 4) & 0xF; hdr[n++] = (char)(nib < 10 ? '0' + nib : 'A' + (nib - 10));
          nib = v & 0xF; hdr[n++] = (char)(nib < 10 ? '0' + nib : 'A' + (nib - 10)); }
        hdr[n++] = '\r'; hdr[n++] = '\n';
        if (g_hb && g_hb != INVALID_HANDLE_VALUE) { WriteFile(g_hb, hdr, n, &wr, (void *)0); FlushFileBuffers(g_hb); }
    }
    if (!apis_ok) {
        /* フォールバック: モニター無しの単一スレッド動作 (v2.3 相当)。
           親のタイムアウト (30 秒) が回収する。 */
        log_str("FF API resolve incomplete -> fallback single-thread (no monitor)\r\n");
        worker_run(ci);
        log_str("CHILD END case="); log_dec(ci); log_str("\r\n");
        hb_close();
        log_close();
        ExitThread(0);
    }
    {
        HANDLE hworker; DWORD tid = 0, beats = 0, wr;
        DWORD mon_start, spurious = 0;
        int captured = 0, worker_done = 0, cap_reached = 0;
        hworker = pCreateThread((void *)0, 0, (void *)worker_proc, (void *)ci, 0, &tid);
        if (!hworker) {
            DWORD gle = GetLastError();
            log_str("FF CreateThread FAILED -> fallback single-thread\r\n");
            log_kv_hex("FF createthread_gle", gle);
            worker_run(ci);
            log_str("CHILD END case="); log_dec(ci); log_str("\r\n");
            hb_close();
            log_close();
            ExitThread(0);
        }
        log_kv_hex("FF worker_tid", tid);
        mon_start = GetTickCount();
        /* モニターループ: 250ms ごとにハートビートを書く。
           v1 の反省: WAIT_OBJECT_0 だけでは終わらない。
           GetExitCodeThread で STILL_ACTIVE が返るうちは「見かけの
           復帰」として記録し、ループを継続する。 */
        for (;;) {
            wr = WaitForSingleObject(hworker, FF_HB_INTERVAL_MS);
            beats++;
            hb_line(ci, beats);
            if (wr == WAIT_OBJECT_0) {
                DWORD wexit = 0; int alive = 0;
                if (pGetExitCodeThread) {
                    SetLastError(0);
                    if (pGetExitCodeThread(hworker, &wexit) && wexit == STILL_ACTIVE)
                        alive = 1;
                }
                if (!alive) { worker_done = 1; break; }
                spurious++;
                if (spurious <= 5) {
                    log_str("MONITOR wait=OBJECT_0 but worker STILL_ACTIVE; continue\r\n");
                    log_kv_dec("MONITOR spurious_count", spurious);
                }
            }
            /* 捕捉の発動: フラグと tick のみで判断する (無条件) */
            if (!captured && g_ff_entered && !g_ff_returned &&
                (DWORD)(GetTickCount() - g_ff_enter_tick) >= FF_CAPTURE_DELAY_MS) {
                captured = 1;
                log_str("MONITOR capture trigger\r\n");
                log_kv_dec("MONITOR hb_beats_at_capture", beats);
                log_kv_hex("MONITOR tick_at_capture", GetTickCount());
                monitor_capture(ci, hworker);
                /* 捕捉後もモニターは継続する。子の終了は親に委ねる */
            }
            if ((DWORD)(GetTickCount() - mon_start) >= FF_MONITOR_CAP_MS) {
                cap_reached = 1;
                log_str("MONITOR cap reached; monitor ends (parent will reap)\r\n");
                break;
            }
        }
        {
            DWORD wexit = 0; int have_exit = 0;
            if (pGetExitCodeThread) {
                SetLastError(0);
                if (pGetExitCodeThread(hworker, &wexit)) have_exit = 1;
            }
            if (have_exit) log_kv_hex("FF worker_exit", wexit);
            else log_str("FF worker_exit=unknown (GetExitCodeThread unavailable/failed)\r\n");
            log_kv_dec("MONITOR hb_beats_total", beats);
            log_kv_dec("MONITOR captured", captured ? 1 : 0);
            log_kv_dec("MONITOR worker_done", worker_done ? 1 : 0);
            log_kv_dec("MONITOR cap_reached", cap_reached ? 1 : 0);
            log_kv_dec("MONITOR spurious_total", spurious);
            log_str("CHILD END case="); log_dec(ci); log_str("\r\n");
        }
        CloseHandle(hworker);
        hb_close();
        log_close();
        ExitThread(0);
    }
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

static void parent_write_sentinel(void) {
    static const char sentinel[] = "PENDING\r\n";
    WCHAR path[300]; HANDLE f; DWORD wr = 0;
    make_path(path, FF_RESULT_NAME);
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

static int result_line_valid(const char *buf, DWORD op) {
    int hi, lo;
    if (!(buf[0] == 'o' && buf[1] == 'p' && buf[2] == '=' &&
          buf[3] == '0' && buf[4] == 'x')) return 0;
    hi = hexval(buf[5]); lo = hexval(buf[6]);
    if (hi < 0 || lo < 0) return 0;
    if ((DWORD)(hi * 16 + lo) != op) return 0;
    return str_contains(buf, " class=");
}

/* 結果ファイルを読み、検証できればその 1 行を buf に残す (長さを返す)。
   読めない/検証できない場合は 0。raw は生内容 (1 行化済み)。 */
static DWORD parent_read_result(DWORD op, char *buf, DWORD bufsz) {
    WCHAR path[300]; HANDLE f;
    DWORD rd = 0, n = 0;
    make_path(path, FF_RESULT_NAME);
    f = CreateFileW(path, 0x80000000UL, FILE_SHARE_READ | FILE_SHARE_WRITE,
                    (void *)0, 3, FILE_ATTRIBUTE_NORMAL, (HANDLE)0);
    if (f == INVALID_HANDLE_VALUE) { buf[0] = 0; return 0; }
    if (ReadFile(f, buf, bufsz - 1, &rd, (void *)0)) n = rd;
    CloseHandle(f);
    buf[n] = 0;
    while (n > 0 && (buf[n - 1] == '\r' || buf[n - 1] == '\n')) buf[--n] = 0;
    { DWORD i; for (i = 0; i < n; i++) if (buf[i] == '\r' || buf[i] == '\n') buf[i] = ' '; }
    if (n == 0 || !result_line_valid(buf, op)) return 0;
    return n;
}

/* 分類の内部番号: 0=HANDLER 1=HW 2=SPECIAL 3=OTHER 4=NOHIT 5=FAULT
   6=TIMEOUT 7=NORESULT 8=CAPTURED 9=CAPTURE_FAIL */
static int parent_record_result(DWORD ci, DWORD exitcode, int timed_out) {
    const SweepCase *c = &g_ff_cases[ci];
    char buf[512];
    DWORD n = parent_read_result(c->op, buf, sizeof(buf));
    if (n > 0) {
        log_raw(buf, n);
        if (timed_out) log_str(" note=killed_after_result");
        log_kv_hex(" exit", exitcode);
        if (str_contains(buf, "class=CAPTURED")) return 8;
        if (str_contains(buf, "class=CAPTURE_FAIL")) return 9;
        if (str_contains(buf, "class=HANDLER")) return 0;
        if (str_contains(buf, "class=SPECIAL")) return 2;
        if (str_contains(buf, "class=OTHER")) return 3;
        if (str_contains(buf, "class=NOHIT")) return 4;
        if (str_contains(buf, "class=HW")) return 1;
        return 7;
    }
    /* 検証できる結果行が無い: 生内容を raw= として併記する */
    log_str("op=0x"); log_hex8(c->op);
    log_str(" name="); log_str(c->name);
    if (timed_out) log_str(" class=TIMEOUT entry=- status=- hits=-");
    else if (exitcode != 0) log_str(" class=FAULT entry=- status=- hits=-");
    else log_str(" class=NORESULT entry=- status=- hits=-");
    log_str(" raw="); log_str(buf);
    log_kv_hex(" exit", exitcode);
    if (timed_out) return 6;
    if (exitcode != 0) return 5;
    return 7;
}

static void launcher(void) {
    WCHAR exe[260]; DWORD i; WCHAR sumlog[300];
    DWORD tally[10];
    for (i = 0; i < 10; i++) tally[i] = 0;
    make_path(sumlog, FF_SUMMARY_NAME);
    log_open_path(sumlog, 1);
    log_str("==== JzFF v2 START ====\r\n");
    log_str("cases=3 (0:control 0xFE, 1:0xFF, 2:0xFF after HW iconst_0..3) timeout_ms=");
    log_dec(FF_CASE_TIMEOUT_MS); log_str(" capture_delay_ms=");
    log_dec(FF_CAPTURE_DELAY_MS); log_str(" capture_samples=2 sample_gap_ms=");
    log_dec(FF_CAPTURE_SAMPLE_GAP_MS); log_str(" monitor_cap_ms=");
    log_dec(FF_MONITOR_CAP_MS); log_str("\r\n");
    log_kv_hex("LAUNCH tick", GetTickCount());
    if (!GetModuleFileNameW((void *)0, exe, 260)) { log_str("LAUNCH GetModuleFileNameW failed\r\n"); }
    for (i = 0; i < FF_NUM_CASES; i++) {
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
        /* 進捗行: どのケースの実行中だったかを summary に残す */
        log_str("CASE case="); log_dec(i);
        log_str(" op=0x"); log_hex8(g_ff_cases[i].op);
        log_str(" name="); log_str(g_ff_cases[i].name);
        log_str(" desc="); log_str(g_ff_desc[i]);
        log_str(" launching");
        log_kv_hex(" tick", GetTickCount());
        parent_write_sentinel();
        if (!CreateProcessW(exe, cmd, (void *)0, (void *)0, FALSE, 0, (void *)0, (const WCHAR *)0, &si, &pi)) {
            log_str("op=0x"); log_hex8(g_ff_cases[i].op);
            log_str(" name="); log_str(g_ff_cases[i].name);
            log_str(" class=NORESULT spawn_failed");
            log_kv_hex(" gle", GetLastError());
            tally[7]++;
            continue;
        }
        waitres = WaitForSingleObject(pi.hProcess, FF_CASE_TIMEOUT_MS);
        if (waitres == WAIT_TIMEOUT) {
            TerminateProcess(pi.hProcess, 0xDEAD0001);
            WaitForSingleObject(pi.hProcess, 5000);
        }
        GetExitCodeProcess(pi.hProcess, &exitcode);
        CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
        cls = parent_record_result(i, exitcode, waitres == WAIT_TIMEOUT);
        tally[cls]++;
    }
    log_str("==== JzFF v2 DONE ====\r\n");
    log_str("TALLY HANDLER="); log_dec(tally[0]);
    log_str(" HW="); log_dec(tally[1]);
    log_str(" SPECIAL="); log_dec(tally[2]);
    log_str(" OTHER="); log_dec(tally[3]);
    log_str(" NOHIT="); log_dec(tally[4]);
    log_str(" FAULT="); log_dec(tally[5]);
    log_str(" TIMEOUT="); log_dec(tally[6]);
    log_str(" NORESULT="); log_dec(tally[7]);
    log_str(" CAPTURED="); log_dec(tally[8]);
    log_str(" CAPTURE_FAIL="); log_dec(tally[9]);
    log_str("\r\n");
    log_close();
    ExitThread(0);
}

/* ---------------- エントリ (pe-link47 --entry ce_entry) ---------------- */
void ce_entry(void) {
    LPWSTR cmd = GetCommandLineW();
    DWORD i = 0; char name[32]; DWORD n = 0;
    ff_init_cases();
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
        if (ci < FF_NUM_CASES) { child_main(ci); ExitThread(0); }
    }
    launcher();
    ExitThread(0);
}
