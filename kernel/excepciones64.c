/* Excepciones de modo largo con TSS e IST privadas para BSP y AP. */
#include "excepciones64.h"
#include "paginacion.h"
#include "smp64.h"
#include <stddef.h>
struct __attribute__((packed)) descriptor64 { uint16_t limite; uintptr_t base; };
struct __attribute__((packed)) puerta64 {
    uint16_t bajo,cs;
    uint8_t ist,atributo;
    uint16_t medio;
    uint32_t alto,reservado;
};
struct __attribute__((packed)) tss64 {
    uint32_t reservado;
    uint64_t rsp[3],cero,ist[7],otro;
    uint16_t fin,io;
};
_Static_assert(sizeof(struct puerta64)==16 && sizeof(struct tss64)==104 &&
               offsetof(struct tss64,ist)==36,"Disposición de tablas x64");
_Static_assert(sizeof(struct nxk_marco64)==176 && offsetof(struct nxk_marco64,vector)==120,
               "Marco de excepciones x64");
unsigned char nxk_ist64[NXK_IST_CANTIDAD][NXK_IST_BYTES] __attribute__((aligned(4096)));
/* La CPU escribe el bit ocupado al ejecutar LTR. Después de cargar TR
 * las tablas quedan en su propia página protegida contra escritura. */
struct __attribute__((aligned(4096))) nxk_tablas64 {
    struct puerta64 idt[NXK_SERVICIO64+1];
    uint64_t gdt[8];
    struct tss64 tss;
};
_Static_assert(sizeof(struct nxk_tablas64)==4096,"Una página para las tablas del BSP");
struct nxk_tablas64 nxk_tablas64;
extern const uintptr_t nxk_vectores64[NXK_SERVICIO64+1];
static uint16_t selector;
static int detenido;
/* Solo salida y servicios se pueden invocar desde CPL3. */
static unsigned atributos(unsigned v) { return v>=NXK_SALIDA64 ? 0xee : 0x8e; }
static unsigned pila(unsigned v) {
    if (v>=NXK_SALIDA64) return 7;
    if (v>=32) return 6;
    if (v==14) return 2;
    if (v==8) return 3;
    if (v==2) return 4;
    if (v==18) return 5;
    return 1;
}
static uintptr_t cima(unsigned i) { return (uintptr_t)nxk_ist64[i]+NXK_IST_BYTES; }
static uint64_t descriptor_tss_para(uintptr_t a) {
    return (sizeof(nxk_tablas64.tss)-1) | ((a&0xffffffu)<<16) | (UINT64_C(0x89)<<40) |
           ((a&0xff000000u)<<32);
}
static uint64_t descriptor_tss(void) {
    return descriptor_tss_para((uintptr_t)&nxk_tablas64.tss);
}
void nxk_excepciones_ap64(unsigned cpu) {
    struct nxk_tablas64 *t=(void *)NXK_TABLAS_AP(cpu);
    *t=nxk_tablas64;
    t->gdt[4]=descriptor_tss_para((uintptr_t)&t->tss);
    t->gdt[5]=(uintptr_t)&t->tss>>32;
    for (unsigned i=0;i<NXK_IST_CANTIDAD;++i)
        t->tss.ist[i]=NXK_IST_AP(cpu)+(i+1)*NXK_IST_BYTES;
    const struct descriptor64 gd={sizeof(t->gdt)-1,(uintptr_t)t->gdt};
    const struct descriptor64 id={sizeof(t->idt)-1,(uintptr_t)t->idt};
    __asm__ volatile("lgdt %0; ltr %w2; lidt %1"::"m"(gd),"m"(id),"r"(32):"memory");
    nxk_sellar_ap64(cpu);
}
void nxk_excepciones_iniciar(void) {
    /* UEFI entra con CS=8, BIOS con CS=24. Conservar ambos descriptores
     * de código y el segmento de datos para los retornos de IRETQ. */
    __asm__ volatile("mov %%cs,%0":"=r"(selector));
    nxk_tablas64.gdt[1]=nxk_tablas64.gdt[3]=UINT64_C(0x00af9b000000ffff);
    nxk_tablas64.gdt[2]=UINT64_C(0x00cf93000000ffff);
    nxk_tablas64.gdt[4]=descriptor_tss();
    nxk_tablas64.gdt[5]=(uintptr_t)&nxk_tablas64.tss>>32;
    /* Marcar Accedido de antemano. La GDT queda de solo lectura. */
    nxk_tablas64.gdt[6]=UINT64_C(0x00affb000000ffff);
    nxk_tablas64.gdt[7]=UINT64_C(0x00cff3000000ffff);
    nxk_tablas64.tss.io=sizeof(nxk_tablas64.tss);
    for (unsigned i=0;i<NXK_IST_CANTIDAD;++i) nxk_tablas64.tss.ist[i]=cima(i);
    for (unsigned i=0;i<=NXK_SERVICIO64;++i) {
        uintptr_t a=nxk_vectores64[i];
        nxk_tablas64.idt[i]=(struct puerta64){a,selector,pila(i),atributos(i),a>>16,a>>32,0};
    }
    const struct descriptor64 gd={sizeof(nxk_tablas64.gdt)-1,(uintptr_t)nxk_tablas64.gdt};
    const struct descriptor64 id={sizeof(nxk_tablas64.idt)-1,(uintptr_t)nxk_tablas64.idt};
    __asm__ volatile("cli; lgdt %0; ltr %w2; lidt %1"::"m"(gd),"m"(id),"r"(32):"memory");
}
int nxk_excepciones64_estado(void) {
    struct descriptor64 gd,id;
    uint16_t tr,cs;
    __asm__ volatile("sgdt %0; sidt %1; str %2; mov %%cs,%3"
                     :"=m"(gd),"=m"(id),"=r"(tr),"=r"(cs));
    unsigned cpu=nxk_smp64_relevo();
    const struct nxk_tablas64 *t=cpu ? (const void *)NXK_TABLAS_AP(cpu) : &nxk_tablas64;
    if ((!cpu && cs!=selector) || (cs!=8 && cs!=24) || tr!=32 ||
        gd.base!=(uintptr_t)t->gdt || gd.limite!=sizeof(t->gdt)-1 ||
        id.base!=(uintptr_t)t->idt || id.limite!=sizeof(t->idt)-1) return -1;
    /* LTR marca el descriptor de TSS como ocupado. */
    if (t->gdt[6]!=UINT64_C(0x00affb000000ffff) ||
        t->gdt[7]!=UINT64_C(0x00cff3000000ffff) ||
        t->gdt[1]!=UINT64_C(0x00af9b000000ffff) ||
        t->gdt[3]!=t->gdt[1] ||
        t->gdt[2]!=UINT64_C(0x00cf93000000ffff) ||
        t->gdt[4]!=(descriptor_tss_para((uintptr_t)&t->tss)|(UINT64_C(2)<<40)) ||
        t->gdt[5]!=((uintptr_t)&t->tss>>32) || t->tss.io!=sizeof(t->tss)) return -2;
    for (unsigned i=0;i<NXK_IST_CANTIDAD;++i)
        if (t->tss.ist[i]!=(cpu ? NXK_IST_AP(cpu)+(i+1)*NXK_IST_BYTES : cima(i))) return -3;
    for (unsigned i=0;i<=NXK_SERVICIO64;++i) {
        const struct puerta64 *p=&t->idt[i];
        uintptr_t a=p->bajo|((uintptr_t)p->medio<<16)|((uintptr_t)p->alto<<32);
        if (p->cs!=selector || p->ist!=pila(i) || p->atributo!=atributos(i) ||
            p->reservado || a!=nxk_vectores64[i]) return -4;
    }
    return 0;
}
#ifdef NXK_TEST
extern uint64_t nxk_sondas64(unsigned nx);
extern char tras_int3[],sonda_ud[],tras_ud[],sonda_gp[],tras_gp[],sonda_nula[],tras_nula[],
            sonda_ro[],tras_ro[],sonda_pila[],tras_pila[],sonda_idt[],tras_idt[],tras_nx[];
struct caso64 { uint32_t vector,error; uintptr_t instruccion,retorno,cr2; };
static const struct caso64 casos[]={
    {3,0,(uintptr_t)tras_int3,(uintptr_t)tras_int3,0},
    {6,0,(uintptr_t)sonda_ud,(uintptr_t)tras_ud,0},
    {13,0xfff8,(uintptr_t)sonda_gp,(uintptr_t)tras_gp,0},
    {14,0,(uintptr_t)sonda_nula,(uintptr_t)tras_nula,0},
    {14,3,(uintptr_t)sonda_ro,(uintptr_t)tras_ro,0x10000},
    {14,2,(uintptr_t)sonda_pila,(uintptr_t)tras_pila,0},
    {14,3,(uintptr_t)sonda_idt,(uintptr_t)tras_idt,(uintptr_t)&nxk_tablas64},
    {14,17,0x100000,(uintptr_t)tras_nx,0x100000}
};
static volatile unsigned paso,limite;
int nxk_excepciones64_probar(void) {
    if (!nxk_paginacion_es_guarda((void *)(nxk_tope_guarda64-4096))) return 1;
    for (unsigned i=0;i<NXK_IST_CANTIDAD;++i)
        if (!nxk_paginacion_es_guarda(nxk_ist64[i]) ||
            nxk_paginacion_es_guarda(nxk_ist64[i]+4096)) return 1;
    unsigned nx=nxk_paginacion_nx();
    paso=0;
    unsigned cantidad=sizeof(casos)/sizeof(casos[0])-(nx ? 0 : 1);
    limite=cantidad;
    uint64_t marca=nxk_sondas64(nx);
    limite=0;
    return marca!=UINT64_C(0x1122334455667788) || paso!=cantidad ||
           nxk_excepciones64_estado() || nxk_paginacion_diagnostico();
}
#endif
void nxk_atender64(struct nxk_marco64 *m,uint64_t cr2) {
#ifdef NXK_TEST
    unsigned n=paso;
    if (n<limite && n<sizeof(casos)/sizeof(casos[0])) {
        const struct caso64 *c=&casos[n];
        if (m->cs==selector && m->vector==c->vector && m->error==c->error &&
            m->rip==c->instruccion && (m->vector!=14 || n==5 || cr2==c->cr2) &&
            m->r10==UINT64_C(0x1122334455667788) && (n!=5 || (m->rsp==nxk_tope_guarda64 && cr2==m->rsp-8)) &&
            (uintptr_t)(m+1)==cima(pila(c->vector)-1)) {
            m->rip=c->retorno;
            paso=n+1;
            return;
        }
    }
#endif
    /* Evitar reentrar en los controladores de salida si falla el informe. */
    if (__atomic_exchange_n(&detenido,1,__ATOMIC_RELAXED))
        for (;;) __asm__ volatile("cli; hlt");
    nxk_fatal64(m,cr2);
}
