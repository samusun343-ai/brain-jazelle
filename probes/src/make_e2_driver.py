#!/usr/bin/env python3
"""make_e2_driver.py - derive probe_e2.c from probe_e1.c.

Every replacement is asserted, so a silent no-op transform is
impossible.  Design differences vs E1 (see reports/
jazelle-probe-e.md):
- JMCR is written as 0x60000001 (JE=1, AP=1, FP=1): the FP bit
  (JMCR bit30, report section 9.1) is the single variable under
  test.  The bxj#je0 restore inside the loop (unused by E2's
  test set) is adjusted to the same base value for consistency.
- Test set is tests_e2.h (FP battery), result file is
  jzprobe_e2.txt, banner/DONE strings say E2.
"""
import os

HERE = os.path.dirname(os.path.abspath(__file__))
src = open(os.path.join(HERE, "probe_e1.c")).read()


def rep(s, old, new, n=1):
    assert s.count(old) == n, (old[:60], s.count(old))
    return s.replace(old, new)


E2_HEADER = """/* probe_e2.c - Jazelle probe E2: FP-bit battery.
 *
 * Probe D measured all FP arithmetic / FP conversions / FP
 * comparisons as handler-routed under JMCR FP=0 (bit30, report
 * sections 9.1 and 15.5).  E2 repeats exactly those bytecodes
 * with FP=1 (JMCR=0x60000001; JE=1 and AP=1 unchanged), plus
 * controls (nop, iadd, fneg - the latter was hardware-executed
 * even at FP=0).  This core (ARM926EJ-S in the i.MX28) has no
 * VFP, and the published hardware count for this core (138,
 * report section 9.7) is the no-FP-option figure, so FP=1 may
 * change nothing; if any FP bytecode turns hardware-executed,
 * path=1 shows it.
 *
 * E2 is a SEPARATE package from E1 on purpose: with FP=1 the
 * hardware might attempt FP execution paths that misbehave on
 * a VFP-less core (undefined-instruction behaviour inside
 * Jazelle state is unmeasured).  Run E2 only after E1's result
 * file has been collected.  The first three tests are controls,
 * so if FP=1 breaks BXJ itself, the file shows it immediately.
 *
 * Safety discipline is identical to E1/D2: configuration
 * registers are NEVER read except JIDR; JMCR and JPR are
 * written only; JOSCR is never touched; every test is preceded
 * by a flushed ">>" marker naming the bytecode, so a hang or
 * reboot leaves the culprit named in the file.
 *
 * Result file: \\Storage Card\\jzprobe_e2.txt
 * (line format identical to probe E1 - see probe_e1.c)
 */
"""

head, sep, tail = src.partition('#include "jz_log.h"')
assert sep and "probe_e1.c" in head
s = E2_HEADER + sep + tail

s = rep(s, '#include "tests_e1.h"', '#include "tests_e2.h"')
s = rep(s, 'static const W16 RESULTPATH[] = L"\\\\Storage Card\\\\jzprobe_e1.txt";',
        'static const W16 RESULTPATH[] = L"\\\\Storage Card\\\\jzprobe_e2.txt";')
s = rep(s, 'static const W16 RESULTFALLBACK[] = L"\\\\jzprobe_e1.txt";',
        'static const W16 RESULTFALLBACK[] = L"\\\\jzprobe_e2.txt";')
s = rep(s, 'jz_raw("JZPROBE E1 START (unknowns battery: dedicated entries, r8, lrem#zero)\\n");',
        'jz_raw("JZPROBE E2 START (FP bit=1 battery)\\n");')
s = rep(s, 'jz_raw("JZPROBE E1 DONE\\n");', 'jz_raw("JZPROBE E2 DONE\\n");')
s = rep(s, "     * then JMCR=0x20000001 (JE=1, AP=1: direct pointers, the\n"
           "     * section 8.5 value).  JOSCR is never touched; CV is established",
        "     * then JMCR=0x60000001 (JE=1, AP=1: direct pointers, the\n"
        "     * section 8.5 value; FP=1: bit30, the variable under test\n"
        "     * in E2).  JOSCR is never touched; CV is established")
s = rep(s, 'jz_step("write JMCR=0x20000001 (JE=1,AP=1) (MCR p14,7,c2)");',
        'jz_step("write JMCR=0x60000001 (JE=1,AP=1,FP=1) (MCR p14,7,c2)");')
s = rep(s, "jz_write_jmcr(0x20000001);", "jz_write_jmcr(0x60000001);", n=2)
s = rep(s, 'jz_step("restore JMCR=0x20000001 after bxj#je0");',
        'jz_step("restore JMCR=0x60000001 after bxj#je0");')
open(os.path.join(HERE, "probe_e2.c"), "w").write(s)
print("probe_e2.c written")
