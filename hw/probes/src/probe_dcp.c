/* probe_dcp.c - DCP / PXP / OCRAM physical-memory mapping probe.
 *
 * Question: can a user-mode app on this WinCE build map physical
 * memory at all?  The firmware leaves the i.MX28 DCP (crypto) and
 * PXP (pixel pipeline) blocks completely unused, and never touches
 * OCRAM after boot; all three become usable from our own code only
 * if a physical mapping route exists.
 *
 * Mapping routes tried, in order, per target (each outcome logged):
 *   M1  coredll MmMapIoSpace, resolved at runtime via
 *       GetModuleHandleW + GetProcAddressA.  NOTE: this build's
 *       coredll export table (recovered from the module image,
 *       work-avian-jazelle/ce-jb/def/coredll.def, 1796 lines) has
 *       NO MmMapIoSpace at all, so M1 is expected to fail at the
 *       resolution step; the probe records that as a finding.
 *   M2  VirtualAlloc(MEM_RESERVE) + VirtualCopy(PAGE_PHYSICAL |
 *       PAGE_READWRITE | PAGE_NOCACHE), phys passed >> 8 per the
 *       CE convention.  Both imports are in the pe-link47 seed
 *       table (VirtualAlloc @524, VirtualCopy @560).
 *   M3  SharpLib.dll dormant export EdMmMapIoSpace (@103),
 *       LoadLibraryW + GetProcAddressA.  The Brain analysis line
 *       verified on this very device that it wraps the VMCopy
 *       driver IOCTL 0x80002007 and VirtualCopy's the range into
 *       the calling process PAGE_READWRITE (hidden-diagapp.md).
 *
 * Read-only discipline: DCP and PXP registers are READ ONLY - no
 * writes, ever.  The single write in this probe is the OCRAM
 * tail test: the last 64 bytes of the 128 KiB OCRAM are saved,
 * pattern-written, read back, restored to the saved values, and
 * the restore is verified.  Every step writes a flushed marker
 * line BEFORE the operation it names, so if an access faults or
 * wedges the device, the result file shows exactly where.
 *
 * Result file: \Storage Card\dcpprobe.txt (fallback: \dcpprobe.txt)
 */
#include "jz_log.h"

/* ---- extra coredll imports (ordinals from the pe-link47 seed) ---- */
extern void *VirtualAlloc(void *, U32, U32, U32);          /* @524 */
extern int VirtualFree(void *, U32, U32);                  /* @525 */
extern int VirtualCopy(void *, void *, U32, U32);          /* @560 */
extern void *GetModuleHandleW(const W16 *);                /* @1177 */
extern void *GetProcAddressA(void *, const char *);        /* @1230 */
extern void *LoadLibraryW(const W16 *);                    /* @528 */
extern U32 GetLastError(void);                             /* @516 */

#define MEM_RESERVE_FLAG   0x2000u
#define MEM_RELEASE_FLAG   0x8000u
#define PAGE_NOACCESS_V    0x01u
#define PAGE_READWRITE_V   0x04u
#define PAGE_NOCACHE_V     0x200u
#define PAGE_PHYSICAL_V    0x40000000u

/* MmMapIoSpace takes a 64-bit PHYSICAL_ADDRESS, ULONG, BOOLEAN */
typedef void *(*fn_mmap_t)(unsigned long long, U32, U32);
typedef void (*fn_munmap_t)(void *, U32);
/* EdMmMapIoSpace(DWORD phys, DWORD size, DWORD cacheable) -> VA */
typedef void *(*fn_edmap_t)(U32, U32, U32);

static fn_mmap_t pMmMapIoSpace;
static fn_munmap_t pMmUnmapIoSpace;
static fn_edmap_t pEdMmMapIoSpace;
static int resolvers_done;

/* Resolve M1/M3 function pointers once; log what was found. */
static void resolve_all(void)
{
    void *hcore, *hsharp;
    if (resolvers_done) return;
    resolvers_done = 1;

    jz_step("resolve MmMapIoSpace in coredll");
    hcore = GetModuleHandleW(L"coredll.dll");
    jz_kv_hex("coredll_handle=", (U32)hcore);
    if (hcore) {
        pMmMapIoSpace = (fn_mmap_t)GetProcAddressA(hcore, "MmMapIoSpace");
        pMmUnmapIoSpace = (fn_munmap_t)GetProcAddressA(hcore, "MmUnmapIoSpace");
    }
    jz_kv_hex("MmMapIoSpace=", (U32)pMmMapIoSpace);
    jz_kv_hex("MmUnmapIoSpace=", (U32)pMmUnmapIoSpace);

    jz_step("resolve EdMmMapIoSpace in SharpLib.dll");
    hsharp = LoadLibraryW(L"SharpLib.dll");
    jz_kv_hex("sharplib_handle=", (U32)hsharp);
    if (hsharp) {
        pEdMmMapIoSpace = (fn_edmap_t)GetProcAddressA(hsharp, "EdMmMapIoSpace");
    }
    jz_kv_hex("EdMmMapIoSpace=", (U32)pEdMmMapIoSpace);
}

/* Try to map [phys, phys+len).  Returns VA or 0; *method gets
 * 1/2/3 for the route that worked (0 = all failed).  Every attempt
 * is preceded by a flushed marker and followed by its outcome. */
static void *try_map(const char *tag, U32 phys, U32 len, int *method)
{
    void *va;
    char buf[160]; int p;

    *method = 0;
    resolve_all();

    /* M1: MmMapIoSpace */
    p = 0; p = jz_app_str(buf, p, "step: "); p = jz_app_str(buf, p, tag);
    p = jz_app_str(buf, p, " map via MmMapIoSpace"); buf[p++] = '\n'; buf[p] = 0;
    jz_raw(buf);
    if (pMmMapIoSpace) {
        va = pMmMapIoSpace((unsigned long long)phys, len, 0 /*uncached*/);
        jz_kv_hex("M1_result=", (U32)va);
        if (va) { *method = 1; return va; }
    } else {
        jz_raw("M1_result=NOT_EXPORTED\n");
    }

    /* M2: VirtualAlloc + VirtualCopy(PAGE_PHYSICAL) */
    p = 0; p = jz_app_str(buf, p, "step: "); p = jz_app_str(buf, p, tag);
    p = jz_app_str(buf, p, " map via VirtualAlloc+VirtualCopy"); buf[p++] = '\n'; buf[p] = 0;
    jz_raw(buf);
    va = VirtualAlloc(0, len, MEM_RESERVE_FLAG, PAGE_NOACCESS_V);
    jz_kv_hex("M2_valloc=", (U32)va);
    if (va) {
        int ok = VirtualCopy(va, (void *)(phys >> 8), len,
                             PAGE_READWRITE_V | PAGE_NOCACHE_V | PAGE_PHYSICAL_V);
        jz_kv_dec("M2_vcopy_ok=", ok);
        if (ok) { *method = 2; return va; }
        jz_kv_hex("M2_gle=", GetLastError());
        VirtualFree(va, 0, MEM_RELEASE_FLAG);
    } else {
        jz_kv_hex("M2_gle=", GetLastError());
    }

    /* M3: SharpLib EdMmMapIoSpace (VMCopy IOCTL route) */
    p = 0; p = jz_app_str(buf, p, "step: "); p = jz_app_str(buf, p, tag);
    p = jz_app_str(buf, p, " map via SharpLib.EdMmMapIoSpace"); buf[p++] = '\n'; buf[p] = 0;
    jz_raw(buf);
    if (pEdMmMapIoSpace) {
        va = pEdMmMapIoSpace(phys, len, 0 /*uncached*/);
        jz_kv_hex("M3_result=", (U32)va);
        if (va) { *method = 3; return va; }
    } else {
        jz_raw("M3_result=NOT_EXPORTED\n");
    }

    jz_raw("map=ALL_FAILED\n");
    return 0;
}

static void do_unmap(void *va, U32 len, int method)
{
    if (!va) return;
    if (method == 1 && pMmUnmapIoSpace) pMmUnmapIoSpace(va, len);
    else if (method == 2) VirtualFree(va, 0, MEM_RELEASE_FLAG);
    /* method 3: EdMmUnmapIoSpace's signature is not verified;
     * the mapping dies with the process instead. */
}

static U32 rd32(void *base, U32 off)
{
    return *(volatile U32 *)((char *)base + off);
}

static void log_reg(const char *name, void *base, U32 off)
{
    char buf[160]; int p = 0;
    /* marker first: a faulting read still names its register */
    p = jz_app_str(buf, p, "step: read ");
    p = jz_app_str(buf, p, name);
    buf[p++] = '\n'; buf[p] = 0;
    jz_raw(buf);
    jz_kv_hex(name, rd32(base, off));
}

/* ---- target 1: DCP, phys 0x80028000, read-only ---- */
static void probe_dcp(void)
{
    int method; void *va;
    jz_raw("== TARGET DCP phys=0x80028000 len=0x1000 (READ ONLY)\n");
    va = try_map("DCP", 0x80028000u, 0x1000u, &method);
    jz_kv_dec("DCP_method=", method);
    jz_kv_hex("DCP_va=", (U32)va);
    if (!va) return;
    log_reg("DCP_CTRL=", va, 0x000);
    log_reg("DCP_STAT=", va, 0x010);
    log_reg("DCP_CAPABILITY0=", va, 0x030);
    log_reg("DCP_CAPABILITY1=", va, 0x040);
    do_unmap(va, 0x1000u, method);
    jz_raw("DCP done\n");
}

/* ---- target 2: PXP, phys 0x8002A000, read-only ---- */
static void probe_pxp(void)
{
    int method; void *va;
    jz_raw("== TARGET PXP phys=0x8002A000 len=0x1000 (READ ONLY)\n");
    va = try_map("PXP", 0x8002A000u, 0x1000u, &method);
    jz_kv_dec("PXP_method=", method);
    jz_kv_hex("PXP_va=", (U32)va);
    if (!va) return;
    log_reg("PXP_CTRL=", va, 0x000);
    /* VERSION sits at the tail of the register block in the
     * i.MX28 PXP map (offset 0x0F0); labelled as candidate. */
    log_reg("PXP_VERSION_cand_0x0F0=", va, 0x0F0);
    do_unmap(va, 0x1000u, method);
    jz_raw("PXP done\n");
}

/* ---- target 3: OCRAM, phys 0x00000000, 128 KiB.
 * Reads anywhere; the ONLY write is the reversible test on the
 * last 64 bytes: save -> pattern -> verify -> restore -> verify. */
static void probe_ocram(void)
{
    int method; void *va; int i, ok;
    volatile U32 *tail;
    U32 saved[16], back;
    jz_raw("== TARGET OCRAM phys=0x00000000 len=0x20000\n");
    va = try_map("OCRAM", 0x00000000u, 0x20000u, &method);
    jz_kv_dec("OCRAM_method=", method);
    jz_kv_hex("OCRAM_va=", (U32)va);
    if (!va) return;

    log_reg("OCRAM_first_word=", va, 0x00000);
    log_reg("OCRAM_word_at_0x10000=", va, 0x10000);

    tail = (volatile U32 *)((char *)va + 0x20000 - 64);
    jz_step("OCRAM tail: save original 16 words");
    for (i = 0; i < 16; i++) saved[i] = tail[i];
    jz_kv_hex("OCRAM_tail_orig0=", saved[0]);
    jz_kv_hex("OCRAM_tail_orig15=", saved[15]);

    jz_step("OCRAM tail: WRITE test pattern (only write in this probe)");
    for (i = 0; i < 16; i++) tail[i] = 0xD00D0000u | (U32)i;

    jz_step("OCRAM tail: read back pattern");
    ok = 1;
    for (i = 0; i < 16; i++) {
        back = tail[i];
        if (back != (0xD00D0000u | (U32)i)) {
            ok = 0;
            jz_kv_hex("OCRAM_mismatch_word=", (U32)i);
            jz_kv_hex("OCRAM_mismatch_val=", back);
        }
    }
    jz_kv_dec("OCRAM_write_test_ok=", ok);

    jz_step("OCRAM tail: RESTORE original values");
    for (i = 0; i < 16; i++) tail[i] = saved[i];

    jz_step("OCRAM tail: verify restore");
    ok = 1;
    for (i = 0; i < 16; i++) if (tail[i] != saved[i]) ok = 0;
    jz_kv_dec("OCRAM_restore_ok=", ok);

    do_unmap(va, 0x20000u, method);
    jz_raw("OCRAM done\n");
}

static const W16 RESULTPATH[] = L"\\Storage Card\\dcpprobe.txt";
static const W16 RESULTFALLBACK[] = L"\\dcpprobe.txt";

int ce_entry(void)
{
    jz_open(RESULTPATH, RESULTFALLBACK);
    jz_raw("DCPPROBE START (DCP/PXP/OCRAM physical map feasibility)\n");
    probe_dcp();
    probe_pxp();
    probe_ocram();
    jz_raw("DCPPROBE DONE\n");
    jz_close();
    ExitThread(0);
    return 0;
}
