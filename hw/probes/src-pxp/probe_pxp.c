/* probe_pxp.c - PXP (i.MX28 Pixel Pipeline) register dump probe #1.
 *
 * Campaign PXP phase 1: READ-ONLY full dump of the PXP register
 * block (phys 0x8002A000, offsets 0x000-0x2FC) to settle the
 * register map and the VERSION register offset on this unit.
 * NO writes to PXP registers, no job execution in this probe.
 *
 * Mapping routes are the same three as DCP probe #1 (probe_dcp.c),
 * tried in the same order and logged the same way:
 *   M1  coredll MmMapIoSpace (runtime-resolved; expected NOT_EXPORTED)
 *   M2  VirtualAlloc + VirtualCopy(PAGE_PHYSICAL)
 *   M3  SharpLib.dll EdMmMapIoSpace (VMCopy IOCTL 0x80002007) -
 *       the route already proven on this device for DCP/PXP/OCRAM.
 *
 * Every 0x40-byte block is preceded by a flushed "step:" marker so
 * a faulting read still shows exactly where the dump stopped.
 *
 * Result file: \Storage Card\pxpprobe1.txt (fallback: \pxpprobe1.txt)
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
 * 1/2/3 for the route that worked (0 = all failed). */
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
    /* method 3: mapping dies with the process (same as DCP probes). */
}

static U32 rd32(void *base, U32 off)
{
    return *(volatile U32 *)((char *)base + off);
}

/* "PXPREG_0xNNN=0x........\n" */
static void log_word(void *base, U32 off)
{
    char buf[160]; int p = 0;
    p = jz_app_str(buf, p, "PXPREG_");
    p = jz_app_hex(buf, p, off);
    buf[p++] = '='; buf[p] = 0;
    jz_kv_hex(buf, rd32(base, off));
}

#define PXP_PHYS   0x8002A000u
#define DUMP_END   0x2FCu   /* last offset dumped (inclusive) */

static void probe_pxp(void)
{
    int method; void *va; U32 off;
    jz_raw("== TARGET PXP phys=0x8002A000 len=0x1000 (READ ONLY, dump 0x000-0x2FC)\n");
    va = try_map("PXP", PXP_PHYS, 0x1000u, &method);
    jz_kv_dec("PXP_method=", method);
    jz_kv_hex("PXP_va=", (U32)va);
    if (!va) { jz_raw("PXP dump SKIPPED (no mapping)\n"); return; }

    for (off = 0; off <= DUMP_END; off += 4) {
        if ((off & 0x3Fu) == 0) {
            char buf[160]; int p = 0;
            p = jz_app_str(buf, p, "step: dump block at offset ");
            p = jz_app_hex(buf, p, off);
            buf[p++] = '\n'; buf[p] = 0;
            jz_raw(buf);
        }
        log_word(va, off);
    }

    /* Named highlights for continuity with DCP probe #1 and for the
     * version-candidate analysis.  All are re-reads of words already
     * in the dump above; they exist so the result file can be read
     * without cross-referencing the raw dump. */
    jz_step("named highlights");
    jz_kv_hex("PXP_CTRL=", rd32(va, 0x000));
    jz_kv_hex("PXP_STAT=", rd32(va, 0x010));
    jz_kv_hex("PXP_PS_PITCH_or_VERSION_cand_0x0F0=", rd32(va, 0x0F0));
    /* Stability re-read: CTRL/STAT again after the full dump. */
    jz_kv_hex("PXP_CTRL_reread=", rd32(va, 0x000));
    jz_kv_hex("PXP_STAT_reread=", rd32(va, 0x010));

    do_unmap(va, 0x1000u, method);
    jz_raw("PXP dump done\n");
}

static const W16 RESULTPATH[] = L"\\Storage Card\\pxpprobe1.txt";
static const W16 RESULTFALLBACK[] = L"\\pxpprobe1.txt";

int ce_entry(void)
{
    jz_open(RESULTPATH, RESULTFALLBACK);
    jz_raw("PXPPROBE1 START (PXP register dump, read only)\n");
    probe_pxp();
    jz_raw("PXPPROBE1 DONE\n");
    jz_close();
    ExitThread(0);
    return 0;
}
