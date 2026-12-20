/* Coordinación interna de las raíces privadas x86. Sin cambios en la ABI. */
#ifndef NXK_TLB_H
#define NXK_TLB_H
#include "cerrojo.h"
#include "paginacion.h"
#define NXK_TLB_CPU_MAX 32u

/* Conectar una sola vez en arranque, antes de usar raíces privadas.
 * El índice lógico es estable y único. Avisar envía IPI sin esperar al
 * receptor. El receptor llama a atender con interrupciones deshabilitadas,
 * en una pila de núcleo compartida y sin cerrojos. */
int nxk_tlb_conectar(unsigned cantidad,unsigned (*indice)(void),void (*avisar)(uint32_t));
int nxk_tlb_atender(void);

/* Orden obligatorio: espacios y después asignador físico. Salir de la
 * sección crítica libera también todas las CPU apartadas, incluso en error. */
struct nxk_guardia nxk_mapas_entrar(void);
void nxk_mapas_salir(struct nxk_guardia *g);
#define NXK_MAPAS() struct nxk_guardia mapas __attribute__((cleanup(nxk_mapas_salir)))=nxk_mapas_entrar()

/* Solo bajo NXK_MAPAS. Cada operación puede apartar una raíz como máximo.
 * Fallar antes de tocar tablas si faltan confirmaciones. */
int nxk_tlb_cambiar(uint32_t raiz);
uint32_t nxk_tlb_usuarios(uint32_t raiz);
int nxk_tlb_apartar(uint32_t raiz);

#if __STDC_HOSTED__
/* En la prueba de hilos cada contexto tiene su propio registro de prueba. */
uint32_t nxk_tlb_leer(void);
void nxk_tlb_cargar(uint32_t raiz);
#else
static inline uint32_t nxk_tlb_leer(void) {
    uint32_t raiz;
    __asm__ volatile("mov %%cr3,%0":"=r"(raiz)::"memory");
    return raiz;
}
static inline void nxk_tlb_cargar(uint32_t raiz) {
    __asm__ volatile("mov %0,%%cr3"::"r"(raiz):"memory");
}
#endif
#endif
