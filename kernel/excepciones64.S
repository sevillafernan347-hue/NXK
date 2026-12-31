/* Puente de modo largo a C. La CPU ya apiló SS, RSP, RFLAGS, CS y RIP
 * sobre una IST alineada. Agregar error cero solo si no lo puso la CPU. */
.intel_syntax noprefix
.section .text
.macro vector n
fallo_\n:
    .if (\n!=8) && ((\n<10) || (\n>14)) && (\n!=17) && (\n!=21) && (\n!=29) && (\n!=30)
        push 0
    .endif
    push \n
    jmp comun
    .pushsection .rodata
    .quad fallo_\n
    .popsection
.endm
.section .rodata
.balign 8
.global nxk_vectores64
nxk_vectores64:
.section .text
.irp numero,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47
    vector \numero
.endr
comun:
    cld
    .irp reg,rax,rbx,rcx,rdx,rbp,rsi,rdi,r8,r9,r10,r11,r12,r13,r14,r15
        push \reg
    .endr
    mov rdi,rsp
    cmp qword ptr [rsp+120],32
    jb excepcion
    call nxk_irq64
    jmp restaurar
excepcion:
    mov rsi,cr2
    call nxk_atender64
#ifndef NXK_TEST
    /* La imagen normal nunca reanuda una excepción interna. */
1:  cli
    hlt
    jmp 1b
#endif
restaurar:
    .irp reg,r15,r14,r13,r12,r11,r10,r9,r8,rdi,rsi,rbp,rdx,rcx,rbx,rax
        pop \reg
    .endr
    add rsp,16
    iretq

#ifdef NXK_TEST
/* Los símbolos acotan las únicas instrucciones que admiten recuperación.
 * La prueba final deja RSP sobre la guarda sin tocar la pila del llamador. */
.global nxk_sondas64, tras_int3, sonda_ud, tras_ud, sonda_gp, tras_gp
.global sonda_nula, tras_nula, sonda_ro, tras_ro, sonda_pila, tras_pila, tras_nx
nxk_sondas64:
    mov r10,0x1122334455667788
    int3
tras_int3:
sonda_ud:
    ud2
tras_ud:
    mov eax,0xfff8
sonda_gp:
    mov ds,ax
tras_gp:
    xor eax,eax
sonda_nula:
    mov al,byte ptr [rax]
tras_nula:
    mov eax,0x10000
sonda_ro:
    mov byte ptr [rax],0
tras_ro:
    mov r11,rsp
    mov esp,0x81000
sonda_pila:
    push rax
tras_pila:
    mov rsp,r11
.global sonda_idt, tras_idt
    lea rax,[rip+nxk_tablas64]
sonda_idt:
    or byte ptr [rax],0
tras_idt:
    test edi,edi
    jz tras_nx
    mov eax,0x100000
    jmp rax
tras_nx:
    mov rax,r10
    ret
#endif
.section .note.GNU-stack,"",@progbits
