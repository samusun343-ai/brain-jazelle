/* probe_jzextra.c -- JzExtra v1: 未測定項目のバッチ測定
 * (WinCE 6.0 / ARM926EJ-S, PW-AJ2)
 *
 * 目的 (ユーザーの方針: 実機テストは1回で多数の問いをまとめて測る):
 * 全域スイープ (JzSweep v1-v2.3) と 0xFF 切り分け (JzFF) の後に残った
 * 未測定項目を、1 パッケージ・1 回の実機セッションでまとめて測る。
 *
 *   項目1 ゼロ除算: idiv / irem / ldiv / lrem を除数 0 で実行し、
 *         配送先 (自身のエントリか、専用エントリか、その他か) と
 *         status を記録する。正常系 (除数 != 0) を対照に含む。
 *   項目2 配列まわり: arraylength の null 配送、xaload 各型の要素
 *         オフセット・サイズ (JPR の効き方)、負の長さの配列での
 *         arraylength 返り値と iaload 範囲検査の挙動。
 *   項目3 JMCR FP=1 (0x60000001) のスポットチェック: FP 系代表と
 *         整数系代表を FP=1 構成で再実行し、分類が FP=0 の全域
 *         マップと一致するか比較できる形で記録する (結果行に
 *         jmcr= を併記する)。
 *   項目4 ハンドラ配送時レジスタの記録: 代表的な HANDLER ケース
 *         (idiv ゼロ/正常、arraylength null、fadd、getfield、
 *         invokevirtual、tableswitch) について、進入時の全レジスタ
 *         とメモリスタック上位ワードをケース別に summary へ集約
 *         する (子の結果ファイルに結果行 + HIT ブロックを書き、
 *         親が summary へ転記する方式。ファイル数は増やさない)。
 *
 * 基盤は JzSweep 系ハーネス (probe_sweep23.c) のフォーク:
 *   - 子プロセス分離 (ケースごとに独立した子で進入は各 1 回)
 *   - 固定名 3 ファイル (jzex_summary.txt / jzex_result.txt /
 *     jzex_detail.txt)。ケース別ファイルは作らない
 *   - summary 逐次追記 (CASE 進捗行、STAGE マーカー、センチネル)
 *   - 分類定義は JzSweep と同一 (HANDLER / HW / SPECIAL / OTHER /
 *     NOHIT / FAULT / TIMEOUT / NORESULT)
 *   - 進入ハーネス・記録スタブ・進入 asm は v2.3 と同一
 *     (jz_sweep_asm.s はバイト同一、スタブは同じ生成器で生成)
 *
 * JzSweep からの変更点:
 *   - ケース表を opcode 索引の 256 件表から、任意バイトコード列を
 *     持つ 44 件の専用表 (jz_extra_cases.h) に変更した。
 *   - 配列オブジェクトをケースごとに 4 種類 (標準 int / 型判定用 /
 *     負長さ / 参照用) から選べるようにした。
 *   - local0 を null にできるようにした (arraylength null 用)。
 *   - JMCR の値をケースごとに選べるようにした (FP=1 用)。
 *   - jz_record_hit のメモリ採取を全エントリに拡張した (従来は
 *     idx 172 / 256 / 257 のみ)。採取は Java スタック範囲内の
 *     ワードだけに限る従来の境界検査のまま。
 *   - 結果行に、決定ヒット (分類を決めた最初の非 260 ヒット) の
 *     r0 とメモリワード (m8/m4/m0/mp4)、jmcr=、cv410= を併記する。
 *     HW ケースでは決定ヒットが ireturn (172) になるため、r0 と
 *     スタック上位ワードが演算結果の観測チャネルになる
 *     (E4a v3 で r0 = 結果値の対応を確認済み)。
 *
 * 安全設計 (JzSweep 踏襲):
 *   - バイトコードバッファの残りは全て ireturn (0xAC) で満たし、
 *     分岐・スイッチの飛び先は自前の着地点に閉じる。後方分岐なし。
 *   - 配列参照は自前配列か null のみ。負長さケースのインデックス
 *     は 0 と 3 のみで、範囲検査を通過しても要素アドレスは配列
 *     バッファ (256 バイト) の内側に収まる。未マップ領域への
 *     アクセスは起こさない。
 *   - Jazelle 状態でのデータアボート (E4b 領域) には踏み込まない。
 *   - JMCR 設定から BXJ までの区間にはシステムコール・スリープ・
 *     ログ書き込みを挟まない (子のメインスレッドがそのまま実行)。
 *   - 例外の捕捉は BER に委任し、プロセス内 VEH は使わない。
 *     フォルトしたケースは子の終了コードが例外コードになるので、
 *     親が summary に FAULT として記録する。
 *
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

#include "jz_extra_cases.h"

#define X_TIMEOUT_MS 20000
/* ファイル名とバナーは JzCvCheck (src/jzcv) が -D で差し替える */
#ifndef X_SUMMARY_NAME
#define X_SUMMARY_NAME "jzex_summary.txt"
#endif
#ifndef X_RESULT_NAME
#define X_RESULT_NAME "jzex_result.txt"
#endif
#ifndef X_DETAIL_NAME
#define X_DETAIL_NAME "jzex_detail.txt"
#endif
#ifndef X_BANNER
#define X_BANNER "JzExtra v1"
#endif
#define JMCR_FP0 0x20000001UL
#define JMCR_FP1 0x60000001UL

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

/* ---------------- 進入記録 ----------------
 * JzSweep との差分: メモリ採取 (r6 相対の 4 ワード) を全エントリで
 * 行う。r6 が Java スタックを指していないエントリでは境界検査で
 * 採取対象外になり mem_mask=0 になる (not_captured として区別)。 */
#define X_MAX_DETAIL 24
typedef struct {
    DWORD idx, lr, cpsr;
    DWORD r[13];
    DWORD saved_lr;
    DWORD mem_valid;
    DWORD mem_mask;
    DWORD mem_m8, mem_m4, mem_0, mem_p4;
} XHit;
static XHit g_hits[X_MAX_DETAIL];
static DWORD g_hit_detail = 0;
static DWORD g_hit_total = 0;
static DWORD g_jstack_lo = 0, g_jstack_hi = 0;

void jz_record_hit(DWORD idx, DWORD java_pc, DWORD *saved, DWORD cpsr) {
    DWORD i;
    g_e2_last_idx = idx;
    if (idx < 264) g_e2_hit_count[idx]++;
    g_hit_total++;
    if (g_hit_detail < X_MAX_DETAIL) {
        XHit *h = &g_hits[g_hit_detail++];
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
/* メモリワード 1 個: 採取できていれば 0x........、無ければ "-" */
static void log_mem_field(const char *key, DWORD mask_bit, DWORD mask, DWORD v) {
    log_str(key);
    if (mask & mask_bit) { log_str("=0x"); log_hex32(v); }
    else log_str("=-");
}

/* ---------------- 実行領域 ---------------- */
static DWORD g_bytecode = 0;
static DWORD g_array = 0;
static DWORD g_locals_addr = 0;

static int setup_areas(const ExtraCase *c) {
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
      switch (c->array_kind) {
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

/* バイトコード列を構築する。バッファ全体を ireturn (0xAC) で
   満たしてから先頭にケースの列を書く。 */
static void build_sequence(const ExtraCase *c) {
    unsigned char *b = (unsigned char *)g_bytecode;
    DWORD i;
    for (i = 0; i < 256; i++) b[i] = 0xAC;
    for (i = 0; i < c->seq_len; i++) b[i] = c->seq[i];
}

static void reset_records(void) {
    DWORD i;
    for (i = 0; i < 264; i++) g_e2_hit_count[i] = 0;
    g_hit_detail = 0; g_hit_total = 0; g_e2_status = 0xFF;
}

static void dump_records(void) {
    DWORD i, k;
    log_str("Extra records\r\n");
    log_kv_dec(" hits_total", g_hit_total);
    for (i = 0; i < 264; i++) {
        if (g_e2_hit_count[i]) {
            log_str(" HITCOUNT idx="); log_dec(i);
            log_str(" off=0x"); log_hex32(i * 4);
            log_kv_dec(" count", g_e2_hit_count[i]);
        }
    }
    for (k = 0; k < g_hit_detail; k++) {
        XHit *h = &g_hits[k];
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

/* 分類: 詳細記録 (時系列順) の +0x410 以外の最初のヒットで決める
   (JzSweep と同一)。entry_out には決め手の idx、hit_out には
   そのヒットの記録番号 (値フィールドの採取元) を返す。 */
static const XHit *g_decide_hit = (const XHit *)0;
static const char *classify(const ExtraCase *c, long *entry_out) {
    DWORD k;
    *entry_out = -1;
    g_decide_hit = (const XHit *)0;
    for (k = 0; k < g_hit_detail; k++) {
        DWORD idx = g_hits[k].idx;
        if (idx == 260) continue; /* Configuration Invalid は分類に入れない */
        g_decide_hit = &g_hits[k];
        if (idx == (DWORD)c->target_op) { *entry_out = (long)idx; return "HANDLER"; }
        if (idx >= 256)                 { *entry_out = (long)idx; return "SPECIAL"; }
        if (idx == 172)                 { return "HW"; }
        *entry_out = (long)idx; return "OTHER";
    }
    return "NOHIT";
}

/* 結果 1 行 (子ログ・結果ファイル・summary で共用する形式):
   case=<id> class=<CLASS> entry=<dec|-> status=<dec> hits=<csv|->
   r0=<hex|-> m8=<hex|-> m4=<hex|-> m0=<hex|-> mp4=<hex|->
   jmcr=0x........ cv410=<0|1>
   r0 / m* は決定ヒット (分類を決めたヒット) の記録から取る。
   HW のとき決定ヒットは ireturn (172) で、r0 とスタック上位
   ワードが演算結果の観測値になる。 */
static void log_result_line(const ExtraCase *c, const char *cls, long entry, DWORD st) {
    DWORD i; int first = 1;
    log_str("case="); log_str(c->id);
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
    if (g_decide_hit) {
        log_str(" r0=0x"); log_hex32(g_decide_hit->r[0]);
        log_mem_field(" m8", 1, g_decide_hit->mem_mask, g_decide_hit->mem_m8);
        log_mem_field(" m4", 2, g_decide_hit->mem_mask, g_decide_hit->mem_m4);
        log_mem_field(" m0", 4, g_decide_hit->mem_mask, g_decide_hit->mem_0);
        log_mem_field(" mp4", 8, g_decide_hit->mem_mask, g_decide_hit->mem_p4);
    } else {
        log_str(" r0=- m8=- m4=- m0=- mp4=-");
    }
    log_str(" jmcr=0x"); log_hex32(c->fp1 ? JMCR_FP1 : JMCR_FP0);
    log_str(" cv410="); log_dec(g_e2_hit_count[260] ? 1 : 0);
}

/* regdump 用: 記録した全ヒットのレジスタブロックを 1 ヒット 1 行で
   結果ファイルへ書き足す (親が summary へインデント付きで転記)。 */
static void log_hit_blocks(void) {
    DWORD i, k;
    for (k = 0; k < g_hit_detail; k++) {
        XHit *h = &g_hits[k];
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

/* ---------------- 子プロセス ---------------- */
/* 段階マーカー (JzSweep v2.1 以降と同方式): 結果ファイル (固定名) に
   子の到達段階を上書きする。 */
static void child_write_stage(const ExtraCase *c, const char *stage, DWORD st) {
    WCHAR path[300];
    log_close();
    make_path(path, X_RESULT_NAME);
    log_open_path(path, 1);
    log_str("STAGE case="); log_str(c->id);
    log_str(" "); log_str(stage);
    log_str(" status="); log_dec(st);
    log_str("\r\n");
    log_close();
    make_path(path, X_DETAIL_NAME);
    log_open_path(path, 0);
}

static void run_case(const ExtraCase *c) {
    DWORD jidr, st, i;
    const char *cls; long entry;
    DWORD jmcr = c->fp1 ? JMCR_FP1 : JMCR_FP0;
    if (!setup_areas(c)) { log_str("Extra setup_areas FAILED (VirtualAlloc)\r\n"); return; }
    build_sequence(c);
    /* ローカル変数: local0 は通常は自前の配列、ケースにより null */
    *(DWORD *)g_e2_locals = c->local0_null ? 0 : g_array;
    *(DWORD *)(g_e2_locals + 4) = 0;
    g_e2_local0 = c->local0_null ? 0 : g_array;
    log_kv_hex("Extra table", g_e2_table);
    log_kv_hex("Extra jstack", g_e2_jstack);
    log_kv_hex("Extra locals", g_e2_locals);
    log_kv_hex("Extra bytecode_addr", g_bytecode);
    log_kv_hex("Extra array_addr", g_array);
    log_kv_hex("Extra local0", g_e2_local0);
    log_kv_dec("Extra array_kind", c->array_kind);
    { DWORD *aw = (DWORD *)g_array;
      for (i = 0; i < 6; i++) { log_str(" array word"); log_dec(i); log_kv_hex("", aw[i]); } }
    log_kv_hex("Extra jmcr", jmcr);
    log_str("Extra seq len="); log_dec(c->seq_len); log_str(" bytes=");
    { unsigned char *b = (unsigned char *)g_bytecode;
      for (i = 0; i < c->seq_len; i++) { if (i) log_str(" "); log_hex8(b[i]); } }
    log_str("\r\n");
    jidr = read_jidr();
    log_kv_hex("E1 jidr", jidr);
    reset_records();
    g_e2_form_operand = g_bytecode;
    g_e2_form_lr = g_bytecode;
    log_str("STEP: write JPR=0x1200, JMCR (case value)\r\n");
    write_jpr(0x1200);
    write_jmcr(jmcr);
    log_str("STEP: config written, before BXJ\r\n");
    child_write_stage(c, "config_written", 0xFF);
    /* ここから BXJ まで (exec_jazelle 内) システムコール・スリープなし */
    st = exec_jazelle();
    log_str("STEP: returned from exec_jazelle\r\n");
    log_kv_hex("Extra status", st);
    log_kv_hex("Extra status_global", g_e2_status);
    child_write_stage(c, "returned", st);
    dump_records();
    cls = classify(c, &entry);
    log_str("EXTRA_RESULT ");
    log_result_line(c, cls, entry, st);
    log_str("\r\n");
    write_jmcr(0);
    write_jpr(0);
    log_str("STEP: restored JMCR=0 JPR=0\r\n");
    /* 結果ファイル (固定名) へ結果行 (+ regdump 時は HIT ブロック) を
       上書きで書き、詳細ログへ戻る */
    {
        WCHAR path[300];
        make_path(path, X_RESULT_NAME);
        log_close();
        log_open_path(path, 1);
        log_result_line(c, cls, entry, st);
        log_str("\r\n");
        if (c->regdump) log_hit_blocks();
        log_close();
        make_path(path, X_DETAIL_NAME);
        log_open_path(path, 0);
    }
}

static void child_main(DWORD ci) {
    const ExtraCase *c = &g_extra_cases[ci];
    WCHAR path[300];
    make_path(path, X_DETAIL_NAME);
    log_open_path(path, 1);
    log_str("CHILD START case="); log_str(c->id);
    log_str(" ("); log_str(X_BANNER); log_str(")\r\n");
    log_kv_hex("CHILD tick", GetTickCount());
    run_case(c);
    log_str("CHILD END case="); log_str(c->id); log_str("\r\n");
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
static int str_starts(const char *s, const char *prefix) {
    DWORD i = 0;
    while (prefix[i]) { if (s[i] != prefix[i]) return 0; i++; }
    return 1;
}

static void parent_write_sentinel(void) {
    static const char sentinel[] = "PENDING\r\n";
    WCHAR path[300]; HANDLE f; DWORD wr = 0;
    make_path(path, X_RESULT_NAME);
    f = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                    (void *)0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, (HANDLE)0);
    if (f == INVALID_HANDLE_VALUE) return;
    WriteFile(f, sentinel, (DWORD)(sizeof(sentinel) - 1), &wr, (void *)0);
    FlushFileBuffers(f);
    CloseHandle(f);
}

/* 結果ファイル (固定名。最大 16KB) を読み、summary へ集約する。
   1 行目が対象ケースの結果行 (case=<id> で始まり class= を含む)
   ならそのまま転記し、2 行目以降 (regdump の HIT ブロック) は
   インデントを付けて続ける。戻り値は分類の内部番号 (JzSweep と
   同じ: 0=HANDLER 1=HW 2=SPECIAL 3=OTHER 4=NOHIT 5=FAULT
   6=TIMEOUT 7=NORESULT)。 */
static char g_rbuf[16384];
static int parent_record_result(DWORD ci, DWORD exitcode, int timed_out) {
    const ExtraCase *c = &g_extra_cases[ci];
    WCHAR path[300]; HANDLE f;
    DWORD rd = 0, n = 0, pos, linestart;
    char expect[80]; DWORD ei = 0;
    if (timed_out) {
        log_str("case="); log_str(c->id);
        log_str(" class=TIMEOUT entry=- status=- hits=-");
        log_kv_hex(" exit", exitcode);
        return 6;
    }
    if (exitcode != 0) {
        log_str("case="); log_str(c->id);
        log_str(" class=FAULT entry=- status=- hits=-");
        log_kv_hex(" exit", exitcode);
        return 5;
    }
    make_path(path, X_RESULT_NAME);
    f = CreateFileW(path, 0x80000000UL, FILE_SHARE_READ | FILE_SHARE_WRITE,
                    (void *)0, 3, FILE_ATTRIBUTE_NORMAL, (HANDLE)0);
    if (f == INVALID_HANDLE_VALUE) {
        log_str("case="); log_str(c->id);
        log_str(" class=NORESULT entry=- status=- hits=-");
        log_kv_hex(" exit", exitcode);
        return 7;
    }
    if (ReadFile(f, g_rbuf, 16383, &rd, (void *)0)) n = rd;
    CloseHandle(f);
    g_rbuf[n] = 0;
    /* 期待プレフィクス "case=<id> " を組み立てる */
    { const char *p = "case="; DWORD k = 0;
      while (p[k]) expect[ei++] = p[k++];
      k = 0; while (c->id[k]) expect[ei++] = c->id[k++];
      expect[ei++] = ' '; expect[ei] = 0; }
    /* 1 行目の切り出し */
    pos = 0;
    while (pos < n && g_rbuf[pos] != '\r' && g_rbuf[pos] != '\n') pos++;
    if (n == 0 || pos == 0 || !str_starts(g_rbuf, expect) ||
        !str_contains(g_rbuf, " class=")) {
        log_str("case="); log_str(c->id);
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
    log_raw(g_rbuf, pos);
    log_kv_hex(" exit", exitcode);
    /* 2 行目以降 (HIT ブロック) をインデント付きで転記する */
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
    if (str_contains(g_rbuf, "class=HANDLER")) return 0;
    if (str_contains(g_rbuf, "class=SPECIAL")) return 2;
    if (str_contains(g_rbuf, "class=OTHER")) return 3;
    if (str_contains(g_rbuf, "class=NOHIT")) return 4;
    if (str_contains(g_rbuf, "class=HW")) return 1;
    return 7;
}

static void launcher(void) {
    WCHAR exe[260]; DWORD i; WCHAR sumlog[300];
    DWORD tally[8];
    for (i = 0; i < 8; i++) tally[i] = 0;
    make_path(sumlog, X_SUMMARY_NAME);
    log_open_path(sumlog, 1);
    log_str("==== "); log_str(X_BANNER); log_str(" START ====\r\n");
    log_str("cases="); log_dec(XN);
    log_str(" timeout_ms="); log_dec(X_TIMEOUT_MS);
    log_str(" jmcr_fp0=0x20000001 jmcr_fp1=0x60000001 (FP=JMCR bit30; fp1 cases carry jmcr=0x60000001 in the result line)\r\n");
    log_kv_hex("LAUNCH tick", GetTickCount());
#ifdef X_NOTE
    log_str(X_NOTE "\r\n");
#endif
    if (!GetModuleFileNameW((void *)0, exe, 260)) { log_str("LAUNCH GetModuleFileNameW failed\r\n"); }
    for (i = 0; i < XN; i++) {
        const ExtraCase *c = &g_extra_cases[i];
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
        log_str("CASE case="); log_str(c->id);
        log_str(" launching");
        log_kv_hex(" tick", GetTickCount());
        parent_write_sentinel();
        if (!CreateProcessW(exe, cmd, (void *)0, (void *)0, FALSE, 0, (void *)0, (const WCHAR *)0, &si, &pi)) {
            log_str("case="); log_str(c->id);
            log_str(" class=NORESULT spawn_failed");
            log_kv_hex(" gle", GetLastError());
            tally[7]++;
            continue;
        }
        waitres = WaitForSingleObject(pi.hProcess, X_TIMEOUT_MS);
        if (waitres == WAIT_TIMEOUT) {
            TerminateProcess(pi.hProcess, 0xDEAD0001);
            WaitForSingleObject(pi.hProcess, 5000);
        }
        GetExitCodeProcess(pi.hProcess, &exitcode);
        CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
        cls = parent_record_result(i, exitcode, waitres == WAIT_TIMEOUT);
        tally[cls]++;
    }
    log_str("==== "); log_str(X_BANNER); log_str(" DONE ====\r\n");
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
        if (ci < XN) { child_main(ci); ExitThread(0); }
    }
    launcher();
    ExitThread(0);
}
