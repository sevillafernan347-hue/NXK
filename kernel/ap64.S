/* Trampolín en su propia página RX del núcleo. SIPI fija CS en la página
 * de entrada. Hasta activar el modo largo no se usa la pila del BSP. */
.intel_syntax noprefix
.section .text.ap64,"ax"
.balign 4096
.code16
.global nxk_ap64
nxk_ap64:
    cli
    cld
    xor ax,ax
    mov ds,ax
    /* LGDT con base relativa al segmento de entrada. */
    .byte 0x2e,0x0f,0x01,0x16
    .word descriptor_ap-nxk_ap64
    mov eax,cr0
    or eax,1
    mov cr0,eax
    .byte 0x66,0xea
    .long protegido_ap
    .word 8
.balign 8
gdt_ap:
    .quad 0
    .quad 0x00cf9b000000ffff
    .quad 0x00cf93000000ffff
    .quad 0x00af9b000000ffff
descriptor_ap:
    .word 31
    .long gdt_ap
.code32
protegido_ap:
    mov ax,16
    mov ds,ax
    mov es,ax
    mov ss,ax
    mov eax,0x80000001
    cpuid
    and edx,0x20100000
    cmp edx,0x20100000
    jne detener_ap
    mov eax,0x20
    mov cr4,eax
    mov eax,dword ptr [nxk_raiz_ap64]
    mov cr3,eax
    mov ecx,0xc0000080
    rdmsr
    or eax,0x900
    wrmsr
    mov eax,cr0
    and eax,0x9fffffff
    or eax,0x80010000
    mov cr0,eax
    .byte 0xea
    .long largo_ap
    .word 24
detener_ap:
    hlt
    jmp detener_ap
.code64
largo_ap:
    mov rsp,qword ptr [rip+nxk_cima_ap64]
    call nxk_secundario64
    ud2
.section .note.GNU-stack,"",@progbits
