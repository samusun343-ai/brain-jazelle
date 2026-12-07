/* fault.c -- BerFault (WinCE 6.0 / ARM926EJ-S, PW-AJ2)
 *
 * BER (Brain Exception Reporter) と組み合わせる最小フォルトアプリ。
 * 自前の例外捕捉は一切しない (VEH も SEH も使わない)。
 * 前提: BER (または Selector 等の登録型例外ハンドラ) が登録されて
 * いる状態で実行する。登録がない状態でフォルトすると、既定の
 * debugger の仕様でデバイスが再起動する (E3 系の実測および
 * ユーザーの説明、reports/e3-v3-realdevice-results.md 追記)。
 *
 * 仕組み (JzProbe のランチャ/子プロセス分離を流用):
 *   - 子はケース専用ファイル (berfault_<case>.txt) にのみ書く。
 *     実行ケースを示すマーカー行を書いてフラッシュしてから
 *     フォルトを起こす。フォルト後の行は通常は到達しない
 *     (BER が捕捉すればプロセスは BERDebugger に終了させられる)。
 *   - 親は子を30秒タイムアウト付きで待ち、終了コードを記録し、
 *     子ログを親ログ (berfault_log.txt) へ埋め込む。
 *
 * ケース (この順):
 *   ok   正常終了 (対照)
 *   null ヌルポインタ読み (データアボート系、対象アドレス 0)
 *   udf  UDF 命令 0xE7F000F0 (未定義命令)
 */
#include "wincedef.h"

void exec_udf(void);

/* ---------------- 共通 ---------------- */
static HANDLE g_log = (HANDLE)0;
static WCHAR g_dir[260]; /* exe のディレクトリ (末尾 '\\' 込み) */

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

/* ---------------- ログ ---------------- */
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

/* ---------------- 子プロセス ---------------- */
static void run_case(const char *name) {
    if (name[0] == 'o') { /* ok */
        log_str("STEP ok: no fault, exiting normally\r\n");
    } else if (name[0] == 'n') { /* null */
        volatile DWORD v = 0;
        log_str("STEP null: about to read address 0x00000000\r\n");
        v = *(volatile DWORD *)0;
        log_str("STEP null: SURVIVED (unexpected)\r\n");
        log_kv_hex("NULL value", v);
    } else { /* udf */
        log_str("STEP udf: about to execute UDF 0xE7F000F0\r\n");
        exec_udf();
        log_str("STEP udf: SURVIVED (unexpected)\r\n");
    }
}
static void child_main(const char *name) {
    WCHAR path[300]; char fn[40]; DWORD k = 0, j;
    { const char *a = "berfault_"; while (a[k]) { fn[k] = a[k]; k++; } }
    for (j = 0; name[j]; j++) fn[k++] = name[j];
    { const char *b = ".txt"; for (j = 0; b[j]; j++) fn[k++] = b[j]; }
    fn[k] = 0;
    make_path(path, fn);
    log_open_path(path, 1);
    log_str("CHILD START case=");
    log_str(name);
    log_str(" (berfault)\r\n");
    log_kv_hex("CHILD tick", GetTickCount());
    run_case(name);
    log_str("CHILD END case=");
    log_str(name);
    log_str(" (reached end)\r\n");
    log_close();
    ExitThread(0);
}

/* ---------------- ランチャ ---------------- */
static const char *g_cases[3] = { "ok", "null", "udf" };

static void embed_child_log(const char *name) {
    WCHAR path[300]; char fn[40]; DWORD k = 0, j; HANDLE f;
    { const char *a = "berfault_"; while (a[k]) { fn[k] = a[k]; k++; } }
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
    make_path(mainlog, "berfault_log.txt");
    log_open_path(mainlog, 0);
    log_str("\r\n==== BerFault START ====\r\n");
    log_kv_hex("LAUNCH tick", GetTickCount());
    if (!GetModuleFileNameW((void *)0, exe, 260)) { log_str("LAUNCH GetModuleFileNameW failed\r\n"); }
    for (i = 0; i < 3; i++) {
        WCHAR cmd[300]; DWORD k = 0, j; DWORD waitres, exitcode = 0;
        STARTUPINFOW si; PROCESS_INFORMATION pi;
        log_str("CASE BEGIN "); log_str(g_cases[i]); log_str("\r\n");
        log_close(); /* 子の実行中は親はログを持たない */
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
    log_str("==== BerFault DONE ====\r\n");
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
