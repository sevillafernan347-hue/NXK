/* Exclusión corta x86. No recursiva. No usar en NMI ni dormir dentro.
 * El llamador debe adquirir siempre los cerrojos en el mismo orden. */
#ifndef NXK_CERROJO_H
#define NXK_CERROJO_H
#include <stdint.h>
struct nxk_cerrojo { uint32_t ocupado; };
struct nxk_guardia { struct nxk_cerrojo *cerrojo; uint32_t flags; };
_Static_assert(__atomic_always_lock_free(4,0),"Se necesita intercambio atómico de 32 bits");
static inline struct nxk_guardia nxk_entrar(struct nxk_cerrojo *c) {
    uint32_t flags=0;
#if !__STDC_HOSTED__
    /* En el núcleo, impedir reentrada local antes de competir por el turno.
     * La prueba nativa de hilos no tiene privilegios para cambiar IF. */
#if defined(__x86_64__)
    uintptr_t rflags;
    __asm__ volatile("pushfq; popq %0; cli":"=r"(rflags)::"memory");
    flags=(uint32_t)rflags;
#else
    __asm__ volatile("pushfl; popl %0; cli":"=r"(flags)::"memory");
#endif
#endif
    while (__atomic_exchange_n(&c->ocupado,1,__ATOMIC_ACQUIRE))
        while (__atomic_load_n(&c->ocupado,__ATOMIC_RELAXED))
            __asm__ volatile("pause");
    return (struct nxk_guardia){c,flags};
}
static inline void nxk_salir(struct nxk_guardia *g) {
    __atomic_store_n(&g->cerrojo->ocupado,0,__ATOMIC_RELEASE);
#if !__STDC_HOSTED__
    if (g->flags&0x200u) __asm__ volatile("sti":::"memory");
#endif
}
/* El compilador libera también al salir por un retorno de error. */
#define NXK_GUARDIA(nombre,c) \
    struct nxk_guardia nombre __attribute__((cleanup(nxk_salir)))=nxk_entrar(c)
#endif
