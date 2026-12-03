/* jz_log.h - shared result-file logging for the Jazelle probes.
 *
 * Marker discipline: every step writes a "step: ..." line BEFORE the
 * risky operation and a result line after it, flushing after each
 * line (WriteFile + FlushFileBuffers).  If a CP14 access raises an
 * undefined-instruction exception and WinCE kills the process, the
 * file still shows exactly which step was reached.
 *
 * Freestanding: coredll imports only, resolved by pelink from the
 * SDK sandbox def files (same pattern as work-avian/ce/guest).
 */
#ifndef JZ_LOG_H
#define JZ_LOG_H

typedef unsigned int U32;
typedef unsigned short W16;

extern void *CreateFileW(const W16 *, U32, U32, void *, U32, U32, void *);
extern int WriteFile(void *, const void *, U32, U32 *, void *);
extern int FlushFileBuffers(void *);
extern int CloseHandle(void *);
extern void ExitThread(U32);

static void *jz_file;

static int jz_slen(const char *s) { int n = 0; while (s[n]) n++; return n; }

static void jz_raw(const char *s)
{
    U32 written = 0;
    if (jz_file && jz_file != (void *)-1) {
        WriteFile(jz_file, s, (U32)jz_slen(s), &written, 0);
        FlushFileBuffers(jz_file);
    }
}

static void jz_open(const W16 *path, const W16 *fallback)
{
    jz_file = CreateFileW(path, 0x40000000 /* GENERIC_WRITE */,
                          1 /* FILE_SHARE_READ */, 0,
                          2 /* CREATE_ALWAYS */, 0x80, 0);
    if (!jz_file || jz_file == (void *)-1) {
        jz_file = CreateFileW(fallback, 0x40000000, 1, 0, 2, 0x80, 0);
    }
}

static void jz_close(void)
{
    if (jz_file && jz_file != (void *)-1) CloseHandle(jz_file);
    jz_file = 0;
}

static int jz_app_str(char *dst, int pos, const char *s)
{
    int i; for (i = 0; s[i]; i++) dst[pos++] = s[i]; return pos;
}

static int jz_app_hex(char *dst, int pos, U32 v)
{
    int i;
    dst[pos++] = '0'; dst[pos++] = 'x';
    for (i = 7; i >= 0; i--) {
        int nib = (int)((v >> (i * 4)) & 0xF);
        dst[pos++] = (char)(nib < 10 ? '0' + nib : 'a' + (nib - 10));
    }
    return pos;
}

static int jz_app_dec(char *dst, int pos, int v)
{
    char tmp[12]; int n = 0, i; U32 u;
    if (v < 0) { dst[pos++] = '-'; u = (U32)(-v); } else u = (U32)v;
    if (u == 0) { dst[pos++] = '0'; return pos; }
    while (u) { tmp[n++] = (char)('0' + (u % 10)); u /= 10; }
    for (i = n - 1; i >= 0; i--) dst[pos++] = tmp[i];
    return pos;
}

/* "tag=0x........\n" */
static void jz_kv_hex(const char *tag, U32 val)
{
    char buf[128]; int p = 0;
    p = jz_app_str(buf, p, tag);
    p = jz_app_hex(buf, p, val);
    buf[p++] = '\n'; buf[p] = 0;
    jz_raw(buf);
}

/* "tag=<dec>\n" */
static void jz_kv_dec(const char *tag, int val)
{
    char buf[128]; int p = 0;
    p = jz_app_str(buf, p, tag);
    p = jz_app_dec(buf, p, val);
    buf[p++] = '\n'; buf[p] = 0;
    jz_raw(buf);
}

/* "step: <what>\n" - written BEFORE the operation it names. */
static void jz_step(const char *what)
{
    char buf[160]; int p = 0;
    p = jz_app_str(buf, p, "step: ");
    p = jz_app_str(buf, p, what);
    buf[p++] = '\n'; buf[p] = 0;
    jz_raw(buf);
}

#endif /* JZ_LOG_H */
