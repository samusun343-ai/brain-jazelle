/* probe_jzall2.c -- JzAll2: JzAll v1 の未実施分だけを測る修正版
 * (WinCE 6.0 / ARM926EJ-S, PW-AJ2)
 *
 * 背景: JzAll v1 実機実行 (2026-12-11) は startup 2 件 + FP=0
 * スイープ 0x00-0xFE の 255 件まで進み、スイープ末尾の 0xFF で
 * 子が停止した状態で回収された (1 件あたり中央値 3.77 秒)。
 * 本版は未実施分だけを測る:
 *   [sweep_fp1] スイープ 256-510: opcode 0x00-0xFE (JMCR=
 *              0x60000001, FP=1)。スイープから 0xFF を外す
 *              (0xFF は最後尾の ff_mechanism で測る)。
 *   [extra]    追加ケース 2-67 (66 件): ゼロ除算 / 除算
 *              オーバーフロー / 専用エントリ・例外条件 /
 *              配列レイアウト (v1 と同一のケース定義)。
 *   [write_order] 追加ケース 73-74 (2 件)。
 *   [cp14_access] 追加ケース 68-72 (5 件)。ff_mechanism の
 *              直前に置く (CP14 読取りが未定義命令例外になる
 *              可能性があり、例外捕捉の前提が崩れた場合の
 *              影響を最後尾側に寄せるため。README 参照)。
 *   [ff]       0xFF 機序 3 件 (最後尾): 0xFE 制御、0xFF 単独、
 *              HW バイトコードの後の 0xFF。捕捉はワーカー側
 *              メモリに依存しない時間だけの無条件発動
 *              (ケース開始から 4000ms で SuspendThread ->
 *              GetThreadContext を 2 回サンプリング)。
 * 合計 331 件。ケース定義 (jz_all_cases.h / jz_sweep_cases.h) と
 * 進入 asm・記録スタブは v1 とバイト同一の部品を使う。測定の
 * 意味論は v1 から変えず、変更は待機と I/O の削減に限る:
 *   - ログはメモリにバッファし、境界 (ケース起動行、段階
 *     マーカー、BXJ 直前、結果ファイル、ケース結果行) で
 *     まとめて書いて FlushFileBuffers する。v1 は断片ごとに
 *     WriteFile + FlushFileBuffers しており、これが 1 件
 *     3.77 秒の主因とみられる (reports/jzall2-build.md)。
 *   - 親の待ちは 200ms 刻みの分割待ち + 終了コード確認にし、
 *     タイムアウト時は TerminateProcess の前に
 *     TIMEOUT_DETECTED 行を記録して flush する。
 *   - 固定名 4 ファイル (jzall2_summary.txt /
 *     jzall2_result.txt / jzall2_detail.txt / jzall2_hb.txt)。
 *     ケース別ファイルは作らない。
 * 安全設計は v1 と同一 (閉じたバイトコード列、自前配列のみ、
 * JMCR 設定から BXJ の間にシステムコールなし、等)。
 */
#include "wincedef.h"

DWORD read_jidr(void);
void write_jmcr(DWORD v);
void write_jpr(DWORD v);
DWORD read_jmcr(void);
DWORD read_jpr(void);
DWORD read_joscr(void);
void write_joscr(DWORD v);
DWORD exec_jazelle(void);
void jz_arm_exit_stub(void);
extern DWORD jz_stub_addrs[264];

#include "jz_sweep_cases.h"
#include "jz_all_cases.h"

#define A_TIMEOUT_MS 10000
#define A_FF_TIMEOUT_MS 12000
#define A_SUMMARY_NAME "jzall2_summary.txt"
#define A_RESULT_NAME "jzall2_result.txt"
#define A_DETAIL_NAME "jzall2_detail.txt"
#define A_HB_NAME "jzall2_hb.txt"
#define JMCR_FP0 0x20000001UL
#define JMCR_FP1 0x60000001UL
#define SW_PAD_OFF 200

/* 0xFF 捕捉 (モニター) の定数。発動は経過時間のみで判断する */
#define FF_CAPTURE_DELAY_MS 4000
#define FF_CAPTURE_SAMPLE_GAP_MS 400
#define FF_MONITOR_CAP_MS 10000
#define FF_HB_INTERVAL_MS 250
#define FF_NUM_CASES 3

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

/* ---------------- 進入記録 (JzExtra と同一方式: 全エントリで
 * メモリ採取を行う。r6 が Java スタック範囲外なら mem_mask=0) -------- */
#define A_MAX_DETAIL 24
typedef struct {
    DWORD idx, lr, cpsr;
    DWORD r[13];
    DWORD saved_lr;
    DWORD mem_valid;
    DWORD mem_mask;
    DWORD mem_m8, mem_m4, mem_0, mem_p4;
} AHit;
static AHit g_hits[A_MAX_DETAIL];
static DWORD g_hit_detail = 0;
static DWORD g_hit_total = 0;
static DWORD g_jstack_lo = 0, g_jstack_hi = 0;
static DWORD g_jidr = 0;

void jz_record_hit(DWORD idx, DWORD java_pc, DWORD *saved, DWORD cpsr) {
    DWORD i;
    g_e2_last_idx = idx;
    if (idx < 264) g_e2_hit_count[idx]++;
    g_hit_total++;
    if (g_hit_detail < A_MAX_DETAIL) {
        AHit *h = &g_hits[g_hit_detail++];
        h->idx = idx; h->lr = java_pc; h->cpsr = cpsr;
        for (i = 0; i < 13; i++) h->r[i] = saved[i];
        h->saved_lr = saved[13];
        h->mem_valid = 0;
        h->mem_mask = 0;
        h->mem_m8 = h->mem_m4 = h->mem_0 = h->mem_p4 = 0;
        {
            DWORD sp = saved[6]; /* r6 = Java SP (規約) */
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

/* ---------------- ログ共通 (JzSweep 系と同一) ---------------- */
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
/* JzAll2 の高速化の核: ログ断片をメモリにバッファし、境界で
 * まとめて書いて FlushFileBuffers する。v1 は log_raw のたび
 * (log_dec は 1 桁ごと) に WriteFile + FlushFileBuffers して
 * おり、1 ケースで約 250 回の flush が SD への同期書込みに
 * なっていた。flush の境界は次のとおりで、完了したケースの
 * 結果行と、実行中ケースの起動行・段階マーカーは、途中で
 * 固まってリセットしても回収できる形を維持する:
 *   - 親: CASE 起動行 (子を起動する前) と結果行の転記後
 *   - 子: 段階マーカー書込みの前後 (log_close 経由)、BXJ 直前、
 *         結果ファイル書込み後 (log_close 経由)
 * 0xFF 子だけはワーカーとモニターが同じログを書くため、
 * 従来どおり断片ごとの書込み+flush (g_log_unbuffered) にする
 * (3 ケースのみで、速度への影響はない)。 */
static char g_logbuf[16384];
static DWORD g_logbuf_len = 0;
static int g_log_unbuffered = 0;
static void log_write_direct(const char *s, DWORD n) {
    DWORD wr = 0;
    if (g_log && g_log != INVALID_HANDLE_VALUE && n)
        WriteFile(g_log, s, n, &wr, (void *)0);
}
static void log_flush(void) {
    if (g_logbuf_len) {
        log_write_direct(g_logbuf, g_logbuf_len);
        g_logbuf_len = 0;
    }
    if (g_log && g_log != INVALID_HANDLE_VALUE) FlushFileBuffers(g_log);
}
static void log_close(void) {
    log_flush();
    if (g_log && g_log != INVALID_HANDLE_VALUE) CloseHandle(g_log);
    g_log = (HANDLE)0;
}
static void log_open_path(const WCHAR *path, int truncate) {
    if (g_log) log_close(); /* バッファを前のファイルへ出し切る */
    g_log = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                        (void *)0, truncate ? CREATE_ALWAYS : OPEN_ALWAYS,
                        FILE_ATTRIBUTE_NORMAL, (HANDLE)0);
    if (g_log != INVALID_HANDLE_VALUE && !truncate)
        SetFilePointer(g_log, 0, (long *)0, FILE_END);
}
static void log_raw(const char *s, DWORD n) {
    if (g_log_unbuffered) {
        log_write_direct(s, n);
        if (g_log && g_log != INVALID_HANDLE_VALUE) FlushFileBuffers(g_log);
        return;
    }
    while (n) {
        DWORD space = (DWORD)sizeof(g_logbuf) - g_logbuf_len;
        DWORD chunk, i;
        if (space == 0) {
            log_write_direct(g_logbuf, g_logbuf_len);
            g_logbuf_len = 0;
            space = (DWORD)sizeof(g_logbuf);
        }
        chunk = n < space ? n : space;
        for (i = 0; i < chunk; i++) g_logbuf[g_logbuf_len + i] = s[i];
        g_logbuf_len += chunk;
        s += chunk;
        n -= chunk;
    }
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
static void log_mem_field(const char *key, DWORD mask_bit, DWORD mask, DWORD v) {
    log_str(key);
    if (mask & mask_bit) { log_str("=0x"); log_hex32(v); }
    else log_str("=-");
}

/* ---------------- 実行領域 ---------------- */
static DWORD g_bytecode = 0;
static DWORD g_array = 0;
static DWORD g_locals_addr = 0;

/* 配列オブジェクトを用意する。array_kind は jz_all_cases.h の定義:
   0=標準 int / 1=型判定用 / 2=負長さ / 3=参照用 / 4=長さ 0 */
static int setup_areas(int array_kind) {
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
    { DWORD *aw = (DWORD *)array;
      aw[0] = 0;
      switch (array_kind) {
      case 1: /* 型判定用 */
          aw[1] = 16;
          aw[2] = 0x11223344; aw[3] = 0x55667788;
          aw[4] = 0x99AABBCC; aw[5] = 0xDDEEFF00;
          break;
      case 2: /* 負長さ */
          aw[1] = 0xFFFFFFFC;
          aw[2] = 10; aw[3] = 20; aw[4] = 30; aw[5] = 40;
          break;
      case 3: /* 参照用 (アドレスは割当て後に確定) */
          aw[1] = 4;
          aw[2] = array; aw[3] = bcode; aw[4] = locals; aw[5] = 0;
          break;
      case 4: /* 長さ 0 (データ部は型判定用と同じパターン) */
          aw[1] = 0;
          aw[2] = 0x11223344; aw[3] = 0x55667788;
          aw[4] = 0x99AABBCC; aw[5] = 0xDDEEFF00;
          break;
      default: /* 0: 標準 int 配列 (E4a v3 確定レイアウト) */
          aw[1] = 4;
          aw[2] = 10; aw[3] = 20; aw[4] = 30; aw[5] = 40;
          break;
      } }
    g_array = array;
    g_locals_addr = locals;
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

/* スイープ用バイトコード列の構築 (JzSweep と同一) */
static DWORD build_sequence_sweep(const SweepCase *c) {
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

/* 追加ケース用バイトコード列の構築 (JzExtra と同一: 生の列) */
static void build_sequence_raw(const unsigned char *seq, DWORD seq_len) {
    unsigned char *b = (unsigned char *)g_bytecode;
    DWORD i;
    for (i = 0; i < 256; i++) b[i] = 0xAC;
    for (i = 0; i < seq_len; i++) b[i] = seq[i];
}

static void reset_records(void) {
    DWORD i;
    for (i = 0; i < 264; i++) g_e2_hit_count[i] = 0;
    g_hit_detail = 0; g_hit_total = 0; g_e2_status = 0xFF;
}

static void dump_records(void) {
    DWORD i, k;
    log_str("All records\r\n");
    log_kv_dec(" hits_total", g_hit_total);
    for (i = 0; i < 264; i++) {
        if (g_e2_hit_count[i]) {
            log_str(" HITCOUNT idx="); log_dec(i);
            log_str(" off=0x"); log_hex32(i * 4);
            log_kv_dec(" count", g_e2_hit_count[i]);
        }
    }
    for (k = 0; k < g_hit_detail; k++) {
        AHit *h = &g_hits[k];
        log_str(" HIT idx="); log_dec(h->idx);
        log_str(" off=0x"); log_hex32(h->idx * 4); log_str("\r\n");
        log_kv_hex("  lr(java_pc)", h->lr);
        log_kv_hex("  cpsr_at_entry", h->cpsr);
        log_kv_hex("  saved_lr", h->saved_lr);
        for (i = 0; i < 13; i++) {
            log_str("  r"); log_dec(i); log_str("=0x"); log_hex32(h->r[i]); log_str("\r\n");
        }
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

/* 分類 (JzSweep / JzExtra と同一): 詳細記録の +0x410 以外の最初の
   ヒットで決める。g_decide_hit に決め手のヒットを残す。 */
static const AHit *g_decide_hit = (const AHit *)0;
static const char *classify_op(DWORD target_op, long *entry_out) {
    DWORD k;
    *entry_out = -1;
    g_decide_hit = (const AHit *)0;
    for (k = 0; k < g_hit_detail; k++) {
        DWORD idx = g_hits[k].idx;
        if (idx == 260) continue; /* Configuration Invalid は分類に入れない */
        g_decide_hit = &g_hits[k];
        if (idx == target_op) { *entry_out = (long)idx; return "HANDLER"; }
        if (idx >= 256)       { *entry_out = (long)idx; return "SPECIAL"; }
        if (idx == 172)       { return "HW"; }
        *entry_out = (long)idx; return "OTHER";
    }
    return "NOHIT";
}

/* 結果行の共通尾部: hits / 決定ヒットの r0 とメモリワード / jmcr / cv410 / jidr */
static void log_result_tail(DWORD jmcr) {
    DWORD i; int first = 1;
    log_str(" hits=");
    for (i = 0; i < 264; i++) {
        if (g_e2_hit_count[i]) {
            if (!first) log_str(",");
            log_dec(i);
            first = 0;
        }
    }
    if (first) log_str("-");
    if (g_decide_hit) {
        log_str(" r0=0x"); log_hex32(g_decide_hit->r[0]);
        log_mem_field(" m8", 1, g_decide_hit->mem_mask, g_decide_hit->mem_m8);
        log_mem_field(" m4", 2, g_decide_hit->mem_mask, g_decide_hit->mem_m4);
        log_mem_field(" m0", 4, g_decide_hit->mem_mask, g_decide_hit->mem_0);
        log_mem_field(" mp4", 8, g_decide_hit->mem_mask, g_decide_hit->mem_p4);
    } else {
        log_str(" r0=- m8=- m4=- m0=- mp4=-");
    }
    log_str(" jmcr=0x"); log_hex32(jmcr);
    log_str(" cv410="); log_dec(g_e2_hit_count[260] ? 1 : 0);
    log_str(" jidr=0x"); log_hex32(g_jidr);
}

/* スイープ用結果 1 行:
   op=0xNN name=<name> class=<CLS> entry=<dec|-> status=<dec> + 尾部 */
static void log_result_line_sweep(const SweepCase *c, const char *cls, long entry, DWORD st, DWORD jmcr) {
    log_str("op=0x"); log_hex8(c->op);
    log_str(" name="); log_str(c->name);
    log_str(" class="); log_str(cls);
    log_str(" entry=");
    if (entry >= 0) log_dec((DWORD)entry); else log_str("-");
    log_str(" status="); log_dec(st);
    log_result_tail(jmcr);
}

/* 追加ケース用結果 1 行:
   case=<id> class=<CLS> entry=<dec|-> status=<dec> + 尾部 */
static void log_result_line_extra(const AllCase *c, const char *cls, long entry, DWORD st, DWORD jmcr) {
    log_str("case="); log_str(c->id);
    log_str(" class="); log_str(cls);
    log_str(" entry=");
    if (entry >= 0) log_dec((DWORD)entry); else log_str("-");
    log_str(" status="); log_dec(st);
    log_result_tail(jmcr);
}

/* 記録した全ヒットのレジスタブロックを 1 ヒット 1 行で書く
   (親が summary へインデント付きで転記する) */
static void log_hit_blocks(void) {
    DWORD i, k;
    for (k = 0; k < g_hit_detail; k++) {
        AHit *h = &g_hits[k];
        log_str(" HIT idx="); log_dec(h->idx);
        log_str(" lr=0x"); log_hex32(h->lr);
        log_str(" cpsr=0x"); log_hex32(h->cpsr);
        for (i = 0; i < 13; i++) {
            log_str(" r"); log_dec(i); log_str("=0x"); log_hex32(h->r[i]);
        }
        log_str(" slr=0x"); log_hex32(h->saved_lr);
        log_mem_field(" m8", 1, h->mem_mask, h->mem_m8);
        log_mem_field(" m4", 2, h->mem_mask, h->mem_m4);
        log_mem_field(" m0", 4, h->mem_mask, h->mem_0);
        log_mem_field(" mp4", 8, h->mem_mask, h->mem_p4);
        log_str("\r\n");
    }
}

/* ストア系ケース用: 実行後の配列バッファ先頭 16 ワードを 1 行で書く */
static void log_array_line(void) {
    DWORD i;
    DWORD *aw = (DWORD *)g_array;
    log_str(" ARRAY");
    for (i = 0; i < 16; i++) {
        log_str(" w"); log_dec(i); log_str("=0x"); log_hex32(aw[i]);
    }
    log_str("\r\n");
}

/* ---------------- 子プロセス共通 ---------------- */
/* 段階マーカー: 結果ファイル (固定名) に到達段階を上書きする。
   最終結果が書かれれば結果行に上書きされる。 */
static void child_write_stage_raw(const char *line) {
    WCHAR path[300];
    log_close();
    make_path(path, A_RESULT_NAME);
    log_open_path(path, 1);
    log_str(line);
    log_str("\r\n");
    log_close();
    make_path(path, A_DETAIL_NAME);
    log_open_path(path, 0);
}

/* 進入 1 回分の共通手順 (JPR/JMCR 書込み -> BXJ -> 復元)。
   order=1 のとき書込み順を JMCR -> JPR にする。 */
static DWORD enter_once(DWORD jmcr, int order) {
    DWORD st;
    if (order) {
        write_jmcr(jmcr);
        write_jpr(0x1200);
    } else {
        write_jpr(0x1200);
        write_jmcr(jmcr);
    }
    st = exec_jazelle();
    write_jmcr(0);
    write_jpr(0);
    return st;
}

/* ---------------- スイープ子プロセス ----------------
 * 引数 sNNN (NNN=256..510)。FP=1 で対象 opcode は NNN & 0xFF
 * (0x00..0xFE。0xFF はスイープから外した)。
 * 全ケースで HIT ブロックを結果に残す。 */
static void sweep_child_main(DWORD sidx) {
    DWORD op = sidx & 0xFF;
    int fp1 = (sidx >= 256) ? 1 : 0;
    const SweepCase *c = &g_sweep_cases[op];
    DWORD jmcr = fp1 ? JMCR_FP1 : JMCR_FP0;
    DWORD st, seqlen, i;
    const char *cls; long entry;
    WCHAR path[300];
    char stagebuf[96]; DWORD sn;
    make_path(path, A_DETAIL_NAME);
    log_open_path(path, 1);
    log_str("CHILD START sweep idx="); log_dec(sidx);
    log_str(" op=0x"); log_hex8((DWORD)c->op);
    log_str(" name="); log_str(c->name);
    log_str(" jmcr=0x"); log_hex32(jmcr);
    log_str(" (JzAll2)\r\n");
    log_kv_hex("CHILD tick", GetTickCount());
    if (!setup_areas(0)) { log_str("All setup_areas FAILED (VirtualAlloc)\r\n"); log_close(); ExitThread(3); }
    seqlen = build_sequence_sweep(c);
    *(DWORD *)g_e2_locals = g_array;
    *(DWORD *)(g_e2_locals + 4) = (c->flags & 1) ? (g_bytecode + SW_PAD_OFF) : 0;
    g_e2_local0 = g_array;
    log_kv_hex("All table", g_e2_table);
    log_kv_hex("All jstack", g_e2_jstack);
    log_kv_hex("All locals", g_e2_locals);
    log_kv_hex("All bytecode_addr", g_bytecode);
    log_kv_hex("All array_addr", g_array);
    log_kv_hex("All local1", *(DWORD *)(g_e2_locals + 4));
    log_str("All seq len="); log_dec(seqlen); log_str(" bytes=");
    { unsigned char *b = (unsigned char *)g_bytecode;
      for (i = 0; i < seqlen; i++) { if (i) log_str(" "); log_hex8(b[i]); } }
    log_str("\r\n");
    g_jidr = read_jidr();
    log_kv_hex("E1 jidr", g_jidr);
    reset_records();
    g_e2_form_operand = g_bytecode;
    g_e2_form_lr = g_bytecode;
    log_str("STEP: write JPR=0x1200, JMCR (case value)\r\n");
    /* 段階マーカー */
    sn = 0;
    { const char *p = "STAGE op=0x"; while (*p) stagebuf[sn++] = *p++; }
    { DWORD v = c->op; DWORD nib;
      nib = (v >> 4) & 0xF; stagebuf[sn++] = (char)(nib < 10 ? '0' + nib : 'A' + (nib - 10));
      nib = v & 0xF; stagebuf[sn++] = (char)(nib < 10 ? '0' + nib : 'A' + (nib - 10)); }
    { const char *p = " config_written status=255"; while (*p) stagebuf[sn++] = *p++; }
    stagebuf[sn] = 0;
    child_write_stage_raw(stagebuf);
    log_str("STEP: config written, before BXJ\r\n");
    log_flush(); /* BXJ で固まっても detail の到達点が残るように */
    /* ここから BXJ まで (exec_jazelle 内) システムコールなし */
    st = enter_once(jmcr, 0);
    log_str("STEP: returned from exec_jazelle\r\n");
    log_kv_hex("All status", st);
    log_kv_hex("All status_global", g_e2_status);
    dump_records();
    cls = classify_op(c->op, &entry);
    log_str("ALL_RESULT ");
    log_result_line_sweep(c, cls, entry, st, jmcr);
    log_str("\r\n");
    log_str("STEP: restored JMCR=0 JPR=0\r\n");
    /* 結果ファイルへ: 結果行 + 全 HIT ブロック */
    {
        WCHAR rpath[300];
        make_path(rpath, A_RESULT_NAME);
        log_close();
        log_open_path(rpath, 1);
        log_result_line_sweep(c, cls, entry, st, jmcr);
        log_str("\r\n");
        log_hit_blocks();
        log_close();
        make_path(path, A_DETAIL_NAME);
        log_open_path(path, 0);
    }
    log_str("CHILD END sweep idx="); log_dec(sidx); log_str("\r\n");
    log_close();
    ExitThread(0);
}

/* ---------------- 追加ケース子プロセス ---------------- */
/* CP14 書込みケース (cp14_op=4) から呼ばれるときは、detail の
   既存内容 (書込みが戻った記録) を消さないよう追記で開く */
static int g_detail_no_truncate = 0;
static void extra_child_main(DWORD ci) {
    const AllCase *c = &g_all_cases[ci];
    DWORD st, i;
    const char *cls; long entry;
    DWORD jmcr = JMCR_FP0;
    WCHAR path[300];
    make_path(path, A_DETAIL_NAME);
    log_open_path(path, g_detail_no_truncate ? 0 : 1);
    log_str("CHILD START case="); log_str(c->id);
    log_str(" (JzAll2)\r\n");
    log_kv_hex("CHILD tick", GetTickCount());
    if (!setup_areas(c->array_kind)) { log_str("All setup_areas FAILED (VirtualAlloc)\r\n"); log_close(); ExitThread(3); }
    build_sequence_raw(c->seq, c->seq_len);
    *(DWORD *)g_e2_locals = c->local0_null ? 0 : g_array;
    *(DWORD *)(g_e2_locals + 4) = 0;
    g_e2_local0 = c->local0_null ? 0 : g_array;
    log_kv_hex("All table", g_e2_table);
    log_kv_hex("All jstack", g_e2_jstack);
    log_kv_hex("All locals", g_e2_locals);
    log_kv_hex("All bytecode_addr", g_bytecode);
    log_kv_hex("All array_addr", g_array);
    log_kv_hex("All local0", g_e2_local0);
    log_kv_dec("All array_kind", c->array_kind);
    { DWORD *aw = (DWORD *)g_array;
      for (i = 0; i < 6; i++) { log_str(" array word"); log_dec(i); log_kv_hex("", aw[i]); } }
    log_kv_hex("All jmcr", jmcr);
    log_kv_dec("All order", c->order);
    log_str("All seq len="); log_dec(c->seq_len); log_str(" bytes=");
    { unsigned char *b = (unsigned char *)g_bytecode;
      for (i = 0; i < c->seq_len; i++) { if (i) log_str(" "); log_hex8(b[i]); } }
    log_str("\r\n");
    g_jidr = read_jidr();
    log_kv_hex("E1 jidr", g_jidr);
    reset_records();
    g_e2_form_operand = g_bytecode;
    g_e2_form_lr = g_bytecode;
    if (c->order) log_str("STEP: write JMCR (case value), JPR=0x1200 (reversed order)\r\n");
    else log_str("STEP: write JPR=0x1200, JMCR (case value)\r\n");
    /* 段階マーカー */
    {
        char stagebuf[160]; DWORD sn = 0;
        const char *p = "STAGE case=";
        while (*p) stagebuf[sn++] = *p++;
        p = c->id; while (*p) stagebuf[sn++] = *p++;
        p = " config_written status=255"; while (*p) stagebuf[sn++] = *p++;
        stagebuf[sn] = 0;
        child_write_stage_raw(stagebuf);
    }
    log_str("STEP: config written, before BXJ\r\n");
    log_flush();
    st = enter_once(jmcr, c->order);
    log_str("STEP: returned from exec_jazelle\r\n");
    log_kv_hex("All status", st);
    log_kv_hex("All status_global", g_e2_status);
    dump_records();
    cls = classify_op(c->target_op, &entry);
    log_str("ALL_RESULT ");
    log_result_line_extra(c, cls, entry, st, jmcr);
    log_str("\r\n");
    log_str("STEP: restored JMCR=0 JPR=0\r\n");
    {
        WCHAR rpath[300];
        make_path(rpath, A_RESULT_NAME);
        log_close();
        log_open_path(rpath, 1);
        log_result_line_extra(c, cls, entry, st, jmcr);
        log_str("\r\n");
        if (c->regdump) log_hit_blocks();
        if (c->dump_array) log_array_line();
        log_close();
        make_path(path, A_DETAIL_NAME);
        log_open_path(path, 0);
    }
    log_str("CHILD END case="); log_str(c->id); log_str("\r\n");
    log_close();
    ExitThread(0);
}

/* ---------------- CP14 アクセス子プロセス ----------------
 * kind=1 のケース。読取り (cp14_op 0-3): 命令が完了すれば結果行
 * (class=RETURNED, value=読み値) を書き、未定義命令例外になれば
 * 子は例外コードで終了する (親が FAULT として記録する)。
 * 書込み (cp14_op 4): JOSCR へ 0 を書いた後、通常進入を行う。 */
static void cp14_child_main(DWORD ci) {
    const AllCase *c = &g_all_cases[ci];
    WCHAR path[300];
    DWORD v = 0;
    make_path(path, A_DETAIL_NAME);
    log_open_path(path, 1);
    log_str("CHILD START case="); log_str(c->id);
    log_str(" cp14_op="); log_dec(c->cp14_op);
    log_str(" (JzAll2)\r\n");
    log_kv_hex("CHILD tick", GetTickCount());
    if (c->cp14_op == 4) {
        /* JOSCR 書込み -> 戻ってくれば、そのまま通常進入へ進む */
        log_str("CP14 write_joscr(0) ...\r\n");
        log_flush(); /* 例外になっても試行の記録が残るように */
        write_joscr(0);
        log_str("CP14 write_joscr returned\r\n");
        log_close();
        g_detail_no_truncate = 1;
        extra_child_main(ci); /* seq で通常進入し結果行を書く */
        return; /* extra_child_main は ExitThread するので到達しない */
    }
    switch (c->cp14_op) {
    case 0:
        log_str("CP14 read_jidr ...\r\n");
        log_flush();
        v = read_jidr();
        break;
    case 1:
        write_jmcr(JMCR_FP0);
        log_str("CP14 read_jmcr (after JMCR=0x20000001 written) ...\r\n");
        log_flush();
        v = read_jmcr();
        write_jmcr(0);
        break;
    case 2:
        write_jpr(0x1200);
        log_str("CP14 read_jpr (after JPR=0x1200 written) ...\r\n");
        log_flush();
        v = read_jpr();
        write_jpr(0);
        break;
    default: /* 3 */
        log_str("CP14 read_joscr ...\r\n");
        log_flush();
        v = read_joscr();
        break;
    }
    log_str("CP14 read returned");
    log_kv_hex(" value", v);
    {
        WCHAR rpath[300];
        make_path(rpath, A_RESULT_NAME);
        log_close();
        log_open_path(rpath, 1);
        log_str("case="); log_str(c->id);
        log_str(" class=RETURNED value=0x"); log_hex32(v);
        log_str("\r\n");
        log_close();
        make_path(path, A_DETAIL_NAME);
        log_open_path(path, 0);
    }
    log_str("CHILD END case="); log_str(c->id); log_str("\r\n");
    log_close();
    ExitThread(0);
}

/* ==================================================================
 * 0xFF 機序ケース (計画の最後尾に配置)
 *
 * JzFF v1 / v2 の判定で確定した教訓への対策:
 *   - v1: 発動条件が stage 変数 (ワーカー側メモリ) に依存し崩れた。
 *   - v2: 単調フラグ (entered/returned) に替えたが、returned が
 *     進入直後の最初のサンプルで既に 1 になっており発動しなかった。
 *     フラグの 1 は正常復帰による書込みではないことが確定した。
 *   -> JzAll のモニターはワーカー側メモリを一切読まない。判断材料は
 *      (a) ケース開始 (ワーカー生成) からの経過時間と、(b) カーネル
 *      側の状態である GetExitCodeThread の STILL_ACTIVE 判定だけ。
 *      経過時間が FF_CAPTURE_DELAY_MS に達し、その時点でワーカーが
 *      まだ生きていれば、無条件に捕捉する。
 * 捕捉は JzFF v2 と同じ 2 回サンプリング (SuspendThread ->
 * GetThreadContext -> ResumeThread、400ms 間隔)。子の終了は親に
 * 委ね、子は自力終了しない。
 * ================================================================== */
static SweepCase g_ff_cases[FF_NUM_CASES];
static const char *g_ff_desc[FF_NUM_CASES] = {
    "control_fe", "ff_only", "ff_after_hw"
};

static void ff_init_cases(void) {
    DWORD i;
    for (i = 0; i < FF_NUM_CASES; i++) g_ff_cases[i] = g_sweep_cases[i ? 0xFF : 0xFE];
    /* case 2: 0xFF の前に iconst_0..3 (0x03..0x06) を置く */
    g_ff_cases[2].prep[0] = 0x03;
    g_ff_cases[2].prep[1] = 0x04;
    g_ff_cases[2].prep[2] = 0x05;
    g_ff_cases[2].prep[3] = 0x06;
    g_ff_cases[2].prep_len = 4;
    g_ff_cases[2].name = "impdep2_after_hw";
}

/* ---------------- スレッド系 API の実行時解決 (JzFF と同一方式) -------- */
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
    log_str("FF api_ExitProcess=not_resolved_by_design (child never self-terminates)\r\n");
    return (pCreateThread && pSuspendThread && pResumeThread && pGetThreadContext) ? 1 : 0;
}

/* ワーカーの生存確認はカーネル側の状態 (GetExitCodeThread) でのみ
   行う。ワーカー側メモリは読まない。GetExitCodeThread が無い場合は
   wait の結果で代用する (wait_signaled は呼び出し側が渡す)。 */
static int ff_worker_alive(HANDLE hworker, DWORD waitres) {
    DWORD wexit = 0;
    if (pGetExitCodeThread) {
        SetLastError(0);
        if (pGetExitCodeThread(hworker, &wexit))
            return wexit == STILL_ACTIVE;
    }
    return waitres != WAIT_OBJECT_0;
}

/* 段階マーカー (結果ファイルへ。FF 用の書式) */
static void ff_write_stage(DWORD ci, const char *stage, DWORD st) {
    const SweepCase *c = &g_ff_cases[ci];
    char buf[96]; DWORD n = 0;
    const char *p = "STAGE op=0x";
    while (*p) buf[n++] = *p++;
    { DWORD v = c->op; DWORD nib;
      nib = (v >> 4) & 0xF; buf[n++] = (char)(nib < 10 ? '0' + nib : 'A' + (nib - 10));
      nib = v & 0xF; buf[n++] = (char)(nib < 10 ? '0' + nib : 'A' + (nib - 10)); }
    buf[n++] = ' ';
    while (*stage) buf[n++] = *stage++;
    p = " status="; while (*p) buf[n++] = *p++;
    { char tmp[10]; DWORD tn = 0; DWORD v = st;
      if (v == 0) tmp[tn++] = '0';
      while (v) { tmp[tn++] = (char)('0' + (v % 10)); v /= 10; }
      while (tn) buf[n++] = tmp[--tn]; }
    buf[n] = 0;
    child_write_stage_raw(buf);
}

/* 結果ファイル (固定名) に結果 1 行を書く */
static void ff_write_result(DWORD ci, const char *cls, long entry, DWORD st) {
    const SweepCase *c = &g_ff_cases[ci];
    WCHAR path[300];
    log_close();
    make_path(path, A_RESULT_NAME);
    log_open_path(path, 1);
    log_result_line_sweep(c, cls, entry, st, JMCR_FP0);
    log_str("\r\n");
    log_close();
    make_path(path, A_DETAIL_NAME);
    log_open_path(path, 0);
}

/* ワーカー本体: setup はメイン側で済ませてある前提 */
static void ff_worker_run(DWORD ci) {
    const SweepCase *c = &g_ff_cases[ci];
    DWORD st;
    const char *cls; long entry;
    log_str("STEP: write JPR=0x1200, JMCR=0x20000001\r\n");
    ff_write_stage(ci, "config_written", 0xFF);
    log_str("STEP: config written, before BXJ\r\n");
    log_flush();
    /* ここから BXJ まで (exec_jazelle 内) システムコール・スリープなし */
    st = enter_once(JMCR_FP0, 0);
    log_str("STEP: returned from exec_jazelle\r\n");
    log_kv_hex("All status", st);
    log_kv_hex("All status_global", g_e2_status);
    dump_records();
    cls = classify_op(c->op, &entry);
    log_str("ALL_RESULT ");
    log_result_line_sweep(c, cls, entry, st, JMCR_FP0);
    log_str("\r\n");
    log_str("STEP: restored JMCR=0 JPR=0\r\n");
    ff_write_stage(ci, "returned", st);
    ff_write_result(ci, cls, entry, st);
}

static DWORD ff_worker_proc(void *param) {
    ff_worker_run((DWORD)param);
    return 0;
}

/* ---------------- ハートビート ----------------
 * 1 行: HB case=N tick=0x........ elapsed=<ms> alive=<0|1>
 *       captured=<0|1> beats=<n>
 * v1/v2 の stage= / entered= / returned= (ワーカー側メモリ由来) は
 * 廃止し、カーネル側で確認した生存状態だけを記録する。 */
static HANDLE g_hb = (HANDLE)0;
/* ハートビートは 1 行をバッファして改行で 1 回だけ書いて
 * flush する (v1 は断片ごとに flush しており、250ms 間隔の
 * モニター周期と捕捉発動時刻を圧迫していた)。行単位の
 * 可視性は維持する。 */
static char g_hbbuf[256];
static DWORD g_hbbuf_len = 0;
static void hb_flush(void) {
    DWORD wr = 0;
    if (g_hb && g_hb != INVALID_HANDLE_VALUE && g_hbbuf_len) {
        WriteFile(g_hb, g_hbbuf, g_hbbuf_len, &wr, (void *)0);
        FlushFileBuffers(g_hb);
    }
    g_hbbuf_len = 0;
}
static void hb_open(void) {
    WCHAR path[300];
    make_path(path, A_HB_NAME);
    g_hbbuf_len = 0;
    g_hb = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                       (void *)0, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, (HANDLE)0);
    if (g_hb != INVALID_HANDLE_VALUE)
        SetFilePointer(g_hb, 0, (long *)0, FILE_END);
}
static void hb_close(void) {
    hb_flush();
    if (g_hb && g_hb != INVALID_HANDLE_VALUE) CloseHandle(g_hb);
    g_hb = (HANDLE)0;
}
static void hb_raw(const char *s, DWORD n) {
    DWORD i;
    for (i = 0; i < n; i++) {
        if (g_hbbuf_len >= (DWORD)sizeof(g_hbbuf)) hb_flush();
        g_hbbuf[g_hbbuf_len++] = s[i];
        if (s[i] == '\n') hb_flush();
    }
}
static void hb_str(const char *s) { DWORD n = 0; while (s[n]) n++; hb_raw(s, n); }
static void hb_dec(DWORD v) {
    char buf[10]; int n = 0;
    if (v == 0) { hb_raw("0", 1); return; }
    while (v) { buf[n++] = (char)('0' + (v % 10)); v /= 10; }
    while (n) { char c = buf[--n]; hb_raw(&c, 1); }
}
static void hb_hex32(DWORD v) {
    char buf[8]; int i;
    for (i = 0; i < 8; i++) { DWORD nib = (v >> ((7 - i) * 4)) & 0xF; buf[i] = (char)(nib < 10 ? '0' + nib : 'A' + (nib - 10)); }
    hb_raw(buf, 8);
}
static void hb_line(DWORD ci, DWORD beats, DWORD start_tick, int alive, int captured) {
    DWORD now = GetTickCount();
    hb_str("HB case="); hb_dec(ci);
    hb_str(" tick=0x"); hb_hex32(now);
    hb_str(" elapsed="); hb_dec((DWORD)(now - start_tick));
    hb_str(" alive="); hb_dec(alive ? 1 : 0);
    hb_str(" captured="); hb_dec(captured ? 1 : 0);
    hb_str(" beats="); hb_dec(beats);
    hb_str("\r\n");
}

/* ---------------- 捕捉 (JzFF v2 と同じ 2 回サンプリング) ---------------- */
typedef struct {
    DWORD tick;
    DWORD suspend_ok;
    DWORD suspend_prev;
    DWORD suspend_gle;
    DWORD gtc_ok;
    DWORD gtc_flags;
    DWORD gtc_gle;
    DWORD resume_ok;
    DWORD resume_prev;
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
    SetLastError(0);
    prev = pSuspendThread(hworker);
    s->suspend_gle = GetLastError();
    if (prev == 0xFFFFFFFFUL) {
        s->suspend_ok = 0;
        return; /* suspend できていないので resume はしない */
    }
    s->suspend_ok = 1;
    s->suspend_prev = prev;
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

static void capture_write_result(DWORD ci, const FFSample *s1, const FFSample *s2) {
    const SweepCase *c = &g_ff_cases[ci];
    WCHAR path[300];
    const FFSample *rep = s1->gtc_ok ? s1 : s2;
    log_close();
    make_path(path, A_RESULT_NAME);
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
    make_path(path, A_DETAIL_NAME);
    log_open_path(path, 0);
}

static void monitor_capture(DWORD ci, HANDLE hworker, DWORD start_tick) {
    FFSample s1, s2;
    log_str("CAPTURE begin\r\n");
    log_kv_hex("CAPTURE tick", GetTickCount());
    log_kv_dec("CAPTURE elapsed_ms", (DWORD)(GetTickCount() - start_tick));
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

/* ---------------- 0xFF 子プロセス ---------------- */
static void ff_child_main(DWORD ci) {
    const SweepCase *c = &g_ff_cases[ci];
    g_log_unbuffered = 1; /* ワーカーとモニターが同じログを書くため */
    WCHAR path[300];
    int apis_ok;
    DWORD seqlen, i;
    make_path(path, A_DETAIL_NAME);
    log_open_path(path, 1);
    log_str("CHILD START ffcase="); log_dec(ci);
    log_str(" op=0x"); log_hex8(c->op);
    log_str(" name="); log_str(c->name);
    log_str(" desc="); log_str(g_ff_desc[ci]);
    log_str(" (JzAll2)\r\n");
    log_str("FF design=v3 trigger=elapsed_time_only (no worker-memory flags) capture_samples=2 child_never_self_terminates\r\n");
    log_kv_hex("CHILD tick", GetTickCount());
    apis_ok = resolve_apis();
    if (!setup_areas(0)) { log_str("FF setup_areas FAILED (VirtualAlloc)\r\n"); log_close(); ExitThread(3); }
    seqlen = build_sequence_sweep(c);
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
    g_jidr = read_jidr();
    log_kv_hex("E1 jidr", g_jidr);
    reset_records();
    g_e2_form_operand = g_bytecode;
    g_e2_form_lr = g_bytecode;
    hb_open();
    hb_str("HB START case="); hb_dec(ci);
    hb_str(" op=0x");
    { char hb2[2]; DWORD v = c->op; DWORD nib;
      nib = (v >> 4) & 0xF; hb2[0] = (char)(nib < 10 ? '0' + nib : 'A' + (nib - 10));
      nib = v & 0xF; hb2[1] = (char)(nib < 10 ? '0' + nib : 'A' + (nib - 10));
      hb_raw(hb2, 2); }
    hb_str("\r\n");
    if (!apis_ok) {
        /* フォールバック: モニター無しの単一スレッド動作。
           親のタイムアウト (12 秒) が回収する */
        log_str("FF API resolve incomplete -> fallback single-thread (no monitor)\r\n");
        ff_worker_run(ci);
        log_str("CHILD END ffcase="); log_dec(ci); log_str("\r\n");
        hb_close();
        log_close();
        ExitThread(0);
    }
    {
        HANDLE hworker; DWORD tid = 0, beats = 0;
        DWORD mon_start, spurious = 0;
        int captured = 0, worker_done = 0, cap_reached = 0;
        mon_start = GetTickCount();
        hworker = pCreateThread((void *)0, 0, (void *)ff_worker_proc, (void *)ci, 0, &tid);
        if (!hworker) {
            DWORD gle = GetLastError();
            log_str("FF CreateThread FAILED -> fallback single-thread\r\n");
            log_kv_hex("FF createthread_gle", gle);
            ff_worker_run(ci);
            log_str("CHILD END ffcase="); log_dec(ci); log_str("\r\n");
            hb_close();
            log_close();
            ExitThread(0);
        }
        log_kv_hex("FF worker_tid", tid);
        /* モニターループ: 判断材料は経過時間と GetExitCodeThread の
           生存確認だけ (ワーカー側メモリは読まない)。
           WAIT_OBJECT_0 は GetExitCodeThread で裏取りする。 */
        for (;;) {
            DWORD wr = WaitForSingleObject(hworker, FF_HB_INTERVAL_MS);
            int alive;
            beats++;
            alive = ff_worker_alive(hworker, wr);
            hb_line(ci, beats, mon_start, alive, captured);
            if (!alive) { worker_done = 1; break; }
            if (wr == WAIT_OBJECT_0) {
                spurious++;
                if (spurious <= 5) {
                    log_str("MONITOR wait=OBJECT_0 but worker STILL_ACTIVE; continue\r\n");
                    log_kv_dec("MONITOR spurious_count", spurious);
                }
            }
            /* 捕捉の発動: 経過時間のみ (無条件) */
            if (!captured &&
                (DWORD)(GetTickCount() - mon_start) >= FF_CAPTURE_DELAY_MS) {
                captured = 1;
                log_str("MONITOR capture trigger (elapsed only)\r\n");
                log_kv_dec("MONITOR hb_beats_at_capture", beats);
                log_kv_hex("MONITOR tick_at_capture", GetTickCount());
                monitor_capture(ci, hworker, mon_start);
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
            log_str("CHILD END ffcase="); log_dec(ci); log_str("\r\n");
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
static int str_starts(const char *s, const char *prefix) {
    DWORD i = 0;
    while (prefix[i]) { if (s[i] != prefix[i]) return 0; i++; }
    return 1;
}
static int hexval(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    return -1;
}

static void parent_write_sentinel(void) {
    static const char sentinel[] = "PENDING\r\n";
    WCHAR path[300]; HANDLE f; DWORD wr = 0;
    make_path(path, A_RESULT_NAME);
    f = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                    (void *)0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, (HANDLE)0);
    if (f == INVALID_HANDLE_VALUE) return;
    WriteFile(f, sentinel, (DWORD)(sizeof(sentinel) - 1), &wr, (void *)0);
    FlushFileBuffers(f);
    CloseHandle(f);
}

/* 分類の内部番号: 0=HANDLER 1=HW 2=SPECIAL 3=OTHER 4=NOHIT 5=FAULT
   6=TIMEOUT 7=NORESULT 8=CAPTURED 9=CAPTURE_FAIL 10=RETURNED */
#define TALLY_N 11
static DWORD g_tally[TALLY_N];

static char g_rbuf[32768];

/* 結果ファイルを読む。読めたバイト数を返し、g_rbuf を NUL 終端する */
static DWORD parent_read_result_file(void) {
    WCHAR path[300]; HANDLE f;
    DWORD rd = 0, n = 0;
    make_path(path, A_RESULT_NAME);
    f = CreateFileW(path, 0x80000000UL, FILE_SHARE_READ | FILE_SHARE_WRITE,
                    (void *)0, 3, FILE_ATTRIBUTE_NORMAL, (HANDLE)0);
    if (f == INVALID_HANDLE_VALUE) { g_rbuf[0] = 0; return 0; }
    if (ReadFile(f, g_rbuf, 32767, &rd, (void *)0)) n = rd;
    CloseHandle(f);
    g_rbuf[n] = 0;
    return n;
}

/* 付随行 (HIT ブロック / ARRAY 行) をインデント付きで転記する */
static void parent_transcribe_extra_lines(DWORD n) {
    DWORD pos = 0, linestart;
    while (pos < n && g_rbuf[pos] != '\r' && g_rbuf[pos] != '\n') pos++;
    linestart = pos;
    while (linestart < n && (g_rbuf[linestart] == '\r' || g_rbuf[linestart] == '\n')) linestart++;
    while (linestart < n) {
        DWORD le = linestart;
        while (le < n && g_rbuf[le] != '\r' && g_rbuf[le] != '\n') le++;
        if (le > linestart) {
            log_str("  ");
            log_raw(g_rbuf + linestart, le - linestart);
            log_str("\r\n");
        }
        linestart = le;
        while (linestart < n && (g_rbuf[linestart] == '\r' || g_rbuf[linestart] == '\n')) linestart++;
    }
}

static int class_from_content(void) {
    if (str_contains(g_rbuf, "class=CAPTURED")) return 8;
    if (str_contains(g_rbuf, "class=CAPTURE_FAIL")) return 9;
    if (str_contains(g_rbuf, "class=HANDLER")) return 0;
    if (str_contains(g_rbuf, "class=SPECIAL")) return 2;
    if (str_contains(g_rbuf, "class=OTHER")) return 3;
    if (str_contains(g_rbuf, "class=NOHIT")) return 4;
    if (str_contains(g_rbuf, "class=HW")) return 1;
    return 7;
}

/* スイープ / 追加ケースの結果記録 (JzExtra 方式: 終了コード優先) */
static int parent_record_normal(int is_sweep, DWORD idx, DWORD exitcode, int timed_out) {
    DWORD n, pos;
    char expect[96]; DWORD ei = 0;
    const SweepCase *sc = (const SweepCase *)0;
    const AllCase *xc = (const AllCase *)0;
    DWORD op = 0;
    if (is_sweep) { sc = &g_sweep_cases[idx & 0xFF]; op = sc->op; }
    else xc = &g_all_cases[idx];
    if (timed_out) {
        if (is_sweep) {
            log_str("op=0x"); log_hex8(op);
            log_str(" name="); log_str(sc->name);
            log_str(" class=TIMEOUT entry=- status=- hits=-");
        } else {
            log_str("case="); log_str(xc->id);
            log_str(" class=TIMEOUT entry=- status=- hits=-");
        }
        log_kv_hex(" exit", exitcode);
        return 6;
    }
    if (exitcode != 0) {
        if (is_sweep) {
            log_str("op=0x"); log_hex8(op);
            log_str(" name="); log_str(sc->name);
            log_str(" class=FAULT entry=- status=- hits=-");
        } else {
            log_str("case="); log_str(xc->id);
            log_str(" class=FAULT entry=- status=- hits=-");
        }
        log_kv_hex(" exit", exitcode);
        return 5;
    }
    n = parent_read_result_file();
    /* 期待プレフィクスを組み立てる */
    if (is_sweep) {
        const char *p = "op=0x"; DWORD k = 0;
        while (p[k]) expect[ei++] = p[k++];
        { DWORD v = op; DWORD nib;
          nib = (v >> 4) & 0xF; expect[ei++] = (char)(nib < 10 ? '0' + nib : 'A' + (nib - 10));
          nib = v & 0xF; expect[ei++] = (char)(nib < 10 ? '0' + nib : 'A' + (nib - 10)); }
        expect[ei++] = ' '; expect[ei] = 0;
    } else {
        const char *p = "case="; DWORD k = 0;
        while (p[k]) expect[ei++] = p[k++];
        k = 0; while (xc->id[k]) expect[ei++] = xc->id[k++];
        expect[ei++] = ' '; expect[ei] = 0;
    }
    pos = 0;
    while (pos < n && g_rbuf[pos] != '\r' && g_rbuf[pos] != '\n') pos++;
    {
        int valid = (n > 0 && pos > 0 && str_starts(g_rbuf, expect) &&
                     str_contains(g_rbuf, " class="));
        if (valid && is_sweep) {
            /* FP=0 / FP=1 の取り違えを防ぐため jmcr= も照合する */
            valid = str_contains(g_rbuf, (idx >= 256) ? "jmcr=0x60000001" : "jmcr=0x20000001");
        }
        if (valid && !is_sweep && xc->kind == 1 && xc->cp14_op != 4) {
            valid = str_contains(g_rbuf, "class=RETURNED");
        }
        if (!valid) {
            if (is_sweep) {
                log_str("op=0x"); log_hex8(op);
                log_str(" name="); log_str(sc->name);
            } else {
                log_str("case="); log_str(xc->id);
            }
            log_str(" class=NORESULT entry=- status=- hits=-");
            if (n > 0) {
                DWORD m = pos > 48 ? 48 : pos, t;
                log_str(" raw=");
                for (t = 0; t < m; t++) {
                    char ch = g_rbuf[t];
                    if (ch < 0x20 || ch > 0x7E) ch = '.';
                    log_raw(&ch, 1);
                }
            }
            log_kv_hex(" exit", exitcode);
            return 7;
        }
    }
    /* 1 行目を転記し exit= を付け、付随行を転記する */
    log_raw(g_rbuf, pos);
    log_kv_hex(" exit", exitcode);
    parent_transcribe_extra_lines(n);
    if (!is_sweep && xc->kind == 1 && xc->cp14_op != 4) return 10;
    return class_from_content();
}

/* 0xFF ケースの結果記録 (JzFF 方式: 結果ファイル優先。
   捕捉結果は子が先に書いて flush するため、親がタイムアウトで
   子を終了させた後でも回収できる) */
static int parent_record_ff(DWORD ci, DWORD exitcode, int timed_out) {
    const SweepCase *c = &g_ff_cases[ci];
    DWORD n = parent_read_result_file();
    DWORD pos = 0;
    int valid = 0;
    while (pos < n && g_rbuf[pos] != '\r' && g_rbuf[pos] != '\n') pos++;
    if (n > 0 && pos > 6 &&
        g_rbuf[0] == 'o' && g_rbuf[1] == 'p' && g_rbuf[2] == '=' &&
        g_rbuf[3] == '0' && g_rbuf[4] == 'x') {
        int hi = hexval(g_rbuf[5]), lo = hexval(g_rbuf[6]);
        if (hi >= 0 && lo >= 0 && (DWORD)(hi * 16 + lo) == (DWORD)c->op &&
            str_contains(g_rbuf, " class="))
            valid = 1;
    }
    if (valid) {
        log_raw(g_rbuf, pos);
        if (timed_out) log_str(" note=killed_after_result");
        log_kv_hex(" exit", exitcode);
        parent_transcribe_extra_lines(n);
        return class_from_content();
    }
    log_str("op=0x"); log_hex8(c->op);
    log_str(" name="); log_str(c->name);
    if (timed_out) log_str(" class=TIMEOUT entry=- status=- hits=-");
    else if (exitcode != 0) log_str(" class=FAULT entry=- status=- hits=-");
    else log_str(" class=NORESULT entry=- status=- hits=-");
    { /* 生内容を 1 行化して raw= に併記する */
        DWORD i, m = n > 120 ? 120 : n;
        log_str(" raw=");
        for (i = 0; i < m; i++) {
            char ch = g_rbuf[i];
            if (ch == '\r' || ch == '\n') ch = ' ';
            if (ch < 0x20 || ch > 0x7E) ch = '.';
            log_raw(&ch, 1);
        }
    }
    log_kv_hex(" exit", exitcode);
    if (timed_out) return 6;
    if (exitcode != 0) return 5;
    return 7;
}

/* 計画 1 件分の起動と回収。mode: 0=sweep 1=extra 2=ff */
static WCHAR g_exe_path[260];
static void run_one(int mode, DWORD idx) {
    WCHAR cmd[300]; DWORD k = 0, j;
    char arg[8];
    STARTUPINFOW si; PROCESS_INFORMATION pi;
    DWORD waitres, exitcode = 0, timeout_ms;
    int cls;
    arg[0] = (mode == 0) ? 's' : (mode == 1) ? 'x' : 'f';
    arg[1] = (char)('0' + (idx / 100) % 10);
    arg[2] = (char)('0' + (idx / 10) % 10);
    arg[3] = (char)('0' + idx % 10);
    arg[4] = 0;
    timeout_ms = (mode == 2) ? A_FF_TIMEOUT_MS : A_TIMEOUT_MS;
    /* 進捗行 */
    if (mode == 0) {
        const SweepCase *sc = &g_sweep_cases[idx & 0xFF];
        log_str("CASE sweep idx="); log_dec(idx);
        log_str(" op=0x"); log_hex8(sc->op);
        log_str(" name="); log_str(sc->name);
        log_str(idx >= 256 ? " fp1" : " fp0");
    } else if (mode == 1) {
        log_str("CASE extra idx="); log_dec(idx);
        log_str(" case="); log_str(g_all_cases[idx].id);
    } else {
        log_str("CASE ff idx="); log_dec(idx);
        log_str(" op=0x"); log_hex8(g_ff_cases[idx].op);
        log_str(" desc="); log_str(g_ff_desc[idx]);
    }
    log_str(" launching");
    log_kv_hex(" tick", GetTickCount());
    log_flush(); /* 子が固まっても、どのケースか summary に残る */
    cmd[k++] = '"';
    for (j = 0; g_exe_path[j]; j++) cmd[k++] = g_exe_path[j];
    cmd[k++] = '"'; cmd[k++] = ' ';
    for (j = 0; arg[j]; j++) cmd[k++] = (WCHAR)(unsigned char)arg[j];
    cmd[k] = 0;
    mem_zero(&si, sizeof(si)); si.cb = sizeof(si);
    mem_zero(&pi, sizeof(pi));
    parent_write_sentinel();
    if (!CreateProcessW(g_exe_path, cmd, (void *)0, (void *)0, FALSE, 0, (void *)0, (const WCHAR *)0, &si, &pi)) {
        if (mode == 0) {
            const SweepCase *sc = &g_sweep_cases[idx & 0xFF];
            log_str("op=0x"); log_hex8(sc->op);
            log_str(" name="); log_str(sc->name);
        } else if (mode == 1) {
            log_str("case="); log_str(g_all_cases[idx].id);
        } else {
            log_str("op=0x"); log_hex8(g_ff_cases[idx].op);
            log_str(" name="); log_str(g_ff_cases[idx].name);
        }
        log_str(" class=NORESULT spawn_failed");
        log_kv_hex(" gle", GetLastError());
        g_tally[7]++;
        log_flush();
        return;
    }
    /* 親タイムアウトの確実化 (JzAll2):
     * v1 は WaitForSingleObject(20秒) -> TerminateProcess ->
     * WaitForSingleObject(5秒) -> TIMEOUT 行の記録、という順で、
     * 途中のどこかで戻らなければ TIMEOUT 行自体が残らなかった
     * (実機では記録されなかった。約 25 秒以内に回収されたか、
     * 待ちが戻らなかったかは未確定)。本版は:
     *   - 待ちを 200ms 刻みに分割し、刻みごとに終了コードでも
     *     子の終了を確認する (単一の長い待ちに依存しない)。
     *   - 5 秒を超えたら WAIT 行を 1 回記録して flush する
     *     (親が生きて待っている証拠。正常ケースでは出ない)。
     *   - タイムアウト確定時は、TerminateProcess より先に
     *     TIMEOUT_DETECTED 行を記録して flush する。終了操作の
     *     どこで止まっても、タイムアウトした事実は残る。
     *   - 終了操作後の待ちは最大 2 秒で打ち切り、結果行の
     *     記録と flush を CloseHandle より先に行う。 */
    {
        DWORD start_tick = GetTickCount();
        int timed_out = 0, wait_failed = 0, wait_noticed = 0;
        waitres = WAIT_TIMEOUT;
        for (;;) {
            DWORD elapsed = (DWORD)(GetTickCount() - start_tick);
            DWORD slice;
            if (elapsed >= timeout_ms) { timed_out = 1; break; }
            slice = timeout_ms - elapsed;
            if (slice > 200) slice = 200;
            waitres = WaitForSingleObject(pi.hProcess, slice);
            if (waitres == WAIT_OBJECT_0) break;
            if (waitres != WAIT_TIMEOUT) { wait_failed = 1; break; }
            { DWORD ec = STILL_ACTIVE;
              if (GetExitCodeProcess(pi.hProcess, &ec) && ec != STILL_ACTIVE) {
                  waitres = WAIT_OBJECT_0;
                  break;
              } }
            elapsed = (DWORD)(GetTickCount() - start_tick);
            if (!wait_noticed && elapsed >= 5000) {
                wait_noticed = 1;
                log_str("WAIT parent_alive elapsed_ms="); log_dec(elapsed);
                log_str(" timeout_ms="); log_dec(timeout_ms);
                log_str(" (child still running)\r\n");
                log_flush();
            }
        }
        if (wait_failed) {
            DWORD ec = STILL_ACTIVE;
            log_str("WAIT_FAILED waitres=0x"); log_hex32(waitres);
            log_kv_hex(" gle", GetLastError());
            log_flush();
            if (GetExitCodeProcess(pi.hProcess, &ec) && ec != STILL_ACTIVE)
                wait_failed = 0;
            else
                timed_out = 1;
        }
        if (timed_out) {
            log_str("TIMEOUT_DETECTED elapsed_ms=");
            log_dec((DWORD)(GetTickCount() - start_tick));
            log_str(" timeout_ms="); log_dec(timeout_ms);
            log_str(" terminating child\r\n");
            log_flush();
            TerminateProcess(pi.hProcess, 0xDEAD0001);
            WaitForSingleObject(pi.hProcess, 2000);
        }
        exitcode = STILL_ACTIVE;
        GetExitCodeProcess(pi.hProcess, &exitcode);
        if (mode == 2) cls = parent_record_ff(idx, exitcode, timed_out);
        else cls = parent_record_normal(mode == 0, idx, exitcode, timed_out);
        g_tally[cls]++;
        log_flush(); /* 完了したケースの結果行をこの時点で確定させる */
        CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
    }
}

/* 完了表示 (v1 改訂で追加): 全ケース終了後、summary を閉じてから
   画面にダイアログを 1 回だけ出す。測定内容・ケース・ログ形式には
   一切触れない。MessageBoxW は序数輸入せず、スレッド系 API と同じ
   実行時解決 (GetModuleHandleW / GetProcAddressW、どちらも実機検証
   済み序数 1177 / 530 で輸入済み) で引く。理由:
   (1) coredll が MessageBoxW を名前で輸出していることは、実機で
       動作確認済みの BER インストーラ (MessageBoxW を名前輸入し、
       完了ダイアログを表示する) で裏が取れている。
   (2) 序数輸入を追加すると、万一序数が違った場合に exe 自体が
       起動せず測定全体が失われる。実行時解決なら解決に失敗しても
       測定とログは無事で、表示だけが出ない。
   呼び出しは log_close() の後なので、表示側で何が起きても
   測定データには影響しない。0xFF ケースで子が止まったまま親が
   タイムアウトして終わる経路でも、親は必ずここへ到達する。 */
typedef int (*PFN_MessageBoxW)(void *, const WCHAR *, const WCHAR *, UINT);
static void show_done_dialog(void) {
    HANDLE hmod = GetModuleHandleW(L"coredll.dll");
    PFN_MessageBoxW pMessageBoxW;
    if (!hmod) return;
    pMessageBoxW = (PFN_MessageBoxW)resolve_one(hmod, "MessageBoxW");
    if (!pMessageBoxW) return;
    pMessageBoxW((void *)0,
                 L"測定が完了しました。\r\n"
                 L"ログファイル (jzall2_summary.txt 等 4 つ) を回収してください。",
                 L"JzAll2 完了", 0 /* MB_OK */);
}

static void launcher(void) {
    WCHAR sumlog[300];
    DWORD i;
    for (i = 0; i < TALLY_N; i++) g_tally[i] = 0;
    make_path(sumlog, A_SUMMARY_NAME);
    log_open_path(sumlog, 1);
    log_str("==== JzAll2 START ====\r\n");
    log_str("cases_total=331 sweep_fp1=255 extra=66 write_order=2 cp14_access=5 ff=3\r\n");
    log_str("note: startup and sweep_fp0 were measured by JzAll v1; sweep excludes 0xFF (measured in ff_mechanism)\r\n");
    log_str("timeout_ms="); log_dec(A_TIMEOUT_MS);
    log_str(" ff_timeout_ms="); log_dec(A_FF_TIMEOUT_MS);
    log_str(" ff_capture_delay_ms="); log_dec(FF_CAPTURE_DELAY_MS);
    log_str(" ff_monitor_cap_ms="); log_dec(FF_MONITOR_CAP_MS);
    log_str("\r\n");
    log_str("jmcr_fp0=0x20000001 jmcr_fp1=0x60000001 jpr=0x1200\r\n");
    log_str("files: jzall2_summary.txt jzall2_result.txt jzall2_detail.txt jzall2_hb.txt (fixed names only)\r\n");
    log_kv_hex("LAUNCH tick", GetTickCount());
    if (!GetModuleFileNameW((void *)0, g_exe_path, 260)) { log_str("LAUNCH GetModuleFileNameW failed\r\n"); }
    log_flush();
    log_str("SECTION sweep_fp1 (sweep 256-510: op 0x00-0xFE, jmcr=0x60000001; 0xFF excluded)\r\n");
    for (i = 256; i < 511; i++) run_one(0, i);
    log_str("SECTION extra (extra 2-67: division / dedicated entries / array layout)\r\n");
    for (i = 2; i < 68; i++) run_one(1, i);
    log_str("SECTION write_order (extra 73-74)\r\n");
    for (i = 73; i < 75; i++) run_one(1, i);
    log_str("SECTION cp14_access (extra 68-72; immediately before ff_mechanism)\r\n");
    for (i = 68; i < 73; i++) run_one(1, i);
    log_str("SECTION ff_mechanism (ff 0-2: 0xFE control, 0xFF, 0xFF after HW; LAST)\r\n");
    for (i = 0; i < FF_NUM_CASES; i++) run_one(2, i);
    log_str("==== JzAll2 DONE ====\r\n");
    log_str("TALLY HANDLER="); log_dec(g_tally[0]);
    log_str(" HW="); log_dec(g_tally[1]);
    log_str(" SPECIAL="); log_dec(g_tally[2]);
    log_str(" OTHER="); log_dec(g_tally[3]);
    log_str(" NOHIT="); log_dec(g_tally[4]);
    log_str(" FAULT="); log_dec(g_tally[5]);
    log_str(" TIMEOUT="); log_dec(g_tally[6]);
    log_str(" NORESULT="); log_dec(g_tally[7]);
    log_str(" CAPTURED="); log_dec(g_tally[8]);
    log_str(" CAPTURE_FAIL="); log_dec(g_tally[9]);
    log_str(" RETURNED="); log_dec(g_tally[10]);
    log_str("\r\n");
    log_close();
    show_done_dialog();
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
    if (n == 4 && (name[0] == 's' || name[0] == 'x' || name[0] == 'f') &&
        name[1] >= '0' && name[1] <= '9' &&
        name[2] >= '0' && name[2] <= '9' &&
        name[3] >= '0' && name[3] <= '9') {
        DWORD ci = (DWORD)(name[1] - '0') * 100 + (DWORD)(name[2] - '0') * 10 + (DWORD)(name[3] - '0');
        if (name[0] == 's' && ci >= 256 && ci < 511) { sweep_child_main(ci); ExitThread(0); }
        if (name[0] == 'x' && ci >= 2 && ci < XN) {
            if (g_all_cases[ci].kind == 1) cp14_child_main(ci);
            else extra_child_main(ci);
            ExitThread(0);
        }
        if (name[0] == 'f' && ci < FF_NUM_CASES) { ff_child_main(ci); ExitThread(0); }
    }
    launcher();
    ExitThread(0);
}
