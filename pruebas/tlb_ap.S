/* Imagen de laboratorio BIOS para dos vCPU. El sector NEXTRY ASM carga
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

/* El segundo procesador recibe SIPI 8. GDT propia de segmentos planos. */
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
    movl $0x60000,%esp
    call prueba_secundaria
2:  cli
    hlt
    jmp 2b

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
