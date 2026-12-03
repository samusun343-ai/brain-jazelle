/* probe_a.c - Jazelle probe A: JIDR read only.
 *
 * The single question: does this i.MX28 silicon carry a real
 * (non-trivial) Jazelle DBX, and can user mode read JIDR at all?
 *   MRC p14, 7, r0, c0, c0, 0
 * JIDR fields (ARM ARM): [31:28] architecture (6 = ARMv5TEJ),
 * [27:20] implementor (0x41 = ARM), [19:12] subarchitecture
 * (0 = Jazelle V1), [11:0] subarchitecture-defined (926 reads 4).
 * A trivial implementation reads implementor/subarchitecture as 0.
 *
 * If the MRC raises an undefined-instruction exception, WinCE kills
 * the process; the result file then ends right after the
 * "step: read JIDR" marker, which is itself the answer
 * (user-mode CP14 read not permitted / no Jazelle).
 *
 * Result file: \Storage Card\jzprobe_a.txt
 */
#include "jz_log.h"

extern U32 jz_read_jidr(void);

static const W16 RESULTPATH[] = L"\\Storage Card\\jzprobe_a.txt";
static const W16 RESULTFALLBACK[] = L"\\jzprobe_a.txt";

int ce_entry(void)
{
    U32 jidr, arch, impl, subarch, subdef;

    jz_open(RESULTPATH, RESULTFALLBACK);
    jz_raw("JZPROBE A START (JIDR read)\n");

    jz_step("read JIDR (MRC p14,7,c0)");
    jidr = jz_read_jidr();
    jz_kv_hex("JIDR=", jidr);

    arch = (jidr >> 28) & 0xF;
    impl = (jidr >> 20) & 0xFF;
    subarch = (jidr >> 12) & 0xFF;
    subdef = jidr & 0xFFF;
    jz_kv_dec("arch=", (int)arch);
    jz_kv_hex("implementor=", impl);
    jz_kv_dec("subarch=", (int)subarch);
    jz_kv_hex("subarch_defined=", subdef);

    if (impl == 0x41 && subarch == 0)
        jz_raw("VERDICT: Jazelle V1 present, non-trivial (implementor=ARM)\n");
    else if (jidr == 0 || (impl == 0 && subarch == 0))
        jz_raw("VERDICT: trivial or absent (implementor/subarch read as 0)\n");
    else
        jz_raw("VERDICT: unexpected JIDR fields - see raw value above\n");

    jz_raw("JZPROBE A DONE\n");
    jz_close();
    ExitThread(0);
    return 0;
}
