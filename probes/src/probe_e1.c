/* probe_e1.c - Jazelle probe E1: battery for the questions probe
 * D/D2 left open (report section 15), low-risk group.
 *
 * Contents (see gen_tests_e.py for the full design):
 * - lrem#zero: the last unmeasured division-by-zero case.
 * - division overflow battery (MIN_VALUE / -1, int and long).
 * - bxj#je0: BXJ with JE=0 for one test - direct probe of the
 *   +0x40C dedicated slot ("Jazelle disabled").
 * - r8 battery: sentinel / fake-constant-pool variants; the E
 *   engine (jz_sweep_e.s) records r8/r9/r11/r12 at handler entry,
 *   so the result file shows whether the hardware wrote r8.
 * - dedicated-entry trigger candidates around arrays (null
 *   stores, aastore variants, non-array reference, negative
 *   length), all pointing into the hardened bigbuf or at small
 *   committed fake objects - no wild pointers.
 * - athrow LAST: the only test whose fake object the hardware
 *   might try to interpret.  All earlier results are already
 *   flushed, so even a hang loses nothing.
 *
 * Safety discipline (real-device proven, see report sections
 * 11/12): configuration registers are NEVER read except JIDR.
 * JMCR and JPR are written only.  JOSCR is never touched.  All
 * bytecode, stack, locals and fake objects live in committed
 * memory (this image's .bss/.data).  If any test wedges or
 * reboots the device, the last ">>" marker line in the file
 * names the bytecode that was being tried.
 *
 * Result file: \Storage Card\jzprobe_e1.txt
 *   >> idx=<i> op=<hex> <name>                    (marker, pre-exec)
 *   T idx=<i> op=<hex> <name> path=<p> eoff=<o> ebyte=<hex|->
 *     lroff=<n> cfg=<n> r5l=<hex> spoff=<n>
 *     R0=<hex> R1=<hex> R2=<hex> R3=<hex>
 *     R8=<hex> R9=<hex> R11=<hex> R12=<hex>
 *     S0=<hex> ... S7=<hex>
 *     L0=<hex> ... L3=<hex> chk=<hex|->
 * R8/R9/R11/R12 are the values at handler entry (probe E
 * addition).  R8 compares against the value the driver loaded
 * (0, sentinel 0xA5A5A5A5, or the fake constant pool address,
 * selected by the test's flags); R12 normally reads back as the
 * engine's ARM fallback target - see jz_sweep_e.h.
 */
#include "jz_log.h"
#include "jz_sweep_e.h"

extern U32 jz_read_jidr(void);
extern void jz_write_jmcr(U32);
extern void jz_write_jpr(U32);
extern int sweep_exec(unsigned int *table, sweep_diag *diag,
                      const unsigned char *code, sweep_setup *setup);

/* ---- fake heap objects (committed memory; layout per JPR=0x1200:
 * word0 = class dummy, word1 = length, word2.. = elements) ---- */
static unsigned int fake_obj1[4] = {0xC1A55001, 0x11111111, 0x22222222, 0x33333333};
static unsigned int fake_obj2[4] = {0xC1A55002, 0x44444444, 0x55555555, 0x66666666};
static unsigned int fake_obj3[4] = {0xC1A55003, 0x77777777, 0x88888888, 0x99999999};

/* ---- hardened fake arrays (same design as D2b).  One 32 KiB
 * committed buffer (.bss) backs every fake array, so that no
 * plausible JPR misinterpretation can produce a wild pointer:
 * - word k holds 0x100+k everywhere.  Any word the hardware may
 *   read as a length is then a moderate length (>= 0x100), in
 *   bounds for the indices used (0..7), and any word read as
 *   element data is a known pattern value.
 * - each array anchor word holds the anchor's own address, so a
 *   handle-style dereference lands back on the same anchor (a
 *   fixed point, safe for any number of dereference levels).
 * Anchors are 640 words apart, >= 1024 words from either end. ---- */
static unsigned int bigbuf[8192];
#define fake_iarray (bigbuf + 1024)
#define fake_larray (bigbuf + 1664)
#define fake_farray (bigbuf + 2304)
#define fake_darray (bigbuf + 2944)
#define fake_aarray (bigbuf + 3584)
#define fake_barray (bigbuf + 4224)
#define fake_carray (bigbuf + 4864)
#define fake_sarray (bigbuf + 5504)

/* ---- negative-length array: length word (word1) = 0xFFFFFFFF.
 * word0 is the array's own address (handle fixed point, as for
 * the bigbuf anchors).  Elements are small known values; whether
 * the hardware treats the length as signed (-1: every index is
 * out of bounds) or unsigned (huge: index 0 is in bounds), all
 * reads stay inside this committed array. ---- */
static unsigned int negarr[8];

static unsigned int fake_cp[4];

static void reset_fakes(void)
{
    int k;
    for (k = 0; k < 8192; k++) bigbuf[k] = 0x100 + (unsigned int)k;
    fake_iarray[0] = (unsigned int)fake_iarray;
    fake_larray[0] = (unsigned int)fake_larray;
    fake_farray[0] = (unsigned int)fake_farray;
    fake_darray[0] = (unsigned int)fake_darray;
    fake_aarray[0] = (unsigned int)fake_aarray;
    fake_barray[0] = (unsigned int)fake_barray;
    fake_carray[0] = (unsigned int)fake_carray;
    fake_sarray[0] = (unsigned int)fake_sarray;
    negarr[0] = (unsigned int)negarr;
    negarr[1] = 0xFFFFFFFF;
    negarr[2] = 111; negarr[3] = 222; negarr[4] = 333; negarr[5] = 444;
    negarr[6] = 0; negarr[7] = 0;
    fake_cp[0] = 0; fake_cp[1] = 0x12345678;
    fake_cp[2] = 0x9ABCDEF0; fake_cp[3] = 0;
}

#include "tests_e1.h"

/* 8 KiB so the 1024-aligned handler table can be carved out. */
static unsigned char tbl_raw[8192];
static sweep_diag diag;
static sweep_setup setup;
static unsigned char code_raw[128];

/* ---- line formatting (uses jz_log.h helpers) ---- */
static char line[1200];
static int lp;
static void ls(const char *s) { lp = jz_app_str(line, lp, s); }
static void lx(const char *tag, U32 v) { ls(tag); lp = jz_app_hex(line, lp, v); }
static void ld(const char *tag, int v) { ls(tag); lp = jz_app_dec(line, lp, v); }
static void lword(char kind, int idx, U32 v)
{
    char tag[4]; tag[0] = ' '; tag[1] = kind;
    tag[2] = (char)('0' + idx); tag[3] = 0;
    lx(tag, v);
    {
        int end = lp;
        int i;
        for (i = end; i > end - 10; i--) line[i] = line[i - 1];
        line[end - 10] = '=';
        lp = end + 1;
        line[lp] = 0;
    }
}
static void lflush(void) { line[lp++] = '\n'; line[lp] = 0; jz_raw(line); lp = 0; }

static const W16 RESULTPATH[] = L"\\Storage Card\\jzprobe_e1.txt";
static const W16 RESULTFALLBACK[] = L"\\jzprobe_e1.txt";

int ce_entry(void)
{
    U32 jidr;
    unsigned int *table;
    unsigned char *code;
    int i, t;
    int hist[12];

    for (i = 0; i < 12; i++) hist[i] = 0;

    jz_open(RESULTPATH, RESULTFALLBACK);
    jz_raw("JZPROBE E1 START (unknowns battery: dedicated entries, r8, lrem#zero)\n");

    jz_step("read JIDR (MRC p14,7,c0)");
    jidr = jz_read_jidr();
    jz_kv_hex("JIDR=", jidr);

    /* Configuration: WRITE ONLY.  JPR first (Avian layout 0x1200),
     * then JMCR=0x20000001 (JE=1, AP=1: direct pointers, the
     * section 8.5 value).  JOSCR is never touched; CV is established
     * by the config-invalid lazy-init path on the first BXJ. */
    jz_step("write JPR=0x1200 (MCR p14,7,c3)");
    jz_write_jpr(0x1200);
    jz_raw("JPR write returned (no fault)\n");
    jz_step("write JMCR=0x20000001 (JE=1,AP=1) (MCR p14,7,c2)");
    jz_write_jmcr(0x20000001);
    jz_raw("JMCR write returned (no fault)\n");

    table = (unsigned int *)(((unsigned int)tbl_raw + 1023) & ~1023u);
    code = (unsigned char *)(((unsigned int)code_raw + 3) & ~3u);
    jz_kv_hex("handler_table=", (U32)table);
    jz_kv_hex("bigbuf=", (U32)bigbuf);
    jz_kv_hex("fake_iarray=", (U32)fake_iarray);
    jz_kv_hex("fake_aarray=", (U32)fake_aarray);
    jz_kv_hex("negarr=", (U32)negarr);
    jz_kv_hex("fake_cp=", (U32)fake_cp);
    lp = 0; ld("tests=", NUM_TESTS); lflush();

    for (t = 0; t < NUM_TESTS; t++) {
        const dtest *dt = &TESTS[t];
        int clen = dt->clen;
        int path, eoff, ebyte;
        int j;

        reset_fakes();
        for (j = 0; j < clen; j++) code[j] = dt->code[j];
        if (!(dt->flags & D_FULLSEQ)) code[clen++] = 0xAC; /* ireturn */

        setup.nmem = dt->nstk;
        for (j = 0; j < 8; j++) setup.memstack[j] = (j < dt->nstk) ? dt->stk[j] : 0;
        for (j = 0; j < 8; j++) setup.locals[j] = (j < 4) ? dt->loc[j] : 0;
        if (dt->flags & D_R8CP) setup.r8val = (U32)fake_cp;
        else if (dt->flags & D_R8SENT) setup.r8val = 0xA5A5A5A5;
        else setup.r8val = 0;

        /* Marker BEFORE the risky operation; jz_raw flushes.
         * If the device dies inside this test, this marker is
         * the last line and it names the bytecode. */
        lp = 0;
        ls(">>"); ld(" idx=", t); lx(" op=", dt->op); ls(" "); ls(dt->name);
        lflush();

        if (dt->flags & D_JE0) {
            /* bxj#je0: JE=0 for this test only.  Both writes are
             * marker-flushed first, like every risky step. */
            jz_step("write JMCR=0 (JE=0) for bxj#je0");
            jz_write_jmcr(0);
            jz_raw("JMCR=0 write returned (no fault)\n");
        }

        path = sweep_exec(table, &diag, code, &setup);

        if (dt->flags & D_JE0) {
            jz_step("restore JMCR=0x20000001 after bxj#je0");
            jz_write_jmcr(0x20000001);
            jz_raw("JMCR restore write returned (no fault)\n");
        }

        if (path >= 0 && path < 12) hist[path]++;
        eoff = (int)(diag.packed >> 8);
        ebyte = -1;
        if (path == 3 && diag.entry_lr >= (U32)code &&
            diag.entry_lr < (U32)code + 64)
            ebyte = *(const unsigned char *)diag.entry_lr;

        lp = 0;
        ls("T"); ld(" idx=", t); lx(" op=", dt->op); ls(" "); ls(dt->name);
        ld(" path=", path);
        ld(" eoff=", eoff);
        if (ebyte >= 0) lx(" ebyte=", (U32)ebyte); else ls(" ebyte=-");
        ld(" lroff=", (int)(diag.entry_lr - (U32)code));
        ld(" cfg=", (int)diag.cfginv_count);
        lx(" r5l=", diag.entry_r5 & 0x3FF);
        ld(" spoff=", (int)diag.sp_off);
        lx(" R0=", diag.entry_r0); lx(" R1=", diag.entry_r1);
        lx(" R2=", diag.entry_r2); lx(" R3=", diag.entry_r3);
        lx(" R8=", diag.entry_r8); lx(" R9=", diag.entry_r9);
        lx(" R11=", diag.entry_r11); lx(" R12=", diag.entry_r12);
        for (j = 0; j < 8; j++) lword('S', j, diag.stw[j]);
        for (j = 0; j < 4; j++) lword('L', j, diag.loc[j]);
        if (dt->chk) lx(" chk=", *dt->chk); else ls(" chk=-");
        lflush();
    }

    lp = 0; ls("HIST paths1-11:");
    for (i = 1; i < 12; i++) ld(" ", hist[i]);
    lflush();

    jz_step("restore JMCR=0 (JE=0)");
    jz_write_jmcr(0);
    jz_raw("JMCR restored\n");
    jz_step("restore JPR=0");
    jz_write_jpr(0);
    jz_raw("JPR restored\n");

    jz_raw("JZPROBE E1 DONE\n");
    jz_close();
    ExitThread(0);
    return 0;
}
