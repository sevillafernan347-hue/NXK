/* Código y constantes de usuario, sin datos globales. Reservar 64 bytes de cabecera. */
ENTRY(usuario_entrada)
SECTIONS {
 . = 0x400000;
 .text : { *(.text.entry) *(.text*) }
 .rodata : { *(.rodata*) }
 ASSERT(. <= (DEFINED(nxk_nxe3) ? 0x403fc0 : 0x400fc0), "Aplicacion supera el limite NXE seleccionado")
 .data : { *(.data*) }
 .bss (NOLOAD) : { *(.bss*) *(COMMON) }
 ASSERT(SIZEOF(.data) == 0 && SIZEOF(.bss) == 0, "Usuario aun no admite datos globales")
 /DISCARD/ : { *(.eh_frame*) *(.comment*) *(.note*) }
}
