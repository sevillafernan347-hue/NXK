/* Ventana física compartida por el cargador y el núcleo. */
#ifndef NXK_LIMITE_RAM_H
#define NXK_LIMITE_RAM_H
#if defined(__x86_64__)
/* El cuarto GiB contiene ventanas PCI y puede alojar GOP. */
#define NXK_FIN_BAJA 0xc0000000u
#define NXK_INICIO_ALTA 0x100000000ull
#define NXK_BANCO_OCHO 0x200000000ull
#define NXK_BANCO_DIECISEIS 0x400000000ull
#define NXK_LIMITE_RAM 0x800000000ull
#else
#define NXK_LIMITE_RAM 0x40000000u
#define NXK_FIN_BAJA NXK_LIMITE_RAM
#endif
#define NXK_MAPAS_BYTES (NXK_LIMITE_RAM/4096u/8u*2u)
#define NXK_MAPAS_FIN (0x600000u+NXK_MAPAS_BYTES)
#endif
