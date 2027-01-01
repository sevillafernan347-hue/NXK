/* El titular valida y mantiene el grupo. Cada CPU ejecuta como máximo un
 * proceso por ronda, con su propio contexto privilegiado de retorno. */
#include "smp64.h"
#include "procesos64.h"
#include "excepciones64.h"
#include "paginas.h"
#include "paginacion.h"
#include "tareas.h"
#include "volumen.h"

#define BASE64 UINT64_C(0x8000000000)
#define PILA64 (BASE64+0x3000)
#define TOPE64 (PILA64+4096)
enum { RAIZ, PDPT, DIRECTORIO, TABLA, CODIGO, DATOS, PILA, MARCOS };
enum { CAPACIDAD=8, PLAZO_MAX=100 };
enum { IPC_OK, IPC_VACIO, IPC_LLENO, IPC_DENEGADO, IPC_PLAZO, IPC_CERRADO, IPC_ARGUMENTO };
struct mensaje64 { uint64_t valor; uint32_t remitente; };
struct proceso64 {
    struct nxk_info64 info;
    struct nxk_marco64 marco;
    uintptr_t paginas[MARCOS];
    unsigned externo,impresos;
    struct mensaje64 buzon[CAPACIDAD];
    unsigned cabeza;
    uint64_t vence;
};
static struct proceso64 grupo[NXK_P64_MAX],*actual[NXK_CPU_MAX];
/* El AP recibe una copia privada. Si no vuelve, el titular conserva
 * la lista original de marcos y no lee memoria mutable del trabajador. */
/* Página supervisora reservada junto a los directorios, fuera de BSS.
 * Se escribe el contexto completo antes de publicar cada encargo. */
_Static_assert(sizeof(struct proceso64)*(NXK_CPU_MAX-1)<=4096,"Despachos fuera de la página");
static struct proceso64 *const despacho=(void *)NXK_DESPACHOS_AP;
static uintptr_t retenidas[NXK_CPU_MAX][MARCOS];
/* El lote debe sobrevivir a la pérdida de la pila del BSP. Solo escribe
 * el titular. Los AP trabajan en sus copias hasta publicar DISPONIBLE.
 * La cesión publica la ronda completa, incluido el siguiente AP pendiente. */
static struct {
    struct proceso64 *lote[NXK_CPU_MAX];
    unsigned cpu[NXK_CPU_MAX];
    unsigned enviados,siguiente;
    int error;
} ronda;
static struct proceso64 *en_vuelo;
static unsigned saldo;
static int cerrar_ronda(unsigned titular);
#ifdef NXK_PRUEBA_RELEVO
static unsigned inyeccion,ap_detenido;
void nxk_procesos64_inyectar(enum nxk_prueba64 caso) {
    unsigned presupuesto=1;
    if (caso==PRUEBA_ESPERA) presupuesto=32;
    if (caso>=PRUEBA_RONDA) {
        /* Reservar una ronda completa. El AP detenido necesita otro AP
         * que termine su turno y pueda asumir la planificación. */
        unsigned listos=0;
        for (unsigned i=0;i<NXK_P64_MAX;++i)
            if (grupo[i].info.estado==P64_LISTO) ++listos;
        if (listos<4 || (nxk_smp64_mascara()&15u)!=15u) return;
        presupuesto=caso==PRUEBA_RONDA_TARDIA ? 128 : 1+nxk_smp64_activo();
    }
    __atomic_store_n(&ap_detenido,0,__ATOMIC_RELAXED);
    __atomic_store_n(&inyeccion,caso,__ATOMIC_RELEASE);
    nxk_procesos64_ejecutar(presupuesto);
    __atomic_store_n(&inyeccion,0,__ATOMIC_RELEASE);
}
unsigned nxk_procesos64_prueba_espera(unsigned cpu) {
    return cpu==2 && __atomic_load_n(&ap_detenido,__ATOMIC_ACQUIRE)==2;
}
static void interrumpir_prueba(unsigned cpu) {
    unsigned caso=__atomic_load_n(&inyeccion,__ATOMIC_ACQUIRE);
    if (!caso || nxk_smp64_relevo()) return;
    /* Mantener CR3 activo en un AP hasta que un tercero gane la elección. */
    if (cpu) {
        if (caso>=PRUEBA_RONDA && cpu==(caso==PRUEBA_ESPERA_AP ? 2u : 1u)) {
            __atomic_store_n(&ap_detenido,cpu,__ATOMIC_RELEASE);
            if (caso==PRUEBA_DOBLE) for (;;) __asm__ volatile("cli; hlt");
            while (!nxk_smp64_relevo()) __asm__ volatile("pause");
        }
        return;
    }
    if (caso==PRUEBA_ESPERA_AP || caso==PRUEBA_ESPERA) return;
    if (caso>=PRUEBA_RONDA)
        while (!__atomic_load_n(&ap_detenido,__ATOMIC_ACQUIRE)) __asm__ volatile("pause");
    if (caso==PRUEBA_RETORNO || caso==PRUEBA_RONDA_TARDIA) {
        while (!nxk_smp64_relevo()) __asm__ volatile("pause");
    } else for (;;) __asm__ volatile("cli; hlt");
}
#endif
static unsigned cuarentena;
static uintptr_t retorno[NXK_CPU_MAX];
static uint32_t generacion[NXK_P64_MAX];
static unsigned cursor;
extern const unsigned char trabajo64[],fin_trabajo64[],sondas_cpl3[],fin_sondas_cpl3[];
extern void nxk_entrar64(struct nxk_marco64 *m,uintptr_t raiz,uintptr_t *pila);
_Static_assert(offsetof(struct nxk_marco64,cs)==144,"CS en el puente x64");

static uintptr_t cr3(void) {
    uintptr_t r;
    __asm__ volatile("mov %%cr3,%0":"=r"(r));
    return r;
}
static int ocupado(void) {
    for (unsigned i=0;i<NXK_CPU_MAX;++i)
        if (!(cuarentena&(1u<<i)) && actual[i]) return 1;
    return 0;
}
unsigned nxk_procesos64_retenidos(void) { return cuarentena; }
int nxk_procesos64_recoger(void) {
    /* DEVUELTO es una publicación de salida con semántica release.
     * Hasta observarla no se consulta ni siquiera la pila de retorno. */
    for (unsigned cpu=0;cpu<NXK_CPU_MAX;++cpu) {
        if (!(cuarentena&(1u<<cpu)) || !nxk_smp64_devuelto(cpu)) continue;
        uintptr_t *lista=retenidas[cpu];
        /* El BSP tardío ya abandonó CR3 y no vuelve a su pila privada. */
        if (!cpu) { actual[0]=0; retorno[0]=0; }
        if (actual[cpu] || retorno[cpu] || nxk_paginas_liberar_lista(lista,MARCOS)) return -1;
        memset(lista,0,sizeof retenidas[0]);
        if (cpu) memset(&despacho[cpu-1],0,sizeof despacho[0]);
        cuarentena&=~(1u<<cpu);
    }
    return 0;
}
static void aislar(struct proceso64 *p,unsigned cpu) {
    memcpy(retenidas[cpu],p->paginas,sizeof p->paginas);
    cuarentena|=1u<<cpu;
    /* El PID queda consultable, pero el registro ya no posee páginas,
     * buzón ni permiso IPC. La titularidad pasa a la cuarentena de la CPU. */
    uint32_t id=p->info.id,banco=p->info.banco;
    memset(p,0,sizeof *p);
    p->info=(struct nxk_info64){.id=id,.estado=P64_AISLADO,.cpu=cpu,.banco=banco};
}
int nxk_procesos64_continuar(void) {
    if (!nxk_smp64_relevo()) return -1;
    unsigned restantes=saldo;
    saldo=0;
    if (en_vuelo) {
        /* El proceso pudo modificar su memoria antes del bloqueo. No
         * repetir su instrucción ni confirmar un servicio sin resultado. */
        aislar(en_vuelo,0);
        en_vuelo=0;
    }
    /* Reunir primero todas las copias, incluida la del propio sucesor.
     * Hasta entonces puede haber tablas de usuario todavía activas. */
    if (ronda.enviados && cerrar_ronda(nxk_smp64_relevo())) return -1;
    if (nxk_procesos64_recoger() || nxk_procesos64_diagnostico()) return -1;
    if (!restantes) return 0;
    return nxk_procesos64_ejecutar(restantes)<0 ? -1 : 1;
}
static int disponible(void) {
    return !ocupado() && !nxk_tarea_actual() && nxk_paginacion_nx() &&
           !nxk_reloj64_estado() && !nxk_excepciones64_estado() && !nxk_paginacion_diagnostico();
}
static uint64_t *pagina(struct proceso64 *p,unsigned n) {
    return (uint64_t *)(uintptr_t)p->paginas[n];
}
/* Auditar el grupo fuera de IRQ, una vez por lote de despachos. Solo la CPU
 * puede actualizar Accedido y Sucio en las entradas presentes. No seguir
 * punteros leídos de las tablas para inspeccionar los niveles inferiores. */
int nxk_procesos64_diagnostico(void) {
    if (ocupado() || (cuarentena&~nxk_smp64_retiros())) return -1;
    uintptr_t usados[(NXK_P64_MAX+NXK_CPU_MAX)*MARCOS];
    unsigned n=0;
    /* Nunca inspeccionar las tablas de una raíz posiblemente activa. */
    for (unsigned cpu=0;cpu<NXK_CPU_MAX;++cpu)
        if (cuarentena&(1u<<cpu))
            for (unsigned j=0;j<MARCOS;++j) usados[n++]=retenidas[cpu][j];
    for (unsigned i=0;i<NXK_P64_MAX;++i) {
        struct proceso64 *p=&grupo[i];
        if (!p->info.estado) continue;
        if (p->info.id!=((generacion[i]<<8)|(i+1)) || p->info.estado==P64_EJECUTANDO ||
            p->info.estado>P64_ESPERA || p->cabeza>=CAPACIDAD ||
            p->info.pendientes>CAPACIDAD || p->info.estado_ipc>IPC_ARGUMENTO ||
            (p->info.estado==P64_ESPERA && p->info.pendientes)) return -2;
        if (p->info.estado==P64_AISLADO) {
            if (p->info.cpu>=NXK_CPU_MAX ||
                !(nxk_smp64_retiros()&(1u<<p->info.cpu))) return -2;
            for (unsigned j=0;j<MARCOS;++j) if (p->paginas[j]) return -2;
            continue;
        }
        for (unsigned j=0;j<MARCOS;++j) {
            uintptr_t a=p->paginas[j];
            if ((a&4095) || a<0x800000u || a>=NXK_LIMITE_RAM ||
                (a>=NXK_FIN_BAJA && a<NXK_INICIO_ALTA)) return -3;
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
    if (!longitud || longitud>4096) return -3;
    /* Preferir marcos altos para las raíces y las hojas del usuario.
     * La vía original sigue funcionando con equipos de poca RAM. */
    int r=nxk_paginas_desde(p->paginas,MARCOS,NXK_BANCO_DIECISEIS);
    if (r==-4) r=nxk_paginas_desde(p->paginas,MARCOS,NXK_BANCO_OCHO);
    if (r==-4) r=nxk_paginas_desde(p->paginas,MARCOS,NXK_INICIO_ALTA);
    if (r==-4) r=nxk_paginas_desde(p->paginas,MARCOS,0x40000000u);
    if (r==-4) r=nxk_paginas_reservar_lista(p->paginas,MARCOS);
    if (r) return -3;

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
    p->info=(struct nxk_info64){.id=nuevo,.estado=P64_LISTO,.banco=p->paginas[RAIZ]>>30};
    *id=nuevo;
    return 0;
}
int nxk_proceso64_crear(uint32_t pulsos,uint32_t *id) { return crear(pulsos,0,id); }
/* Perfil NX64 v1. Sin saltos libres, prefijos sueltos ni retornos.
 * DEC RCX/JNZ solo puede volver a su propio DEC. No reinterpretar los
 * inmediatos como instrucciones ni admitir caída al relleno de la página. */
static int texto_valido(const uint8_t *s,unsigned n) {
    while (n>=2) {
        unsigned paso;
        if (s[0]==0xcd && s[1]==NXK_SALIDA64) return n==2;
        if (s[0]==0xcd && s[1]==NXK_SERVICIO64) paso=2;
        else if (s[0]==0x48 && (s[1]==0xb8 || s[1]==0xb9 || s[1]==0xbe || s[1]==0xbf)) paso=10;
        else if (s[0]==0x48 && s[1]==5) paso=6;
        /* MOV RSI,RAX permite reenviar el resultado anterior sin punteros. */
        else if (n>=3 && s[0]==0x48 && s[1]==0x89 && s[2]==0xc6) paso=3;
        else if (n>=5 && s[0]==0x48 && s[1]==0xff && s[2]==0xc9 &&
                 s[3]==0x75 && s[4]==0xfb) paso=5;
        else return 0;
        if (paso>n) return 0;
        s+=paso; n-=paso;
    }
    return 0;
}
int nxk_proceso64_cargar(const char *nombre,uint32_t *id) {
    /* NXFS copia y verifica el archivo completo antes de crear el proceso.
     * Buffer en la pila del BSP, nunca en la pila de una interrupción. */
    uint32_t archivo[1024];
    if (!id || !nombre || !disponible()) return -1;
    int n=nxk_volumen_leer(nombre,archivo,sizeof archivo);
    if (n<18 || archivo[0]!=0x3436584eu || archivo[1]!=1 ||
        archivo[2]>(unsigned)n-16 || archivo[3]!=(unsigned)n-16-archivo[2]) return -2;
    const uint8_t *s=(const uint8_t *)(archivo+4);
    if (!texto_valido(s,archivo[2])) return -2;
    uint32_t pid;
    if (crear(1,0,&pid)) return -3;
    struct proceso64 *p=&grupo[(pid&255u)-1];
    memset(pagina(p,CODIGO),0,4096);
    memcpy(pagina(p,CODIGO),s,archivo[2]);
    memcpy(pagina(p,DATOS),s+archivo[2],archivo[3]);
    p->marco.rdi=BASE64+4096;
    p->marco.rsi=archivo[3];
    p->externo=1;
    *id=pid;
    return 0;
}
int nxk_proceso64_info(unsigned i,struct nxk_info64 *salida) {
    if (i>=NXK_P64_MAX || !salida || !grupo[i].info.estado) return -1;
    *salida=grupo[i].info;
    return 0;
}
int nxk_proceso64_liberar(uint32_t id) {
    unsigned i=(id&255u)-1;
    if (ocupado() || i>=NXK_P64_MAX || grupo[i].info.id!=id || grupo[i].paginas[RAIZ]==cr3())
        return -1;
    if (grupo[i].info.estado!=P64_AISLADO &&
        nxk_paginas_liberar_lista(grupo[i].paginas,MARCOS)) return -2;
    memset(&grupo[i],0,sizeof(grupo[i]));
    return 0;
}
int nxk_procesos64_limpiar(void) {
    for (unsigned i=0;i<NXK_P64_MAX;++i)
        if (grupo[i].info.estado && nxk_proceso64_liberar(grupo[i].info.id)) return -1;
    cursor=0;
    return 0;
}

/* Las CPU solo depositan peticiones en su PCB. El titular recorre el lote
 * después de confirmar o aislar cada copia de despacho. */
static struct proceso64 *buscar_vivo(uint32_t id) {
    unsigned i=(id&255u)-1;
    if (i>=NXK_P64_MAX || grupo[i].info.id!=id) return 0;
    unsigned estado=grupo[i].info.estado;
    return estado==P64_LISTO || estado==P64_ESPERA || estado==P64_IPC ? &grupo[i] : 0;
}
int nxk_proceso64_enlazar(uint32_t origen,uint32_t destino) {
    if (ocupado() || origen==destino) return -1;
    struct proceso64 *p=buscar_vivo(origen);
    if (!p || !p->externo) return -1;
    if (destino) {
        struct proceso64 *q=buscar_vivo(destino);
        if (!q || !q->externo) return -1;
    }
    p->info.destino=destino;
    return 0;
}
static void completar(struct proceso64 *p,unsigned estado,uint64_t valor) {
    p->info.estado_ipc=estado;
    p->marco.rax=estado ? UINT64_MAX : valor;
    p->marco.rdx=estado;
    p->info.estado=P64_LISTO;
    p->vence=0;
}
static void enviar_mensaje(struct proceso64 *p) {
    struct proceso64 *q=buscar_vivo(p->info.destino);
    if (!p->info.destino) completar(p,IPC_DENEGADO,0);
    else if (!q) completar(p,IPC_CERRADO,0);
    else if (q->info.pendientes>=CAPACIDAD) completar(p,IPC_LLENO,0);
    else {
        unsigned i=(q->cabeza+q->info.pendientes)%CAPACIDAD;
        q->buzon[i]=(struct mensaje64){p->marco.rsi,p->info.id};
        ++q->info.pendientes;
        completar(p,IPC_OK,0);
    }
}
static void recibir_mensaje(struct proceso64 *p,uint64_t ahora) {
    if (p->info.pendientes) {
        struct mensaje64 m=p->buzon[p->cabeza];
        p->buzon[p->cabeza]=(struct mensaje64){0};
        p->cabeza=(p->cabeza+1)%CAPACIDAD;
        --p->info.pendientes;
        p->info.remitente=m.remitente;
        completar(p,IPC_OK,m.valor);
    } else if (p->info.estado==P64_IPC) {
        p->info.remitente=0;
        if (!p->marco.rdi) completar(p,IPC_VACIO,0);
        else {
            p->vence=ahora+p->marco.rdi;
            p->info.estado=P64_ESPERA;
        }
    }
}
/* El plazo se compara módulo 2^64, siempre menor que medio ciclo.
 * Un mensaje confirmado en el límite permanece en cola para otra lectura. */
static int esperas(uint64_t ahora) {
    int pendientes=0;
    for (unsigned i=0;i<NXK_P64_MAX;++i) {
        struct proceso64 *p=&grupo[i];
        if (p->info.estado!=P64_ESPERA) continue;
        if (ahora-p->vence<(UINT64_C(1)<<63)) completar(p,IPC_PLAZO,0);
        else if (p->info.pendientes) recibir_mensaje(p,ahora);
        else pendientes=1;
    }
    return pendientes;
}
static void resolver_ipc(struct proceso64 **lote,unsigned n) {
    uint64_t ahora=nxk_reloj64_ticks();
    for (unsigned i=0;i<n;++i) {
        struct proceso64 *p=lote[i];
        if (p->info.estado==P64_IPC && p->marco.rax==5) enviar_mensaje(p);
    }
    for (unsigned i=0;i<n;++i) {
        struct proceso64 *p=lote[i];
        if (p->info.estado!=P64_IPC) continue;
        if (p->marco.rdi>PLAZO_MAX) completar(p,IPC_ARGUMENTO,0);
        else recibir_mensaje(p,ahora);
    }
    esperas(ahora);
}

/* Entrada desde IST con IF=0. Cero vuelve al mismo marco tras una IRQ
 * ajena al reloj. En otro caso se devuelve la pila de la CPU local. */
uintptr_t nxk_evento64(const struct nxk_marco64 *m,uint64_t cr2) {
    unsigned cpu=nxk_marco_ap(m);
#ifdef NXK_PRUEBA_RELEVO
    interrumpir_prueba(cpu);
#endif
    if (!cpu) nxk_smp64_reclamar();
    struct proceso64 *p=actual[cpu];
    if (!p || p->info.estado!=P64_EJECUTANDO || p->paginas[RAIZ]!=cr3() ||
        m->cs!=NXK_CS_USUARIO64 || m->ss!=NXK_SS_USUARIO64 || (m->flags&0x3000u))
        nxk_fatal64(m,cr2);
#ifdef NXK_TEST
    nxk_smp64_bloqueo_prueba(cpu);
#endif
    if (m->vector>=32 && m->vector<48) {
        if (!nxk_irq64(m)) {
            if (!cpu && en_vuelo) nxk_smp64_ceder();
            return 0;
        }
        p->marco=*m;
        /* No propagar permisos, traza ni banderas privilegiadas a IRETQ. */
        p->marco.flags=(m->flags&0xcd5u)|0x202u;
        ++p->info.desalojos;
        if (!p->externo) pagina(p,DATOS)[1]=p->info.desalojos;
        p->info.estado=P64_LISTO;
    } else if (m->vector==NXK_SERVICIO64) {
        /* Una llamada consume un evento del presupuesto. El servicio de
         * salida copia desde la hoja privada, nunca desreferencia RDI. */
        p->marco=*m;
        p->marco.flags=(m->flags&0xcd5u)|0x202u;
        ++p->info.servicios;
        uint64_t r=UINT64_MAX;
        if (m->rax==0) r=p->info.id;
        else if (m->rax==1) r=nxk_reloj64_ticks();
        else if (m->rax==3) r=0;
        else if (m->rax==4) r=p->info.cpu;
        else if (m->rax==5 || m->rax==6) {
            p->info.estado=P64_IPC;
            return retorno[cpu];
        } else if (m->rax==7) r=p->info.remitente;
        else if (m->rax==8) r=p->info.estado_ipc;
        else if (m->rax==2) {
            uint64_t pos=m->rdi-(BASE64+4096);
            if (pos<4096 && m->rsi<=4096-pos && m->rsi<=128-p->impresos) {
                const unsigned char *s=(const unsigned char *)pagina(p,DATOS)+pos;
                unsigned i=0;
                while (i<m->rsi && s[i]>=32 && s[i]<=126) ++i;
                if (i==m->rsi) {
                    memcpy(p->info.texto+p->impresos,s,i);
                    p->impresos+=i;
                    r=i;
                }
            }
        }
        p->marco.rax=r;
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
    return retorno[cpu];
}
int nxk_despachar64(void *proceso,unsigned cpu) {
    struct proceso64 *p=proceso;
    if (!p || cpu>=NXK_CPU_MAX || p->info.estado!=P64_LISTO) return -1;
    if (p->marco.rip<BASE64 || p->marco.rip>=BASE64+4096 ||
        p->marco.rsp<PILA64 || p->marco.rsp>TOPE64) {
        p->info.estado=P64_FALLO;
        return 0;
    }
    uintptr_t origen=cr3();
    __asm__ volatile("cli":::"memory");
    p->info.estado=P64_EJECUTANDO;
    p->info.cpu=cpu;
    actual[cpu]=p;
    __asm__ volatile("":::"memory");
#ifdef NXK_TEST
    if (!cpu) nxk_smp64_prueba_bsp();
#endif
    if (!cpu && en_vuelo) {
        /* El ensamblador restaura registros desde esta copia privada.
         * Una cesión tardía no puede dejar RSP apuntando al PCB reciclado. */
        struct nxk_marco64 entrada=p->marco;
        uintptr_t raiz=p->paginas[RAIZ];
        nxk_smp64_ceder();
        nxk_entrar64(&entrada,raiz,&retorno[0]);
        nxk_smp64_reclamar();
    } else nxk_entrar64(&p->marco,p->paginas[RAIZ],&retorno[cpu]);
    __asm__ volatile("":::"memory");
    actual[cpu]=0;
    retorno[cpu]=0;
    if (cr3()!=origen) __asm__ volatile("ud2");
    if (!cpu || cpu==nxk_smp64_relevo()) __asm__ volatile("sti":::"memory");
    return p->info.estado==P64_EJECUTANDO ? -2 : 0;
}
/* El turno local se descuenta antes de la cesión. Si queda interrumpido
 * en CPL3, el sucesor lo aísla en vez de repetirlo. */
static int despachar_local(struct proceso64 *p,unsigned titular) {
    if (!titular && nxk_smp64_activo()) en_vuelo=p;
    int r=nxk_despachar64(p,titular);
    en_vuelo=0;
    return r;
}
static int cerrar_ronda(unsigned titular) {
    while (ronda.siguiente<ronda.enviados) {
        unsigned j=ronda.siguiente;
        unsigned cpu=ronda.cpu[j];
        struct proceso64 *p=ronda.lote[j];
        struct proceso64 *copia=&despacho[cpu-1];
        int estado=nxk_smp64_esperar(cpu,copia);
        /* La espera puede ceder el control. El cursor solo avanza después
         * de recuperarlo y antes de entrar en un posible turno reasignado. */
        ++ronda.siguiente;
        if (estado==NXK_AP_OK) *p=*copia;
        else if (estado==NXK_AP_AISLAR) aislar(p,cpu);
        else if (estado!=NXK_AP_REPETIR || despachar_local(p,titular)) ronda.error=-2;
    }
    /* Con todos los despachos resueltos, aplicar envíos y recepciones en
     * orden de planificación. Durante esta operación la cesión está cerrada. */
    resolver_ipc(ronda.lote,ronda.enviados);
    ronda.enviados=0;
    return ronda.error;
}
int nxk_procesos64_ejecutar(unsigned presupuesto) {
    if (!presupuesto || presupuesto>1024 || !disponible()) return -1;
    if (nxk_procesos64_recoger() || nxk_procesos64_diagnostico()) return -3;
    while (presupuesto) {
        int esperando=esperas(nxk_reloj64_ticks());
        struct proceso64 **lote=ronda.lote;
        unsigned titular=nxk_smp64_relevo();
        unsigned n=0,limite=1+nxk_smp64_activo();
        /* Elegir toda la ronda antes de publicar, sin repetir un PCB. */
        for (unsigned i=0;i<NXK_P64_MAX && n<limite && n<presupuesto;++i) {
            struct proceso64 *p=&grupo[cursor];
            cursor=(cursor+1)%NXK_P64_MAX;
            if (p->info.estado==P64_LISTO) lote[n++]=p;
        }
        if (!n) {
            if (!esperando) return 0;
            if (!titular && limite>1) {
                /* No hay encargos ni cambios IPC pendientes. Conservar el
                 * presupuesto y los plazos absolutos, sin reiniciar esperas. */
                saldo=presupuesto;
                unsigned prueba=0;
#ifdef NXK_PRUEBA_RELEVO
                prueba=__atomic_load_n(&inyeccion,__ATOMIC_ACQUIRE)==PRUEBA_ESPERA;
#endif
                nxk_smp64_reposo(prueba);
                saldo=0;
            } else __asm__ volatile("hlt":::"memory");
            continue;
        }
        unsigned enviados=1;
        unsigned mascara=nxk_smp64_mascara()&~(1u<<titular);
        for (unsigned cpu=1;cpu<NXK_CPU_MAX && enviados<n;++cpu) {
            if (!(mascara&(1u<<cpu))) continue;
            despacho[cpu-1]=*lote[enviados];
            if (nxk_smp64_publicar(cpu,&despacho[cpu-1])) break;
            ronda.cpu[enviados++]=cpu;
        }
        presupuesto-=enviados;
        saldo=presupuesto;
        ronda.enviados=enviados;
        ronda.siguiente=1;
        ronda.error=enviados==n ? 0 : -2;
        if (despachar_local(lote[0],titular)) ronda.error=-2;
        int r=cerrar_ronda(titular);
        saldo=0;
        if (r) return r;
    }
    for (unsigned i=0;i<NXK_P64_MAX;++i)
        if (grupo[i].info.estado==P64_LISTO || grupo[i].info.estado==P64_ESPERA) return 1;
    return 0;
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
