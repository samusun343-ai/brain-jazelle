#!/usr/bin/env python3
"""make_d2_drivers.py - derive probe_d2a.c / probe_d2b.c from probe_d.c.

Every replacement is asserted to occur exactly once, so a silent
no-op transform is impossible.  Design differences vs probe D
(see report 14.5):
- JMCR is written as 0x20000001 (JE=1, AP=1: stack array
  references are direct pointers - the section 8.5 integration
  value), not 1 (which left AP=0 = handle semantics while direct
  pointers were pushed; prime hang suspect for D's iaload).
- D2b replaces the small fake arrays with one hardened 32 KiB
  buffer (pattern fill + self-pointer anchors; see probe_d2b.c).
"""
import os

HERE = os.path.dirname(os.path.abspath(__file__))
src = open(os.path.join(HERE, "probe_d.c")).read()


def rep(s, old, new, n=1):
    assert s.count(old) == n, (old[:60], s.count(old))
    return s.replace(old, new)


COMMON = [
    ('jz_step("write JMCR=1 (JE=1) (MCR p14,7,c2)");',
     'jz_step("write JMCR=0x20000001 (JE=1,AP=1) (MCR p14,7,c2)");'),
    ("jz_write_jmcr(1);", "jz_write_jmcr(0x20000001);"),
    (" * then JMCR JE=1.  JOSCR is never touched; CV is established",
     " * then JMCR=0x20000001 (JE=1, AP=1: direct pointers, the\n"
     " * section 8.5 value).  JOSCR is never touched; CV is established"),
]

# ---------------- D2a: non-array remainder ----------------
a = src
a = rep(a, "/* probe_d.c - Jazelle probe D: per-bytecode hardware/handler sweep.",
        "/* probe_d2a.c - Jazelle probe D2a: per-bytecode sweep, non-array\n"
        " * remainder of probe D (D stopped at idx=68; see report 14).")
a = rep(a, " * Result file: \\Storage Card\\jzprobe_d.txt",
        " * Result file: \\Storage Card\\jzprobe_d2a.txt")
a = rep(a, '#include "tests_d.h"', '#include "tests_d2a.h"')
a = rep(a, 'static const W16 RESULTPATH[] = L"\\\\Storage Card\\\\jzprobe_d.txt";',
        'static const W16 RESULTPATH[] = L"\\\\Storage Card\\\\jzprobe_d2a.txt";')
a = rep(a, 'static const W16 RESULTFALLBACK[] = L"\\\\jzprobe_d.txt";',
        'static const W16 RESULTFALLBACK[] = L"\\\\jzprobe_d2a.txt";')
a = rep(a, 'jz_raw("JZPROBE D START (per-bytecode sweep)\\n");',
        'jz_raw("JZPROBE D2A START (non-array remainder sweep)\\n");')
a = rep(a, 'jz_raw("JZPROBE D DONE\\n");', 'jz_raw("JZPROBE D2A DONE\\n");')
for old, new in COMMON:
    a = rep(a, old, new)
open(os.path.join(HERE, "probe_d2a.c"), "w").write(a)
print("probe_d2a.c written")

# ---------------- D2b: array tests, hardened buffer ----------------
b = src
b = rep(b, "/* probe_d.c - Jazelle probe D: per-bytecode hardware/handler sweep.",
        "/* probe_d2b.c - Jazelle probe D2b: array-bytecode sweep with a\n"
        " * hardened fake-array buffer (probe D hung at iaload; report 14).")
b = rep(b, " * Result file: \\Storage Card\\jzprobe_d.txt",
        " * Result file: \\Storage Card\\jzprobe_d2b.txt")
b = rep(b, '#include "tests_d.h"', '#include "tests_d2b.h"')
b = rep(b, 'static const W16 RESULTPATH[] = L"\\\\Storage Card\\\\jzprobe_d.txt";',
        'static const W16 RESULTPATH[] = L"\\\\Storage Card\\\\jzprobe_d2b.txt";')
b = rep(b, 'static const W16 RESULTFALLBACK[] = L"\\\\jzprobe_d.txt";',
        'static const W16 RESULTFALLBACK[] = L"\\\\jzprobe_d2b.txt";')
b = rep(b, 'jz_raw("JZPROBE D START (per-bytecode sweep)\\n");',
        'jz_raw("JZPROBE D2B START (array sweep, hardened buffer)\\n");')
b = rep(b, 'jz_raw("JZPROBE D DONE\\n");', 'jz_raw("JZPROBE D2B DONE\\n");')
for old, new in COMMON:
    b = rep(b, old, new)

OLD_FAKES = """static unsigned int fake_iarray[8], fake_larray[8], fake_farray[8],
                    fake_darray[8], fake_aarray[8], fake_barray[8],
                    fake_carray[8], fake_sarray[8];
static const unsigned int TPL_I[8] = {0xC1A55100, 4, 10, 20, 30, 40, 0, 0};
static const unsigned int TPL_L[8] = {0xC1A55101, 2, 0x55667788, 0x11223344,
                                      0xFFFFFFFF, 0xFFFFFFFF, 0, 0};
static const unsigned int TPL_F[8] = {0xC1A55102, 2, 0x3F800000, 0x40000000, 0, 0, 0, 0};
static const unsigned int TPL_D[8] = {0xC1A55103, 1, 0x00000000, 0x3FF00000, 0, 0, 0, 0};
static const unsigned int TPL_B[8] = {0xC1A55104, 8, 0x44332211, 0x88776655, 0, 0, 0, 0};
static const unsigned int TPL_C[8] = {0xC1A55105, 4, 0x00420041, 0x00440043, 0, 0, 0, 0};
static const unsigned int TPL_S[8] = {0xC1A55106, 4, 0x0002FFFE, 0x00040003, 0, 0, 0, 0};

static unsigned int fake_cp[4] = {0, 0x12345678, 0x9ABCDEF0, 0};

static void copy8(unsigned int *dst, const unsigned int *src)
{
    int i; for (i = 0; i < 8; i++) dst[i] = src[i];
}

static void reset_fakes(void)
{
    copy8(fake_iarray, TPL_I);
    copy8(fake_larray, TPL_L);
    copy8(fake_farray, TPL_F);
    copy8(fake_darray, TPL_D);
    copy8(fake_barray, TPL_B);
    copy8(fake_carray, TPL_C);
    copy8(fake_sarray, TPL_S);
    fake_aarray[0] = 0xC1A55107; fake_aarray[1] = 3;
    fake_aarray[2] = (unsigned int)fake_obj1;
    fake_aarray[3] = (unsigned int)fake_obj2;
    fake_aarray[4] = (unsigned int)fake_obj3;
    fake_aarray[5] = 0; fake_aarray[6] = 0; fake_aarray[7] = 0;
}"""

NEW_FAKES = """/* ---- hardened fake arrays (D2b).  One 32 KiB committed buffer
 * (.bss) backs every fake array, so that no plausible JPR
 * misinterpretation can produce a wild pointer:
 * - word k holds 0x100+k everywhere.  Any word the hardware may
 *   read as a length (descriptor at ref +/- up to 15 words, either
 *   sADO sign) is then a moderate length (>= 0x100), in bounds
 *   for the indices used (0..7), and any word read as element
 *   data is a known pattern value that identifies the exact
 *   offset the hardware used (offline decode).
 * - each array anchor word holds the anchor's own address, so if
 *   the hardware treats the stack reference as a HANDLE (JMCR
 *   AP=0 semantics) and dereferences it, it lands back on the
 *   same anchor inside the buffer (a fixed point, safe for any
 *   number of dereference levels).
 * Anchors are 640 words apart, >= 1024 words from either end, so
 * descriptor (+/-15 words) and element (ARO <= 15 words + index
 * <= 7 doublewords) accesses stay inside the buffer. ---- */
static unsigned int bigbuf[8192];
#define fake_iarray (bigbuf + 1024)
#define fake_larray (bigbuf + 1664)
#define fake_farray (bigbuf + 2304)
#define fake_darray (bigbuf + 2944)
#define fake_aarray (bigbuf + 3584)
#define fake_barray (bigbuf + 4224)
#define fake_carray (bigbuf + 4864)
#define fake_sarray (bigbuf + 5504)

static unsigned int fake_cp[4] = {0, 0x12345678, 0x9ABCDEF0, 0};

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
}"""
b = rep(b, OLD_FAKES, NEW_FAKES)

# log buffer geometry for offline decode of pattern values
b = rep(b, '    jz_kv_hex("handler_table=", (U32)table);',
        '    jz_kv_hex("handler_table=", (U32)table);\n'
        '    jz_kv_hex("bigbuf=", (U32)bigbuf);\n'
        '    jz_kv_hex("fake_iarray=", (U32)fake_iarray);\n'
        '    jz_kv_hex("fake_aarray=", (U32)fake_aarray);')
open(os.path.join(HERE, "probe_d2b.c"), "w").write(b)
print("probe_d2b.c written")
