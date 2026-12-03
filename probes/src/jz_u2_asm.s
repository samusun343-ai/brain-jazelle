@ jz_u2_asm.s - CP14 accessors for probe U2 (campaign J-U, Selector
@ premise).  Unlike jz_sweep_e.s, this file INTENTIONALLY contains
@ exactly one configuration-register READ: the guarded JMCR read.
@ That is the entire purpose of U2, and U2 must never be run
@ without the Selector-side premise in its README.
@
@ Present:
@   jz_read_jidr            MRC p14,7,c0  (safe, as always)
@   jz_write_jmcr           MCR p14,7,c2  (write-only, proven)
@   jz_write_jpr            MCR p14,7,c3  (write-only, proven)
@   jz_do_udf               one permanently-undefined instruction
@                           at the exported label jz_udf_insn; the
@                           VEH self-test target (harmless: no
@                           Jazelle state involved)
@   jz_read_jmcr_guarded    presets r0 to a sentinel, then the one
@                           intentional JMCR read at the exported
@                           label jz_jmcr_read_insn.  If the read
@                           faults, the VEH advances PC past the
@                           MRC and r0 keeps the sentinel.
@ Deliberately ABSENT: JOSCR read/write, JCOTTR read/write,
@ JPR read, JMCR read anywhere else.

    .text
    .align 2

    .global jz_read_jidr
jz_read_jidr:
    mrc p14, 7, r0, c0, c0, 0
    bx lr

    .global jz_write_jmcr
jz_write_jmcr:
    mcr p14, 7, r0, c2, c0, 0
    bx lr

    .global jz_write_jpr
jz_write_jpr:
    mcr p14, 7, r0, c3, c0, 0
    bx lr

    .global jz_do_udf
    .global jz_udf_insn
jz_do_udf:
jz_udf_insn:
    .word 0xE7F000F0          @ UDF: permanently undefined (ARM ARM)
    bx lr

    .global jz_read_jmcr_guarded
    .global jz_jmcr_read_insn
jz_read_jmcr_guarded:
    ldr r0, .Lsentinel
jz_jmcr_read_insn:
    mrc p14, 7, r0, c2, c0, 0   @ THE one intentional JMCR read
    bx lr
.Lsentinel:
    .word 0x5E17DEAD
