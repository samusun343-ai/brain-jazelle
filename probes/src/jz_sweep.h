/* jz_sweep.h - diag/setup blocks shared between probe_d.c and
 * jz_sweep.s.  Offsets are load-bearing: jz_sweep.s accesses them
 * numerically. */
#ifndef JZ_SWEEP_H
#define JZ_SWEEP_H

/* Diag block: filled by the handler stubs in jz_sweep.s at the
 * moment a handler entry fires (or by the BXJ fallback path).
 * Register values are the values AT handler entry, before any
 * stub code runs (the capture prologue stores r0-r3/r5/r6/lr
 * before touching anything else). */
typedef struct {
    unsigned int packed;      /* +0  low byte: path code; rest: entry_off<<8
                                 path: 1=ireturn terminator reached
                                       2=BXJ fell back to ARM
                                       3=opcode handler entry (default stub)
                                       4=config-invalid gave up (looped)
                                       5=JE=0 entry (+0x40C)
                                       6=entry +0x400 (null ptr?)
                                       7=entry +0x404 (array bounds?)
                                       8=entry +0x408 (unknown - arithmetic?)
                                       9=entry +0x414 (prefetch abort?)
                                      10=entry +0x418 (unknown slot)
                                      11=entry +0x41C (unknown slot) */
    unsigned int cfginv_count;/* +4  configuration-invalid entries this test */
    unsigned int entry_lr;    /* +8  lr at handler entry (bytecode address) */
    unsigned int entry_r5;    /* +12 r5 at entry (table ptr + stack-reg bits) */
    unsigned int entry_r6;    /* +16 r6 at entry (Java stack pointer) */
    unsigned int entry_r0;    /* +20 r0 at entry (stack top candidate) */
    unsigned int entry_r1;    /* +24 */
    unsigned int entry_r2;    /* +28 */
    unsigned int entry_r3;    /* +32 */
    unsigned int stw[8];      /* +36 first 8 words of the Java stack area
                                 (table+0x800), as flushed at handler entry */
    unsigned int loc[4];      /* +68 locals words 0..3 at handler entry */
    unsigned int code_base;   /* +84 bytecode base address for this test */
    unsigned int sp_off;      /* +88 entry_r6 - (table+0x800) */
} sweep_diag;

/* Setup block: filled by C for each test. */
typedef struct {
    unsigned int nmem;        /* +0  words preloaded on the memory stack */
    unsigned int memstack[8]; /* +4  memory stack image (table+0x800) */
    unsigned int locals[8];   /* +36 locals image (table+0x900) */
    unsigned int r8val;       /* +68 value loaded into r8 at entry */
} sweep_setup;

#endif /* JZ_SWEEP_H */
