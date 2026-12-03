/* probe_b.c - Jazelle probe B: can user mode write JMCR?
 *
 * The pivotal unknown from the feasibility report (section 4.3,
 * updated by section 9): with JOSCR.CD=0 the architecture says a
 * user-mode EJVM may WRITE the configuration registers (JMCR, JPR)
 * but may NOT READ them back - reading any configuration register
 * other than JIDR raises an Undefined Instruction exception
 * (Cortex-A9 TRM, JOSCR description; Cortex-A8 TRM summarises JMCR
 * as "write-only in User mode").  The only remaining unknown is
 * whether WinCE 6 on this device has written CD=1.
 *
 * ORDER MATTERS (revised 2026-11-28, report section 9.6): the
 * original version of this probe read JMCR first, which under the
 * rule above can kill the process BEFORE the write - the actual
 * question - is ever attempted.  The sequence is now:
 *   1. read JIDR (sanity, same as probe A; JIDR is user-readable)
 *   2. write JMCR = 1 (JE=1)  <- THE question.  If this returns,
 *      user-mode configuration write works on this device.
 *   3. write JMCR = 0 (restore to the reset value JE=0; the
 *      initial value cannot be relied on because step "read the
 *      initial value" may fault, so restore to reset, not to a
 *      previously read value)
 *   4. REFERENCE ONLY, deliberately last, each behind its own
 *      flushed marker: try reading JMCR, then JOSCR.  Either may
 *      fault and kill the process; by then the verdict of step 2
 *      is already in the file.  If the JMCR read does succeed, the
 *      returned value is recorded (post-restore it should read
 *      JE=0, which also confirms the restore write took effect).
 *
 * Every step is preceded by a flushed "step:" marker, so if any
 * access faults and WinCE kills the process, the file names the
 * exact access that is not permitted.
 *
 * Result file: \Storage Card\jzprobe_b.txt
 */
#include "jz_log.h"

extern U32 jz_read_jidr(void);
extern U32 jz_read_jmcr(void);
extern void jz_write_jmcr(U32);
extern U32 jz_read_joscr(void);

static const W16 RESULTPATH[] = L"\\Storage Card\\jzprobe_b.txt";
static const W16 RESULTFALLBACK[] = L"\\jzprobe_b.txt";

int ce_entry(void)
{
    U32 jidr, jmcr_ref, joscr;

    jz_open(RESULTPATH, RESULTFALLBACK);
    jz_raw("JZPROBE B START (JMCR write test, write-first order)\n");

    /* 1. JIDR: user-readable even with CD=0. */
    jz_step("read JIDR (MRC p14,7,c0)");
    jidr = jz_read_jidr();
    jz_kv_hex("JIDR=", jidr);

    /* 2. THE question: write JMCR = 1 (JE=1).  Returning at all is
     *    the answer; there is no readback at this point because a
     *    user-mode read is expected to fault (see header). */
    jz_step("write JMCR=1 (JE=1) (MCR p14,7,c2)");
    jz_write_jmcr(1);
    jz_raw("JMCR write returned (no fault)\n");
    jz_raw("VERDICT: user-mode JMCR write works\n");

    /* 3. Restore to the reset value (JE=0).  Do NOT restore a
     *    previously read value: reading the initial value may
     *    fault in user mode, so it was never read. */
    jz_step("write JMCR=0 (restore to reset value JE=0)");
    jz_write_jmcr(0);
    jz_raw("JMCR restore write returned (no fault)\n");

    /* 4. Reference reads - may fault; everything above is already
     *    flushed to the file, so a fault here loses nothing. */
    jz_step("REFERENCE read JMCR (MRC p14,7,c2) - may fault, informational only");
    jmcr_ref = jz_read_jmcr();
    jz_kv_hex("JMCR_reference_read=", jmcr_ref);
    if (jmcr_ref & 1)
        jz_raw("NOTE: JMCR readable and JE still set - restore write did not take effect?\n");
    else
        jz_raw("NOTE: JMCR readable, JE=0 (restore confirmed)\n");

    jz_step("REFERENCE read JOSCR (MRC p14,7,c1) - may fault, informational only");
    joscr = jz_read_joscr();
    jz_kv_hex("JOSCR=", joscr);

    jz_raw("JZPROBE B DONE\n");
    jz_close();
    ExitThread(0);
    return 0;
}
