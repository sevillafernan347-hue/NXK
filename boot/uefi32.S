/* Transferencia final IA32 desde memoria identidad del firmware.
 * Instala segmentos compatibles con la entrada NEXTRY y su pila reservada. */
.text
.globl _entrar_nxk
_entrar_nxk:
    cli
    cld
    lgdt descriptor_nxk
    ljmp $8, $segmentos_nxk
segmentos_nxk:
    movw $16, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %ss
    movw %ax, %fs
    movw %ax, %gs
    # Tope de la pila realmente reservada por el cargador IA32.
    movl 0x5008, %esp
    movl %cr0, %eax
    andl $0x7fffffff, %eax
    movl %eax, %cr0
    /* El destino se reservó como datos. Tras salir del firmware e instalar
     * nuestro entorno, copiar palabras y los últimos 0..3 bytes. */
    movl $_carga_inicio, %esi
    movl $_carga_fin, %ecx
    subl %esi, %ecx
    movl %ecx, %edx
    shrl $2, %ecx
    movl $0x10000, %edi
    rep movsl
    movl %edx, %ecx
    andl $3, %ecx
    rep movsb
    movl $0x10000, %eax
    jmp *%eax
descriptor_nxk:
    .word 23
    .long 0x5400
