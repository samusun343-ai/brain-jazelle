/* probe_dcp3.c - DCP probe #3: two routes around the "second
 * gate" (getting a DMA buffer's physical address), judged in one
 * device run.
 *
 * Probe #2 (measured 2026-12-03 via JzLight) failed in phase 1 at
 * the LockPages call itself: LockPages(buf, 8192, pfn, 0x30)
 * returned 0 with gle=0x00000006, so no PFN was ever obtained and
 * the SHA-256 phase never ran.
 *
 * Route A - LockPages call audit + variants.
 *   Host-side audit of probe_dcp2.c against the WinCE LockPages
 *   specification found one concrete defect and one cosmetic one:
 *   (1) fOptions values were WRONG.  probe_dcp2.c assumed
 *       LOCKFLAG_READ=0x10 / LOCKFLAG_WRITE=0x20 (fOptions=0x30).
 *       The documented WinCE values (pkfuncs.h, as reconstructed
 *       from MSDN by HaRET and reproduced in CE SDK manuals) are
 *       LOCKFLAG_WRITE=0x001, LOCKFLAG_QUERY_ONLY=0x002,
 *       LOCKFLAG_READ=0x004.  0x30 sets bits outside the defined
 *       mask - a concrete suspect for the call's rejection.
 *   (2) UnlockPages was typedef'd with LockPages' 4-argument
 *       signature; the real signature is UnlockPages(LPVOID,
 *       DWORD) - 2 arguments (also confirmed by the recovered
 *       coredll headers in work-jvmown/build/sbinc: ordinal 1162
 *       takes 2 args).  Harmless on ARM (extra args ignored),
 *       not the failure cause, fixed here anyway.
 *   The buffer side of probe #2 was NOT defective: VirtualAlloc
 *   returns page-aligned memory, 8192 is exactly 2 pages, and the
 *   4-entry PFN array covers 2 pages with sentinels to spare.
 *   Route A therefore retries the call in one run with several
 *   fOptions variants, each on a fresh 2-page buffer, logging
 *   ok/gle/PFNs per variant:
 *     A0  0x30  probe #2's exact call (control: reproduce?)
 *     A1  0x05  LOCKFLAG_READ|LOCKFLAG_WRITE (corrected)
 *     A2  0x01  LOCKFLAG_WRITE
 *     A3  0x00  no flags
 *     A4  0x07  QUERY_ONLY|READ|WRITE (pages in, not locked)
 *   On the first variant that returns success, the probe #2
 *   scaling verification runs unchanged (candidate PA = PFN<<8 /
 *   PFN<<12 / PFN<<0 re-mapped through the uncached M3 alias and
 *   pattern-matched word for word, plus the reverse check), then
 *   the pages are unlocked with the correct 2-arg UnlockPages.
 *
 * Route B - OCRAM bypass (the expected main route).
 *   The descriptor, context, input and digest all live inside
 *   OCRAM, whose physical address is known by construction
 *   (i.MX28 OCRAM is at physical 0x00000000; probe #1 mapped the
 *   full 128 KiB via M3 and read/wrote it).  No LockPages, no
 *   VA->PA question at all.  The work area is 4 KiB at OCRAM
 *   offset 0x10000 (probe #1's reversible test used the tail
 *   64 bytes at 0x1FFC0, so there is no overlap); its original
 *   contents are saved before use and restored afterwards
 *   (restore verified by comparison), on every exit path.
 *   The SHA-256 job for "abc" is probe #2's phase-2 design
 *   rebuilt on the OCRAM buffers: descriptor format and register
 *   sequence follow Linux mainline drivers/crypto/mxs-dcp.c
 *   (control0=0x3043, control1=SHA256 select, CONTEXT register,
 *   CHANNELCTRL enable, CMDPTR, SEMA kick, completion polled via
 *   the descriptor status sentinel).  The expected digest is
 *   compiled in; the device compares byte-for-byte (straight and
 *   per-word byte-swapped) and logs the raw digest hex either
 *   way.  The open question this route answers: can the DCP bus
 *   master reach OCRAM at all?  If the job makes no progress we
 *   log register snapshots and stop as NO_PROGRESS - no
 *   clock-control registers are touched anywhere in this probe.
 *
 * Marker discipline is probe #1's: a flushed "step:" line BEFORE
 * every operation that could fault or hang.
 * Result file: \Storage Card\dcpprobe3.txt (fallback \dcpprobe3.txt)
 */
#include "jz_log.h"

/* ---- coredll imports (ordinals from the pe-link47 seed) ---- */
extern void *VirtualAlloc(void *, U32, U32, U32);          /* @524 */
extern int VirtualFree(void *, U32, U32);                  /* @525 */
extern void *GetModuleHandleW(const W16 *);                /* @1177 */
extern void *GetProcAddressA(void *, const char *);        /* @1230 */
extern void *LoadLibraryW(const W16 *);                    /* @528 */
extern U32 GetLastError(void);                             /* @516 */

#define MEM_COMMIT_FLAG    0x1000u
#define MEM_RESERVE_FLAG   0x2000u
#define MEM_RELEASE_FLAG   0x8000u
#define PAGE_READWRITE_V   0x04u

/* LockPages(LPVOID, DWORD cbSize, PDWORD pPfnArray, int fOptions) */
typedef int (*fn_lockpages_t)(void *, U32, U32 *, int);
/* UnlockPages(LPVOID, DWORD cbSize) - only 2 arguments */
typedef int (*fn_unlockpages_t)(void *, U32);
/* Documented WinCE fOptions values (pkfuncs.h) */
#define LOCKFLAG_WRITE_V      0x001
#define LOCKFLAG_QUERY_ONLY_V 0x002
#define LOCKFLAG_READ_V       0x004
/* EdMmMapIoSpace(DWORD phys, DWORD size, DWORD cacheable) -> VA */
typedef void *(*fn_edmap_t)(U32, U32, U32);

static fn_lockpages_t pLockPages;
static fn_unlockpages_t pUnlockPages;
static fn_edmap_t pEdMmMapIoSpace;

static void resolve_all(void)
{
    void *hcore, *hsharp;
    jz_step("resolve LockPages/UnlockPages in coredll");
    hcore = GetModuleHandleW(L"coredll.dll");
    jz_kv_hex("coredll_handle=", (U32)hcore);
    if (hcore) {
        pLockPages = (fn_lockpages_t)GetProcAddressA(hcore, "LockPages");
        pUnlockPages = (fn_unlockpages_t)GetProcAddressA(hcore, "UnlockPages");
    }
    jz_kv_hex("LockPages=", (U32)pLockPages);
    jz_kv_hex("UnlockPages=", (U32)pUnlockPages);

    jz_step("resolve EdMmMapIoSpace in SharpLib.dll");
    hsharp = LoadLibraryW(L"SharpLib.dll");
    jz_kv_hex("sharplib_handle=", (U32)hsharp);
    if (hsharp) {
        pEdMmMapIoSpace = (fn_edmap_t)GetProcAddressA(hsharp, "EdMmMapIoSpace");
    }
    jz_kv_hex("EdMmMapIoSpace=", (U32)pEdMmMapIoSpace);
}

/* Push a page range out of the 16 KiB data cache: stream through
 * 512 KiB of scratch, writing and reading every word. */
static void evict_cache(void)
{
    volatile U32 *s;
    U32 i, sum = 0;
    s = (volatile U32 *)VirtualAlloc(0, 0x80000,
                                     MEM_COMMIT_FLAG | MEM_RESERVE_FLAG,
                                     PAGE_READWRITE_V);
    if (!s) { jz_raw("evict: scratch alloc failed (skipped)\n"); return; }
    for (i = 0; i < 0x80000 / 4; i++) s[i] = i * 2654435761u;
    for (i = 0; i < 0x80000 / 4; i++) sum += s[i];
    jz_kv_hex("evict_checksum=", sum);
    VirtualFree((void *)s, 0, MEM_RELEASE_FLAG);
}

#define PAT_A(i)  (0xA5A50000u | (U32)(i))       /* page 0 */
#define PAT_A1(i) (0x5A5A0000u | (U32)(i))       /* page 1 */
#define PAT_B(i)  (0xBEEF0000u | (U32)(i))

/* Compare the first 32 words of each page against pattern A / A1
 * through the uncached alias.  Returns 1 on full match; on
 * mismatch logs the first bad index/value and returns 0. */
static int verify_pattern(void *alias)
{
    volatile U32 *a = (volatile U32 *)alias;
    int i;
    for (i = 0; i < 32; i++) {
        if (a[i] != PAT_A(i)) {
            jz_kv_dec("verify_mismatch_page0_idx=", i);
            jz_kv_hex("verify_mismatch_val=", a[i]);
            return 0;
        }
    }
    for (i = 0; i < 32; i++) {
        if (a[1024 + i] != PAT_A1(i)) {
            jz_kv_dec("verify_mismatch_page1_idx=", i);
            jz_kv_hex("verify_mismatch_val=", a[1024 + i]);
            return 0;
        }
    }
    return 1;
}

/* ================= route A: LockPages variants ================= */

struct variant { const char *name; int foptions; };
static const struct variant A_VARIANTS[] = {
    { "0x30_orig_probe2", 0x30 },
    { "0x05_read_write",  LOCKFLAG_READ_V | LOCKFLAG_WRITE_V },
    { "0x01_write",       LOCKFLAG_WRITE_V },
    { "0x00_none",        0 },
    { "0x07_query_rw",    LOCKFLAG_QUERY_ONLY_V | LOCKFLAG_READ_V |
                          LOCKFLAG_WRITE_V },
};

static void route_a(void)
{
    unsigned int v;
    int any_lock = 0;

    jz_raw("== ROUTE A: LockPages fOptions variants\n");

    if (!pLockPages) {
        jz_raw("A_lockpages=NOT_EXPORTED\n");
        jz_raw("A_result=FAIL_NO_LOCKPAGES\n");
        return;
    }

    for (v = 0; v < sizeof(A_VARIANTS) / sizeof(A_VARIANTS[0]); v++) {
        U32 *buf;
        U32 pfn[4];
        int i, ok, verified = 0;
        char line[128]; int p;

        p = 0;
        p = jz_app_str(line, p, "step: A variant ");
        p = jz_app_str(line, p, A_VARIANTS[v].name);
        p = jz_app_str(line, p, ": alloc 2-page buffer");
        line[p] = 0;
        jz_step(line + 6); /* jz_step adds its own "step: " prefix */

        buf = (U32 *)VirtualAlloc(0, 8192,
                                  MEM_COMMIT_FLAG | MEM_RESERVE_FLAG,
                                  PAGE_READWRITE_V);
        jz_kv_hex("A_buf_va=", (U32)buf);
        if (!buf) {
            jz_raw("A_variant_alloc=FAIL (continuing)\n");
            continue;
        }

        for (i = 0; i < 1024; i++) buf[i] = PAT_A(i);
        for (i = 0; i < 1024; i++) buf[1024 + i] = PAT_A1(i);
        evict_cache();

        for (i = 0; i < 4; i++) pfn[i] = 0xFFFFFFFFu;
        p = 0;
        p = jz_app_str(line, p, "A call LockPages(buf, 8192, pfn, ");
        p = jz_app_str(line, p, A_VARIANTS[v].name);
        p = jz_app_str(line, p, ")");
        line[p] = 0;
        jz_step(line);

        ok = pLockPages(buf, 8192, pfn, A_VARIANTS[v].foptions);
        p = 0;
        p = jz_app_str(line, p, "A_variant=");
        p = jz_app_str(line, p, A_VARIANTS[v].name);
        line[p++] = '\n'; line[p] = 0;
        jz_raw(line);
        jz_kv_dec("A_variant_ok=", ok);
        if (!ok) {
            jz_kv_hex("A_variant_gle=", GetLastError());
            VirtualFree(buf, 0, MEM_RELEASE_FLAG);
            continue;
        }
        any_lock = 1;
        jz_kv_hex("A_pfn0=", pfn[0]);
        jz_kv_hex("A_pfn1=", pfn[1]);
        jz_kv_hex("A_pfn2=", pfn[2]);
        jz_kv_hex("A_pfn3=", pfn[3]);
        if (A_VARIANTS[v].foptions & LOCKFLAG_QUERY_ONLY_V)
            jz_raw("A_note=QUERY_ONLY success: pages paged in but "
                   "NOT locked\n");

        /* Scaling verification, same method as probe #2 phase 1. */
        if (!pEdMmMapIoSpace) {
            jz_raw("A_edmap=NOT_EXPORTED (cannot verify)\n");
            jz_raw("A_result=FAIL_NO_EDMAP\n");
        } else {
            int scales[3];
            int delta = (pfn[1] == 0xFFFFFFFFu) ? -1
                                                : (int)(pfn[1] - pfn[0]);
            jz_kv_dec("A_pfn_delta=", delta);
            if (delta == 1) { scales[0] = 12; scales[1] = 8;  scales[2] = 0; }
            else            { scales[0] = 8;  scales[1] = 12; scales[2] = 0; }
            for (i = 0; i < 3 && !verified; i++) {
                U32 pa = pfn[0] << scales[i];
                void *alias;
                p = 0;
                p = jz_app_str(line, p, "A verify candidate scale=");
                p = jz_app_dec(line, p, scales[i]);
                line[p] = 0;
                jz_step(line);
                jz_kv_hex("A_candidate_pa=", pa);
                alias = pEdMmMapIoSpace(pa, 8192, 0 /*uncached*/);
                jz_kv_hex("A_candidate_alias=", (U32)alias);
                if (!alias) continue;
                if (verify_pattern(alias)) {
                    volatile U32 *a = (volatile U32 *)alias;
                    int rok = 1, j;
                    jz_kv_dec("A_verify_scale=", scales[i]);
                    jz_raw("A_verify=MATCH\n");
                    jz_kv_hex("A_pa=", pa);
                    /* Reverse check: write via alias, evict,
                     * read back via the cached VA. */
                    jz_step("A reverse check: write pattern B via alias");
                    for (j = 0; j < 16; j++) a[j] = PAT_B(j);
                    jz_step("A reverse check: evict, read via cached VA");
                    evict_cache();
                    for (j = 0; j < 16; j++)
                        if (buf[j] != PAT_B(j)) rok = 0;
                    jz_kv_dec("A_reverse_match=", rok);
                    verified = 1;
                } else {
                    jz_kv_dec("A_verify_scale=", scales[i]);
                    jz_raw("A_verify=MISMATCH\n");
                }
            }
            if (verified) jz_raw("A_result=PASS\n");
            else jz_raw("A_result=FAIL_NO_SCALE_VERIFIED "
                        "(lock succeeded, no scaling matched)\n");
        }

        jz_step("A cleanup: UnlockPages(buf, 8192) [2-arg]");
        if (pUnlockPages) {
            int uok = pUnlockPages(buf, 8192);
            jz_kv_dec("A_unlock_ok=", uok);
            if (!uok) jz_kv_hex("A_unlock_gle=", GetLastError());
        }
        VirtualFree(buf, 0, MEM_RELEASE_FLAG);

        /* Reaching here means this variant's LockPages call
         * succeeded; route A is decided by its verification
         * outcome above, so do not try further variants. */
        return;
    }

    if (!any_lock) jz_raw("A_result=FAIL_ALL_VARIANTS\n");
    /* If a variant locked but no scaling verified, A_result was
     * already written inside the loop. */
}

/* ================= route B: DCP job from OCRAM ================= */

#define DCP_PHYS        0x80028000u
#define DCP_CTRL        0x00
#define DCP_STAT        0x10
#define DCP_STAT_CLR    0x18
#define DCP_CHANNELCTRL 0x20
#define DCP_CAPABILITY1 0x40
#define DCP_CONTEXT     0x50
#define DCP_CH0_CMDPTR  0x100
#define DCP_CH0_SEMA    0x110
#define DCP_CH0_STAT    0x120
#define DCP_CH0_STATCLR 0x128

#define OCRAM_PHYS      0x00000000u
#define OCRAM_SIZE      0x20000u          /* full 128 KiB, as probe #1 */
#define WORK_OFF        0x10000u          /* work area offset in OCRAM */
#define WORK_LEN        0x1000u           /* 4 KiB work area */
#define WORK_PA         (OCRAM_PHYS + WORK_OFF)

#define OFF_DESC   0x000
#define OFF_CTX    0x040
#define OFF_INPUT  0x200
#define OFF_DIGEST 0x300

static const unsigned char EXPECT[32] = {
    0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,
    0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,
    0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,
    0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad
};

static U32 rd32v(volatile char *base, U32 off)
{
    return *(volatile U32 *)(base + off);
}
static void wr32v(volatile char *base, U32 off, U32 v)
{
    *(volatile U32 *)(base + off) = v;
}

static void route_b(void)
{
    volatile char *ocram;
    volatile char *work;
    volatile char *dcp = 0;
    volatile U32 *desc;
    U32 *save;
    U32 i, st;
    int completed = 0;
    unsigned int iter;

    jz_raw("== ROUTE B: DCP SHA-256 job, buffers in OCRAM\n");

    jz_step("B map OCRAM (phys 0, 128 KiB) via M3");
    if (!pEdMmMapIoSpace) {
        jz_raw("B_edmap=NOT_EXPORTED\n");
        jz_raw("B_result=FAIL_NO_EDMAP\n");
        return;
    }
    ocram = (volatile char *)pEdMmMapIoSpace(OCRAM_PHYS, OCRAM_SIZE,
                                             0 /*uncached*/);
    jz_kv_hex("B_ocram_va=", (U32)ocram);
    if (!ocram) { jz_raw("B_result=FAIL_MAP_OCRAM\n"); return; }
    work = ocram + WORK_OFF;
    jz_kv_hex("B_work_pa=", WORK_PA);

    jz_step("B save original OCRAM work area (4 KiB)");
    save = (U32 *)VirtualAlloc(0, WORK_LEN,
                               MEM_COMMIT_FLAG | MEM_RESERVE_FLAG,
                               PAGE_READWRITE_V);
    jz_kv_hex("B_save_va=", (U32)save);
    if (!save) { jz_raw("B_result=FAIL_SAVE_ALLOC\n"); return; }
    for (i = 0; i < WORK_LEN / 4; i++)
        save[i] = ((volatile U32 *)work)[i];
    jz_kv_hex("B_ocram_orig_first=", save[0]);
    jz_kv_hex("B_ocram_orig_last=", save[WORK_LEN / 4 - 1]);
    jz_raw("B_ocram_saved=1\n");

    jz_step("B map DCP registers via M3");
    dcp = (volatile char *)pEdMmMapIoSpace(DCP_PHYS, 0x1000, 0);
    jz_kv_hex("B_dcp_va=", (U32)dcp);
    if (!dcp) {
        jz_raw("B_result=FAIL_MAP_DCP\n");
        goto restore;
    }

    jz_step("B read DCP baseline registers");
    jz_kv_hex("DCP_CTRL=", rd32v(dcp, DCP_CTRL));
    jz_kv_hex("DCP_STAT=", rd32v(dcp, DCP_STAT));
    jz_kv_hex("DCP_CHANNELCTRL_before=", rd32v(dcp, DCP_CHANNELCTRL));
    jz_kv_hex("DCP_CONTEXT_before=", rd32v(dcp, DCP_CONTEXT));
    jz_kv_hex("DCP_CAPABILITY1=", rd32v(dcp, DCP_CAPABILITY1));

    jz_step("B prepare OCRAM work area via uncached mapping");
    for (i = 0; i < 0x400 / 4; i++) ((volatile U32 *)work)[i] = 0;
    for (i = 0; i < 64; i++) work[OFF_DIGEST + i] = (char)0xAA;
    work[OFF_INPUT + 0] = 'a';
    work[OFF_INPUT + 1] = 'b';
    work[OFF_INPUT + 2] = 'c';

    desc = (volatile U32 *)(work + OFF_DESC);
    desc[0] = 0;                                   /* next */
    desc[1] = (1u << 0) | (1u << 1) | (1u << 6) |
              (1u << 12) | (1u << 13);             /* control0 = 0x3043 */
    desc[2] = (2u << 16);                          /* control1: SHA256 */
    desc[3] = WORK_PA + OFF_INPUT;                 /* source */
    desc[4] = 0;                                   /* destination */
    desc[5] = 3;                                   /* size */
    desc[6] = WORK_PA + OFF_DIGEST;                /* payload */
    desc[7] = 0xDEADBEEFu;                         /* status sentinel */
    jz_kv_hex("B_desc_control0=", desc[1]);
    jz_kv_hex("B_desc_control1=", desc[2]);
    jz_kv_hex("B_desc_source=", desc[3]);
    jz_kv_hex("B_desc_payload=", desc[6]);

    jz_step("B clear stale channel-0 status");
    wr32v(dcp, DCP_STAT_CLR, 1u);
    wr32v(dcp, DCP_CH0_STATCLR, 1u);
    jz_kv_hex("DCP_CH0_STAT_after_clear=", rd32v(dcp, DCP_CH0_STAT));

    jz_step("B write CONTEXT register (OCRAM context PA)");
    wr32v(dcp, DCP_CONTEXT, WORK_PA + OFF_CTX);
    jz_kv_hex("DCP_CONTEXT_after=", rd32v(dcp, DCP_CONTEXT));

    jz_step("B enable channel 0 in CHANNELCTRL");
    st = rd32v(dcp, DCP_CHANNELCTRL);
    wr32v(dcp, DCP_CHANNELCTRL, st | 1u);
    jz_kv_hex("DCP_CHANNELCTRL_after=", rd32v(dcp, DCP_CHANNELCTRL));

    jz_step("B kick: write CH0_CMDPTR then CH0_SEMA=1");
    wr32v(dcp, DCP_CH0_CMDPTR, WORK_PA + OFF_DESC);
    wr32v(dcp, DCP_CH0_SEMA, 1u);
    jz_kv_hex("DCP_CH0_CMDPTR_readback=", rd32v(dcp, DCP_CH0_CMDPTR));
    jz_kv_hex("DCP_CH0_SEMA_readback=", rd32v(dcp, DCP_CH0_SEMA));
    jz_kv_hex("DCP_STAT_after_kick=", rd32v(dcp, DCP_STAT));

    jz_step("B poll descriptor status (bounded)");
    for (iter = 0; iter < 3000000u; iter++) {
        U32 dst = desc[7];
        if (dst != 0xDEADBEEFu) { completed = 1; break; }
        if (iter == 0 || iter == 10 || iter == 100 || iter == 1000 ||
            iter == 10000 || iter == 100000 || iter == 500000 ||
            iter == 1000000 || iter == 2000000) {
            jz_kv_dec("B_poll_iter=", (int)iter);
            jz_kv_hex("B_poll_STAT=", rd32v(dcp, DCP_STAT));
            jz_kv_hex("B_poll_CH0_STAT=", rd32v(dcp, DCP_CH0_STAT));
            jz_kv_hex("B_poll_SEMA=", rd32v(dcp, DCP_CH0_SEMA));
        }
    }
    jz_kv_dec("B_poll_iters=", (int)iter);
    jz_kv_dec("B_completed=", completed);
    jz_kv_hex("B_desc_status=", desc[7]);
    jz_kv_hex("DCP_STAT_final=", rd32v(dcp, DCP_STAT));
    jz_kv_hex("DCP_CH0_STAT_final=", rd32v(dcp, DCP_CH0_STAT));
    jz_kv_hex("DCP_CH0_SEMA_final=", rd32v(dcp, DCP_CH0_SEMA));

    if (!completed) {
        jz_raw("B_result=NO_PROGRESS (job never completed; "
               "candidates: DCP clock not supplied because the "
               "firmware never enables the block, channel not "
               "running, DCP bus master cannot reach OCRAM, or "
               "descriptor format issue - see the snapshots "
               "above)\n");
        goto restore;
    }

    /* Read the digest back through the uncached mapping. */
    jz_step("B read digest and compare");
    {
        unsigned char got[32];
        char hex[128]; int p = 0, match = 1, match_sw = 1;
        for (i = 0; i < 32; i++) got[i] = (unsigned char)work[OFF_DIGEST + i];
        p = jz_app_str(hex, p, "B_DCP_digest_hex=");
        for (i = 0; i < 32; i++) {
            int hi = (got[i] >> 4) & 0xF, lo = got[i] & 0xF;
            hex[p++] = (char)(hi < 10 ? '0' + hi : 'a' + (hi - 10));
            hex[p++] = (char)(lo < 10 ? '0' + lo : 'a' + (lo - 10));
        }
        hex[p++] = '\n'; hex[p] = 0;
        jz_raw(hex);
        for (i = 0; i < 32; i++) if (got[i] != EXPECT[i]) match = 0;
        for (i = 0; i < 32; i++) {
            unsigned char sw = got[(i & ~3u) + (3u - (i & 3u))];
            if (sw != EXPECT[i]) match_sw = 0;
        }
        jz_kv_dec("B_digest_match=", match);
        jz_kv_dec("B_digest_match_wordswapped=", match_sw);
        if (match) jz_raw("B_result=PASS\n");
        else if (match_sw) jz_raw("B_result=PASS_WORDSWAPPED\n");
        else jz_raw("B_result=FAIL_DIGEST_MISMATCH\n");
    }

restore:
    jz_step("B restore original OCRAM work area");
    {
        int rok = 1;
        for (i = 0; i < WORK_LEN / 4; i++)
            ((volatile U32 *)work)[i] = save[i];
        for (i = 0; i < WORK_LEN / 4; i++)
            if (((volatile U32 *)work)[i] != save[i]) rok = 0;
        jz_kv_dec("B_ocram_restore_ok=", rok);
    }
    VirtualFree(save, 0, MEM_RELEASE_FLAG);
}

static const W16 RESULTPATH[] = L"\\Storage Card\\dcpprobe3.txt";
static const W16 RESULTFALLBACK[] = L"\\dcpprobe3.txt";

int ce_entry(void)
{
    jz_open(RESULTPATH, RESULTFALLBACK);
    jz_raw("DCPPROBE3 START (route A: LockPages variants; "
           "route B: DCP SHA-256 job from OCRAM)\n");
    resolve_all();
    route_a();
    route_b();
    jz_raw("DCPPROBE3 DONE\n");
    jz_close();
    ExitThread(0);
    return 0;
}
