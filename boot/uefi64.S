/* Tras salir del firmware, NXK instala sus segmentos y tablas en modo largo. */
.text
.globl entrar_nxk, fin_transicion
entrar_nxk:
    cli
    cld
    leaq carga_inicio(%rip), %rsi
    leaq carga_fin(%rip), %rcx
    subq %rsi, %rcx
    movl $0x10000, %edi
    rep movsb
    lgdt gdtr(%rip)
    pushq $8
    leaq segmentos(%rip), %rax
    pushq %rax
    lretq
segmentos:
    movw $16, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %ss
    xorl %eax, %eax
    movw %ax, %fs
    movw %ax, %gs
    /* Descartar también las traducciones globales de firmware. */
    movq %cr4, %rax
    andq $-129, %rax
    movq %rax, %cr4
    movl $0x6000, %eax
    movq %rax, %cr3
    movl $0x90000, %esp
    movl $0x5500, %edi
    movl $0x10000, %eax
    jmp *%rax
fin_transicion:
gdtr:
    .word 23
    .quad 0x5400
