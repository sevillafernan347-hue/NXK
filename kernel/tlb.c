/* Mapas x86 gestionados. Las páginas privadas no son globales y no se
 * utiliza PCID. Pasar por CR3 del núcleo descarta las traducciones privadas
 * y la carga de regreso incorpora también el PDPT nuevo en modo PAE. */
#if defined(__i386__)
#include "tlb.h"
static struct nxk_cerrojo mapas_privados;
static unsigned cantidad=1;
static unsigned (*indice_cpu)(void);
static void (*enviar)(uint32_t);
static uint32_t raices[NXK_TLB_CPU_MAX]; /* Cero equivale al mapa del núcleo. */
static uint32_t pendientes;
static int iniciado;
/* Solo el escritor publica una raíz alineada. La CPU destino confirma
 * añadiendo el bit 0 una vez que ya está en el CR3 del núcleo. */
static uint32_t solicitudes[NXK_TLB_CPU_MAX];

int nxk_tlb_conectar(unsigned n,unsigned (*indice)(void),void (*avisar)(uint32_t)) {
    NXK_GUARDIA(g,&mapas_privados);
    if (iniciado || indice_cpu || n<2 || n>NXK_TLB_CPU_MAX ||
        !indice || !avisar || indice()>=n) return -1;
    cantidad=n;
    indice_cpu=indice;
    enviar=avisar;
    return 0;
}
static unsigned actual(void) { return indice_cpu ? indice_cpu() : 0; }

struct nxk_guardia nxk_mapas_entrar(void) {
    struct nxk_guardia g=nxk_entrar(&mapas_privados);
    iniciado=1;
    return g;
}
void nxk_mapas_salir(struct nxk_guardia *g) {
    /* Publicar los cambios de tablas antes de permitir la recarga. */
    while (pendientes) {
        unsigned i=__builtin_ctz(pendientes);
        __atomic_store_n(&solicitudes[i],0,__ATOMIC_RELEASE);
        pendientes&=pendientes-1;
    }
    nxk_salir(g);
}

static int coincide(unsigned cpu) {
    return cpu<cantidad && nxk_tlb_leer()==(raices[cpu] ? raices[cpu] : NXK_RAIZ_KERNEL);
}
int nxk_tlb_cambiar(uint32_t raiz) {
    unsigned cpu=actual();
    if (!raiz || (raiz&4095u) || pendientes || !coincide(cpu)) return -3;
    if (nxk_tlb_leer()!=raiz) nxk_tlb_cargar(raiz);
    raices[cpu]=raiz==NXK_RAIZ_KERNEL ? 0 : raiz;
    return 0;
}
uint32_t nxk_tlb_usuarios(uint32_t raiz) {
    uint32_t mascara=0;
    for (unsigned i=0;i<cantidad;++i)
        if (raices[i]==raiz) mascara|=1u<<i;
    return mascara;
}

/* No adquirir cerrojos, reservar memoria ni esperar al emisor de la IPI
 * antes de confirmar. Una notificación tardía sin solicitud es inocua. */
int nxk_tlb_atender(void) {
    unsigned cpu=actual();
    if (cpu>=cantidad) return -1;
    uint32_t *buzon=&solicitudes[cpu];
    uint32_t raiz=__atomic_load_n(buzon,__ATOMIC_ACQUIRE);
    if (!raiz || (raiz&1u)) return 0;
    if (nxk_tlb_leer()!=raiz) return -1;
    nxk_tlb_cargar(NXK_RAIZ_KERNEL);
    uint32_t pedido=raiz;
    int aceptada=__atomic_compare_exchange_n(buzon,&pedido,raiz|1u,0,
                                             __ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE);
    if (aceptada)
        while (__atomic_load_n(buzon,__ATOMIC_ACQUIRE)==(raiz|1u))
            __asm__ volatile("pause");
    nxk_tlb_cargar(raiz);
    return aceptada;
}

int nxk_tlb_apartar(uint32_t raiz) {
    unsigned cpu=actual();
    if (pendientes || !raiz || (raiz&4095u) || raiz==NXK_RAIZ_KERNEL || !coincide(cpu)) return -3;
    uint32_t remotas=nxk_tlb_usuarios(raiz)&~(1u<<cpu);
    if (!remotas) return 0;
    pendientes=remotas;
    for (uint32_t m=remotas;m;m&=m-1)
        __atomic_store_n(&solicitudes[__builtin_ctz(m)],raiz,__ATOMIC_RELEASE);
    enviar(remotas);
    /* Plazo por iteraciones. No depender del PIT con IF a cero. Una CPU
     * que aún no puede atender hace fallar la operación sin liberar marcos. */
    for (unsigned vuelta=0;vuelta<1000000u;++vuelta) {
        for (uint32_t m=remotas;m;m&=m-1) {
            unsigned i=__builtin_ctz(m);
            if (__atomic_load_n(&solicitudes[i],__ATOMIC_ACQUIRE)==(raiz|1u))
                remotas&=~(1u<<i);
        }
        if (!remotas) return 0;
        __asm__ volatile("pause");
    }
    return -3;
}
#endif
