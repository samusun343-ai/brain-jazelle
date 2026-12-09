@ jz_all_asm.s -- JzAll 用アセンブリ (JzSweep の jz_sweep_asm.s を基に、
@ JzAll 項目6 (CP14 ユーザーモードアクセス測定) 用のアクセサを追加したもの。
@ 進入部 (exec_jazelle / jz_handler_act / jz_exit) は jz_sweep_asm.s と同一)
@ CP14 Jazelle アクセスは全て .word で直接埋め込む (検証済みエンコーディング):
@   JIDR 読み   MRC p14,7,r0,c0,c0,0 = 0xEEF00E10
@   JMCR 書き   MCR p14,7,r0,c2,c0,0 = 0xEEE20E10
@   JPR  書き   MCR p14,7,r0,c3,c0,0 = 0xEEE30E10
@   BXJ r12                          = 0xE12FFF2C
@ JzAll で追加したアクセサ (項目6 の隔離した子ケースでのみ実行される。
@ 従来プローブが設計規則で含めなかった命令であり、JzAll では測定対象
@ そのものとして、ケース単位の子プロセス内でのみ実行する):
@   JMCR 読み   MRC p14,7,r0,c2,c0,0 = 0xEEF20E10
@   JPR  読み   MRC p14,7,r0,c3,c0,0 = 0xEEF30E10
@   JOSCR 読み  MRC p14,7,r0,c1,c0,0 = 0xEEF10E10
@   JOSCR 書き  MCR p14,7,r0,c1,c0,0 = 0xEEE10E10
    .text
    .align 2

    .global read_jidr
    .type read_jidr, %function
read_jidr:
    .word 0xEEF00E10
    bx lr

    .global write_jmcr
    .type write_jmcr, %function
write_jmcr:                 @ r0 = 書く値
    .word 0xEEE20E10
    bx lr

    .global write_jpr
    .type write_jpr, %function
write_jpr:                  @ r0 = 書く値
    .word 0xEEE30E10
    bx lr

@ ------------------------------------------------------------------
@ JzAll 項目6 (CP14 ユーザーモードアクセス) 用アクセサ。
@ ユーザーモードで未定義命令例外になれば、その子プロセスは例外
@ コードで終了し、親が FAULT として記録する (それが測定結果)。
@ 成功すれば読み値が r0 で返る / 書込みが完了して戻る。

    .global read_jmcr
    .type read_jmcr, %function
read_jmcr:
    .word 0xEEF20E10        @ MRC p14,7,r0,c2,c0,0 (JMCR 読み)
    bx lr

    .global read_jpr
    .type read_jpr, %function
read_jpr:
    .word 0xEEF30E10        @ MRC p14,7,r0,c3,c0,0 (JPR 読み)
    bx lr

    .global read_joscr
    .type read_joscr, %function
read_joscr:
    .word 0xEEF10E10        @ MRC p14,7,r0,c1,c0,0 (JOSCR 読み)
    bx lr

    .global write_joscr
    .type write_joscr, %function
write_joscr:                @ r0 = 書く値
    .word 0xEEE10E10        @ MCR p14,7,r0,c1,c0,0 (JOSCR 書き)
    bx lr

@ ------------------------------------------------------------------
@ exec_jazelle: 仕様書 §5 手順5 のレジスタ規約を揃えて BXJ を実行する。
@ 事前に C 側がグローバルへ設定する:
@   g_e2_table (表基底, 簿記0) / g_e2_jstack / g_e2_locals /
@   g_e2_hstack_top (ハンドラ専用スタック最上位) /
@   g_e2_form_operand (BXJ オペランド r12) / g_e2_form_lr (lr)
@ 戻りは必ず jz_exit 経由 (ハンドラの ireturn スタブ等から) で、
@ g_e2_arm_sp に保存した ARM スタックを復元して呼び出し側へ帰る。
@ 戻り値 r0 = g_e2_status (C 側が読む)。
    .global exec_jazelle
    .type exec_jazelle, %function
exec_jazelle:
    push {r4-r11, lr}
    ldr r0, =g_e2_arm_sp
    str sp, [r0]
    ldr sp, =g_e2_hstack_top
    ldr sp, [sp]                @ ハンドラ専用スタックへ切替
    ldr r5, =g_e2_table
    ldr r5, [r5]                @ r5 = 表基底 + 簿記 0
    ldr r6, =g_e2_jstack
    ldr r6, [r6]                @ r6 = Java スタック (空: 基底)
    ldr r7, =g_e2_locals
    ldr r7, [r7]                @ r7 = ローカル変数領域
    ldr r4, =g_e2_local0
    ldr r4, [r4]                @ r4 = ローカル変数0 (C 側がケースごとに設定)
    mov r0, #0
    mov r1, #0
    mov r2, #0
    mov r3, #0
    ldr lr, =g_e2_form_lr
    ldr lr, [lr]
    ldr r12, =g_e2_form_operand
    ldr r12, [r12]
    .word 0xE12FFF2C            @ BXJ r12
    @ 通常は到達しない (BXJ は分岐命令)。到達した場合は status=5 で退出。
    ldr r0, =g_e2_status
    mov r1, #5
    str r1, [r0]
    b jz_exit

@ ------------------------------------------------------------------
@ jz_arm_exit_stub: 変種ケースで BXJ が BX 相当になった場合の ARM 側復帰先。
@ (JE が立たず Jazelle に入らなかった場合にここへ分岐する想定)
    .global jz_arm_exit_stub
    .type jz_arm_exit_stub, %function
jz_arm_exit_stub:
    ldr r0, =g_e2_status
    mov r1, #3
    str r1, [r0]
    b jz_exit

@ ------------------------------------------------------------------
@ jz_handler_act: スタブが jz_record_hit を呼んだ後に来る。
@ 入口状態: sp = ハンドラスタック上の保存ブロック
@   [sp+0]=r0 ... [sp+48]=r12, [sp+52]=lr(Java PC)
@ 動作:
@   idx==260 (+0x410 Configuration Invalid): CV はハードが自動設定済み。
@     保存レジスタとフォームを復元して BXJ を再試行する (上限 4 回、
@     超えたら status=4 で退出)。
@   idx==172 (ireturn 0xAC): status=0 で退出 (結果は記録済みレジスタと
@     メモリスタックから C 側が回収する)。
@   その他: status=1 (予期しないハンドラ進入) で退出。
    .global jz_handler_act
jz_handler_act:
    ldr r0, =g_e2_last_idx
    ldr r0, [r0]
    cmp r0, #260
    beq act_config_invalid
    cmp r0, #172
    beq act_ireturn
    sub r1, r0, #256            @ 257 は即値エンコード不可のため差分で判定
    cmp r1, #0
    beq act_null_entry
    cmp r1, #1
    beq act_oob_entry
    ldr r0, =g_e2_status
    mov r1, #1
    str r1, [r0]
    b jz_exit
act_null_entry:                 @ +0x400 (idx 256): E4a の null 配送先
    ldr r0, =g_e2_status
    mov r1, #6
    str r1, [r0]
    b jz_exit
act_oob_entry:                  @ +0x404 (idx 257): E4a の範囲外 配送先
    ldr r0, =g_e2_status
    mov r1, #7
    str r1, [r0]
    b jz_exit
act_ireturn:
    ldr r0, =g_e2_status
    mov r1, #0
    str r1, [r0]
    b jz_exit
act_config_invalid:
    ldr r0, =g_e2_hit_count
    ldr r0, [r0, #1040]         @ hit_count[260] (260*4)
    cmp r0, #4
    bgt act_ci_exhausted
    @ 保存ブロックから進入時レジスタを復元し、フォーム通りに BXJ 再試行
    ldr r0, [sp, #0]
    ldr r1, [sp, #4]
    ldr r2, [sp, #8]
    ldr r3, [sp, #12]
    ldr r4, [sp, #16]
    ldr r5, [sp, #20]
    ldr r6, [sp, #24]
    ldr r7, [sp, #28]
    ldr lr, =g_e2_form_lr
    ldr lr, [lr]
    ldr r12, =g_e2_form_operand
    ldr r12, [r12]
    ldr sp, =g_e2_hstack_top
    ldr sp, [sp]                @ ハンドラスタックを初期位置へ戻す
    .word 0xE12FFF2C            @ BXJ r12 (再試行)
    b jz_exit                   @ 到達しない想定。到達時は現 status で退出
act_ci_exhausted:
    ldr r0, =g_e2_status
    mov r1, #4
    str r1, [r0]
    b jz_exit

@ ------------------------------------------------------------------
@ jz_exit: 設定を復元 (JMCR=0 / JPR=0) し、ARM 側の文脈へ帰る。
@ 戻り値 r0 = g_e2_status。
    .global jz_exit
jz_exit:
    mov r0, #0
    .word 0xEEE20E10            @ MCR JMCR = 0
    .word 0xEEE30E10            @ MCR JPR = 0
    ldr r0, =g_e2_status
    ldr r0, [r0]
    ldr sp, =g_e2_arm_sp
    ldr sp, [sp]
    pop {r4-r11, pc}
