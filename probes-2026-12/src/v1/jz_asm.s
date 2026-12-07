    .text
    .align 2
    .global read_jidr
    .type read_jidr, %function
@ read_jidr: JIDR を読む (MRC p14, 7, r0, c0, c0, 0)
@ エンコーディング 0xEEF00E10 は repo 文書の検証記録 (reports/jvm-jazelle.md) と一致。
@ ユーザモードで読めなければ未定義命令例外になる (それ自体が E1 の観測対象)。
read_jidr:
    .word 0xEEF00E10
    bx lr

    .global exec_udf
    .type exec_udf, %function
@ exec_udf: 意図的な未定義命令 (UDF 永続エンコーディング 0xE7F000F0。
@ CAMPAIGN-JU の JzExcTest でも同じ語が使われた実績あり)
exec_udf:
    .word 0xE7F000F0
    bx lr
