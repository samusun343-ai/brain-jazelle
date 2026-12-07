/* probe.c -- JzProbe E1/E3 v2 (WinCE 6.0 / ARM926EJ-S, PW-AJ2)
 *
 * v1 (src/v1/probe.c) の実機結果 (2026-12-06) を受けた改訂:
 *   問題1: 親子が同一ログファイルに独立したファイルポインタで書いたため、
 *          親の CASE END 行が子 e1 の冒頭行を上書きした (実測で確認)。
 *          -> v2: 子はケース専用ファイル (jzprobe_<case>.txt) にのみ書き、
 *             親は子プロセス実行中はログハンドルを閉じる。親は子の終了後に
 *             子ログを読み取って親ログへ埋め込む。
 *   問題2: e3a (UDF) で記録が STEP 行の長さ分の NUL で途絶し、VEH の
 *          ファイル書込みが機能した証拠が得られなかった。
 *          -> v2: VEH ハンドラ内ではファイル書込みを一切しない。例外の
 *             生値 (EXCEPTION_RECORD / CONTEXT) を通常メモリ上の捕捉
 *             バッファへコピーし、ctx->Pc を次の命令へ進めて
 *             EXCEPTION_CONTINUE_EXECUTION を返す。捕捉内容のログ出力は
 *             通常コンテキスト (run_case 復帰後) で行う。
 *
 * ケース (v1 と同一):
 *   e1_jidr     E1: ユーザモードで JIDR (MRC p14,7,c0) を読む
 *   e3a_udf     E3a: ARM 状態で未定義命令 0xE7F000F0 を実行
 *   e3b_null    E3b: ヌルポインタ読み
 *   e3c_reserved E3c: MEM_RESERVE のみ (未コミット) 領域の読み
 *
 * 安全規則 (設計書 §3): CP14 アクセスは JIDR 読取り1命令のみ。
 * JMCR/JPR/JOSCR の読み書き・BXJ は含まない (E1/E3 専用)。
 */
#include "wincedef.h"

DWORD read_jidr(void);
void exec_udf(void);

/* ---------------- 共通 ---------------- */
static HANDLE g_log = (HANDLE)0;
static WCHAR g_dir[260]; /* exe のディレクトリ (末尾 '\\' 込み) */

static void mem_zero(void *p, DWORD n) {
    volatile unsigned char *c = (volatile unsigned char *)p;
    DWORD i; for (i = 0; i < n; i++) c[i] = 0;
}
static DWORD wstr_len(const WCHAR *s) { DWORD n = 0; while (s[n]) n++; return n; }

/* パス構築: g_dir + ascii名 */
static void make_path(WCHAR *out, const char *name) {
    DWORD k = 0, j = 0;
    while (g_dir[k]) { out[k] = g_dir[k]; k++; }
    while (name[j]) { out[k++] = (WCHAR)(unsigned char)name[j]; j++; }
    out[k] = 0;
}

/* ---------------- ログ (呼び出し側プロセス専用ファイル) ---------------- */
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
static void log_kv_hex(const char *key, DWORD v) { log_str(key); log_str("=0x"); log_hex32(v); log_str("\r\n"); }

/* ---------------- VEH (メモリ捕捉のみ、ファイル書込み禁止) ---------------- */
static volatile DWORD g_cap_fired = 0;
static DWORD g_cap_code, g_cap_flags, g_cap_addr, g_cap_nparams;
static DWORD g_cap_info[4];
static DWORD g_cap_psr, g_cap_pc, g_cap_lr, g_cap_sp;
static DWORD g_cap_r[13];

static long veh_handler(EXCEPTION_POINTERS *ep) {
    EXCEPTION_RECORD *er; ARM_CONTEXT *ctx; DWORD i;
    if (g_cap_fired) return EXCEPTION_CONTINUE_SEARCH;
    er = ep->ExceptionRecord; ctx = ep->ContextRecord;
    g_cap_code = er->ExceptionCode;
    g_cap_flags = er->ExceptionFlags;
    g_cap_addr = (DWORD)er->ExceptionAddress;
    g_cap_nparams = er->NumberParameters;
    for (i = 0; i < 4; i++)
        g_cap_info[i] = (i < er->NumberParameters) ? er->ExceptionInformation[i] : 0;
    g_cap_psr = ctx->Psr; g_cap_pc = ctx->Pc; g_cap_lr = ctx->Lr; g_cap_sp = ctx->Sp;
    g_cap_r[0] = ctx->R0; g_cap_r[1] = ctx->R1; g_cap_r[2] = ctx->R2;
    g_cap_r[3] = ctx->R3; g_cap_r[4] = ctx->R4; g_cap_r[5] = ctx->R5;
    g_cap_r[6] = ctx->R6; g_cap_r[7] = ctx->R7; g_cap_r[8] = ctx->R8;
    g_cap_r[9] = ctx->R9; g_cap_r[10] = ctx->R10; g_cap_r[11] = ctx->R11;
    g_cap_r[12] = ctx->R12;
    g_cap_fired = 1;
    ctx->Pc += 4; /* 故障命令をスキップして実行継続 (ARM 状態・4バイト命令前提) */
    return EXCEPTION_CONTINUE_EXECUTION;
}

static void log_capture(const char *tag) {
    DWORD i;
    log_str("VEH CAPTURED "); log_str(tag); log_str("\r\n");
    log_kv_hex("VEH code", g_cap_code);
    log_kv_hex("VEH flags", g_cap_flags);
    log_kv_hex("VEH addr", g_cap_addr);
    log_kv_hex("VEH nparams", g_cap_nparams);
    for (i = 0; i < g_cap_nparams && i < 4; i++)
        log_kv_hex("VEH info", g_cap_info[i]);
    log_kv_hex("CTX psr", g_cap_psr);
    log_kv_hex("CTX pc", g_cap_pc);
    log_kv_hex("CTX lr", g_cap_lr);
    log_kv_hex("CTX sp", g_cap_sp);
    log_kv_hex("CTX r0", g_cap_r[0]); log_kv_hex("CTX r1", g_cap_r[1]);
    log_kv_hex("CTX r2", g_cap_r[2]); log_kv_hex("CTX r3", g_cap_r[3]);
    log_kv_hex("CTX r4", g_cap_r[4]); log_kv_hex("CTX r5", g_cap_r[5]);
    log_kv_hex("CTX r6", g_cap_r[6]); log_kv_hex("CTX r7", g_cap_r[7]);
    log_kv_hex("CTX r8", g_cap_r[8]); log_kv_hex("CTX r9", g_cap_r[9]);
    log_kv_hex("CTX r10", g_cap_r[10]); log_kv_hex("CTX r11", g_cap_r[11]);
    log_kv_hex("CTX r12", g_cap_r[12]);
}

/* ---------------- 子プロセス ---------------- */
static DWORD g_jidr;
static void run_case(const char *name) {
    if (name[0] == 'e' && name[1] == '1') {
        g_jidr = 0xDEADBEEF;
        log_str("STEP e1_jidr: before MRC p14,7,c0 (JIDR)\r\n");
        g_jidr = read_jidr();
        if (g_cap_fired) {
            log_str("STEP e1_jidr: MRC faulted (VEH captured, skipped)\r\n");
            log_capture("e1_jidr");
            log_kv_hex("E1 jidr (sentinel)", g_jidr);
        } else {
            log_str("STEP e1_jidr: survived MRC\r\n");
            log_kv_hex("E1 jidr", g_jidr);
        }
    } else if (name[2] == 'a') {
        log_str("STEP e3a_udf: before UDF 0xE7F000F0\r\n");
        exec_udf();
        if (g_cap_fired) { log_capture("e3a_udf"); }
        else log_str("STEP e3a_udf: SURVIVED without capture (unexpected)\r\n");
    } else if (name[2] == 'b') {
        volatile DWORD v = 0;
        log_str("STEP e3b_null: before null read\r\n");
        v = *(volatile DWORD *)0;
        if (g_cap_fired) { log_capture("e3b_null"); }
        else { log_str("STEP e3b_null: SURVIVED without capture (unexpected)\r\n"); log_kv_hex("E3b value", v); }
    } else if (name[2] == 'c') {
        void *p = VirtualAlloc((void *)0, 4096, MEM_RESERVE, PAGE_NOACCESS);
        volatile DWORD v = 0;
        log_kv_hex("E3c reserved_addr", (DWORD)p);
        log_str("STEP e3c_reserved: before read of reserved page\r\n");
        v = *(volatile DWORD *)p;
        if (g_cap_fired) { log_capture("e3c_reserved"); }
        else { log_str("STEP e3c_reserved: SURVIVED without capture (unexpected)\r\n"); log_kv_hex("E3c value", v); }
    }
}
static void child_main(const char *name) {
    void *h; WCHAR path[300]; char fn[40]; DWORD k = 0, j;
    /* 子専用ログ名: jzprobe_<case>.txt */
    { const char *a = "jzprobe_"; while (a[k]) { fn[k] = a[k]; k++; } }
    for (j = 0; name[j]; j++) fn[k++] = name[j];
    { const char *b = ".txt"; for (j = 0; b[j]; j++) fn[k++] = b[j]; }
    fn[k] = 0;
    make_path(path, fn);
    log_open_path(path, 1);
    log_str("CHILD START case=");
    log_str(name);
    log_str(" (v2)\r\n");
    log_kv_hex("CHILD tick", GetTickCount());
    h = AddVectoredExceptionHandler(1, (void *)veh_handler);
    log_kv_hex("CHILD veh_handle", (DWORD)h);
    run_case(name);
    log_str("CHILD END case=");
    log_str(name);
    log_kv_hex(" veh_fired", g_cap_fired);
    log_close();
    ExitThread(0);
}

/* ---------------- ランチャ ---------------- */
static const char *g_cases[4] = { "e1_jidr", "e3a_udf", "e3b_null", "e3c_reserved" };

/* 子ログを親ログへ埋め込む (親の通常コンテキストで読む) */
static void embed_child_log(const char *name) {
    WCHAR path[300]; char fn[40]; DWORD k = 0, j; HANDLE f;
    { const char *a = "jzprobe_"; while (a[k]) { fn[k] = a[k]; k++; } }
    for (j = 0; name[j]; j++) fn[k++] = name[j];
    { const char *b = ".txt"; for (j = 0; b[j]; j++) fn[k++] = b[j]; }
    fn[k] = 0;
    make_path(path, fn);
    log_str("----- child log ");
    log_str(name);
    log_str(" -----\r\n");
    f = CreateFileW(path, 0x80000000UL /*GENERIC_READ*/, FILE_SHARE_READ | FILE_SHARE_WRITE,
                    (void *)0, 3 /*OPEN_EXISTING*/, FILE_ATTRIBUTE_NORMAL, (HANDLE)0);
    if (f == INVALID_HANDLE_VALUE) { log_str("(child log missing)\r\n"); return; }
    { char buf[512]; DWORD rd = 0;
      while (ReadFile(f, buf, 512, &rd, (void *)0) && rd > 0) log_raw(buf, rd); }
    CloseHandle(f);
    log_str("----- end child log -----\r\n");
}

static void launcher(void) {
    WCHAR exe[260]; DWORD i; WCHAR mainlog[300];
    make_path(mainlog, "jzprobe_log.txt");
    log_open_path(mainlog, 0);
    log_str("\r\n==== JzProbeE1E3 v2 START ====\r\n");
    log_kv_hex("LAUNCH tick", GetTickCount());
    if (!GetModuleFileNameW((void *)0, exe, 260)) { log_str("LAUNCH GetModuleFileNameW failed\r\n"); }
    for (i = 0; i < 4; i++) {
        WCHAR cmd[300]; DWORD k = 0, j; DWORD waitres, exitcode = 0;
        STARTUPINFOW si; PROCESS_INFORMATION pi;
        log_str("CASE BEGIN "); log_str(g_cases[i]); log_str("\r\n");
        log_close(); /* 子の実行中は親はログを持たない (上書き競合の根絶) */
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
    log_str("==== JzProbeE1E3 v2 DONE ====\r\n");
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
        for (t = 0; t < 4; t++) {
            const char *c = g_cases[t]; DWORD m = 0; int eq = 1;
            while (c[m]) { if (name[m] != c[m]) { eq = 0; break; } m++; }
            if (eq && name[m] == 0) { child_main(name); ExitThread(0); }
        }
    }
    launcher();
    ExitThread(0);
}
