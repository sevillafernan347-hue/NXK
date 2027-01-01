/* Puente x64 para el PIC dual y el PIT del PC. Solo el BSP recibe el PIT.
 * Las tareas conservan plazos modulares de 32 bits. El planificador de usuario recibe el pulso tras el EOI. */
#include "excepciones64.h"
#include "smp64.h"

enum { PIC=0x20, ESCLAVO=0xa0, PIT=0x40, DIVISOR=11932 };
static uint64_t ticks;
static int iniciado,activo;
static unsigned rescates;
unsigned nxk_reloj64_rescates(void) {
    return __atomic_load_n(&rescates,__ATOMIC_RELAXED);
}
static uint8_t leer(uint16_t p) {
    uint8_t v;
    __asm__ volatile("inb %1,%0":"=a"(v):"Nd"(p));
    return v;
}
static void enviar(uint16_t p,uint8_t v) {
    __asm__ volatile("outb %0,%1"::"a"(v),"Nd"(p):"memory");
}
static void configurar(uint16_t p,uint8_t v) {
    enviar(p,v);
    enviar(0x80,0);
}
static int en_servicio(uint16_t pic,unsigned linea) {
    enviar(pic,0x0b);
    return leer(pic)&(1u<<linea);
}
static int interrupciones(void) {
    uintptr_t f;
    __asm__ volatile("pushfq; popq %0":"=r"(f)::"memory");
    return (f&0x200u)!=0;
}
uint64_t nxk_reloj64_ticks(void) { return __atomic_load_n(&ticks,__ATOMIC_RELAXED); }
uint32_t nxk_reloj_ticks(void) { return (uint32_t)nxk_reloj64_ticks(); }
int nxk_reloj64_activo(void) { return activo && interrupciones(); }
/* Solo el AP elegido, tras excluir al escritor PIT. Unidad local sin
 * calibración en segundos. Conservar los plazos y el origen del contador. */
void nxk_reloj64_pulso_local(void) {
    __atomic_store_n(&ticks,nxk_reloj64_ticks()+1,__ATOMIC_RELAXED);
}
int nxk_reloj64_estado(void) {
    if (nxk_smp64_relevo()) return nxk_reloj64_activo() && nxk_smp64_reloj_local() ? 0 : -1;
    return nxk_reloj64_activo() && leer(PIC+1)==0xfe && leer(ESCLAVO+1)==0xff ? 0 : -1;
}

int nxk_irq64(const struct nxk_marco64 *m) {
    if (nxk_marco_ap(m)) return nxk_irq_ap64(m);
    nxk_smp64_reclamar();
    /* La puerta inhibe IRQ anidadas. Validar el marco antes de retornar. */
    if (m->vector<32 || m->vector>47 || m->error || ((m->cs&3) && m->cs!=NXK_CS_USUARIO64) ||
        (uintptr_t)(m+1)!=(uintptr_t)nxk_ist64[5]+NXK_IST_BYTES)
        nxk_fatal64(m,0);
    if (m->vector==NXK_IPI_BSP) {
        int aviso=nxk_smp64_aviso_bsp();
        if (aviso>=0) {
            if (!aviso || !activo) return 0;
            /* Reponer el canal 0 solo en el BSP y con el resto de las
             * líneas enmascaradas. La IPI no cuenta como tiempo PIT. */
            uint8_t mascara=leer(PIC+1);
            if ((mascara&0xfe)!=0xfe || leer(ESCLAVO+1)!=0xff) return 0;
            configurar(PIT+3,0x34);
            configurar(PIT,DIVISOR&255); configurar(PIT,DIVISOR>>8);
            configurar(PIC+1,0xfe);
            __atomic_add_fetch(&rescates,1,__ATOMIC_RELAXED);
            return 1;
        }
    }
    unsigned irq=m->vector-32;
    uint16_t pic=irq<8 ? PIC : ESCLAVO;
    unsigned linea=irq&7u;
    /* No contabilizar una puerta invocada por software. Una IRQ7 espuria
     * no recibe EOI. La IRQ15 espuria puede dejar en servicio la cascada. */
    if (!en_servicio(pic,linea)) {
        if (irq==15 && en_servicio(PIC,2)) enviar(PIC,0x62);
        return 0;
    }
    if (!irq) {
        /* Un único escritor y la puerta mantiene IF=0. */
        __atomic_store_n(&ticks,nxk_reloj64_ticks()+1,__ATOMIC_RELAXED);
    } else {
        /* No habilitar ninguna línea sin controlador. */
        enviar(pic+1,leer(pic+1)|(1u<<linea));
    }
    enviar(pic,0x60u|linea);
    if (pic==ESCLAVO) enviar(PIC,0x62);
    return irq==0;
}

void nxk_reloj_iniciar(void) {
    if (iniciado) return;
    iniciado=1;
    __asm__ volatile("cli":::"memory");
    if (nxk_excepciones64_estado()) return;
    configurar(PIC+1,0xff); configurar(ESCLAVO+1,0xff);
    configurar(PIC,0x11); configurar(ESCLAVO,0x11);
    configurar(PIC+1,32); configurar(ESCLAVO+1,40);
    configurar(PIC+1,4); configurar(ESCLAVO+1,2);
    configurar(PIC+1,1); configurar(ESCLAVO+1,1);
    configurar(ESCLAVO+1,0xff);
    /* Canal 0, divisor binario en dos bytes, modo periódico 2. */
    configurar(PIT+3,0x34);
    configurar(PIT,DIVISOR&255); configurar(PIT,DIVISOR>>8);
    configurar(PIC+1,0xfe);
    if (leer(PIC+1)==0xfe && leer(ESCLAVO+1)==0xff) {
        __asm__ volatile("sti":::"memory");
        /* Sin una ruta PIT funcional no entrar en HLT ni bloquear la
         * consola. Esperar más de un pulso para comprobar también el EOI. */
        for (unsigned i=0;i<8000000u;++i) {
            if (nxk_reloj64_ticks()>=3) { activo=1; return; }
            __asm__ volatile("pause");
        }
    }
    __asm__ volatile("cli":::"memory");
    configurar(PIC+1,0xff); configurar(ESCLAVO+1,0xff);
}

#ifdef NXK_TEST
int nxk_reloj64_probar(void) {
    if (nxk_reloj64_estado()) return 1;
    uint64_t marca,banderas;
    __asm__ volatile("cli":::"memory");
    uint64_t antes=nxk_reloj64_ticks();
    /* Puertas sin petición del PIC. IRETQ debe restaurar también DF e IF. */
    __asm__ volatile("movabs $0x97531abcedf01234,%%r10; std; int $32; int $39; int $47; "
                     "pushfq; popq %0; cld; mov %%r10,%1"
                     :"=&r"(banderas),"=r"(marca)::"r10","memory","cc");
    int fallo=antes!=nxk_reloj64_ticks() || (banderas&0x600u)!=0x400u ||
              marca!=UINT64_C(0x97531abcedf01234);
    __asm__ volatile("sti":::"memory");
    if (fallo) return 2;
    nxk_reloj_iniciar();
    for (unsigned i=0;i<4;++i) __asm__ volatile("hlt":::"memory");
    return nxk_reloj64_ticks()<antes+4 || nxk_reloj64_estado() ? 3 : 0;
}
#endif
