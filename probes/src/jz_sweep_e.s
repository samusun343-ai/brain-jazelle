@ jz_sweep_e.s - Jazelle sweep engine for probe E.
@
@ Derived from jz_sweep.s (probe D/D2) with ONE change class:
@ the capture set is extended with r8/r9/r11/r12 so probe E can
@ test whether the hardware writes r8 (the rumoured constant-pool
@ pointer) or any of the other bystander registers during
@ bytecode execution:
@   - every stub (and the BXJ fallback) stores r12 into
@     diag+92 as its FIRST instruction, before overwriting r12
@     with the packed path code;
@   - sw_capture additionally stores r8 (diag+96), r9 (diag+100)
@     and r11 (diag+104).  Neither the stubs nor the capture
@     prologue touch r8/r9/r11 before that point (stubs write
@     r12 only; the default stub also reads [lr]).
@ Everything else - accessors, table layout, stub assignment,
@ config-invalid retry, exit path - is identical to jz_sweep.s.
@
@ Accessors (write-only discipline, proven on the real device by
@ probes B/C v2 and JzEnable; NO configuration-register reads
@ except JIDR, which is user-readable):
@   jz_read_jidr   MRC p14,7,c0  (safe)
@   jz_write_jmcr  MCR p14,7,c2  (safe, write-only in user mode)
@   jz_write_jpr   MCR p14,7,c3  (safe: JzEnable step3 WRITE_OK)
@ Deliberately ABSENT (they reboot the real device or are
@ privileged): jz_read_jmcr, jz_read_joscr, jz_write_joscr,
@ jz_read_jpr.
@
@ sweep_exec(table, diag, code, setup):
@   table: 1024-aligned handler table (buffer must extend to
@          table+0x1000: stack area at +0x800, locals at +0x900)
@   diag:  sweep_diag (jz_sweep_e.h)
@   code:  bytecode sequence to execute (lr at entry)
@   setup: sweep_setup (memory stack image, locals image, r8 value)
@
@ Handler design (follows probe C): handlers use no ARM stack;
@ they capture r0-r3/r5/r6/lr into the diag block via r10 before
@ touching anything, then copy the flushed Java stack area and
@ locals into diag, then exit.  Every table slot gets a DISTINCT
@ recording stub so the result file shows exactly which entry
@ fired:
@   opcode entries 0x00-0xFF -> default stub (path 3; entry
@     identified from the byte at lr)
@   0xAC (ireturn) -> terminator stub (path 1)
@   +0x400 -> path 6, +0x404 -> path 7, +0x408 -> path 8,
@   +0x40C -> path 5 (JE=0), +0x410 -> cfginv retry (path 4 if
@     it loops), +0x414 -> path 9, +0x418 -> path 10,
@   +0x41C -> path 11 (slots beyond +0x414 exist as words in
@     the table; libjz's ErrHandler[8] suggests 8 special slots
@     0x400..0x41C, so they are armed and recorded too)
@ The config-invalid stub retries once with a full state reload
@ (CV is auto-set on entry; architecture lazy initialisation,
@ proven by probe C: cfginv_count=1 then direct execution).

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

    .global sweep_exec
sweep_exec:
    push {r4-r11, lr}
    mov r9, r0              @ r9  = handler table base
    mov r10, r1             @ r10 = diag block
    mov r11, r3             @ r11 = setup block
    str r2, [r10, #84]      @ diag.code_base = code
    @ clear diag outputs
    mov r0, #0
    str r0, [r10, #0]       @ packed
    str r0, [r10, #4]       @ cfginv_count
    str r0, [r10, #8]       @ entry_lr
    str r0, [r10, #12]      @ entry_r5
    str r0, [r10, #16]      @ entry_r6
    str r0, [r10, #92]      @ entry_r12
    str r0, [r10, #96]      @ entry_r8
    str r0, [r10, #100]     @ entry_r9
    str r0, [r10, #104]     @ entry_r11
    @ fill all 256 opcode entries with the default stub
    adr r0, sw_h_default
    mov r1, #0
.Lfill:
    str r0, [r9, r1, lsl #2]
    add r1, r1, #1
    cmp r1, #256
    bne .Lfill
    @ ireturn (0xAC) gets the terminator stub
    adr r0, sw_h_ireturn
    mov r1, #0xAC
    str r0, [r9, r1, lsl #2]
    @ special entries
    adr r0, sw_h_400
    str r0, [r9, #0x400]
    adr r0, sw_h_404
    str r0, [r9, #0x404]
    adr r0, sw_h_408
    str r0, [r9, #0x408]
    adr r0, sw_h_je0
    str r0, [r9, #0x40C]
    adr r0, sw_h_cfginv
    str r0, [r9, #0x410]
    adr r0, sw_h_414
    str r0, [r9, #0x414]
    adr r0, sw_h_418
    str r0, [r9, #0x418]
    adr r0, sw_h_41c
    str r0, [r9, #0x41C]

sw_enter:                   @ also the cfginv retry target
    @ copy memory stack image: setup+4 -> table+0x800 (8 words)
    add r0, r9, #0x800
    add r1, r11, #4
    mov r2, #0
.Lcpstk:
    ldr r3, [r1, r2, lsl #2]
    str r3, [r0, r2, lsl #2]
    add r2, r2, #1
    cmp r2, #8
    bne .Lcpstk
    @ copy locals image: setup+36 -> table+0x900 (8 words)
    add r0, r9, #0x900
    add r1, r11, #36
    mov r2, #0
.Lcploc:
    ldr r3, [r1, r2, lsl #2]
    str r3, [r0, r2, lsl #2]
    add r2, r2, #1
    cmp r2, #8
    bne .Lcploc
    @ registers per the Jazelle convention
    mov r5, r9              @ handler table; low bits 0 = no stack regs
    ldr r2, [r11, #0]       @ nmem
    add r6, r9, #0x800
    add r6, r6, r2, lsl #2  @ Java SP above the preloaded words
    add r7, r9, #0x900      @ locals pointer
    ldr r4, [r7]            @ copy of local variable 0
    ldr r8, [r11, #68]      @ r8 = setup.r8val (0 normally)
    mov r0, #0
    mov r1, #0
    mov r2, #0
    mov r3, #0
    ldr lr, [r10, #84]      @ lr = Java PC = code base
    adr r12, sw_fallback    @ BXJ operand = ARM fallback target
    bxj r12

sw_fallback:                @ BXJ behaved as BX: Jazelle not entered
    str r12, [r10, #92]     @ entry_r12 (the fallback target itself)
    mov r12, #2             @ path 2, entry_off 0
    b sw_capture

@ ---- capture prologue: r12 = path | (entry_off << 8) ----
@ Stores the entry-time registers first (r0-r3 are stored before
@ any of them is used as scratch), then copies the flushed stack
@ area and locals into diag.  Uses only r0-r3 as scratch after
@ their values are saved.  r8/r9/r11 are stored before any code
@ that could touch them (nothing in the stubs or here does).
sw_capture:
    str r0, [r10, #20]
    str r1, [r10, #24]
    str r2, [r10, #28]
    str r3, [r10, #32]
    str r5, [r10, #12]
    str r6, [r10, #16]
    str lr, [r10, #8]
    str r12, [r10, #0]
    str r8, [r10, #96]      @ entry_r8
    str r9, [r10, #100]     @ entry_r9
    str r11, [r10, #104]    @ entry_r11
    @ stack area words: table base from r5 & ~0x3FF
    bic r1, r5, #0xFF
    bic r1, r1, #0x300
    add r1, r1, #0x800      @ stack area base
    sub r0, r6, r1
    str r0, [r10, #88]      @ sp_off
    add r0, r10, #36        @ diag.stw
    mov r2, #0
.Lcpstw:
    ldr r3, [r1, r2, lsl #2]
    str r3, [r0, r2, lsl #2]
    add r2, r2, #1
    cmp r2, #8
    bne .Lcpstw
    @ locals words 0..3 from r7
    add r0, r10, #68        @ diag.loc
    mov r2, #0
.Lcploc2:
    ldr r3, [r7, r2, lsl #2]
    str r3, [r0, r2, lsl #2]
    add r2, r2, #1
    cmp r2, #4
    bne .Lcploc2
    b sw_exit

sw_h_default:               @ opcode handler entry; byte at lr = opcode
    str r12, [r10, #92]     @ entry_r12, before r12 is overwritten
    @ packed = 3 | ((opcode*4) << 8) = 3 | (opcode << 10)
    ldrb r12, [lr]
    mov r12, r12, lsl #10
    orr r12, r12, #3
    b sw_capture

sw_h_ireturn:               @ terminator: test bytecodes executed
    str r12, [r10, #92]
    mov r12, #0x20000
    orr r12, r12, #0xB000   @ entry_off 0x2B0 (0xAC*4) << 8
    orr r12, r12, #1        @ path 1
    b sw_capture

sw_h_400:
    str r12, [r10, #92]
    mov r12, #0x40000       @ entry_off 0x400 << 8
    orr r12, r12, #6
    b sw_capture

sw_h_404:
    str r12, [r10, #92]
    mov r12, #0x40000
    orr r12, r12, #0x400    @ entry_off 0x404 << 8
    orr r12, r12, #7
    b sw_capture

sw_h_408:
    str r12, [r10, #92]
    mov r12, #0x40000
    orr r12, r12, #0x800    @ entry_off 0x408 << 8
    orr r12, r12, #8
    b sw_capture

sw_h_je0:                   @ entered with JE=0 (+0x40C)
    str r12, [r10, #92]
    mov r12, #0x40000
    orr r12, r12, #0xC00    @ entry_off 0x40C << 8
    orr r12, r12, #5
    b sw_capture

sw_h_414:
    str r12, [r10, #92]
    mov r12, #0x40000
    orr r12, r12, #0x1000
    orr r12, r12, #0x400    @ entry_off 0x414 << 8
    orr r12, r12, #9
    b sw_capture

sw_h_418:
    str r12, [r10, #92]
    mov r12, #0x40000
    orr r12, r12, #0x1000
    orr r12, r12, #0x800    @ entry_off 0x418 << 8
    orr r12, r12, #10
    b sw_capture

sw_h_41c:
    str r12, [r10, #92]
    mov r12, #0x40000
    orr r12, r12, #0x1000
    orr r12, r12, #0xC00    @ entry_off 0x41C << 8
    orr r12, r12, #11
    b sw_capture

sw_h_cfginv:                @ CV auto-set to 1; retry once
    str r12, [r10, #92]
    ldr r0, [r10, #4]
    add r0, r0, #1
    str r0, [r10, #4]
    cmp r0, #1
    bgt .Lcfginv_giveup
    b sw_enter
.Lcfginv_giveup:
    mov r12, #0x40000
    orr r12, r12, #0x1000   @ entry_off 0x410 << 8
    orr r12, r12, #4
    b sw_capture

sw_exit:
    ldr r0, [r10, #0]
    and r0, r0, #0xFF       @ return path code
    pop {r4-r11, pc}
