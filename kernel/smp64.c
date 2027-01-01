/* Hasta siete trabajadores xAPIC. El titular es el único productor y espera la retirada
 * de CR3 antes de volver a observar, migrar o liberar el proceso cedido. */
#include "smp64.h"
#include "acpi.h"
#include "paginacion.h"
#if defined(NXK_TEST) || defined(NXK_PRUEBA_RELEVO)
#include "procesos64.h"
#endif
#ifdef NXK_TEST
#include "paginas.h"
static unsigned prueba,bloqueado,corte_bsp;
#endif

extern const unsigned char nxk_ap64[];
uintptr_t nxk_raiz_ap64;
uintptr_t nxk_cima_ap64;
static unsigned lanzando,intentado,activos;
enum { INACTIVO, DISPONIBLE, TRABAJO, TOMADO, ERROR_AP, RETIRADO, AISLADO, DEVUELTO };
enum { VECTOR_RESCATE=46, LIMITE_PIT=100 };
static unsigned retiros,reasignaciones,rescates;
struct trabajador {
    uint32_t id,estado,pulsos,solicitud,confirmada;
    uint64_t turnos,ultimo_pit;
    unsigned sin_pit;
    void *encargo;
} __attribute__((aligned(64)));
static struct trabajador ap[NXK_CPU_MAX];
static unsigned fase(unsigned cpu) { return __atomic_load_n(&ap[cpu].estado,__ATOMIC_ACQUIRE); }
static void cambiar(unsigned cpu,unsigned valor) { __atomic_store_n(&ap[cpu].estado,valor,__ATOMIC_RELEASE); }
/* Byte bajo: 0 ocupado, 255 reposo, 1..7 sucesor definitivo. Los demás
 * bits distinguen esperas sucesivas incluso si no avanzó el reloj PIT.
 * El BSP publica solo sin cerrojos ni escrituras compartidas pendientes. */
enum { REPOSO=255 };
static uint64_t puerta,candidato[NXK_CPU_MAX];
#ifdef NXK_PRUEBA_RELEVO
static unsigned rechazado,omitir;
unsigned nxk_smp64_omitir_prueba(void) {
    unsigned titular=nxk_smp64_relevo();
    unsigned otros=nxk_smp64_mascara()&~(1u<<titular);
    if (!titular || !otros) return 0;
    unsigned cpu=(unsigned)__builtin_ctz(otros);
    __atomic_store_n(&omitir,cpu,__ATOMIC_RELEASE);
    return cpu;
}
#endif
static unsigned cercado;
unsigned nxk_smp64_cercado(void) { return __atomic_load_n(&cercado,__ATOMIC_ACQUIRE); }
unsigned nxk_smp64_relevo(void) {
    unsigned id=__atomic_load_n(&puerta,__ATOMIC_ACQUIRE)&255u;
    return id<NXK_CPU_MAX ? id : 0;
}
void nxk_smp64_reclamar(void) {
    /* Antes de atender una IRQ del BSP o de reanudar el sondeo. Un BSP
     * tardío nunca toca el reloj, los controladores ni la cola de procesos. */
    uint64_t p=__atomic_load_n(&puerta,__ATOMIC_ACQUIRE);
    if (!(p&255u)) return;
    if ((p&255u)==REPOSO && __atomic_compare_exchange_n(&puerta,&p,p-REPOSO,0,
                                                         __ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE)) return;
    /* Si la IRQ o el servicio llegaron desde CPL3, la raíz privada
     * todavía está activa. Abandonarla antes de autorizar su reciclaje.
     * La IST, el código y la raíz del núcleo son comunes a ambos mapas. */
    __asm__ volatile("cli; mov %0,%%cr3"::"r"(nxk_raiz_ap64):"memory");
    __atomic_store_n(&cercado,1,__ATOMIC_RELEASE);
    for (;;) __asm__ volatile("cli; hlt");
}
void nxk_smp64_ceder(void) {
    uint64_t p=__atomic_load_n(&puerta,__ATOMIC_RELAXED);
    if (p&255u) { nxk_smp64_reclamar(); return; }
    /* Agotar las generaciones desactiva futuros relevos, sin reciclarlas. */
    if (p<UINT64_MAX-511) __atomic_store_n(&puerta,p+256+REPOSO,__ATOMIC_RELEASE);
}
void nxk_smp64_reposo(unsigned prueba) {
    __asm__ volatile("cli":::"memory");
#ifdef NXK_PRUEBA_RELEVO
    if (prueba==3) {
        /* El BSP sigue dentro de una orden. Esperar al intento real de
         * relevo sin publicar un permiso. Ningún AP debe tomar el mando. */
        __atomic_store_n(&rechazado,0,__ATOMIC_RELAXED);
        while (!__atomic_load_n(&rechazado,__ATOMIC_ACQUIRE)) __asm__ volatile("pause");
        __asm__ volatile("sti; hlt":::"memory");
        return;
    }
#endif
    nxk_smp64_ceder();
#ifdef NXK_PRUEBA_RELEVO
    if (prueba==1) for (;;) __asm__ volatile("cli; hlt");
    if (prueba==2) {
        while (!nxk_smp64_relevo()) __asm__ volatile("pause");
        /* El aviso pendiente entra por la ruta de IRQ del BSP. */
        __asm__ volatile("sti; hlt; cli":::"memory");
        nxk_smp64_reclamar();
    }
#else
    (void)prueba;
#endif
    __asm__ volatile("sti; hlt; cli":::"memory");
    nxk_smp64_reclamar();
    __asm__ volatile("sti":::"memory");
}
/* El titular puede cambiar sin renumerar CPU ni reincorporar retirados. */
unsigned nxk_smp64_retiros(void) { return retiros | (nxk_smp64_relevo()!=0); }
unsigned nxk_smp64_mascara(void) {
    return ((1u<<(activos+1))-1u)&~nxk_smp64_retiros();
}
unsigned nxk_smp64_activo(void) {
    unsigned n=0,otros=nxk_smp64_mascara()&~(1u<<nxk_smp64_relevo());
    for (;otros;otros&=otros-1) ++n;
    return n;
}
int nxk_smp64_devuelto(unsigned cpu) {
    if (!cpu) return nxk_smp64_cercado();
    return cpu<=activos && (retiros&(1u<<cpu)) && fase(cpu)==DEVUELTO;
}
unsigned nxk_smp64_rescates(void) { return rescates; }
unsigned nxk_smp64_reasignados(void) { return reasignaciones; }
uint32_t nxk_smp64_id(unsigned cpu) { return ap[cpu].id; }
uint64_t nxk_smp64_turnos(unsigned cpu) { return __atomic_load_n(&ap[cpu].turnos,__ATOMIC_RELAXED); }
static uint32_t leer(unsigned reg) {
    return *(volatile uint32_t *)(NXK_VIRTUAL_APIC+reg);
}
int nxk_smp64_reloj_local(void) {
    unsigned cpu=nxk_smp64_relevo();
    return cpu && (leer(0x20)>>24)==ap[cpu].id &&
           (leer(0x320)&0x700ffu)==(0x20000|32) && leer(0x380)!=0;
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
static int enviar(unsigned cpu,uint32_t comando) {
    if (esperar_icr()) return -1;
    escribir(0x310,ap[cpu].id<<24);
    escribir(0x300,comando);
    return esperar_icr();
}
/* Cada AP mide con sus propios pulsos, incluso si el PIT ya no avanza.
 * Un único entero atómico identifica el pulso observado y arbitra
 * qué AP envía el aviso. Un segundo plazo registra falta de respuesta. */
enum { LIMITE_LOCAL=100 };
#define AVISO_BSP (UINT64_C(1)<<62)
#define TARDIO_BSP (UINT64_C(1)<<63)
#define ATENDIDO_BSP (UINT64_C(1)<<61)
#define TIEMPO_BSP (ATENDIDO_BSP-1)
static uint64_t aviso_bsp;
static unsigned vigilar,demoras_bsp;
unsigned nxk_smp64_demoras_bsp(void) {
    return __atomic_load_n(&demoras_bsp,__ATOMIC_RELAXED);
}
static void observar_bsp(unsigned cpu) {
    if (!__atomic_load_n(&vigilar,__ATOMIC_ACQUIRE)) return;
    struct trabajador *t=&ap[cpu];
    uint64_t ahora=nxk_reloj64_ticks();
    if (t->ultimo_pit!=ahora) {
        candidato[cpu]=0;
        t->ultimo_pit=ahora;
        t->sin_pit=0;
        return;
    }
    if (++t->sin_pit<LIMITE_LOCAL) return;
    uint64_t marca=AVISO_BSP|(ahora&TIEMPO_BSP);
    if (t->sin_pit>=2*LIMITE_LOCAL) {
        t->sin_pit=0;
        candidato[cpu]=__atomic_load_n(&puerta,__ATOMIC_ACQUIRE);
        uint64_t esperado=marca;
        if (__atomic_compare_exchange_n(&aviso_bsp,&esperado,marca|TARDIO_BSP,0,
                                         __ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE))
            __atomic_add_fetch(&demoras_bsp,1,__ATOMIC_RELAXED);
        else if (esperado==(ATENDIDO_BSP|(ahora&TIEMPO_BSP))) {
            /* No llegó ningún pulso tras el rearme. Habilitar un nuevo
             * intento sin que los demás AP repitan el mismo aviso. */
            __atomic_compare_exchange_n(&aviso_bsp,&esperado,0,0,
                                         __ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE);
        }
        return;
    }
    if (t->sin_pit!=LIMITE_LOCAL || (leer(0x300)&0x1000)) return;
    uint64_t previo=__atomic_load_n(&aviso_bsp,__ATOMIC_ACQUIRE);
    if (previo==(marca|TARDIO_BSP)) {
        /* Tercer plazo: nadie puede tomar el control con un encargo
         * pendiente, sin cesión explícita o tras otra entrada al monitor. */
        uint64_t p=candidato[cpu];
        if ((p&255u)==REPOSO && fase(cpu)==DISPONIBLE)
            __atomic_compare_exchange_n(&puerta,&p,cpu,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE);
#ifdef NXK_PRUEBA_RELEVO
        else if (!(p&255u)) __atomic_store_n(&rechazado,1,__ATOMIC_RELEASE);
#endif
        return;
    }
    if (previo && (previo&TIEMPO_BSP)==(ahora&TIEMPO_BSP)) return;
    if (!__atomic_compare_exchange_n(&aviso_bsp,&previo,marca,0,
                                      __ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE)) return;
    /* El AP es el único escritor de su ICR. Nunca esperar dentro de la IRQ. */
    escribir(0x310,ap[0].id<<24);
    escribir(0x300,NXK_IPI_BSP);
}
/* -1 deja que el PIC discrimine la IRQ. Un aviso que llegó tarde y cuyo
 * pulso ya cambió se reconoce sin reprogramar el reloj. */
int nxk_smp64_aviso_bsp(void) {
    if (!__atomic_load_n(&vigilar,__ATOMIC_ACQUIRE) ||
        !(leer(0x110)&(1u<<(NXK_IPI_BSP-32)))) return -1;
    escribir(0xb0,0);
    /* Conservar el acuse hasta el siguiente pulso. Si se borrase aquí,
     * otro AP podría rearmar otra vez en la misma ventana de IRQ0. */
    uint64_t marca=__atomic_load_n(&aviso_bsp,__ATOMIC_ACQUIRE);
    while (marca&AVISO_BSP) {
        uint64_t instante=marca&TIEMPO_BSP;
        if (__atomic_compare_exchange_n(&aviso_bsp,&marca,ATENDIDO_BSP|instante,0,
                                         __ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE))
            return instante==(nxk_reloj64_ticks()&TIEMPO_BSP);
    }
    return 0;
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
    unsigned n=0;
    for (unsigned i=0;i<m.cantidad && n<NXK_CPU_MAX-1;++i)
        if (m.ids[i]!=apic.arranque) ap[++n].id=m.ids[i];
    __asm__ volatile("mov %%cr3,%0":"=r"(nxk_raiz_ap64));
    if (nxk_mapear_apic64(apic.base,n) || (leer(0x20)>>24)!=apic.arranque) return -6;
    ap[0].id=apic.arranque;
    /* Conservar la ruta PIC del firmware. Activar el xAPIC local con
     * vector espurio supervisor, sin cambiar la prioridad del BSP. */
    escribir(0xf0,(leer(0xf0)&~255u)|0x100u|47u);
    if (!(leer(0xf0)&0x100) || (leer(0x80)&0xf0)) return -6;
    /* No cambiar de destino ni reutilizar la pila de arranque hasta
     * confirmar la entrada. Ante un fallo conservar solo AP ya activos. */
    for (unsigned cpu=1;cpu<=n;++cpu) {
        lanzando=cpu;
        nxk_cima_ap64=NXK_CIMA_AP(cpu);
        __atomic_thread_fence(__ATOMIC_SEQ_CST);
        if (enviar(cpu,0xc500)) return -7;
        pausa_pit(3);
        if (enviar(cpu,0x600|(inicio>>12))) return -8;
        for (unsigned i=0;i<100 && fase(cpu)==INACTIVO;++i) pausa_pit(1);
        __asm__ volatile("invlpg (%0)"::"r"((uintptr_t)NXK_TABLAS_AP(cpu)):"memory");
        if (fase(cpu)!=DISPONIBLE) { cambiar(cpu,ERROR_AP); return -9; }
        activos=cpu;
        __atomic_store_n(&vigilar,1,__ATOMIC_RELEASE);
    }
    return 0;
}
int nxk_irq_ap64(const struct nxk_marco64 *m) {
    unsigned cpu=nxk_marco_ap(m);
    if (!cpu || (uintptr_t)(m+1)!=NXK_IST_AP(cpu)+6*NXK_IST_BYTES || m->error)
        nxk_fatal64(m,0);
    if (m->vector==47) return 0;
    if (m->vector==VECTOR_RESCATE) {
        /* Vector supervisor. Exigir tanto la solicitud como el bit ISR
         * del APIC local. No avanzar el reloj global ni el contador PIT. */
        if (!(leer(0x110)&(1u<<(VECTOR_RESCATE-32))) ||
            !__atomic_load_n(&ap[cpu].solicitud,__ATOMIC_ACQUIRE)) nxk_fatal64(m,0);
        escribir(0xb0,0);
        __atomic_store_n(&ap[cpu].confirmada,1,__ATOMIC_RELEASE);
        return 1;
    }
    if (m->vector!=32 || !(leer(0x110)&1)) nxk_fatal64(m,0);
    escribir(0xb0,0);
    __atomic_add_fetch(&ap[cpu].pulsos,1,__ATOMIC_RELAXED);
    unsigned titular=nxk_smp64_relevo();
    if (titular==cpu) nxk_reloj64_pulso_local();
    else if (!titular) observar_bsp(cpu);
    return 1;
}
_Noreturn void nxk_secundario64(void) {
    unsigned cpu=lanzando;
    nxk_excepciones_ap64(cpu);
    if ((leer(0x20)>>24)!=ap[cpu].id || nxk_paginacion_diagnostico()) goto detener;
    /* La fuente local desaloja al trabajador. Solo el AP que sustituye
     * al BSP la utiliza además para mantener el contador global. */
    escribir(0xf0,0x100|47);
    escribir(0x80,0);
    escribir(0x3e0,3);
    escribir(0x320,0x20000|32);
    escribir(0x380,625000);
    while (__atomic_load_n(&ap[cpu].pulsos,__ATOMIC_RELAXED)<2)
        __asm__ volatile("sti; hlt; cli":::"memory");
    unsigned inicio=INACTIVO;
    if (!__atomic_compare_exchange_n(&ap[cpu].estado,&inicio,DISPONIBLE,0,__ATOMIC_RELEASE,__ATOMIC_RELAXED))
        goto detener;
    for (;;) {
        unsigned estado=fase(cpu);
        if (estado==ERROR_AP || estado==RETIRADO) break;
#ifndef NXK_TEST
        unsigned titular=nxk_smp64_relevo();
        if (titular==cpu && estado==DISPONIBLE) {
            /* Fuera de la IRQ y en la pila propia del AP. */
            __asm__ volatile("sti":::"memory");
            nxk_monitor64(cpu);
        }
#endif
        if (estado!=TRABAJO) {
            __asm__ volatile("sti; hlt; cli":::"memory");
            continue;
        }
#ifdef NXK_PRUEBA_RELEVO
        /* Pérdida de un segundo núcleo antes de tomar el PCB. El nuevo
         * titular debe cancelar el encargo y atenderlo él mismo. */
        if (cpu==__atomic_load_n(&omitir,__ATOMIC_ACQUIRE)) {
            while (fase(cpu)==TRABAJO) __asm__ volatile("sti; hlt; cli":::"memory");
            continue;
        }
#endif
#ifdef NXK_TEST
        /* AP 2 pierde el aviso antes de adquirir el PCB. */
        if (prueba && cpu==2) {
            while (fase(cpu)==TRABAJO) __asm__ volatile("sti; hlt; cli":::"memory");
            continue;
        }
#endif
        /* El titular solo puede cancelar antes de esta adquisición. */
        unsigned pendiente=TRABAJO;
        if (!__atomic_compare_exchange_n(&ap[cpu].estado,&pendiente,TOMADO,0,
                                         __ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE)) continue;
#ifdef NXK_TEST
        /* Desactivar de verdad el temporizador local con un proceso listo.
         * El programa integrado no cede. Solo una IPI puede interrumpirlo. */
        if (prueba && cpu==1) {
            escribir(0x320,0x10000|32);
            __asm__ volatile("sti; nop; nop; cli":::"memory");
        }
#endif
        if (nxk_despachar64(ap[cpu].encargo,cpu)) break;
        __asm__ volatile("cli":::"memory");
        __atomic_add_fetch(&ap[cpu].turnos,1,__ATOMIC_RELAXED);
        /* Solo después de restaurar CR3 y abandonar la copia de despacho.
         * Una llegada tardía se confirma sin volver a aceptar encargos. */
        unsigned tomado=TOMADO;
        if (!__atomic_compare_exchange_n(&ap[cpu].estado,&tomado,DISPONIBLE,0,
                                         __ATOMIC_RELEASE,__ATOMIC_RELAXED)) {
            if (tomado!=AISLADO) break;
            cambiar(cpu,DEVUELTO);
            for (;;) __asm__ volatile("cli; hlt");
        }
    }
detener:
    if (fase(cpu)!=RETIRADO) cambiar(cpu,ERROR_AP);
    for (;;) __asm__ volatile("cli; hlt");
}
int nxk_smp64_publicar(unsigned cpu,void *proceso) {
    if (!cpu || cpu==nxk_smp64_relevo() || cpu>activos || !proceso || (retiros&(1u<<cpu)) || fase(cpu)!=DISPONIBLE) return -1;
    ap[cpu].encargo=proceso;
    cambiar(cpu,TRABAJO);
    return 0;
}
int nxk_smp64_esperar(unsigned cpu,const void *copia) {
    if (!cpu || cpu>activos || !copia || ap[cpu].encargo!=copia) return -1;
    unsigned titular=nxk_smp64_relevo();
    /* El ganador publicó DISPONIBLE después de abandonar CR3. Puede
     * recoger su propia copia una vez, sin enviarse una IPI ni esperar. */
    if (cpu==titular) return fase(cpu)==DISPONIBLE ? NXK_AP_OK : -1;
    uint64_t antes=nxk_reloj64_ticks();
    int aviso=0;
    for (;;) {
        unsigned estado=fase(cpu);
        if (estado==DISPONIBLE) {
            /* La publicación del AP ocurre después de restaurar CR3. */
            if (aviso) {
                retiros|=1u<<cpu;
                cambiar(cpu,RETIRADO);
                if (__atomic_load_n(&ap[cpu].confirmada,__ATOMIC_ACQUIRE)) ++rescates;
            }
            return 0;
        }
        if (estado==ERROR_AP) { retiros|=1u<<cpu; return -1; }
        uint64_t demora=nxk_reloj64_ticks()-antes;
        if (demora>=LIMITE_PIT && !aviso) {
            unsigned pendiente=TRABAJO;
            if (__atomic_compare_exchange_n(&ap[cpu].estado,&pendiente,RETIRADO,
                                             0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE)) {
                retiros|=1u<<cpu;
                ++reasignaciones;
                return NXK_AP_REPETIR;
            }
            if (pendiente!=TOMADO) continue;
            __atomic_store_n(&ap[cpu].solicitud,1,__ATOMIC_RELEASE);
            aviso=1;
            (void)enviar(cpu,VECTOR_RESCATE);
        }
        /* Si coincidimos con la salida del AP, gana una sola transición.
         * Sin acuse, se reservan la copia de despacho y todos sus marcos. */
        if (demora>=2*LIMITE_PIT) {
            unsigned tomado=TOMADO;
            if (__atomic_compare_exchange_n(&ap[cpu].estado,&tomado,AISLADO,0,
                                             __ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE)) {
                retiros|=1u<<cpu;
                return NXK_AP_AISLAR;
            }
            continue;
        }
        /* Antes del rescate, la espera se puede reconstruir desde la
         * ronda. Tras enviar una IPI solo su emisor procesa el acuse. */
        if (!titular && !aviso) {
            unsigned prueba=0;
#ifdef NXK_PRUEBA_RELEVO
            prueba=nxk_procesos64_prueba_espera(cpu);
#endif
            nxk_smp64_reposo(prueba);
        } else __asm__ volatile("hlt");
    }
}

#ifdef NXK_TEST
/* Inyección solo en la imagen de prueba, desde IST con IF=0 y la raíz
 * de usuario activa. La IPI queda pendiente hasta la salida de la prueba. */
void nxk_smp64_bloqueo_prueba(unsigned cpu) {
    if (cpu!=3 || __atomic_load_n(&bloqueado,__ATOMIC_ACQUIRE)!=1) return;
    __atomic_store_n(&bloqueado,2,__ATOMIC_RELEASE);
    while (__atomic_load_n(&bloqueado,__ATOMIC_ACQUIRE)==2) __asm__ volatile("pause");
}
/* Solo para NXK_TEST. Interrumpir de verdad IRQ0 antes de entrar en
 * CPL3. El proceso integrado no cede y el AP debe interrumpirlo. */
void nxk_smp64_prueba_bsp(void) {
    if (!corte_bsp) return;
    corte_bsp=0;
    __asm__ volatile("outb %0,$0x21"::"a"((uint8_t)0xff):"memory");
}
static int comprobar_bsp(void) {
    unsigned inicial=nxk_reloj64_rescates();
    __asm__ volatile("int $45":::"memory");
    if (nxk_reloj64_rescates()!=inicial || nxk_reloj64_estado()) return 13;
    /* Una IPI real cuyo aviso ya venció tampoco debe modificar el PIT. */
    uint64_t anterior=(nxk_reloj64_ticks()-1)&TIEMPO_BSP;
    __atomic_store_n(&aviso_bsp,AVISO_BSP|anterior,__ATOMIC_RELEASE);
    if (enviar(0,NXK_IPI_BSP)) return 20;
    pausa_pit(3);
    if (__atomic_load_n(&aviso_bsp,__ATOMIC_ACQUIRE)!=(ATENDIDO_BSP|anterior) ||
        nxk_reloj64_rescates()!=inicial) return 21;
    uint32_t pid;
    if (nxk_proceso64_crear(3,&pid)) return 14;
    corte_bsp=1;
    int r=nxk_procesos64_ejecutar(1);
    struct nxk_info64 p;
    if (r!=1 || corte_bsp || nxk_reloj64_rescates()!=inicial+1 ||
        nxk_reloj64_estado() || nxk_proceso64_info(0,&p) || p.desalojos!=1 ||
        p.estado!=P64_LISTO || p.cpu) return 15;
    if (nxk_procesos64_ejecutar(16) || nxk_proceso64_info(0,&p) ||
        p.estado!=P64_FIN || p.resultado!=(UINT64_C(0x1234567800000000)|pid) ||
        nxk_procesos64_limpiar()) return 16;
    /* Mantener IF=0 hasta que otra CPU confirme el segundo plazo.
     * El BSP se desbloquea aquí explícitamente, nunca por una NMI. */
    unsigned demoras=nxk_smp64_demoras_bsp();
    __asm__ volatile("cli":::"memory");
    uint64_t antes=nxk_reloj64_ticks();
    while (nxk_smp64_demoras_bsp()==demoras) __asm__ volatile("pause");
    int error=nxk_reloj64_ticks()!=antes || nxk_reloj64_rescates()!=inicial+1;
    __asm__ volatile("sti; hlt":::"memory");
    if (error) return 17;
    pausa_pit(3);
    return nxk_reloj64_estado() || (__atomic_load_n(&aviso_bsp,__ATOMIC_ACQUIRE)&AVISO_BSP) ||
           nxk_smp64_demoras_bsp()!=demoras+1 ? 18 : 0;
}
int nxk_smp64_probar(void) {
    if (!nxk_paginacion_nx() || nxk_smp64_iniciar() || activos!=3) return -1;
    uint32_t libres=nxk_paginas_libres(),ids[4];
    int bsp=comprobar_bsp();
    if (bsp || nxk_paginas_libres()!=libres) return bsp ? bsp : 19;
    for (unsigned i=0;i<4;++i) if (nxk_proceso64_crear(3,&ids[i])) return 1;
    prueba=1;
    int r=nxk_procesos64_ejecutar(4);
    prueba=0;
    if (r!=1 || retiros!=6 || rescates!=1 || reasignaciones!=1 ||
        nxk_smp64_mascara()!=9 || nxk_smp64_turnos(1)!=1 || nxk_smp64_turnos(2)) return 2;
    for (unsigned i=0;i<4;++i) {
        struct nxk_info64 p;
        if (nxk_proceso64_info(i,&p) || p.desalojos!=1 || p.estado!=P64_LISTO ||
            p.cpu!=(i==2 ? 0 : i)) return 3;
    }
    if (nxk_procesos64_ejecutar(64) || nxk_smp64_turnos(3)<2) return 4;
    for (unsigned i=0;i<4;++i) {
        struct nxk_info64 p;
        if (nxk_proceso64_info(i,&p) || p.estado!=P64_FIN ||
            p.resultado!=(UINT64_C(0x1234567800000000)|ids[i])) return 5;
    }
    if (nxk_procesos64_limpiar() || nxk_paginas_libres()!=libres ||
        nxk_paginacion_diagnostico() || nxk_procesos64_demo(0)) return 6;

    /* El AP 3 ya completó encargos. Ahora deja de contestar incluso a la
     * IPI. El BSP debe terminar su vecino y conservar los siete marcos. */
    if (nxk_proceso64_crear(3,&ids[0]) || nxk_proceso64_crear(3,&ids[1])) return 7;
    __atomic_store_n(&bloqueado,1,__ATOMIC_RELEASE);
    if (nxk_procesos64_ejecutar(32) ||
        __atomic_load_n(&bloqueado,__ATOMIC_ACQUIRE)!=2 ||
        nxk_smp64_mascara()!=1 || nxk_procesos64_retenidos()!=8 ||
        reasignaciones!=1 || rescates!=1 || nxk_smp64_devuelto(3)) return 8;
    struct nxk_info64 p;
    if (nxk_proceso64_info(0,&p) || p.estado!=P64_FIN ||
        p.resultado!=(UINT64_C(0x1234567800000000)|ids[0]) ||
        nxk_proceso64_info(1,&p) || p.estado!=P64_AISLADO || p.cpu!=3 ||
        nxk_procesos64_diagnostico() || nxk_procesos64_limpiar() ||
        nxk_paginas_libres()!=libres-7 || nxk_procesos64_demo(0) ||
        nxk_paginas_libres()!=libres-7) return 9;

    /* Reutilizar el hueco con otro PID antes del retorno tardío. */
    if (nxk_proceso64_crear(2,&ids[2]) || nxk_proceso64_crear(2,&ids[3]) ||
        ids[3]==ids[1] || (ids[3]&255)!=(ids[1]&255) ||
        nxk_paginas_libres()!=libres-21) return 10;
    __atomic_store_n(&bloqueado,0,__ATOMIC_RELEASE);
    uint64_t antes=nxk_reloj64_ticks();
    while (!nxk_smp64_devuelto(3) && nxk_reloj64_ticks()-antes<LIMITE_PIT)
        __asm__ volatile("hlt");
    if (!nxk_smp64_devuelto(3) || nxk_procesos64_recoger() ||
        nxk_procesos64_retenidos() || nxk_paginas_libres()!=libres-14 ||
        nxk_procesos64_recoger() || nxk_procesos64_ejecutar(32) ||
        nxk_proceso64_info(1,&p) || p.estado!=P64_FIN || p.id!=ids[3] ||
        p.resultado!=(UINT64_C(0x1234567800000000)|ids[3])) return 11;
    return nxk_procesos64_limpiar() || nxk_paginas_libres()!=libres ||
           nxk_paginacion_diagnostico() || nxk_procesos64_diagnostico() ? 12 : 0;
}
#endif
