/* probe_c.c - Jazelle probe C: actually execute bytecodes via BXJ.
 *
 * Same shape as the Hackspire ARM926EJ-S worked example: a handler
 * table is installed, JMCR.JE is set, and BXJ is aimed at the
 * sequence iconst_2, iconst_2, iadd, ireturn (expected result 4).
 * ireturn is not executed by the hardware; its handler entry takes
 * the value off the (flushed) stack in memory, which is how the
 * result comes back.
 *
 * Deliberate design choices:
 * - JOSCR is NOT written before BXJ.  JOSCR is documented as
 *   privileged; if user mode cannot write it, CV stays 0 and the
 *   first BXJ lands in the configuration-invalid handler (+0x410),
 *   which auto-sets CV=1 - the architecture's own lazy-init path.
 *   The handler retries the BXJ once and counts its entries, so
 *   the result file distinguishes "ran directly" (cfginv=0) from
 *   "ran via config-invalid retry" (cfginv=1).
 * - The JOSCR write is attempted only AFTER the execution result
 *   is safely in the file, as a pure information step.
 * - JMCR is restored to 0 at the end (JE=0: BXJ degrades to BX
 *   for everyone, the reset state).
 *
 * Result file: \Storage Card\jzprobe_c.txt
 *   path=1, result=4  -> hardware bytecode execution confirmed
 *   path=2            -> BXJ fell back to ARM (Jazelle not entered)
 *   path=3/5/6        -> a handler was reached; see fault_lr/byte
 *   file ends after a "step:" line -> that access faulted
 */
#include "jz_log.h"
#include "jz_diag.h"

extern U32 jz_read_jidr(void);
extern U32 jz_read_jmcr(void);
extern void jz_write_jmcr(U32);
extern void jz_write_joscr(U32);
extern int jazelle_exec(unsigned int *table, jz_diag *diag);

/* 8 KiB so the 1024-aligned table can be carved out at runtime
 * regardless of the section alignment pelink gives .bss. */
static unsigned char jz_area_raw[8192];
static jz_diag diag;

static const W16 RESULTPATH[] = L"\\Storage Card\\jzprobe_c.txt";
static const W16 RESULTFALLBACK[] = L"\\jzprobe_c.txt";

int ce_entry(void)
{
    U32 jidr;
    unsigned int *table;
    unsigned int raw_addr;
    int path;

    jz_open(RESULTPATH, RESULTFALLBACK);
    jz_raw("JZPROBE C START (BXJ execution test)\n");

    jz_step("read JIDR (MRC p14,7,c0)");
    jidr = jz_read_jidr();
    jz_kv_hex("JIDR=", jidr);

    raw_addr = (unsigned int)jz_area_raw;
    table = (unsigned int *)((raw_addr + 1023) & ~1023u);
    jz_kv_hex("handler_table=", (U32)table);

    jz_step("write JMCR=1 (JE=1) (MCR p14,7,c2)");
    jz_write_jmcr(1);
    jz_raw("JMCR write returned (no fault)\n");

    /* v2 (2026-11-30, real-device finding): do NOT read JMCR here.
     * The v1 build read JMCR back at exactly this point, and on the
     * real device that user-mode read (MRC p14,7,c2) reboots the
     * whole device - probe C v1 never reached BXJ (its result file
     * ends after "JMCR write returned", with a 28-byte NUL hole the
     * exact length of the lost "step: read JMCR after write" line).
     * Architecture (report section 9.4) already said configuration
     * registers other than JIDR are write-only in user mode; on
     * this WinCE build the undefined-instruction exception escalates
     * to a device reboot instead of just killing the process.
     * JMCR state is therefore kept as a memory shadow (=1) only. */

    jz_step("BXJ exec iconst_2,iconst_2,iadd,ireturn");
    path = jazelle_exec(table, &diag);
    jz_kv_dec("path=", path);
    jz_kv_dec("cfginv_count=", (int)diag.cfginv_count);
    jz_kv_hex("result=", diag.result);
    jz_kv_hex("fault_lr=", diag.fault_lr);
    jz_kv_hex("unhandled_byte=", diag.unhandled_byte);
    if (path == 1 && diag.result == 4)
        jz_raw("VERDICT: hardware bytecode execution CONFIRMED (2+2=4 via ireturn handler)\n");
    else if (path == 1)
        jz_raw("VERDICT: reached ireturn handler but result is not 4 - see values above\n");
    else if (path == 2)
        jz_raw("VERDICT: BXJ fell back to ARM - Jazelle state was not entered\n");
    else
        jz_raw("VERDICT: execution stopped in a handler - see path/fault values above\n");

    /* v2: the v1 informational JOSCR write after the verdict is
     * removed. JOSCR is privileged; on this device a faulting CP14
     * access reboots the whole device, so an informational step
     * after the verdict would reboot the device for no gain. */

    jz_step("restore JMCR=0 (JE=0)");
    jz_write_jmcr(0);
    jz_raw("JMCR restored\n");

    jz_raw("JZPROBE C DONE\n");
    jz_close();
    ExitThread(0);
    return 0;
}
