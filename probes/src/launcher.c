/* launcher.c - QEMU smoke-test harness ONLY (SDU entry0).
 *
 * Launches the three Jazelle probes as normal processes from
 * \Storage Card\jz\ and records exit codes / timeouts in
 * \Storage Card\jz_launch.txt.  On QEMU the ARM926 model does not
 * execute Jazelle (BXJ degrades to BX, CP14 semantics differ), so
 * the smoke test only proves: the PE binaries load and start, the
 * marker-file mechanism works, and the processes terminate (cleanly
 * or by a fault the markers localise).  It proves NOTHING about
 * Jazelle itself - that judgement is reserved for real hardware.
 */
#include "jz_log.h"

extern int CreateProcessW(const W16 *, const W16 *, void *, void *, int, U32, void *, const W16 *, void *, void *);
extern U32 WaitForSingleObject(void *, U32);
extern int GetExitCodeProcess(void *, U32 *);
extern int TerminateProcess(void *, U32);
extern U32 GetLastError(void);
extern void Sleep(U32);

typedef struct { void *hProcess; void *hThread; U32 pid; U32 tid; } ProcInfo;

static const W16 LOGPATH[] = L"\\Storage Card\\jz_launch.txt";
static const W16 LOGFALLBACK[] = L"\\jz_launch.txt";

static const W16 EXE_A[] = L"\\Storage Card\\jz\\jzprobe_a.exe";
static const W16 EXE_B[] = L"\\Storage Card\\jz\\jzprobe_b.exe";
static const W16 EXE_C[] = L"\\Storage Card\\jz\\jzprobe_c.exe";
static const W16 CMD_A[] = L"\"\\Storage Card\\jz\\jzprobe_a.exe\"";
static const W16 CMD_B[] = L"\"\\Storage Card\\jz\\jzprobe_b.exe\"";
static const W16 CMD_C[] = L"\"\\Storage Card\\jz\\jzprobe_c.exe\"";

static void run_one(const char *tag, const W16 *exepath, const W16 *cmdline)
{
    ProcInfo pi;
    U32 waitResult, exitCode = 0;
    int ok;
    char buf[128]; int p = 0;

    p = jz_app_str(buf, p, "run: ");
    p = jz_app_str(buf, p, tag);
    buf[p++] = '\n'; buf[p] = 0;
    jz_raw(buf);

    ok = CreateProcessW(exepath, cmdline, 0, 0, 0, 0, 0, 0, 0, &pi);
    if (!ok) {
        jz_kv_hex("createprocess_failed gle=", GetLastError());
        return;
    }
    waitResult = WaitForSingleObject(pi.hProcess, 30000);
    jz_kv_hex("wait_result=", waitResult);
    if (waitResult == 0) {
        GetExitCodeProcess(pi.hProcess, &exitCode);
        jz_kv_hex("exit_code=", exitCode);
    } else {
        jz_raw("terminating stuck process\n");
        TerminateProcess(pi.hProcess, 9);
        Sleep(500);
    }
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
}

int ce_entry(void)
{
    jz_open(LOGPATH, LOGFALLBACK);
    jz_raw("jz launcher start (QEMU smoke test)\n");
    run_one("probe_a", EXE_A, CMD_A);
    run_one("probe_b", EXE_B, CMD_B);
    run_one("probe_c", EXE_C, CMD_C);
    jz_raw("jz launcher done\n");
    jz_close();
    ExitThread(0);
    return 0;
}
