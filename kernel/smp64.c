/* Un trabajador xAPIC. El BSP es el único productor y espera la retirada
 * de CR3 antes de volver a observar, migrar o liberar el proceso cedido. */
#include "smp64.h"
#include "acpi.h"
#include "paginacion.h"

extern const unsigned char nxk_ap64[];
uintptr_t nxk_raiz_ap64;
const uintptr_t nxk_cima_ap64=NXK_CIMA_AP;
static uint32_t id_ap;
static uint64_t turnos;
static unsigned intentado,pulsos;
enum { INACTIVO, DISPONIBLE, TRABAJO, ERROR_AP };
static unsigned estado;
static void *encargo;

static unsigned fase(void) { return __atomic_load_n(&estado,__ATOMIC_ACQUIRE); }
static void cambiar(unsigned valor) { __atomic_store_n(&estado,valor,__ATOMIC_RELEASE); }
unsigned nxk_smp64_activo(void) { return fase()==DISPONIBLE; }
uint32_t nxk_smp64_id(void) { return id_ap; }
uint64_t nxk_smp64_turnos(void) { return __atomic_load_n(&turnos,__ATOMIC_RELAXED); }
static uint32_t leer(unsigned reg) {
    return *(volatile uint32_t *)(NXK_VIRTUAL_APIC+reg);
}
static void escribir(unsigned reg,uint32_t valor) {
    *(volatile uint32_t *)(NXK_VIRTUAL_APIC+reg)=valor;
    (void)leer(0x20);
}
static int esperar_icr(void) {
    for (unsigned i=0;i<100000;++i) {
        if (!(leer(0x300)&0x1000)) return 0;
        __asm__ volatile("pause");
    }
    return -1;
}
static int enviar(uint32_t comando) {
    if (esperar_icr()) return -1;
    escribir(0x310,id_ap<<24);
    escribir(0x300,comando);
    return esperar_icr();
}
static void pausa_pit(unsigned n) {
    uint64_t antes=nxk_reloj64_ticks();
    while (nxk_reloj64_ticks()-antes<n) __asm__ volatile("hlt");
}
int nxk_smp64_iniciar(void) {
    if (intentado) return nxk_smp64_activo() ? 0 : -1;
    if (!nxk_paginacion_nx() || nxk_reloj64_estado() || nxk_excepciones64_estado()) return -2;
    struct nxk_madt m;
    struct nxk_xapic apic;
    uint32_t a,b,c,d;
    __asm__ volatile("cpuid":"=a"(a),"=b"(b),"=c"(c),"=d"(d):"a"(1));
    if (!(d&512) || !(d&32) || nxk_acpi_detectar(&m)) return -3;
    __asm__ volatile("rdmsr":"=a"(a),"=d"(d):"c"(0x1b));
    if (nxk_madt_xapic(&m,b>>24,a|((uint64_t)d<<32),&apic) ||
        apic.secundario==UINT32_MAX) return -4;
    uintptr_t inicio=(uintptr_t)nxk_ap64;
    if ((inicio&4095) || inicio<0x10000 || inicio>=0x28000) return -5;
    intentado=1;
    id_ap=apic.secundario;
    __asm__ volatile("mov %%cr3,%0":"=r"(nxk_raiz_ap64));
    if (nxk_mapear_apic64(apic.base) || (leer(0x20)>>24)!=apic.arranque) return -6;
    if (enviar(0xc500)) return -7;
    pausa_pit(3);
    if (enviar(0x600|(inicio>>12))) return -8;
    for (unsigned i=0;i<100 && fase()==INACTIVO;++i) pausa_pit(1);
    /* El AP marca la TSS ocupada con LTR antes de sellar la página. */
    __asm__ volatile("invlpg (%0)"::"r"((uintptr_t)NXK_TABLAS_AP):"memory");
    if (fase()!=DISPONIBLE) { cambiar(ERROR_AP); return -9; }
    return 0;
}
int nxk_irq_ap64(const struct nxk_marco64 *m) {
    if ((uintptr_t)(m+1)!=NXK_IST_AP+6*NXK_IST_BYTES || m->error)
        nxk_fatal64(m,0);
    if (m->vector==47) return 0;
    if (m->vector!=32 || !(leer(0x110)&1)) nxk_fatal64(m,0);
    escribir(0xb0,0);
    __atomic_add_fetch(&pulsos,1,__ATOMIC_RELAXED);
    return 1;
}
_Noreturn void nxk_secundario64(void) {
    nxk_excepciones_ap64();
    if ((leer(0x20)>>24)!=id_ap || nxk_paginacion_diagnostico()) goto detener;
    /* La fuente local solo desaloja al trabajador. El PIT del BSP mantiene
     * el reloj global. No se presupone una frecuencia física del bus. */
    escribir(0xf0,0x100|47);
    escribir(0x80,0);
    escribir(0x3e0,3);
    escribir(0x320,0x20000|32);
    escribir(0x380,625000);
    while (__atomic_load_n(&pulsos,__ATOMIC_RELAXED)<2)
        __asm__ volatile("sti; hlt; cli":::"memory");
    unsigned inicio=INACTIVO;
    if (!__atomic_compare_exchange_n(&estado,&inicio,DISPONIBLE,0,__ATOMIC_RELEASE,__ATOMIC_RELAXED))
        goto detener;
    for (;;) {
        if (fase()==ERROR_AP) break;
        if (fase()!=TRABAJO) {
            __asm__ volatile("sti; hlt; cli":::"memory");
            continue;
        }
        if (nxk_despachar64(encargo,1)) break;
        __asm__ volatile("cli":::"memory");
        __atomic_add_fetch(&turnos,1,__ATOMIC_RELAXED);
        cambiar(DISPONIBLE);
    }
detener:
    cambiar(ERROR_AP);
    for (;;) __asm__ volatile("cli; hlt");
}
int nxk_smp64_publicar(void *proceso) {
    if (!proceso || fase()!=DISPONIBLE) return -1;
    encargo=proceso;
    cambiar(TRABAJO);
    return 0;
}
int nxk_smp64_esperar(void) {
    uint64_t antes=nxk_reloj64_ticks();
    while (fase()==TRABAJO) {
        /* No volver al monitor con una raíz de usuario aún activa. */
        if (nxk_reloj64_ticks()-antes>200) __asm__ volatile("ud2");
        __asm__ volatile("hlt");
    }
    return fase()==DISPONIBLE ? 0 : -1;
}
