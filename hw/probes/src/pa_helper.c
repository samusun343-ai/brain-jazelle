/* pa_helper.c - PaHelper: get a normal-RAM buffer's physical
 * address from the user (who reads the PA/VA mapping in Scalpel)
 * and prove it end-to-end with a DCP SHA-256 job.
 *
 * Background.  DCP probes #2/#3 established that every programmatic
 * route to a normal-RAM physical address is dead on this device:
 * LockPages fails at the call itself for every fOptions variant
 * (gle=0x00000006), so no PFN is ever obtained.  Probe #3 route B
 * proved the DCP can run a SHA-256 job end-to-end with all buffers
 * in OCRAM (physical address known by construction), and that the
 * digest is written back whole-byte-reversed.
 *
 * The remaining route is operational, not programmatic: the user
 * states (first-hand, heard directly from the Brain community)
 * that the PA/VA mapping can be viewed in Scalpel (NexHawks'
 * developer tool; its VirMem/PhyMem editor screens are documented
 * on the Brain Hackers Scrapbox "Scalpel de dump" page).  This
 * helper is the device side of that workflow:
 *
 *   1. Allocate an 8 KiB buffer in normal RAM and fill it with an
 *      identification pattern (magic 0x5041484C "PAHL", the buffer
 *      VA itself, then sequential words 0x5CA10000|i).
 *   2. Write the VA and a pattern summary to the result file
 *      \Storage Card\pahelper.txt (flushed) and stay alive.
 *   3. Poll for \Storage Card\painput.txt containing the physical
 *      address as hex text (the user reads it in Scalpel and
 *      writes the file).  Up to 600 s, heartbeat every 30 s.
 *   4. For each candidate PA: map it through the uncached M3 alias
 *      (EdMmMapIoSpace) and compare the pattern word for word,
 *      page 0 and page 1 reported separately (an 8 KiB VA range is
 *      2 pages and they need not be physically contiguous).  Only
 *      a page-0 full match is trusted; a failed candidate is
 *      logged once and polling continues so the user can correct
 *      the file.
 *   5. On a verified PA, run the DCP SHA-256("abc") job with the
 *      descriptor/context in OCRAM (probe #3 route B's proven
 *      layout) but source and payload pointing into the normal-RAM
 *      buffer at the verified PA (input at PA+0x400, digest at
 *      PA+0x500, both inside the verified page 0).  Job data is
 *      written and read back through the uncached alias, so cache
 *      coherency does not enter the picture; the pattern area is
 *      pushed out of cache by eviction before verification.
 *      The digest comparison reports straight / per-word byte
 *      swapped / whole-byte reversed separately (route B measured
 *      whole-byte reversal on this device).
 *   6. Cleanup on every exit path: DCP CONTEXT and CHANNELCTRL
 *      restored to their pre-job values, OCRAM work area restored
 *      and verified, buffer freed.  No clock-control registers are
 *      touched anywhere.
 *
 * Marker discipline is the probes': a flushed "step:" line BEFORE
 * every operation that could fault or hang.
 * Result file: \Storage Card\pahelper.txt (fallback \pahelper.txt)
 * Input file:  \Storage Card\painput.txt (fallback \painput.txt)
 */
#include "jz_log.h"

/* ---- coredll imports (ordinals from the pe-link47 seed) ---- */
extern void *VirtualAlloc(void *, U32, U32, U32);          /* @524 */
extern int VirtualFree(void *, U32, U32);                  /* @525 */
extern void *GetModuleHandleW(const W16 *);                /* @1177 */
extern void *GetProcAddressA(void *, const char *);        /* @1230 */
extern void *LoadLibraryW(const W16 *);                    /* @528 */
extern U32 GetLastError(void);                             /* @516 */
extern void Sleep(U32);                                    /* @?? */
extern int ReadFile(void *, void *, U32, U32 *, void *);
extern int DeleteFileW(const W16 *);

/* CreateFileW / WriteFile / FlushFileBuffers / CloseHandle /
 * ExitThread come from jz_log.h. */

#define MEM_COMMIT_FLAG    0x1000u
#define MEM_RESERVE_FLAG   0x2000u
#define MEM_RELEASE_FLAG   0x8000u
#define PAGE_READWRITE_V   0x04u

#define GENERIC_READ_V     0x80000000u
#define OPEN_EXISTING_V    3u
#define FILE_SHARE_RW      3u

/* EdMmMapIoSpace(DWORD phys, DWORD size, DWORD cacheable) -> VA */
typedef void *(*fn_edmap_t)(U32, U32, U32);
static fn_edmap_t pEdMmMapIoSpace;

static void resolve_all(void)
{
    void *hsharp;
    jz_step("resolve EdMmMapIoSpace in SharpLib.dll");
    hsharp = LoadLibraryW(L"SharpLib.dll");
    jz_kv_hex("sharplib_handle=", (U32)hsharp);
    if (hsharp) {
        pEdMmMapIoSpace = (fn_edmap_t)GetProcAddressA(hsharp, "EdMmMapIoSpace");
    }
    jz_kv_hex("EdMmMapIoSpace=", (U32)pEdMmMapIoSpace);
    (void)GetModuleHandleW;
}

/* Push a page range out of the 16 KiB data cache (same as
 * probe_dcp3): stream through 512 KiB of scratch. */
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

/* ================= the identification pattern ================= */

#define BUF_LEN   8192u
#define BUF_WORDS (BUF_LEN / 4)

static U32 expected_word(U32 i, U32 buf_va)
{
    if (i == 0) return 0x5041484Cu;        /* "PAHL" magic */
    if (i == 1) return buf_va;             /* the VA itself */
    if (i == 2) return 0x5CA1BEEFu;
    return 0x5CA10000u | i;
}

static void fill_pattern(U32 *buf)
{
    U32 i;
    for (i = 0; i < BUF_WORDS; i++) buf[i] = expected_word(i, (U32)buf);
}

/* Compare words [first, first+count) of the alias view against the
 * pattern.  Returns 1 on full match; on mismatch logs the first
 * bad index/value and returns 0. */
static int verify_words(volatile U32 *alias, U32 buf_va,
                        U32 first, U32 count, const char *tag)
{
    U32 i;
    for (i = first; i < first + count; i++) {
        if (alias[i] != expected_word(i, buf_va)) {
            char line[128]; int p = 0;
            p = jz_app_str(line, p, tag);
            p = jz_app_str(line, p, "_mismatch_idx=");
            p = jz_app_dec(line, p, (int)i);
            line[p++] = '\n'; line[p] = 0;
            jz_raw(line);
            p = 0;
            p = jz_app_str(line, p, tag);
            p = jz_app_str(line, p, "_mismatch_val=");
            p = jz_app_hex(line, p, alias[i]);
            line[p++] = '\n'; line[p] = 0;
            jz_raw(line);
            p = 0;
            p = jz_app_str(line, p, tag);
            p = jz_app_str(line, p, "_mismatch_expected=");
            p = jz_app_hex(line, p, expected_word(i, buf_va));
            line[p++] = '\n'; line[p] = 0;
            jz_raw(line);
            return 0;
        }
    }
    return 1;
}

/* ================= painput.txt polling ================= */

static const W16 PAINPATH[] = L"\\Storage Card\\painput.txt";
static const W16 PAINFALLBACK[] = L"\\painput.txt";

/* Try to read and parse a hex PA from painput.txt.
 * Returns 1 and sets *out when a plausible value was read
 * (nonzero, page-aligned), 0 otherwise. */
static int try_read_pa(U32 *out)
{
    void *h;
    char buf[96];
    U32 nread = 0;
    U32 i, v = 0;
    int digits = 0, started = 0;

    h = CreateFileW(PAINPATH, GENERIC_READ_V, FILE_SHARE_RW, 0,
                    OPEN_EXISTING_V, 0x80, 0);
    if (!h || h == (void *)-1) {
        h = CreateFileW(PAINFALLBACK, GENERIC_READ_V, FILE_SHARE_RW, 0,
                        OPEN_EXISTING_V, 0x80, 0);
        if (!h || h == (void *)-1) return 0;
    }
    if (!ReadFile(h, buf, sizeof(buf) - 1, &nread, 0)) {
        CloseHandle(h);
        return 0;
    }
    CloseHandle(h);
    if (nread == 0) return 0;
    buf[nread] = 0;

    for (i = 0; i < nread; i++) {
        char c = buf[i];
        int d = -1;
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            if (started) break;
            continue;
        }
        if (!started && c == '0' && i + 1 < nread &&
            (buf[i + 1] == 'x' || buf[i + 1] == 'X')) {
            started = 1;
            i++;                     /* skip the 'x' */
            continue;
        }
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
        else break;
        started = 1;
        v = (v << 4) | (U32)d;
        digits++;
    }
    if (digits == 0 || v == 0) return 0;
    if (v & 0xFFFu) return 0;        /* buffer VA is page-aligned */
    *out = v;
    return 1;
}

/* ================= DCP job on the verified PA ================= */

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
#define OCRAM_SIZE      0x20000u
#define WORK_OFF        0x10000u
#define WORK_LEN        0x1000u
#define WORK_PA         (OCRAM_PHYS + WORK_OFF)

#define OFF_DESC   0x000
#define OFF_CTX    0x040

/* Offsets inside the user's normal-RAM buffer (page 0 only). */
#define IN_OFF     0x400u
#define DIG_OFF    0x500u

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

/* Run the SHA-256("abc") job with source/payload in the normal-RAM
 * buffer (accessed through its uncached alias) and the descriptor
 * in OCRAM.  alias/alias_pa describe the verified mapping. */
static void run_job(volatile char *alias, U32 pa)
{
    volatile char *ocram;
    volatile char *work;
    volatile char *dcp = 0;
    volatile U32 *desc;
    U32 *save;
    U32 i, st;
    U32 ctx_before = 0, chan_before = 0;
    int completed = 0;
    unsigned int iter;

    jz_raw("== DCP SHA-256 job on Scalpel-supplied PA (normal RAM)\n");

    jz_step("map OCRAM (phys 0, 128 KiB) via M3");
    ocram = (volatile char *)pEdMmMapIoSpace(OCRAM_PHYS, OCRAM_SIZE, 0);
    jz_kv_hex("job_ocram_va=", (U32)ocram);
    if (!ocram) { jz_raw("PA_job_result=FAIL_MAP_OCRAM\n"); return; }
    work = ocram + WORK_OFF;

    jz_step("save original OCRAM work area (4 KiB)");
    save = (U32 *)VirtualAlloc(0, WORK_LEN,
                               MEM_COMMIT_FLAG | MEM_RESERVE_FLAG,
                               PAGE_READWRITE_V);
    jz_kv_hex("job_save_va=", (U32)save);
    if (!save) { jz_raw("PA_job_result=FAIL_SAVE_ALLOC\n"); return; }
    for (i = 0; i < WORK_LEN / 4; i++)
        save[i] = ((volatile U32 *)work)[i];
    jz_raw("job_ocram_saved=1\n");

    jz_step("map DCP registers via M3");
    dcp = (volatile char *)pEdMmMapIoSpace(DCP_PHYS, 0x1000, 0);
    jz_kv_hex("job_dcp_va=", (U32)dcp);
    if (!dcp) {
        jz_raw("PA_job_result=FAIL_MAP_DCP\n");
        goto restore;
    }

    jz_step("read DCP baseline registers");
    jz_kv_hex("DCP_CTRL=", rd32v(dcp, DCP_CTRL));
    jz_kv_hex("DCP_STAT=", rd32v(dcp, DCP_STAT));
    chan_before = rd32v(dcp, DCP_CHANNELCTRL);
    ctx_before = rd32v(dcp, DCP_CONTEXT);
    jz_kv_hex("DCP_CHANNELCTRL_before=", chan_before);
    jz_kv_hex("DCP_CONTEXT_before=", ctx_before);
    jz_kv_hex("DCP_CAPABILITY1=", rd32v(dcp, DCP_CAPABILITY1));

    jz_step("prepare job data in normal-RAM buffer via uncached alias");
    alias[IN_OFF + 0] = 'a';
    alias[IN_OFF + 1] = 'b';
    alias[IN_OFF + 2] = 'c';
    for (i = 0; i < 64; i++) alias[DIG_OFF + i] = (char)0xAA;

    jz_step("prepare descriptor in OCRAM");
    for (i = 0; i < 0x400 / 4; i++) ((volatile U32 *)work)[i] = 0;
    desc = (volatile U32 *)(work + OFF_DESC);
    desc[0] = 0;                                   /* next */
    desc[1] = (1u << 0) | (1u << 1) | (1u << 6) |
              (1u << 12) | (1u << 13);             /* control0 = 0x3043 */
    desc[2] = (2u << 16);                          /* control1: SHA256 */
    desc[3] = pa + IN_OFF;                         /* source */
    desc[4] = 0;                                   /* destination */
    desc[5] = 3;                                   /* size */
    desc[6] = pa + DIG_OFF;                        /* payload */
    desc[7] = 0xDEADBEEFu;                         /* status sentinel */
    jz_kv_hex("job_desc_control0=", desc[1]);
    jz_kv_hex("job_desc_source=", desc[3]);
    jz_kv_hex("job_desc_payload=", desc[6]);

    jz_step("clear stale channel-0 status");
    wr32v(dcp, DCP_STAT_CLR, 1u);
    wr32v(dcp, DCP_CH0_STATCLR, 1u);
    jz_kv_hex("DCP_CH0_STAT_after_clear=", rd32v(dcp, DCP_CH0_STAT));

    jz_step("write CONTEXT register (OCRAM context PA)");
    wr32v(dcp, DCP_CONTEXT, WORK_PA + OFF_CTX);
    jz_kv_hex("DCP_CONTEXT_after=", rd32v(dcp, DCP_CONTEXT));

    jz_step("enable channel 0 in CHANNELCTRL");
    st = rd32v(dcp, DCP_CHANNELCTRL);
    wr32v(dcp, DCP_CHANNELCTRL, st | 1u);
    jz_kv_hex("DCP_CHANNELCTRL_after=", rd32v(dcp, DCP_CHANNELCTRL));

    jz_step("kick: write CH0_CMDPTR then CH0_SEMA=1");
    wr32v(dcp, DCP_CH0_CMDPTR, WORK_PA + OFF_DESC);
    wr32v(dcp, DCP_CH0_SEMA, 1u);
    jz_kv_hex("DCP_STAT_after_kick=", rd32v(dcp, DCP_STAT));

    jz_step("poll descriptor status (bounded)");
    for (iter = 0; iter < 3000000u; iter++) {
        U32 dst = desc[7];
        if (dst != 0xDEADBEEFu) { completed = 1; break; }
        if (iter == 0 || iter == 10 || iter == 100 || iter == 1000 ||
            iter == 10000 || iter == 100000 || iter == 500000 ||
            iter == 1000000 || iter == 2000000) {
            jz_kv_dec("job_poll_iter=", (int)iter);
            jz_kv_hex("job_poll_STAT=", rd32v(dcp, DCP_STAT));
            jz_kv_hex("job_poll_CH0_STAT=", rd32v(dcp, DCP_CH0_STAT));
            jz_kv_hex("job_poll_SEMA=", rd32v(dcp, DCP_CH0_SEMA));
        }
    }
    jz_kv_dec("job_poll_iters=", (int)iter);
    jz_kv_dec("job_completed=", completed);
    jz_kv_hex("job_desc_status=", desc[7]);
    jz_kv_hex("DCP_STAT_final=", rd32v(dcp, DCP_STAT));
    jz_kv_hex("DCP_CH0_STAT_final=", rd32v(dcp, DCP_CH0_STAT));

    if (!completed) {
        jz_raw("PA_job_result=NO_PROGRESS (job never completed; "
               "the PA itself was pattern-verified, so candidates "
               "are on the DCP side - see snapshots above)\n");
        goto restore_regs;
    }

    jz_step("read digest via uncached alias and compare");
    {
        unsigned char got[32];
        char hex[128]; int p = 0;
        int match = 1, match_sw = 1, match_rev = 1;
        for (i = 0; i < 32; i++) got[i] = (unsigned char)alias[DIG_OFF + i];
        p = jz_app_str(hex, p, "job_DCP_digest_hex=");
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
        for (i = 0; i < 32; i++)
            if (got[31 - i] != EXPECT[i]) match_rev = 0;
        jz_kv_dec("job_digest_match=", match);
        jz_kv_dec("job_digest_match_wordswapped=", match_sw);
        jz_kv_dec("job_digest_match_bytereversed=", match_rev);
        if (match) jz_raw("PA_job_result=PASS\n");
        else if (match_sw) jz_raw("PA_job_result=PASS_WORDSWAPPED\n");
        else if (match_rev) jz_raw("PA_job_result=PASS_BYTEREVERSED "
                                 "(route B's measured convention)\n");
        else jz_raw("PA_job_result=FAIL_DIGEST_MISMATCH\n");
    }

restore_regs:
    jz_step("restore DCP CONTEXT and CHANNELCTRL");
    wr32v(dcp, DCP_CONTEXT, ctx_before);
    wr32v(dcp, DCP_CHANNELCTRL, chan_before);
    jz_kv_hex("DCP_CONTEXT_restored=", rd32v(dcp, DCP_CONTEXT));
    jz_kv_hex("DCP_CHANNELCTRL_restored=", rd32v(dcp, DCP_CHANNELCTRL));

restore:
    if (dcp || ocram) {
        jz_step("restore original OCRAM work area");
        {
            int rok = 1;
            for (i = 0; i < WORK_LEN / 4; i++)
                ((volatile U32 *)work)[i] = save[i];
            for (i = 0; i < WORK_LEN / 4; i++)
                if (((volatile U32 *)work)[i] != save[i]) rok = 0;
            jz_kv_dec("job_ocram_restore_ok=", rok);
        }
    }
    VirtualFree(save, 0, MEM_RELEASE_FLAG);
}

/* ================= main flow ================= */

static const W16 RESULTPATH[] = L"\\Storage Card\\pahelper.txt";
static const W16 RESULTFALLBACK[] = L"\\pahelper.txt";

#define POLL_SECONDS 600

int ce_entry(void)
{
    U32 *buf;
    U32 verified_pa = 0;
    U32 last_bad_pa = 0;
    int have_bad = 0;
    int sec;

    jz_open(RESULTPATH, RESULTFALLBACK);
    jz_raw("PAHELPER START (Scalpel PA workflow: publish VA + "
           "pattern, wait for painput.txt, verify PA by pattern, "
           "then DCP SHA-256 job on normal RAM)\n");
    resolve_all();
    if (!pEdMmMapIoSpace) {
        jz_raw("PA_result=FAIL_NO_EDMAP\n");
        jz_raw("PAHELPER DONE\n");
        jz_close();
        ExitThread(0);
        return 0;
    }

    jz_step("delete stale painput.txt (ignore failure)");
    {
        int dok = DeleteFileW(PAINPATH);
        jz_kv_dec("painput_delete_ok=", dok);
        if (!dok) jz_kv_hex("painput_delete_gle=", GetLastError());
        dok = DeleteFileW(PAINFALLBACK);
        jz_kv_dec("painput_fallback_delete_ok=", dok);
    }

    jz_step("alloc 8 KiB buffer in normal RAM");
    buf = (U32 *)VirtualAlloc(0, BUF_LEN,
                              MEM_COMMIT_FLAG | MEM_RESERVE_FLAG,
                              PAGE_READWRITE_V);
    jz_kv_hex("buf_va=", (U32)buf);
    if (!buf) {
        jz_raw("PA_result=FAIL_ALLOC\n");
        jz_raw("PAHELPER DONE\n");
        jz_close();
        ExitThread(0);
        return 0;
    }
    jz_kv_hex("buf_va_page1=", (U32)buf + 0x1000u);

    jz_step("fill identification pattern");
    fill_pattern(buf);
    jz_kv_hex("pattern_word0_magic=", buf[0]);
    jz_kv_hex("pattern_word1_va=", buf[1]);
    jz_kv_hex("pattern_word2=", buf[2]);
    jz_kv_hex("pattern_word3=", buf[3]);
    jz_kv_hex("pattern_word4=", buf[4]);
    jz_kv_hex("pattern_word1024=", buf[1024]);
    jz_kv_hex("pattern_word2047=", buf[2047]);

    jz_step("evict cache so the pattern reaches RAM");
    evict_cache();

    jz_raw("PAHELPER READY: look up this buffer in Scalpel "
           "(VirMem for the VA below, PhyMem for the physical "
           "side), then write the physical address as hex text "
           "into \\Storage Card\\painput.txt\n");
    jz_kv_hex("lookup_va=", (U32)buf);
    jz_kv_dec("poll_timeout_sec=", POLL_SECONDS);

    for (sec = 0; sec < POLL_SECONDS && !verified_pa; sec++) {
        U32 cand = 0;
        if (sec > 0 && (sec % 30) == 0) {
            jz_kv_dec("poll_elapsed_sec=", sec);
            jz_raw("poll: still waiting for painput.txt\n");
        }
        if (try_read_pa(&cand)) {
            if (have_bad && cand == last_bad_pa) {
                /* Same bad value still in the file; do not
                 * re-verify (and re-log) it every second. */
            } else {
                volatile U32 *alias;
                int p0, p1;
                jz_kv_hex("PA_input=", cand);
                jz_step("map candidate PA via M3 uncached alias");
                alias = (volatile U32 *)pEdMmMapIoSpace(cand, BUF_LEN, 0);
                jz_kv_hex("PA_alias_va=", (U32)alias);
                if (!alias) {
                    jz_raw("PA_verify=FAIL_MAP (keeping polling)\n");
                    last_bad_pa = cand; have_bad = 1;
                } else {
                    jz_step("evict cache, then verify pattern per page");
                    evict_cache();
                    p0 = verify_words(alias, (U32)buf, 0, 1024, "PA_page0");
                    p1 = verify_words(alias, (U32)buf, 1024, 1024, "PA_page1");
                    jz_kv_dec("PA_page0_match=", p0);
                    jz_kv_dec("PA_page1_match=", p1);
                    if (p0) {
                        jz_kv_hex("PA_verified=", cand);
                        jz_raw("PA_verify=MATCH (page 0; page 1 "
                               "reported separately above)\n");
                        verified_pa = cand;
                        run_job((volatile char *)alias, cand);
                    } else {
                        jz_raw("PA_verify=MISMATCH (keeping polling; "
                               "correct painput.txt to retry)\n");
                        last_bad_pa = cand; have_bad = 1;
                    }
                }
            }
        }
        if (!verified_pa) Sleep(1000);
    }

    if (!verified_pa) {
        jz_raw("PA_result=TIMEOUT (no verified PA within the "
               "poll window)\n");
    }

    jz_step("free buffer");
    VirtualFree(buf, 0, MEM_RELEASE_FLAG);
    jz_raw("PAHELPER DONE\n");
    jz_close();
    ExitThread(0);
    return 0;
}
