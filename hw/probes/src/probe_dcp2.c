/* probe_dcp2.c - DCP probe #2: physical-address acquisition (the
 * "second gate") and, if it opens, a real DCP SHA-256 job.
 *
 * Probe #1 (probe_dcp.c, measured 2026-12-01) proved a user-mode
 * app can map DCP/PXP/OCRAM registers via SharpLib EdMmMapIoSpace
 * (VMCopy IOCTL 0x80002007).  What remained unverified is the DMA
 * side: DCP jobs are fed through descriptors in system memory, so
 * we must learn the PHYSICAL address of a buffer we own.
 *
 * Phase 1 - physical address acquisition, candidates in order:
 *   (a) coredll LockPages.  This build's recovered coredll export
 *       ledger (work-avian-jazelle/ce-jb/def/coredll.def) DOES list
 *       LockPages @1161 / UnlockPages @1162 (unlike MmMapIoSpace,
 *       which is absent), so it is resolved at runtime via
 *       GetModuleHandleW + GetProcAddressA, same style as probe #1.
 *   (b) SharpLib.dll Ed* exports: the full export census
 *       (work-jvmown/build/sbinc/sharplib.h) shows only
 *       EdVirtualCopy @102 / EdMmMapIoSpace @103 /
 *       EdMmUnmapIoSpace @104 in the memory area - no VA->PA
 *       conversion exists there.  Recorded as examined, not called
 *       (EdVirtualCopy's signature is name-only/unknown).
 *   (c) VMCopy driver IOCTLs: known codes are 0x80002007 (the
 *       PA->VA map behind EdMmMapIoSpace itself) and
 *       0x8000223F / 0x80002243 (sub-MCU shared-state reads,
 *       hidden-diagapp.md).  No VA->PA code is known.  Recorded as
 *       examined.
 *   Verification (decides (a), including the PFN scaling): fill a
 *   2-page user buffer with a known pattern via its cached VA,
 *   evict the data cache with 512 KiB of traffic, LockPages it,
 *   then re-map the candidate physical address through the
 *   uncached M3 alias and compare the pattern word for word.
 *   Candidate scalings PA = PFN<<8 (the CE VirtualCopy >>8
 *   convention), PFN<<12 (raw 4 KiB page units) and PFN<<0 are
 *   tried until one verifies; a reverse check (write via the
 *   alias, read via the cached VA after eviction) is logged too.
 *
 * Phase 2 - only if phase 1 verified a PA.  One SHA-256 job for
 * the 3-byte input "abc", laid out inside page 0 of the locked
 * buffer and accessed ONLY through the uncached M3 alias, so no
 * cache-coherency question arises.  Register map and descriptor
 * format follow Linux mainline drivers/crypto/mxs-dcp.c:
 *   CTRL 0x00, STAT 0x10, STAT_CLR 0x18, CHANNELCTRL 0x20,
 *   CAPABILITY1 0x40, CONTEXT 0x50, CH0_CMDPTR 0x100,
 *   CH0_SEMA 0x110, CH0_STAT 0x120, CH0_STAT_CLR 0x128.
 *   desc = { next=0, control0, control1, source, destination,
 *            size, payload, status } (8 words);
 *   control0 = INTERRUPT(1<<0) | DECR_SEMAPHORE(1<<1) |
 *              ENABLE_HASH(1<<6) | HASH_INIT(1<<12) |
 *              HASH_TERM(1<<13);
 *   control1 = HASH_SELECT_SHA256 (2<<16);
 *   on TERM, payload = phys addr the digest is written to.
 * The expected SHA-256("abc") digest is compiled in; the device
 * compares byte-for-byte (straight and per-word byte-swapped)
 * and logs the raw digest hex either way.  The DCP clock may be
 * off because the firmware never uses the block: if the job
 * makes no progress we log register snapshots and stop - no
 * clock-control registers are touched anywhere in this probe.
 *
 * Marker discipline is probe #1's: a flushed "step:" line BEFORE
 * every operation that could fault or hang.
 * Result file: \Storage Card\dcpprobe2.txt (fallback \dcpprobe2.txt)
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
#define LOCKFLAG_READ      0x10
#define LOCKFLAG_WRITE     0x20
/* EdMmMapIoSpace(DWORD phys, DWORD size, DWORD cacheable) -> VA */
typedef void *(*fn_edmap_t)(U32, U32, U32);

static fn_lockpages_t pLockPages;
static fn_lockpages_t pUnlockPages;
static fn_edmap_t pEdMmMapIoSpace;

static void resolve_all(void)
{
    void *hcore, *hsharp;
    jz_step("resolve LockPages/UnlockPages in coredll");
    hcore = GetModuleHandleW(L"coredll.dll");
    jz_kv_hex("coredll_handle=", (U32)hcore);
    if (hcore) {
        pLockPages = (fn_lockpages_t)GetProcAddressA(hcore, "LockPages");
        pUnlockPages = (fn_lockpages_t)GetProcAddressA(hcore, "UnlockPages");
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

/* ================= phase 1: physical address ================= */

static U32 *g_buf;            /* cached user VA, 2 pages */
static void *g_alias;         /* uncached M3 alias of the 2 pages */
static U32 g_pa;              /* verified physical address of page 0 */
static int g_scale;           /* verified PFN shift (8 / 12 / 0) */

#define PAT_A(i) (0xA5A50000u | (U32)(i))        /* page 0 */
#define PAT_A1(i) (0x5A5A0000u | (U32)(i))       /* page 1 */
#define PAT_B(i) (0xBEEF0000u | (U32)(i))

/* Push our pages out of the 16 KiB data cache: stream through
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

/* Compare n words of pattern A (page0) + pattern A1 (page1)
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

static int phase1(void)
{
    U32 pfn[4];
    int i, ok, delta;
    int scales[3];

    jz_raw("== PHASE 1: physical address via LockPages\n");

    jz_step("P1 alloc 2-page user buffer");
    g_buf = (U32 *)VirtualAlloc(0, 8192,
                                MEM_COMMIT_FLAG | MEM_RESERVE_FLAG,
                                PAGE_READWRITE_V);
    jz_kv_hex("P1_buf_va=", (U32)g_buf);
    if (!g_buf) { jz_raw("P1_result=FAIL_ALLOC\n"); return 0; }

    jz_step("P1 fill pattern A via cached VA");
    for (i = 0; i < 1024; i++) g_buf[i] = PAT_A(i);
    for (i = 0; i < 1024; i++) g_buf[1024 + i] = PAT_A1(i);

    jz_step("P1 evict data cache (512 KiB traffic)");
    evict_cache();

    if (!pLockPages) {
        jz_raw("P1_lockpages=NOT_EXPORTED\n");
        jz_raw("P1_result=FAIL_NO_LOCKPAGES\n");
        return 0;
    }

    for (i = 0; i < 4; i++) pfn[i] = 0xFFFFFFFFu;
    jz_step("P1 call LockPages(buf, 8192, pfn, READ|WRITE)");
    ok = pLockPages(g_buf, 8192, pfn, LOCKFLAG_READ | LOCKFLAG_WRITE);
    jz_kv_dec("P1_lockpages_ok=", ok);
    if (!ok) {
        jz_kv_hex("P1_lockpages_gle=", GetLastError());
        jz_raw("P1_result=FAIL_LOCKPAGES_CALL\n");
        return 0;
    }
    jz_kv_hex("P1_pfn0=", pfn[0]);
    jz_kv_hex("P1_pfn1=", pfn[1]);
    jz_kv_hex("P1_pfn2=", pfn[2]);
    jz_kv_hex("P1_pfn3=", pfn[3]);

    delta = (pfn[1] == 0xFFFFFFFFu) ? -1 : (int)(pfn[1] - pfn[0]);
    jz_kv_dec("P1_pfn_delta=", delta);
    if (delta == 1)       { scales[0] = 12; scales[1] = 8;  scales[2] = 0; }
    else                  { scales[0] = 8;  scales[1] = 12; scales[2] = 0; }

    if (!pEdMmMapIoSpace) {
        jz_raw("P1_edmap=NOT_EXPORTED (cannot verify)\n");
        jz_raw("P1_result=FAIL_NO_EDMAP\n");
        return 0;
    }

    for (i = 0; i < 3; i++) {
        U32 pa = pfn[0] << scales[i];
        void *alias;
        char tag[64]; int p = 0;
        p = jz_app_str(tag, p, "step: P1 verify candidate scale=");
        p = jz_app_dec(tag, p, scales[i]);
        tag[p] = 0;
        jz_step(tag);
        jz_kv_hex("P1_candidate_pa=", pa);
        alias = pEdMmMapIoSpace(pa, 8192, 0 /*uncached*/);
        jz_kv_hex("P1_candidate_alias=", (U32)alias);
        if (!alias) continue;
        if (verify_pattern(alias)) {
            char vt[64]; int q = 0;
            q = jz_app_str(vt, q, "P1_verify_scale=");
            q = jz_app_dec(vt, q, scales[i]);
            q = jz_app_str(vt, q, " MATCH");
            vt[q] = 0;
            jz_raw(vt); jz_raw("\n");
            g_pa = pa; g_scale = scales[i]; g_alias = alias;
            break;
        }
        {
            char vt[64]; int q = 0;
            q = jz_app_str(vt, q, "P1_verify_scale=");
            q = jz_app_dec(vt, q, scales[i]);
            q = jz_app_str(vt, q, " MISMATCH");
            vt[q] = 0;
            jz_raw(vt); jz_raw("\n");
        }
    }
    if (!g_alias) {
        jz_raw("P1_result=FAIL_NO_SCALE_VERIFIED\n");
        return 0;
    }
    jz_kv_hex("P1_pa=", g_pa);
    jz_kv_dec("P1_scale=", g_scale);

    /* Reverse direction: write pattern B through the uncached
     * alias, evict, read back through the cached VA. */
    jz_step("P1 reverse check: write pattern B via alias");
    {
        volatile U32 *a = (volatile U32 *)g_alias;
        for (i = 0; i < 16; i++) a[i] = PAT_B(i);
    }
    jz_step("P1 reverse check: evict, read via cached VA");
    evict_cache();
    ok = 1;
    for (i = 0; i < 16; i++) if (g_buf[i] != PAT_B(i)) ok = 0;
    jz_kv_dec("P1_reverse_match=", ok);

    jz_raw("P1_result=PASS\n");
    return 1;
}

/* ================= phase 2: DCP SHA-256 job ================= */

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

static void phase2(void)
{
    volatile char *work = (volatile char *)g_alias; /* page 0 */
    volatile char *dcp;
    volatile U32 *desc;
    U32 i, st;
    int completed = 0;
    unsigned int iter;

    jz_raw("== PHASE 2: DCP SHA-256 job for \"abc\"\n");

    jz_step("P2 map DCP registers via M3");
    dcp = (volatile char *)pEdMmMapIoSpace(DCP_PHYS, 0x1000, 0);
    jz_kv_hex("P2_dcp_va=", (U32)dcp);
    if (!dcp) { jz_raw("P2_result=FAIL_MAP\n"); return; }

    jz_step("P2 read DCP baseline registers");
    jz_kv_hex("DCP_CTRL=", rd32v(dcp, DCP_CTRL));
    jz_kv_hex("DCP_STAT=", rd32v(dcp, DCP_STAT));
    jz_kv_hex("DCP_CHANNELCTRL_before=", rd32v(dcp, DCP_CHANNELCTRL));
    jz_kv_hex("DCP_CONTEXT_before=", rd32v(dcp, DCP_CONTEXT));
    jz_kv_hex("DCP_CAPABILITY1=", rd32v(dcp, DCP_CAPABILITY1));

    jz_step("P2 prepare work area via uncached alias");
    for (i = 0; i < 0x400 / 4; i++) ((volatile U32 *)work)[i] = 0;
    for (i = 0; i < 64; i++) work[OFF_DIGEST + i] = (char)0xAA;
    work[OFF_INPUT + 0] = 'a';
    work[OFF_INPUT + 1] = 'b';
    work[OFF_INPUT + 2] = 'c';

    desc = (volatile U32 *)(work + OFF_DESC);
    desc[0] = 0;                                   /* next */
    desc[1] = (1u << 0) | (1u << 1) | (1u << 6) |
              (1u << 12) | (1u << 13);             /* control0 */
    desc[2] = (2u << 16);                          /* control1: SHA256 */
    desc[3] = g_pa + OFF_INPUT;                    /* source */
    desc[4] = 0;                                   /* destination */
    desc[5] = 3;                                   /* size */
    desc[6] = g_pa + OFF_DIGEST;                   /* payload */
    desc[7] = 0xDEADBEEFu;                         /* status sentinel */
    jz_kv_hex("P2_desc_control0=", desc[1]);
    jz_kv_hex("P2_desc_control1=", desc[2]);
    jz_kv_hex("P2_desc_source=", desc[3]);
    jz_kv_hex("P2_desc_payload=", desc[6]);

    jz_step("P2 clear stale channel-0 status");
    wr32v(dcp, DCP_STAT_CLR, 1u);
    wr32v(dcp, DCP_CH0_STATCLR, 1u);
    jz_kv_hex("DCP_CH0_STAT_after_clear=", rd32v(dcp, DCP_CH0_STAT));

    jz_step("P2 write CONTEXT register");
    wr32v(dcp, DCP_CONTEXT, g_pa + OFF_CTX);
    jz_kv_hex("DCP_CONTEXT_after=", rd32v(dcp, DCP_CONTEXT));

    jz_step("P2 enable channel 0 in CHANNELCTRL");
    st = rd32v(dcp, DCP_CHANNELCTRL);
    wr32v(dcp, DCP_CHANNELCTRL, st | 1u);
    jz_kv_hex("DCP_CHANNELCTRL_after=", rd32v(dcp, DCP_CHANNELCTRL));

    jz_step("P2 kick: write CH0_CMDPTR then CH0_SEMA=1");
    wr32v(dcp, DCP_CH0_CMDPTR, g_pa + OFF_DESC);
    wr32v(dcp, DCP_CH0_SEMA, 1u);
    jz_kv_hex("DCP_CH0_CMDPTR_readback=", rd32v(dcp, DCP_CH0_CMDPTR));
    jz_kv_hex("DCP_CH0_SEMA_readback=", rd32v(dcp, DCP_CH0_SEMA));
    jz_kv_hex("DCP_STAT_after_kick=", rd32v(dcp, DCP_STAT));

    jz_step("P2 poll descriptor status (bounded)");
    for (iter = 0; iter < 3000000u; iter++) {
        U32 dst = desc[7];
        if (dst != 0xDEADBEEFu) { completed = 1; break; }
        if (iter == 0 || iter == 10 || iter == 100 || iter == 1000 ||
            iter == 10000 || iter == 100000 || iter == 500000 ||
            iter == 1000000 || iter == 2000000) {
            jz_kv_dec("poll_iter=", (int)iter);
            jz_kv_hex("poll_STAT=", rd32v(dcp, DCP_STAT));
            jz_kv_hex("poll_CH0_STAT=", rd32v(dcp, DCP_CH0_STAT));
            jz_kv_hex("poll_SEMA=", rd32v(dcp, DCP_CH0_SEMA));
        }
    }
    jz_kv_dec("P2_poll_iters=", (int)iter);
    jz_kv_dec("P2_completed=", completed);
    jz_kv_hex("DCP_desc_status=", desc[7]);
    jz_kv_hex("DCP_STAT_final=", rd32v(dcp, DCP_STAT));
    jz_kv_hex("DCP_CH0_STAT_final=", rd32v(dcp, DCP_CH0_STAT));
    jz_kv_hex("DCP_CH0_SEMA_final=", rd32v(dcp, DCP_CH0_SEMA));

    if (!completed) {
        jz_raw("P2_result=NO_PROGRESS (job never completed; "
               "candidates: DCP clock not supplied because the "
               "firmware never enables the block, channel not "
               "running, or descriptor format issue - see the "
               "snapshots above)\n");
        return;
    }

    /* Read the digest back through the uncached alias. */
    jz_step("P2 read digest and compare");
    {
        unsigned char got[32];
        char hex[96]; int p = 0, match = 1, match_sw = 1;
        for (i = 0; i < 32; i++) got[i] = (unsigned char)work[OFF_DIGEST + i];
        p = jz_app_str(hex, p, "DCP_digest_hex=");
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
        jz_kv_dec("DCP_digest_match=", match);
        jz_kv_dec("DCP_digest_match_wordswapped=", match_sw);
        if (match) jz_raw("P2_result=PASS\n");
        else if (match_sw) jz_raw("P2_result=PASS_WORDSWAPPED\n");
        else jz_raw("P2_result=FAIL_DIGEST_MISMATCH\n");
    }
}

static const W16 RESULTPATH[] = L"\\Storage Card\\dcpprobe2.txt";
static const W16 RESULTFALLBACK[] = L"\\dcpprobe2.txt";

int ce_entry(void)
{
    int p1;
    jz_open(RESULTPATH, RESULTFALLBACK);
    jz_raw("DCPPROBE2 START (phase1: physical address; "
           "phase2: DCP SHA-256 job)\n");
    resolve_all();
    p1 = phase1();
    if (p1) {
        phase2();
    } else {
        jz_raw("PHASE 2 SKIPPED (phase 1 did not verify a "
               "physical address)\n");
    }
    if (pUnlockPages && g_buf) {
        int ok;
        jz_step("cleanup: UnlockPages");
        ok = pUnlockPages(g_buf, 8192, 0, 0);
        jz_kv_dec("unlockpages_ok=", ok);
    }
    jz_raw("DCPPROBE2 DONE\n");
    jz_close();
    ExitThread(0);
    return 0;
}
