/* Planificador de procesos de usuario en modo largo. Solo BSP, sin SMP.
 * El núcleo decide qué programa integrado se copia. No acepta punteros de
 * usuario para cargar código ni para recuperar el contexto privilegiado. */
#include "procesos64.h"
#include "excepciones64.h"
#include "paginas.h"
#include "paginacion.h"
#include "tareas.h"

#define BASE64 UINT64_C(0x8000000000)
#define PILA64 (BASE64+0x3000)
#define TOPE64 (PILA64+4096)
enum { RAIZ, PDPT, DIRECTORIO, TABLA, CODIGO, DATOS, PILA, MARCOS };
struct proceso64 {
    struct nxk_info64 info;
    struct nxk_marco64 marco;
    uint32_t paginas[MARCOS];
};
static struct proceso64 grupo[NXK_P64_MAX],*actual;
static uint32_t generacion[NXK_P64_MAX];
static unsigned cursor;
extern const unsigned char trabajo64[],fin_trabajo64[],sondas_cpl3[],fin_sondas_cpl3[];
extern void nxk_entrar64(struct nxk_marco64 *m,uintptr_t raiz);
_Static_assert(offsetof(struct nxk_marco64,cs)==144,"CS en el puente x64");

static uintptr_t cr3(void) {
    uintptr_t r;
    __asm__ volatile("mov %%cr3,%0":"=r"(r));
    return r;
}
static int disponible(void) {
    return !actual && !nxk_tarea_actual() && nxk_paginacion_nx() &&
           !nxk_reloj64_estado() && !nxk_excepciones64_estado() && !nxk_paginacion_diagnostico();
}
static uint64_t *pagina(struct proceso64 *p,unsigned n) {
    return (uint64_t *)(uintptr_t)p->paginas[n];
}
/* Auditar el grupo fuera de IRQ, una vez por lote de despachos. Solo la CPU
 * puede actualizar Accedido y Sucio en las entradas presentes. No seguir
 * punteros leídos de las tablas para inspeccionar los niveles inferiores. */
int nxk_procesos64_diagnostico(void) {
    if (actual) return -1;
    uint32_t usados[NXK_P64_MAX*MARCOS];
    unsigned n=0;
    for (unsigned i=0;i<NXK_P64_MAX;++i) {
        struct proceso64 *p=&grupo[i];
        if (!p->info.estado) continue;
        if (p->info.id!=((generacion[i]<<8)|(i+1)) || p->info.estado==P64_EJECUTANDO ||
            p->info.estado>P64_FALLO) return -2;
        for (unsigned j=0;j<MARCOS;++j) {
            uint32_t a=p->paginas[j];
            if ((a&4095) || a<0x800000u || a>=0x40000000u) return -3;
            for (unsigned k=0;k<n;++k) if (a==usados[k]) return -3;
            usados[n++]=a;
        }
        const uint64_t esperadas[4][4]={
            {((const uint64_t *)cr3())[0]&~UINT64_C(4),p->paginas[PDPT]|7u},
            {p->paginas[DIRECTORIO]|7u},
            {p->paginas[TABLA]|7u},
            {p->paginas[CODIGO]|5u,p->paginas[DATOS]|7u|NXK_PAGINA_NX,0,
             p->paginas[PILA]|7u|NXK_PAGINA_NX}
        };
        for (unsigned nivel=RAIZ;nivel<=TABLA;++nivel) {
            const uint64_t *tabla=pagina(p,nivel);
            for (unsigned j=0;j<512;++j) {
                uint64_t v=j<4 ? esperadas[nivel][j] : 0;
                if ((tabla[j]^v)&~(v ? UINT64_C(0x60) : 0)) return -4;
            }
        }
    }
    return 0;
}
static int crear(unsigned pulsos,unsigned sonda,uint32_t *id) {
    if (!id || !pulsos || pulsos>128 || sonda>6 || !disponible()) return -1;
    unsigned i=0;
    while (i<NXK_P64_MAX && (grupo[i].info.estado || generacion[i]==0xffffffu)) ++i;
    if (i==NXK_P64_MAX) return -2;
    struct proceso64 *p=&grupo[i];
    const unsigned char *inicio=sonda ? sondas_cpl3 : trabajo64;
    uintptr_t longitud=(uintptr_t)(sonda ? fin_sondas_cpl3 : fin_trabajo64)-(uintptr_t)inicio;
    if (!longitud || longitud>4096 || nxk_paginas_reservar_lista(p->paginas,MARCOS)) return -3;

    /* El asignador entrega marcos distintos y limpios. PML4[0] tiene U/S=0
     * incluso si una hoja inferior se marca por error como de usuario. */
    pagina(p,RAIZ)[0]=((const uint64_t *)cr3())[0]&~UINT64_C(4);
    pagina(p,RAIZ)[1]=p->paginas[PDPT]|7u;
    pagina(p,PDPT)[0]=p->paginas[DIRECTORIO]|7u;
    pagina(p,DIRECTORIO)[0]=p->paginas[TABLA]|7u;
    uint64_t *pt=pagina(p,TABLA);
    pt[0]=p->paginas[CODIGO]|5u;
    pt[1]=p->paginas[DATOS]|7u|NXK_PAGINA_NX;
    /* pt[2] ausente entre datos y pila. Tampoco se mapea pt[4]. */
    pt[3]=p->paginas[PILA]|7u|NXK_PAGINA_NX;
    memcpy(pagina(p,CODIGO),inicio,longitud);
    uint32_t nuevo=(++generacion[i]<<8)|(i+1);
    p->marco=(struct nxk_marco64){
        .rip=BASE64,.rsp=TOPE64,.cs=NXK_CS_USUARIO64,.ss=NXK_SS_USUARIO64,
        .flags=0x202,.rdi=UINT64_C(0x1234567800000000)|nuevo,.rsi=sonda ? sonda : pulsos
    };
    p->info=(struct nxk_info64){.id=nuevo,.estado=P64_LISTO};
    *id=nuevo;
    return 0;
}
int nxk_proceso64_crear(uint32_t pulsos,uint32_t *id) { return crear(pulsos,0,id); }
int nxk_proceso64_info(unsigned i,struct nxk_info64 *salida) {
    if (i>=NXK_P64_MAX || !salida || !grupo[i].info.estado) return -1;
    *salida=grupo[i].info;
    return 0;
}
int nxk_proceso64_liberar(uint32_t id) {
    unsigned i=(id&255u)-1;
    if (actual || i>=NXK_P64_MAX || grupo[i].info.id!=id || grupo[i].paginas[RAIZ]==cr3())
        return -1;
    if (nxk_paginas_liberar_lista(grupo[i].paginas,MARCOS)) return -2;
    memset(&grupo[i],0,sizeof(grupo[i]));
    return 0;
}
int nxk_procesos64_limpiar(void) {
    for (unsigned i=0;i<NXK_P64_MAX;++i)
        if (grupo[i].info.estado && nxk_proceso64_liberar(grupo[i].info.id)) return -1;
    cursor=0;
    return 0;
}

/* Entrada desde IST con IF=0. Cero vuelve al mismo marco tras una IRQ
 * ajena al reloj. Uno vuelve al planificador por la pila del núcleo. */
int nxk_evento64(const struct nxk_marco64 *m,uint64_t cr2) {
    struct proceso64 *p=actual;
    if (!p || p->info.estado!=P64_EJECUTANDO || p->paginas[RAIZ]!=cr3() ||
        m->cs!=NXK_CS_USUARIO64 || m->ss!=NXK_SS_USUARIO64 || (m->flags&0x3000u))
        nxk_fatal64(m,cr2);
    if (m->vector>=32 && m->vector<48) {
        if (!nxk_irq64(m)) return 0;
        p->marco=*m;
        /* No propagar permisos, traza ni banderas privilegiadas a IRETQ. */
        p->marco.flags=(m->flags&0xcd5u)|0x202u;
        pagina(p,DATOS)[1]=++p->info.desalojos;
        p->info.estado=P64_LISTO;
    } else if (m->vector==NXK_SALIDA64) {
        p->info.resultado=m->rax;
        p->info.estado=P64_FIN;
    } else {
        /* No encubrir NMI, doble fallo, error de máquina ni corrupción
         * de las estructuras de paginación como un error de aplicación. */
        if (m->vector==2 || m->vector==8 || m->vector==18 ||
            (m->vector==14 && (m->error&12u)!=4u)) nxk_fatal64(m,cr2);
        p->info.vector=m->vector;
        p->info.error=m->error;
        if (m->vector==14) p->info.direccion=cr2;
        p->info.estado=P64_FALLO;
    }
    return 1;
}
int nxk_procesos64_ejecutar(unsigned presupuesto) {
    if (!presupuesto || presupuesto>1024 || !disponible()) return -1;
    if (nxk_procesos64_diagnostico()) return -3;
    uintptr_t origen=cr3();
    for (;;) {
        unsigned i=cursor;
        while (grupo[i].info.estado!=P64_LISTO) {
            i=(i+1)%NXK_P64_MAX;
            if (i==cursor) return 0;
        }
        if (!presupuesto--) return 1;
        cursor=(i+1)%NXK_P64_MAX;
        struct proceso64 *p=&grupo[i];
        if (p->marco.rip<BASE64 || p->marco.rip>=BASE64+4096 ||
            p->marco.rsp<PILA64 || p->marco.rsp>TOPE64) {
            p->info.estado=P64_FALLO;
            continue;
        }
        __asm__ volatile("cli":::"memory");
        p->info.estado=P64_EJECUTANDO;
        actual=p;
        /* El manejador modifica el marco y el estado entre ambas barreras. */
        __asm__ volatile("":::"memory");
        nxk_entrar64(&p->marco,p->paginas[RAIZ]);
        __asm__ volatile("":::"memory");
        actual=0;
        __asm__ volatile("sti":::"memory");
        if (cr3()!=origen || p->info.estado==P64_EJECUTANDO) return -2;
    }
}
static int validar(unsigned sonda) {
    uint32_t a,b;
    if (crear(3,sonda,&a) || crear(3,0,&b)) return 1;
#ifdef NXK_TEST
    if (!sonda) {
        /* Una entrada inesperada en una raíz inactiva debe impedir incluso
         * el primer despacho. Restaurarla antes de iniciar la prueba real. */
        uint64_t *pt=pagina(&grupo[0],TABLA);
        pt[2]=pt[1];
        int r=nxk_procesos64_ejecutar(1);
        pt[2]=0;
        if (r!=-3 || grupo[0].info.desalojos) return 4;
    }
#endif
    if (nxk_procesos64_ejecutar(32) || nxk_procesos64_diagnostico()) return 1;
    for (unsigned i=0;i<2;++i) {
        struct proceso64 *p=&grupo[i];
        if (!i && sonda) {
            static const uint8_t errores[]={0,5,7,21,6,0};
            static const uintptr_t direcciones[]={0,0x10000,BASE64,BASE64+4096,BASE64+0x2ff8};
            if (p->info.estado!=P64_FALLO || p->info.vector!=(sonda<5 ? 14u : 13u) ||
                p->info.error!=(sonda==6 ? 258u : errores[sonda]) ||
                (sonda<5 && p->info.direccion!=direcciones[sonda])) return 2;
        } else {
            uint64_t sello=UINT64_C(0x1234567800000000)|(i ? b : a);
            if (p->info.estado!=P64_FIN || p->info.desalojos<3 ||
                p->info.resultado!=sello || pagina(p,DATOS)[0]!=sello ||
                !pagina(p,DATOS)[2] || pagina(p,PILA)[511]!=sello) return 3;
        }
    }
    return 0;
}
int nxk_procesos64_demo(int fallos) {
    for (unsigned i=0;i<NXK_P64_MAX;++i) if (grupo[i].info.estado) return -2;
    if (!disponible()) return -1;
    uint32_t libres=nxk_paginas_libres();
    for (unsigned n=fallos ? 1 : 0;n<=(fallos ? 6u : 0u);++n) {
        int r=validar(n);
        if (nxk_procesos64_limpiar() || nxk_paginas_libres()!=libres || !disponible()) return -3;
        if (r) return n*10+r;
    }
    return 0;
}
