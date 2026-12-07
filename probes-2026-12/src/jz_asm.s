    .text
    .align 2
    .global read_jidr
    .type read_jidr, %function
@ read_jidr: JIDR を読む (MRC p14, 7, r0, c0, c0, 0)
@ エンコーディング 0xEEF00E10 は repo 文書の検証記録 (reports/jvm-jazelle.md) と一致。
@ ユーザモードで読めなければ未定義命令例外になる (それ自体が E1 の観測対象)。
@ v3: exec_udf は削除 (UDF ケースは入れない。ユーザー判断 2026-12-06)。
read_jidr:
    .word 0xEEF00E10
    bx lr
