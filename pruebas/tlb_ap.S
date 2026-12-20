/* Imagen de laboratorio BIOS para varias vCPU. El sector NEXTRY ASM carga
 * el enlace de prueba en 0x10000. No se incluye en el arranque habitual. */
.section .text.entry,"ax"
.code32
.global kernel_entry
kernel_entry:
    cli
    cld
    movl $__bss_start,%edi
    movl $__bss_end,%ecx
    subl %edi,%ecx
    xorl %eax,%eax
    rep stosb
    call prueba_principal
1:  hlt
    jmp 1b

/* Cada secundario recibe SIPI 8. GDT propia de segmentos planos. */
.section .rodata,"a"
.global ap_inicio,ap_fin
.code16
ap_inicio:
    cli
    cld
    xorw %ax,%ax
    movw %ax,%ds
    lgdt 0x8000+(descriptor-ap_inicio)
    movl %cr0,%eax
    orl $1,%eax
    movl %eax,%cr0
    ljmpl $8,$ap_protegido
.balign 8
tabla:
    .quad 0,0x00cf9a000000ffff,0x00cf92000000ffff
descriptor:
    .word 23
    .long 0x8000+(tabla-ap_inicio)
ap_fin:

.text
.code32
ap_protegido:
    movw $16,%ax
    movw %ax,%ds
    movw %ax,%ss
    movw %ax,%es
    movw %ax,%fs
    movw %ax,%gs
    /* Consumir una sola vez la pila reservada para este ID xAPIC. */
    movl $1,%eax
    cpuid
    shrl $24,%ebx
    xorl %eax,%eax
    xchgl %eax,nxk_pilas_ap(,%ebx,4)
    testl %eax,%eax
    jz 2f
    movl %eax,%esp
    call prueba_secundaria
2:  cli
    hlt
    jmp 2b

/* Sonda de lectura CPL0. Solo se recupera la instrucción exacta
 * de prueba con página ausente y CR2 igual al argumento. */
.global sondear_guarda,entrada_fallo
sondear_guarda:
    movl 4(%esp),%edx
    xorl %eax,%eax
lectura_guarda:
    movl (%edx),%ecx
fin_sonda:
    ret
entrada_fallo:
    cmpl $lectura_guarda,4(%esp)
    jne fallo_inesperado
    cmpl $0,(%esp)
    jne fallo_inesperado
    movl %cr2,%eax
    cmpl %edx,%eax
    jne fallo_inesperado
    movl $fin_sonda,4(%esp)
    addl $4,%esp
    iretl
fallo_inesperado:
    movl $70,%eax
    outl %eax,$0xf4
    cli
    hlt
    jmp fallo_inesperado

.global entrada_trabajo
entrada_trabajo:
    /* EOI del APIC local. El bucle de la CPU atiende el buzón. */
    movl $0,0x700b0
    iretl

.global entrada_ipi,entrada_espuria
entrada_ipi:
    pushal
    cld
    movl %esp,%ebp
    andl $-16,%esp
    call prueba_recibir
    movl %ebp,%esp
    popal
entrada_espuria:
    iretl

/* Mismas rutinas NEXTRY ASM de la imagen de producción. */
.global memset,memcpy,memmove
memset:
    .incbin "build/x86/llenar32.bin"
memcpy:
    .incbin "build/x86/copiar32.bin"
memmove:
    .incbin "build/x86/mover32.bin"
