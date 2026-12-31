/* Cambio cooperativo x64, ABI System V. Se llama fuera de IRQ.
 * Guardar los seis registros no volátiles y conservar el retorno en pila.
 * El núcleo se compila sin zona roja, SIMD ni estado de coma flotante. */
.intel_syntax noprefix
.section .text
.global nxk_cambiar_tarea
nxk_cambiar_tarea:
    push rbp
    push rbx
    push r12
    push r13
    push r14
    push r15
    mov [rdi],rsp
    mov rsp,rsi
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret
.section .note.GNU-stack,"",@progbits
