/* Ventana física compartida por el cargador y el núcleo. */
#ifndef NXK_LIMITE_RAM_H
#define NXK_LIMITE_RAM_H
#if defined(__x86_64__)
#define NXK_LIMITE_RAM 0xc0000000u
#else
#define NXK_LIMITE_RAM 0x40000000u
#endif
#define NXK_MAPAS_BYTES (NXK_LIMITE_RAM/4096u/8u*2u)
#define NXK_MAPAS_FIN (0x600000u+NXK_MAPAS_BYTES)
#endif
