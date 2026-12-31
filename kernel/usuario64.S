/* Programas internos independientes de posición. Solo se copian estas
 * instrucciones en la página de código de cada espacio privado. */
.intel_syntax noprefix
.section .rodata
.global trabajo64,fin_trabajo64,sondas_cpl3,fin_sondas_cpl3
trabajo64:
    /* La misma dirección de datos y el mismo RSP en todos los procesos. */
    mov rbx,0x8000001000
    mov ax,cs
    and eax,3
    cmp eax,3
    jne incoherente
    mov r12,rdi
    push rdi
    mov [rbx],rdi
    /* Sin llamadas ni cesiones: solo IRQ0 puede interrumpir el bucle.
     * El núcleo publica los pulsos recibidos en la segunda palabra. */
contar:
    inc r13
    cmp [rbx+8],rsi
    jb contar
    cmp [rbx],r12
    jne incoherente
    pop rax
    cmp rax,r12
    jne incoherente
    mov [rbx+16],r13
    int 48
incoherente:
    ud2
fin_trabajo64:

/* Casos de aislamiento elegidos por el núcleo. Un retorno normal en
 * cualquiera de estos casos hace fallar la verificación. */
sondas_cpl3:
    mov rbx,0x8000000000
    cmp esi,1
    jne escritura
    mov eax,dword ptr [0x10000]
    jmp inesperado
escritura:
    cmp esi,2
    jne datos
    mov byte ptr [rbx],0
    jmp inesperado
datos:
    cmp esi,3
    jne guarda
    add rbx,4096
    jmp rbx
guarda:
    cmp esi,4
    jne privilegio
    lea rsp,[rbx+0x3000]
    push rax
    jmp inesperado
privilegio:
    cmp esi,5
    jne puerta
    cli
    jmp inesperado
puerta:
    int 32
inesperado:
    xor eax,eax
    int 48
fin_sondas_cpl3:
.section .note.GNU-stack,"",@progbits
