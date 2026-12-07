/* wincedef.h -- WinCE 6.0 coredll の最小宣言 (クリーンルーム、自前定義)
 * 必要 API のみを実署名で宣言する。輸入は pelink が序数表で解決する。 */
#ifndef WINCEDEF_H
#define WINCEDEF_H

typedef unsigned long  DWORD;
typedef unsigned short WCHAR;
typedef int            BOOL;
typedef void          *HANDLE;
typedef void          *LPVOID;
typedef const void    *LPCVOID;
typedef WCHAR         *LPWSTR;
typedef const WCHAR   *LPCWSTR;
typedef char          *LPSTR;
typedef long           LONG;
typedef unsigned int   UINT;
typedef DWORD         *LPDWORD;

#define NULL ((void *)0)
#define TRUE 1
#define FALSE 0
#define INVALID_HANDLE_VALUE ((HANDLE)-1)

#define GENERIC_WRITE 0x40000000UL
#define FILE_SHARE_READ 0x00000001UL
#define FILE_SHARE_WRITE 0x00000002UL
#define OPEN_ALWAYS 4
#define CREATE_ALWAYS 2
#define FILE_ATTRIBUTE_NORMAL 0x00000080UL
#define FILE_BEGIN 0
#define FILE_END 2
#define MEM_COMMIT 0x1000UL
#define MEM_RESERVE 0x2000UL
#define MEM_RELEASE 0x8000UL
#define PAGE_READWRITE 0x04UL
#define PAGE_NOACCESS 0x01UL
#define WAIT_OBJECT_0 0UL
#define WAIT_TIMEOUT 0x102UL
#define STILL_ACTIVE 0x103UL

typedef struct _PROCESS_INFORMATION {
    HANDLE hProcess; HANDLE hThread; DWORD dwProcessId; DWORD dwThreadId;
} PROCESS_INFORMATION;
typedef struct _STARTUPINFOW {
    DWORD cb; LPWSTR lpReserved; LPWSTR lpDesktop; LPWSTR lpTitle;
    DWORD dwX, dwY, dwXSize, dwYSize, dwXCountChars, dwYCountChars;
    DWORD dwFillAttribute, dwFlags; unsigned short wShowWindow, cbReserved2;
    unsigned char *lpReserved2; HANDLE hStdInput, hStdOutput, hStdError;
} STARTUPINFOW;

/* 例外 (ARM CE の EXCEPTION_RECORD / CONTEXT 先頭部の実レイアウト) */
#define EXCEPTION_MAXIMUM_PARAMETERS 15
typedef struct _EXCEPTION_RECORD {
    DWORD ExceptionCode; DWORD ExceptionFlags;
    struct _EXCEPTION_RECORD *ExceptionRecord;
    void *ExceptionAddress; DWORD NumberParameters;
    DWORD ExceptionInformation[EXCEPTION_MAXIMUM_PARAMETERS];
} EXCEPTION_RECORD;
typedef struct _ARM_CONTEXT {
    DWORD ContextFlags; DWORD Psr;
    DWORD R0, R1, R2, R3, R4, R5, R6, R7, R8, R9, R10, R11, R12;
    DWORD Sp, Lr, Pc; DWORD Fpscr;
} ARM_CONTEXT;
typedef struct _EXCEPTION_POINTERS {
    EXCEPTION_RECORD *ExceptionRecord; ARM_CONTEXT *ContextRecord;
} EXCEPTION_POINTERS;
#define EXCEPTION_CONTINUE_SEARCH 0
#define EXCEPTION_EXECUTE_HANDLER 1
#define EXCEPTION_CONTINUE_EXECUTION (-1)

HANDLE CreateFileW(LPCWSTR, DWORD, DWORD, void *, DWORD, DWORD, HANDLE);
BOOL WriteFile(HANDLE, LPCVOID, DWORD, LPDWORD, void *);
BOOL ReadFile(HANDLE, void *, DWORD, LPDWORD, void *);
BOOL FlushFileBuffers(HANDLE);
BOOL CloseHandle(HANDLE);
void ExitThread(DWORD);
BOOL CreateProcessW(LPCWSTR, LPWSTR, void *, void *, BOOL, DWORD, void *, LPCWSTR, void *, PROCESS_INFORMATION *);
DWORD WaitForSingleObject(HANDLE, DWORD);
BOOL GetExitCodeProcess(HANDLE, LPDWORD);
BOOL TerminateProcess(HANDLE, UINT);
DWORD GetLastError(void);
void Sleep(DWORD);
DWORD GetModuleFileNameW(void *, LPWSTR, DWORD);
LPWSTR GetCommandLineW(void);
DWORD SetFilePointer(HANDLE, long, long *, DWORD);
DWORD GetTickCount(void);
LPVOID VirtualAlloc(LPVOID, DWORD, DWORD, DWORD);
BOOL VirtualFree(LPVOID, DWORD, DWORD);
void *AddVectoredExceptionHandler(unsigned long, void *);
unsigned long RemoveVectoredExceptionHandler(void *);

#endif
