/* Admisión de secundarios durante un único arranque. El bit cero, del
 * procesador principal, sella la lista. Los índices válidos son 1..31. */
#ifndef NXK_ADMISION_SMP_H
#define NXK_ADMISION_SMP_H
#include <stdint.h>
struct nxk_admision_smp {
    uint32_t previstos; /* Inmutable tras arrancar el primer secundario. */
    uint32_t registro;  /* Inicialmente cero. No volver a abrir. */
};
static inline int nxk_admitir_ap(struct nxk_admision_smp *a,unsigned cpu) {
    if (!cpu || cpu>=32 || !(a->previstos&(1u<<cpu))) return 0;
    uint32_t bit=1u<<cpu;
    uint32_t previo=__atomic_load_n(&a->registro,__ATOMIC_ACQUIRE);
    while (!(previo&(1u|bit))) {
        if (__atomic_compare_exchange_n(&a->registro,&previo,previo|bit,0,
                                        __ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE)) return 1;
    }
    return 0;
}
static inline uint32_t nxk_admision_leer(const struct nxk_admision_smp *a) {
    return __atomic_load_n(&a->registro,__ATOMIC_ACQUIRE);
}
static inline uint32_t nxk_admision_cerrar(struct nxk_admision_smp *a) {
    return __atomic_fetch_or(&a->registro,1u,__ATOMIC_ACQ_REL)&~1u;
}
#endif
