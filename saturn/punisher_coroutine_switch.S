/* Independent SH-2 cooperative switch. r4=from, r5=to.
 * Caller-clobbered registers and arithmetic flags belong to the C call ABI.
 * Interrupt handlers must preserve interrupted registers independently. */
    .text
    .align 2
    .global _punisher_coroutine_switch
    .type _punisher_coroutine_switch,@function
_punisher_coroutine_switch:
    mov.l r8,@r4
    mov.l r9,@(4,r4)
    mov.l r10,@(8,r4)
    mov.l r11,@(12,r4)
    mov.l r12,@(16,r4)
    mov.l r13,@(20,r4)
    mov.l r14,@(24,r4)
    mov.l r15,@(28,r4)
    sts pr,r0
    mov.l r0,@(32,r4)
    mov.l @r5,r8
    mov.l @(4,r5),r9
    mov.l @(8,r5),r10
    mov.l @(12,r5),r11
    mov.l @(16,r5),r12
    mov.l @(20,r5),r13
    mov.l @(24,r5),r14
    mov.l @(28,r5),r15
    mov.l @(32,r5),r0
    lds r0,pr
    rts
    nop
    .size _punisher_coroutine_switch,.-_punisher_coroutine_switch

    .align 2
    .global _punisher_coroutine_start
    .type _punisher_coroutine_start,@function
_punisher_coroutine_start:
    mov r9,r4
    jsr @r8
    nop
    jsr @r10
    nop
1:  bra 1b
    nop
    .size _punisher_coroutine_start,.-_punisher_coroutine_start
