/* probe.c -- JzProbe E1/E3 (WinCE 6.0 / ARM926EJ-S, PW-AJ2)
 *
 * 設計: reports/e1-e4-design.md (フェーズ3) に基づく新規実装。
 * 旧プローブ群のコードは使っていない (ゼロから作成)。
 *
 * 構成: 単一 EXE がランチャと子プロセスを兼ねる。
 *   引数なし  -> ランチャ: ケースごとに子プロセスを起動し、マーカーと
 *                終了コードを追記型ログ (jzprobe_log.txt) に残す。
 *   引数=ケース名 -> 子: VEH を登録し、ケースを実行する。例外が起きれば
 *                VEH が EXCEPTION_RECORD と CONTEXT の生値をログへ書き、
 *                EXCEPTION_CONTINUE_SEARCH を返す (プロセスは例外コードで
 *                終了し、親がそれを記録する)。
 *
 * ケース:
 *   e1_jidr     E1: ユーザモードで JIDR (MRC p14,7,c0) を読む
 *   e3a_udf     E3a: ARM 状態で未定義命令 0xE7F000F0 を実行
 *   e3b_null    E3b: ヌルポインタ読み
 *   e3c_reserved E3c: MEM_RESERVE のみ (未コミット) 領域の読み
 *
 * 安全規則 (設計書 §3): JIDR 以外の Jazelle 設定レジスタは読まない。
 * JOSCR には触らない。本バイナリは JMCR/JPR 書込みも含まない (E1/E3 専用)。
 */
#include "wincedef.h"

DWORD read_jidr(void);
void exec_udf(void);

/* ---------------- ログ ---------------- */
static HANDLE g_log = (HANDLE)0;
static WCHAR g_logpath[260];

static void mem_zero(void *p, DWORD n) {
    volatile unsigned char *c = (volatile unsigned char *)p;
    DWORD i; for (i = 0; i < n; i++) c[i] = 0;
}
static DWORD wstr_len(const WCHAR *s) { DWORD n = 0; while (s[n]) n++; return n; }
static int wstr_eq_ascii(const WCHAR *w, const char *a) {
    DWORD i = 0; while (a[i]) { if (w[i] != (WCHAR)(unsigned char)a[i]) return 0; i++; }
    return w[i] == 0;
}
static void log_open(void) {
    g_log = CreateFileW(g_logpath, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                        (void *)0, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, (HANDLE)0);
    if (g_log != INVALID_HANDLE_VALUE) SetFilePointer(g_log, 0, (long *)0, FILE_END);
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

/* ---------------- VEH ---------------- */
static int g_veh_fired = 0;
static long veh_handler(EXCEPTION_POINTERS *ep) {
    EXCEPTION_RECORD *er; ARM_CONTEXT *ctx; DWORD i;
    if (g_veh_fired) return EXCEPTION_CONTINUE_SEARCH;
    g_veh_fired = 1;
    er = ep->ExceptionRecord; ctx = ep->ContextRecord;
    log_str("VEH BEGIN\r\n");
    log_kv_hex("VEH code", er->ExceptionCode);
    log_kv_hex("VEH flags", er->ExceptionFlags);
    log_kv_hex("VEH addr", (DWORD)er->ExceptionAddress);
    log_kv_hex("VEH nparams", er->NumberParameters);
    for (i = 0; i < er->NumberParameters && i < 4; i++)
        log_kv_hex("VEH info", er->ExceptionInformation[i]);
    log_kv_hex("CTX psr", ctx->Psr);
    log_kv_hex("CTX pc", ctx->Pc);
    log_kv_hex("CTX lr", ctx->Lr);
    log_kv_hex("CTX sp", ctx->Sp);
    log_kv_hex("CTX r0", ctx->R0); log_kv_hex("CTX r1", ctx->R1);
    log_kv_hex("CTX r2", ctx->R2); log_kv_hex("CTX r3", ctx->R3);
    log_kv_hex("CTX r4", ctx->R4); log_kv_hex("CTX r5", ctx->R5);
    log_kv_hex("CTX r6", ctx->R6); log_kv_hex("CTX r7", ctx->R7);
    log_kv_hex("CTX r8", ctx->R8); log_kv_hex("CTX r9", ctx->R9);
    log_kv_hex("CTX r10", ctx->R10); log_kv_hex("CTX r11", ctx->R11);
    log_kv_hex("CTX r12", ctx->R12);
    log_str("VEH END (continue_search)\r\n");
    return EXCEPTION_CONTINUE_SEARCH;
}

/* ---------------- 子プロセス ---------------- */
static DWORD g_jidr;
static void run_case(const char *name) {
    if (name[0] == 'e' && name[1] == '1') {
        g_jidr = 0xDEADBEEF;
        log_str("STEP e1_jidr: before MRC p14,7,c0 (JIDR)\r\n");
        g_jidr = read_jidr();
        log_str("STEP e1_jidr: survived MRC\r\n");
        log_kv_hex("E1 jidr", g_jidr);
    } else if (name[2] == 'a') {
        log_str("STEP e3a_udf: before UDF 0xE7F000F0\r\n");
        exec_udf();
        log_str("STEP e3a_udf: SURVIVED (unexpected)\r\n");
    } else if (name[2] == 'b') {
        volatile DWORD v;
        log_str("STEP e3b_null: before null read\r\n");
        v = *(volatile DWORD *)0;
        log_str("STEP e3b_null: SURVIVED (unexpected)\r\n");
        log_kv_hex("E3b value", v);
    } else if (name[2] == 'c') {
        void *p = VirtualAlloc((void *)0, 4096, MEM_RESERVE, PAGE_NOACCESS);
        volatile DWORD v;
        log_kv_hex("E3c reserved_addr", (DWORD)p);
        log_str("STEP e3c_reserved: before read of reserved page\r\n");
        v = *(volatile DWORD *)p;
        log_str("STEP e3c_reserved: SURVIVED (unexpected)\r\n");
        log_kv_hex("E3c value", v);
    }
}
static void child_main(const char *name) {
    void *h;
    log_open();
    log_str("\r\nCHILD START case=");
    log_str(name);
    log_str("\r\n");
    log_kv_hex("CHILD tick", GetTickCount());
    h = AddVectoredExceptionHandler(1, (void *)veh_handler);
    log_kv_hex("CHILD veh_handle", (DWORD)h);
    run_case(name);
    log_str("CHILD END case=");
    log_str(name);
    log_str(" (no exception reached end)\r\n");
    if (g_log && g_log != INVALID_HANDLE_VALUE) CloseHandle(g_log);
    ExitThread(0);
}

/* ---------------- ランチャ ---------------- */
static const char *g_cases[4] = { "e1_jidr", "e3a_udf", "e3b_null", "e3c_reserved" };
static void launcher(void) {
    WCHAR exe[260]; DWORD i;
    log_open();
    log_str("\r\n==== JzProbeE1E3 START ====\r\n");
    log_kv_hex("LAUNCH tick", GetTickCount());
    if (!GetModuleFileNameW((void *)0, exe, 260)) { log_str("LAUNCH GetModuleFileNameW failed\r\n"); }
    for (i = 0; i < 4; i++) {
        WCHAR cmd[300]; DWORD k = 0, j; DWORD waitres, exitcode = 0;
        STARTUPINFOW si; PROCESS_INFORMATION pi;
        log_str("CASE BEGIN "); log_str(g_cases[i]); log_str("\r\n");
        cmd[k++] = '"';
        for (j = 0; exe[j]; j++) cmd[k++] = exe[j];
        cmd[k++] = '"'; cmd[k++] = ' ';
        for (j = 0; g_cases[i][j]; j++) cmd[k++] = (WCHAR)(unsigned char)g_cases[i][j];
        cmd[k] = 0;
        mem_zero(&si, sizeof(si)); si.cb = sizeof(si);
        mem_zero(&pi, sizeof(pi));
        if (!CreateProcessW(exe, cmd, (void *)0, (void *)0, FALSE, 0, (void *)0, (const WCHAR *)0, &si, &pi)) {
            log_kv_hex("CASE CreateProcessW gle", GetLastError());
            log_str("CASE END "); log_str(g_cases[i]); log_str(" spawn_failed\r\n");
            continue;
        }
        waitres = WaitForSingleObject(pi.hProcess, 30000);
        if (waitres == WAIT_TIMEOUT) {
            log_str("CASE TIMEOUT (30s), terminating child\r\n");
            TerminateProcess(pi.hProcess, 0xDEAD0001);
            WaitForSingleObject(pi.hProcess, 5000);
        }
        GetExitCodeProcess(pi.hProcess, &exitcode);
        log_str("CASE END "); log_str(g_cases[i]);
        log_kv_hex(" exit", exitcode);
        CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
    }
    log_str("==== JzProbeE1E3 DONE ====\r\n");
    if (g_log && g_log != INVALID_HANDLE_VALUE) CloseHandle(g_log);
    ExitThread(0);
}

/* ---------------- エントリ (pe-link47 --entry ce_entry) ---------------- */
void ce_entry(void) {
    LPWSTR cmd = GetCommandLineW();
    DWORD i = 0; char name[32]; DWORD n = 0;
    /* ログパス = exe のディレクトリ + jzprobe_log.txt */
    {
        WCHAR exe[260]; DWORD k = 0, last = 0;
        if (GetModuleFileNameW((void *)0, exe, 260)) {
            while (exe[k]) { if (exe[k] == '\\') last = k + 1; k++; }
            k = 0; while (k < last) { g_logpath[k] = exe[k]; k++; }
        }
        {
            const char *fn = "jzprobe_log.txt"; DWORD j = 0;
            while (fn[j]) { g_logpath[k++] = (WCHAR)(unsigned char)fn[j]; j++; }
            g_logpath[k] = 0;
        }
    }
    /* 第1トークン (自パス) を飛ばし、第2トークンをケース名として読む */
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
