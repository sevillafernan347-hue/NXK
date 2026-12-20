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

/* Cada secundario recibe SIPI 0x5d. GDT propia de segmentos planos. */
.section .rodata,"a"
.global ap_inicio,ap_fin
.code16
ap_inicio:
    cli
    cld
    movw %cs,%ax
    movw %ax,%ds
    lgdt (descriptor-ap_inicio)
    movl %cr0,%eax
    orl $1,%eax
    movl %eax,%cr0
    ljmpl $8,$ap_protegido
.balign 8
tabla:
    .quad 0,0x00cf9a000000ffff,0x00cf92000000ffff
descriptor:
    .word 23
    .long 0x5d000+(tabla-ap_inicio)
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
    testb $3,8(%esp)
    jnz fallo_usuario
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

/* El marco de retorno de cada AP queda en su propia pila de núcleo.
 * Guardar ESP0 antes de IRET. Ninguna dirección de retorno viene de CPL3. */
.global ejecutar_usuario,retorno_usuario
ejecutar_usuario:
    pushfl
    cli
    pushl %ebx
    pushl %esi
    pushl %edi
    pushl %ebp
    movl 24(%esp),%ecx
    movl 28(%esp),%edx
    movl %esp,(%ecx)
    movw $0x2b,%ax
    movw %ax,%ds
    movw %ax,%es
    pushl $0x2b
    pushl $0x402000
    pushl $0x202
    pushl $0x23
    pushl $0x400000
    xorl %eax,%eax
    xorl %ebx,%ebx
    xorl %ecx,%ecx
    xorl %esi,%esi
    xorl %edi,%edi
    xorl %ebp,%ebp
    iretl
fallo_usuario:
    /* Comprobar por separado el código de error, EIP y dirección de fallo. */
    movl %cr2,%ecx
    cmpl $2,%edx
    je fallo_codigo
    cmpl $3,%edx
    je fallo_nx
    cmpl $1,%edx
    jne fallo_inesperado
    cmpl $5,(%esp)
    jne fallo_inesperado
    cmpl $0x400000+(lectura_supervisora-usuario_inicio),4(%esp)
    jne fallo_inesperado
    cmpl $0x10000,%ecx
    jne fallo_inesperado
    jmp fallo_validado
fallo_codigo:
    cmpl $7,(%esp)
    jne fallo_inesperado
    cmpl $0x400000+(escritura_codigo-usuario_inicio),4(%esp)
    jne fallo_inesperado
    cmpl $0x400000,%ecx
    jne fallo_inesperado
    jmp fallo_validado
fallo_nx:
    cmpl $21,(%esp)
    jne fallo_inesperado
    cmpl $0x402000,4(%esp)
    jne fallo_inesperado
    cmpl $0x402000,%ecx
    jne fallo_inesperado
fallo_validado:
    addl $4,%esp
    movl %edx,%eax
    negl %eax
    jmp volver_ap
retorno_usuario:
    cmpl $0x400000+(fin_usuario-usuario_inicio),(%esp)
    jne fallo_inesperado
volver_ap:
    cmpw $0x23,4(%esp)
    jne fallo_inesperado
    cmpw $0x2b,16(%esp)
    jne fallo_inesperado
    addl $20,%esp
    movw $16,%cx
    movw %cx,%ds
    movw %cx,%es
    movw %cx,%fs
    movw %cx,%gs
    popl %ebp
    popl %edi
    popl %esi
    popl %ebx
    popfl
    ret

/* Código independiente de posición copiado al mapa privado de cada AP. */
.global usuario_inicio,usuario_fin
usuario_inicio:
    cmpl $1,%edx
    je lectura_supervisora
    cmpl $2,%edx
    je escritura_codigo
    cmpl $3,%edx
    je ejecutar_datos
    movl 0x402000,%eax
    pushl %eax
    incl %eax
    movl %eax,0x402000
    popl %ecx
    int $0x82
fin_usuario:
    ud2
lectura_supervisora:
    movl 0x10000,%eax
    ud2
escritura_codigo:
    movb $0,0x400000
    ud2
ejecutar_datos:
    movl $0x402000,%eax
    jmp *%eax
usuario_fin:

.global entrada_trabajo
entrada_trabajo:
    /* EOI del APIC local. El bucle de la CPU atiende el buzón. */
    movl $0,0x5c0b0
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
