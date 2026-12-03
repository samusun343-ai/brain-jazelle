@ jz_asm.s - CP14 Jazelle register accessors + BXJ execution trampoline.
@
@ Register access encoding (ARM ARM DDI 0406, Hackspire measured):
@   MRC/MCR p14, 7, Rd, CRn, c0, 0
@   c0 = JIDR (RO), c1 = JOSCR (CD bit0, CV bit1),
@   c2 = JMCR (JE bit0), c3 = array object layout.
@
@ jazelle_exec(table, diag): fills the VM implementation table at
@ `table` (must be 1024-byte aligned; the surrounding buffer must
@ extend to table+0x1000: Java stack at +0x800, locals at +0x900),
@ sets the Jazelle register convention (Hackspire, ARM926EJ-S
@ measured) and BXJs into a 4-bytecode test sequence:
@   iconst_2, iconst_2, iadd, ireturn   (expected result: 4)
@ Exit paths are recorded in diag (offsets in jz_diag.h):
@   1 = ireturn handler (hardware executed the bytecodes)
@   2 = BXJ fell back to ARM (JE=0 / no Jazelle entry)
@   3 = unhandled-bytecode handler (diag has lr + byte)
@   4 = configuration-invalid handler looped (gave up)
@   5 = JE=0 handler entry (+0x40C)
@   6 = exception handler entry (+0x400/+0x404/+0x414, diag has lr)
@ The configuration-invalid handler (+0x410) retries the BXJ once:
@ CV is set to 1 automatically on entry to that handler, which is
@ the architecture's lazy-initialisation path and the reason the
@ probe does not need to write JOSCR (privileged) first.
@ Handlers use no stack: they only touch r0 and memory via r10.

    .text
    .align 2

    .global jz_read_jidr
jz_read_jidr:
    mrc p14, 7, r0, c0, c0, 0
    bx lr

    .global jz_read_joscr
jz_read_joscr:
    mrc p14, 7, r0, c1, c0, 0
    bx lr

    .global jz_read_jmcr
jz_read_jmcr:
    mrc p14, 7, r0, c2, c0, 0
    bx lr

    .global jz_write_jmcr
jz_write_jmcr:
    mcr p14, 7, r0, c2, c0, 0
    bx lr

    .global jz_write_joscr
jz_write_joscr:
    mcr p14, 7, r0, c1, c0, 0
    bx lr

    .global jazelle_exec
jazelle_exec:
    push {r4-r11, lr}
    mov r9, r0              @ r9  = handler table base (1024-aligned)
    mov r10, r1             @ r10 = diag block
    mov r2, #0
    str r2, [r10, #0]       @ path = 0
    str r2, [r10, #4]       @ cfginv_count = 0
    str r2, [r10, #8]       @ result = 0
    str r2, [r10, #12]      @ fault_lr = 0
    str r2, [r10, #16]      @ unhandled_byte = 0
    @ fill all 256 bytecode entries with the default handler
    adr r0, jz_h_default
    mov r1, #0
.Lfill:
    str r0, [r9, r1, lsl #2]
    add r1, r1, #1
    cmp r1, #256
    bne .Lfill
    @ ireturn (0xAC) gets its own handler
    adr r0, jz_h_ireturn
    mov r1, #0xAC
    str r0, [r9, r1, lsl #2]
    @ exception / special entries after the 256 bytecode entries
    adr r0, jz_h_exc
    str r0, [r9, #0x400]    @ null pointer exception
    str r0, [r9, #0x404]    @ array index out of bounds
    adr r0, jz_h_je0
    str r0, [r9, #0x40C]    @ entered with JE=0
    adr r0, jz_h_cfginv
    str r0, [r9, #0x410]    @ configuration invalid (CV=0)
    adr r0, jz_h_exc
    str r0, [r9, #0x414]    @ prefetch abort mid-instruction

jz_enter:                   @ also the cfginv retry target
    mov r5, r9              @ handler table ptr; low bits 0 = no stack regs
    add r6, r9, #0x800      @ Java stack pointer (grows up)
    add r7, r9, #0x900      @ local variables pointer
    mov r4, #0              @ copy of local variable 0
    mov r8, #0              @ constant pool (unused by the test sequence)
    mov r0, #0
    mov r1, #0
    mov r2, #0
    mov r3, #0
    adr lr, jz_bytecode     @ lr = Java PC
    adr r12, jz_fallback    @ BXJ operand = ARM fallback target
    bxj r12

jz_fallback:                @ BXJ behaved as BX: Jazelle not entered
    mov r0, #2
    str r0, [r10, #0]
    b jz_exit

jz_h_ireturn:               @ stack was flushed to memory before the call
    ldr r0, [r6, #-4]       @ top of stack = the iadd result
    str r0, [r10, #8]
    mov r0, #1
    str r0, [r10, #0]
    b jz_exit

jz_h_default:               @ unhandled bytecode; lr = its address
    str lr, [r10, #12]
    ldrb r0, [lr]
    str r0, [r10, #16]
    mov r0, #3
    str r0, [r10, #0]
    b jz_exit

jz_h_cfginv:                @ CV has been auto-set to 1; retry once
    ldr r0, [r10, #4]
    add r0, r0, #1
    str r0, [r10, #4]
    cmp r0, #1
    bgt .Lcfginv_giveup
    b jz_enter
.Lcfginv_giveup:
    mov r0, #4
    str r0, [r10, #0]
    b jz_exit

jz_h_je0:                   @ entered with JE=0
    mov r0, #5
    str r0, [r10, #0]
    b jz_exit

jz_h_exc:                   @ exception entry; lr = faulting bytecode addr
    str lr, [r10, #12]
    mov r0, #6
    str r0, [r10, #0]
    b jz_exit

jz_exit:
    ldr r0, [r10, #0]       @ return path code
    pop {r4-r11, pc}

    .align 2
jz_bytecode:
    .byte 0x05              @ iconst_2
    .byte 0x05              @ iconst_2
    .byte 0x60              @ iadd
    .byte 0xAC              @ ireturn
