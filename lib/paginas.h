/* Paginas fisicas de 4 KiB. x86 hasta 1 GiB y x64 hasta 16 GiB con hueco PCI. Cerrojo interno no recursivo. */
#ifndef NXK_PAGINAS_H
#define NXK_PAGINAS_H
#include "nxk.h"
#include "limite_ram.h"
struct __attribute__((packed)) nxk_region_ram {
    uint64_t base, longitud;
    uint32_t tipo;
};
int nxk_paginas_iniciar(const struct nxk_region_ram *mapa, unsigned cantidad);
int nxk_paginas_bios(void);
void *nxk_pagina_reservar(void); /* Devuelve cero si no quedan paginas; las entrega en cero. */
int nxk_pagina_liberar(void *pagina); /* Rechaza paginas ajenas, desalineadas y doble liberacion. */
/* Excluye del asignador el rango tocado, redondeando hacia afuera a 4 KiB. */
int nxk_paginas_reservar_region(uintptr_t inicio, uintptr_t longitud);
/* Bloques fisicos: cantidad y alineacion en paginas. Alineacion potencia de 2.
 * Liberar valida todo el rango antes de borrarlo; no comprueba identidad de bloque.
 * Fuera de IRQ. El llamador conserva la propiedad de los bloques. */
void *nxk_paginas_reservar_bloque(uint32_t cantidad,uint32_t alineacion);
int nxk_paginas_liberar_bloque(void *inicio,uint32_t cantidad);
#define NXK_PAGINAS_LISTA_MAX 154u
/* Reserva páginas físicas independientes en cero, en orden ascendente.
 * Salida kernel escribible para cantidad direcciones, fuera de las páginas
 * seleccionadas y los metadatos. En error conserva salida y asignador.
 * -1 contrato, -3 sin iniciar, -4 RAM insuficiente, -64 en otra arquitectura. */
int nxk_paginas_reservar_lista(uintptr_t *salida,uint32_t cantidad);
#if defined(__x86_64__)
/* Las mismas garantías, con límite inferior alineado. Sin alterar la pista
 * de las páginas bajas cuando queda espacio antes del límite. */
int nxk_paginas_desde(uintptr_t *salida,uint32_t cantidad,uintptr_t base);
#endif
/* Lista de 1..154 direcciones fisicas, sin exigir contiguidad. Copia y valida
 * toda la lista antes de borrar paginas; el rechazo no tiene efectos.
 * La lista kernel confiable puede residir dentro de una pagina que libera.
 * 0 exito; -1 null/cantidad/direccion/duplicados, -2 alguna no prestada,
 * -3 no iniciado, -64 otra arquitectura. Una CPU, sin concurrencia ni llamadas desde IRQ. */
int nxk_paginas_liberar_lista(const uintptr_t *paginas,uint32_t cantidad);
/* La retirada opcional se ejecuta una sola vez tras validar todo el lote,
 * antes de borrarlo. Solo kernel, síncrona, infalible y sin reentrar al
 * asignador. El contexto debe seguir vivo durante toda la llamada. */
int nxk_paginas_liberar_mapeadas(const uintptr_t *paginas,uint32_t cantidad,
                                 void (*retirar)(void *),void *contexto);
uint32_t nxk_paginas_libres(void);
uint32_t nxk_paginas_total(void);
/* Instantanea en paginas de 4 KiB. total es la capacidad inicial; excluidas
 * cuenta solo las retiradas despues por reservar_region, no huecos del BIOS.
 * mayor_bloque no garantiza una alineacion superior a una pagina. */
struct nxk_diagnostico_paginas {
    uint32_t total, libres, prestadas, excluidas, mayor_bloque, bloques_libres;
};
/* Consulta explicita O(paginas), sin asignaciones ni cambios del gestor.
 * Solo núcleo, fuera de IRQ. El recorrido mantiene el cerrojo del gestor.
 * salida debe apuntar a memoria kernel escribible fuera de los metadatos.
 * 0 exito; -1 nulo, -3 no iniciado, -2 incoherencia, -64 arquitectura no soportada.
 * En error no modifica salida. */
int nxk_paginas_diagnostico(struct nxk_diagnostico_paginas *salida);
#endif
