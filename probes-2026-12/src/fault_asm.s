    .text
    .align 2
    .global exec_udf
    .type exec_udf, %function
@ exec_udf: UDF (恒常的未定義命令) 0xE7F000F0 を実行する。
@ BER が捕捉すればプロセスは終了させられるため、通常は戻らない。
@ BER 未登録では既定 debugger の仕様でデバイスが再起動する (E3 実測)。
exec_udf:
    .word 0xE7F000F0
    bx lr
