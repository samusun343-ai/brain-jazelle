/* probe_exc.c - JzExcTest: generic unhandled-exception survival test.
 *
 * Campaign J-U, stage 1 (see CAMPAIGN-JU.md section 7).  This test
 * contains NO Jazelle / CP14 code at all.  Its only question is:
 * when a child process dies of an UNHANDLED exception, does the OS
 * (and this master process) survive and keep working?
 *
 * Background: on this WinCE build an unhandled exception is routed
 * to the JIT debugger registered at HKLM\Debug\JITDebugger
 * (first-chance; the debugee PID is passed on its command line).
 * The stock target, \Windows\MyJITDebugger.exe, is reported to
 * force a device reset.  Community knowledge (user, first-hand)
 * says that with Selector or similar resident, the OS no longer
 * goes down.  This test separates that mechanism from Jazelle:
 * run it once with nothing resident and once with Selector
 * resident, and compare the result files.
 *
 * Structure: the same exe is master and child.
 *  - master (no JZEXC token on the command line): writes step
 *    markers to \Storage Card\jzexctest.txt (flushed per line),
 *    then launches itself as a child process for each run:
 *      ctl1 (normal exit), udf (unhandled undefined instruction),
 *      ctl2 (normal exit), nul (unhandled NULL write), ctl3.
 *    After every child it records wait_result and exit_code.
 *    If the OS survives an exception run, the ctl run after it
 *    proves normal operation resumed.  If the OS resets, the file
 *    simply stops at the last flushed marker - that truncation
 *    point IS the no-survival evidence.
 *  - child (JZEXC <mode> on the command line): appends its own
 *    markers to the same file, then either exits normally (ctl)
 *    or raises the unhandled exception (udf / nul).  Nothing in
 *    the child catches the exception: no SEH, no VEH, no filter.
 *
 * Imports: coredll only (same toolchain as probes C/D/E/U1).
 */
#include "jz_log.h"

extern int CreateProcessW(const W16 *, const W16 *, void *, void *,
                          int, U32, void *, const W16 *, void *, void *);
extern U32 WaitForSingleObject(void *, U32);
extern int GetExitCodeProcess(void *, U32 *);
extern int TerminateProcess(void *, U32);
extern U32 GetLastError(void);
extern void Sleep(U32);
extern U32 GetModuleFileNameW(void *, W16 *, U32);
extern W16 *GetCommandLineW(void);
extern U32 SetFilePointer(void *, int, int *, U32);
extern U32 GetTickCount(void);

typedef struct { void *hProcess; void *hThread; U32 pid; U32 tid; } ProcInfo;

static const W16 LOGPATH[] = L"\\Storage Card\\jzexctest.txt";
static const W16 LOGFALL[] = L"\\jzexctest.txt";

/* open with read+write sharing so master and child can both append */
static void exc_open_create(void)
{
    jz_file = CreateFileW(LOGPATH, 0x40000000 /* GENERIC_WRITE */,
                          3 /* SHARE_READ|WRITE */, 0,
                          2 /* CREATE_ALWAYS */, 0x80, 0);
    if (!jz_file || jz_file == (void *)-1)
        jz_file = CreateFileW(LOGFALL, 0x40000000, 3, 0, 2, 0x80, 0);
}

static void exc_open_append(void)
{
    jz_file = CreateFileW(LOGPATH, 0x40000000, 3, 0,
                          4 /* OPEN_ALWAYS */, 0x80, 0);
    if (!jz_file || jz_file == (void *)-1)
        jz_file = CreateFileW(LOGFALL, 0x40000000, 3, 0, 4, 0x80, 0);
    if (jz_file && jz_file != (void *)-1)
        SetFilePointer(jz_file, 0, 0, 2 /* FILE_END */);
}

static void exc_line2(const char *a, const char *b)
{
    char buf[256]; int p = 0;
    p = jz_app_str(buf, p, a);
    if (b) p = jz_app_str(buf, p, b);
    buf[p++] = '\n'; buf[p] = 0;
    jz_raw(buf);
}

/* ---------------- child modes ---------------- */

static int child_main(const char *mode)
{
    exc_open_append();
    if (mode[0] == 'c') {                    /* ctl */
        exc_line2("child ctl: start", 0);
        {
            volatile U32 s = 0; int i;
            for (i = 0; i < 100000; i++) s += (U32)i;
            jz_kv_hex("child ctl: checksum=", s);
        }
        exc_line2("child ctl: end ok", 0);
        jz_close();
        ExitThread(0);
        return 0;
    }
    if (mode[0] == 'u') {                    /* udf */
        exc_line2("child udf: about to execute UDF (permanently undefined instruction 0xE7F000F0), NO handler installed", 0);
        /* The next instruction raises an undefined-instruction
         * exception that nothing in this process handles.  The
         * line after it is reached only if some outside mechanism
         * (debugger) disposes of the exception and resumes us,
         * which the standard dispatch does not do - reaching it
         * would itself be a finding. */
        __asm__ volatile(".word 0xe7f000f0");
        exc_line2("child udf: RETURNED from UDF (unexpected)", 0);
        jz_close();
        ExitThread(0);
        return 0;
    }
    /* nul */
    exc_line2("child nul: about to write to address 0x00000000, NO handler installed", 0);
    *(volatile U32 *)0 = 0xDEADBEEF;
    exc_line2("child nul: RETURNED from NULL write (unexpected)", 0);
    jz_close();
    ExitThread(0);
    return 0;
}

/* ---------------- master ---------------- */

static W16 selfpath[260];
static W16 cmdline[300];

static void run_child(const char *mode)
{
    ProcInfo pi;
    U32 waitResult, exitCode = 0;
    int ok, i, p;

    jz_step(mode[0] == 'c' ? "launch child ctl" :
            mode[0] == 'u' ? "launch child udf" : "launch child nul");

    /* build: "<selfpath>" JZEXC <mode> */
    p = 0;
    cmdline[p++] = '"';
    for (i = 0; selfpath[i]; i++) cmdline[p++] = selfpath[i];
    cmdline[p++] = '"'; cmdline[p++] = ' ';
    {
        const char *t = "JZEXC ";
        while (*t) cmdline[p++] = (W16)*t++;
        while (*mode) cmdline[p++] = (W16)*mode++;
    }
    cmdline[p] = 0;

    ok = CreateProcessW(selfpath, cmdline, 0, 0, 0, 0, 0, 0, 0, &pi);
    if (!ok) {
        jz_kv_hex("createprocess_failed gle=", GetLastError());
        return;
    }
    jz_kv_hex("child pid=", pi.pid);
    waitResult = WaitForSingleObject(pi.hProcess, 20000);
    jz_kv_hex("wait_result=", waitResult);
    if (waitResult == 0) {
        GetExitCodeProcess(pi.hProcess, &exitCode);
        jz_kv_hex("child exit_code=", exitCode);
    } else if (waitResult == 0x102 /* WAIT_TIMEOUT */) {
        exc_line2("master: child timed out, terminating it", 0);
        TerminateProcess(pi.hProcess, 9);
        Sleep(500);
        GetExitCodeProcess(pi.hProcess, &exitCode);
        jz_kv_hex("child exit_code_after_term=", exitCode);
    }
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    exc_line2("master: still alive after child", 0);
}

static int master_main(void)
{
    U32 n;
    exc_open_create();
    exc_line2("JZEXCTEST START (generic unhandled-exception survival test, no Jazelle code)", 0);
    jz_kv_hex("master tick=", GetTickCount());
    exc_line2("condition: run A = nothing resident / run B = Selector resident (rename this file between runs, see README)", 0);

    n = GetModuleFileNameW(0, selfpath, 260);
    if (n == 0) {
        exc_line2("master: GetModuleFileNameW failed, cannot self-launch", 0);
        jz_close();
        ExitThread(1);
        return 1;
    }

    run_child("ctl");      /* baseline: normal child */
    run_child("udf");      /* unhandled undefined instruction */
    run_child("ctl");      /* survival proof 1 */
    run_child("nul");      /* unhandled NULL write (data abort) */
    run_child("ctl");      /* survival proof 2 */

    jz_kv_hex("master tick_end=", GetTickCount());
    exc_line2("JZEXCTEST DONE (master completed all runs: OS survived every child)", 0);
    jz_close();
    ExitThread(0);
    return 0;
}

int ce_entry(void)
{
    W16 *cl = GetCommandLineW();
    int i;
    if (cl) {
        for (i = 0; cl[i]; i++) {
            if (cl[i] == 'J' && cl[i+1] == 'Z' && cl[i+2] == 'E' &&
                cl[i+3] == 'X' && cl[i+4] == 'C') {
                W16 *t = cl + i + 5;
                while (*t == ' ') t++;
                if (t[0] == 'c') return child_main("ctl");
                if (t[0] == 'u') return child_main("udf");
                if (t[0] == 'n') return child_main("nul");
            }
        }
    }
    return master_main();
}
