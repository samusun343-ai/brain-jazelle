/* jz_diag.h - diag block shared between probe_c.c and jz_asm.s.
 * Offsets are load-bearing: jz_asm.s accesses them numerically. */
#ifndef JZ_DIAG_H
#define JZ_DIAG_H

typedef struct {
    unsigned int path;           /* +0  exit path code (see jz_asm.s) */
    unsigned int cfginv_count;   /* +4  configuration-invalid entries */
    unsigned int result;         /* +8  value taken off the stack by ireturn */
    unsigned int fault_lr;       /* +12 lr at handler entry (bytecode addr) */
    unsigned int unhandled_byte; /* +16 bytecode byte at fault_lr, if read */
} jz_diag;

#endif /* JZ_DIAG_H */
