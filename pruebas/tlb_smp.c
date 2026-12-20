/* QEMU pc. Seleccionar dos participantes mediante la MADT de SeaBIOS.
 * Ensayo de las funciones de espacios, paginación y TLB del núcleo normal.
 * Las direcciones bajas de esta prueba son exclusivas de la imagen efímera. */
#include "espacios.h"
#include "acpi.h"
#include "paginas.h"
#include "tlb.h"

enum { VECTOR=0xf1, MMIO=0x70000, MARCA=0x1234abcd, NUEVA=0x5678abcd };
extern const unsigned char ap_inicio[],ap_fin[];
extern void entrada_ipi(void),entrada_espuria(void);
static volatile uint32_t *const apic=(void *)MMIO;
static uint64_t idt[256] __attribute__((aligned(16)));
static uint32_t raiz,id,dato,fase,atendidas,tardias,antes,despues;
static void informar(const char *s) {
    while (*s) __asm__ volatile("outb %0,$0xe9"::"a"(*s++));
}
__attribute__((noreturn)) static void salir(unsigned codigo) {
    __asm__ volatile("outl %0,$0xf4"::"a"(codigo));
    for (;;) __asm__ volatile("cli; hlt");
}
#define EXIGIR(expr,codigo) do { if (!(expr)) salir(codigo); } while (0)
static void publicar(unsigned n) { __atomic_store_n(&fase,n,__ATOMIC_RELEASE); }
static void esperar(unsigned n) {
    for (unsigned i=0;i<20000000;++i) {
        if (__atomic_load_n(&fase,__ATOMIC_ACQUIRE)==n) return;
        __asm__ volatile("pause");
    }
    salir(60+n);
}
static struct nxk_xapic par;
static unsigned indice(void) {
    unsigned fisico=apic[0x20/4]>>24;
    if (fisico==par.arranque) return 0;
    if (fisico==par.secundario) return 1;
    return NXK_TLB_CPU_MAX;
}
static void esperar_icr(void) {
    for (unsigned i=0;i<1000000;++i) {
        if (!(apic[0x300/4]&0x1000u)) return;
        __asm__ volatile("pause");
    }
    salir(31);
}
static void enviar(uint32_t bajo) {
    esperar_icr();
    apic[0x310/4]=par.secundario<<24;
    apic[0x300/4]=bajo;
    esperar_icr();
}
static void avisar(uint32_t destino) {
    EXIGIR(destino==2,32);
    enviar(VECTOR);
}
static void salida(uint16_t puerto,uint8_t valor) {
    __asm__ volatile("outb %0,%1"::"a"(valor),"d"(puerto));
}
/* PIT canal 2, modo 0. Sondeo acotado sin activar interrupciones del BSP. */
static void demora(unsigned ticks) {
    uint8_t estado;
    __asm__ volatile("inb $0x61,%0":"=a"(estado));
    salida(0x61,estado&~3u);
    salida(0x43,0xb0);
    salida(0x42,ticks);
    salida(0x42,ticks>>8);
    salida(0x61,(estado&~2u)|1u);
    for (unsigned i=0;i<1000000;++i) {
        uint8_t dato;
        __asm__ volatile("inb $0x61,%0":"=a"(dato));
        if (dato&0x20u) { salida(0x61,estado); return; }
    }
    salir(33);
}

static uint64_t puerta(void (*f)(void)) {
    uintptr_t p=(uintptr_t)f;
    return (p&65535u)|0x80000u|((uint64_t)((p&0xffff0000u)|0x8e00u)<<32);
}
void prueba_recibir(void) {
    int r=nxk_tlb_atender();
    EXIGIR(r>=0,34);
    apic[0xb0/4]=0;
    if (r) __atomic_add_fetch(&atendidas,1,__ATOMIC_RELEASE);
    else __atomic_add_fetch(&tardias,1,__ATOMIC_RELEASE);
}
void prueba_secundaria(void) {
    if (nxk_paginacion_nx()) {
        uint32_t a,d;
        __asm__ volatile("rdmsr":"=a"(a),"=d"(d):"c"(0xc0000080u));
        __asm__ volatile("wrmsr"::"a"(a|0x800u),"d"(d),"c"(0xc0000080u):"memory");
        __asm__ volatile("mov %%cr4,%0":"=r"(a));
        __asm__ volatile("mov %0,%%cr4"::"r"(a|32u):"memory");
    }
    nxk_tlb_cargar(NXK_RAIZ_KERNEL);
    uint32_t control;
    __asm__ volatile("mov %%cr0,%0":"=r"(control));
    __asm__ volatile("mov %0,%%cr0"::"r"(control|0x80010000u):"memory");
    struct __attribute__((packed)) { uint16_t fin; uint32_t base; } descriptor={sizeof(idt)-1,(uintptr_t)idt};
    __asm__ volatile("lidt %0"::"m"(descriptor):"memory");
    EXIGIR(indice()==1,35);
    apic[0xf0/4]=0x1ff;
    EXIGIR(!nxk_espacio_activar(id) && nxk_tlb_leer()==raiz,36);
    antes=*(volatile uint32_t *)(uintptr_t)dato;
    /* Retrasar la primera IPI hasta que el BSP cancele su solicitud. */
    publicar(1);
    esperar(2);
    __asm__ volatile("sti":::"memory");
    for (unsigned i=0;!__atomic_load_n(&tardias,__ATOMIC_ACQUIRE);++i) {
        EXIGIR(i<1000000,38);
        __asm__ volatile("pause");
    }
    EXIGIR(*(volatile uint32_t *)(uintptr_t)dato==MARCA,39);
    publicar(3);
    esperar(4);
    despues=*(volatile uint32_t *)(uintptr_t)dato;
    EXIGIR(nxk_tlb_leer()==raiz && !nxk_espacio_restaurar(),37);
    publicar(5);
}
void prueba_principal(void) {
    informar("BSP\n");
    struct nxk_madt cpus;
    EXIGIR(!nxk_acpi_detectar(&cpus) && !nxk_xapic_detectar(&cpus,&par) &&
           par.secundario!=UINT32_MAX,41);
    char destino[]="APIC destino 000\n";
    for (unsigned n=par.secundario,i=0;i<3;++i,n/=10)
        destino[sizeof destino-3-i]=(char)('0'+n%10);
    informar(destino);
    EXIGIR(!nxk_paginas_bios() && !nxk_paginacion_iniciar(),17);
    informar(nxk_paginacion_nx() ? "PAE NX\n" : "CLASICA\n");
    /* Ventana MMIO supervisora sin caché, común a las dos raíces. */
    uint32_t tabla=nxk_paginacion_tabla(NXK_RAIZ_KERNEL,MMIO);
    EXIGIR(tabla,18);
    if (nxk_paginacion_nx())
        ((uint64_t *)(uintptr_t)tabla)[MMIO>>12]=NXK_PAGINA_NX|par.base|0x1bu;
    else ((uint32_t *)(uintptr_t)tabla)[MMIO>>12]=par.base|0x1bu;
    nxk_tlb_cargar(NXK_RAIZ_KERNEL);
    salida(0x21,255); salida(0xa1,255);
    EXIGIR(indice()==0 && !nxk_tlb_conectar(2,indice,avisar),19);
    apic[0xf0/4]=0x1ff;
    uint32_t libres=nxk_paginas_libres(),valor=MARCA;
    unsigned char codigo=0xc3;
    struct nxk_espacio_info info;
    EXIGIR(!nxk_espacio_crear_con_capacidad(&codigo,1,NXK_ESPACIO_DATOS_EXTENDIDO,&id) &&
           !nxk_espacio_consultar(id,&info),20);
    raiz=info.directorio;
    EXIGIR(!nxk_espacio_reservar_pagina(id,&dato) && !nxk_espacio_escribir(id,dato,&valor,4),21);
    idt[VECTOR]=puerta(entrada_ipi); idt[255]=puerta(entrada_espuria);
    size_t n=(uintptr_t)ap_fin-(uintptr_t)ap_inicio;
    EXIGIR(n && n<=4096,22);
    memcpy((void *)0x8000,ap_inicio,n);
    enviar(0xc500); demora(12000);
    enviar(0x608); demora(250);
    enviar(0x608); demora(250);
    esperar(1);
    EXIGIR(antes==MARCA && nxk_espacio_destruir(id)==-2,23);
    informar("AP CR3 OK\n");
    uint32_t disponibles=nxk_paginas_libres();
    uint64_t entrada=nxk_paginacion_entrada(raiz,dato);
    EXIGIR(nxk_espacio_liberar_pagina(id,dato)==-3 &&
           nxk_paginas_libres()==disponibles && nxk_paginacion_entrada(raiz,dato)==entrada,40);
    publicar(2);
    esperar(3);
    informar("CANCELACION TLB OK\n");
    EXIGIR(!nxk_espacio_proteger_paginas(id,dato,1,0),24);
    uint32_t original=(uint32_t)nxk_paginacion_entrada(raiz,dato)&~4095u;
    EXIGIR(!nxk_espacio_liberar_pagina(id,dato),25);
    /* Impedir que el mismo marco o tabla oculte una traducción obsoleta. */
    uint32_t reserva[4],otra;
    EXIGIR(!nxk_paginas_reservar_lista(reserva,4) &&
           !nxk_espacio_reservar_pagina(id,&otra) && otra==dato &&
           ((uint32_t)nxk_paginacion_entrada(raiz,dato)&~4095u)!=original,26);
    valor=NUEVA;
    EXIGIR(!nxk_espacio_escribir(id,dato,&valor,4),27);
    publicar(4);
    esperar(5);
    EXIGIR(despues==NUEVA && __atomic_load_n(&atendidas,__ATOMIC_ACQUIRE)==4 &&
           __atomic_load_n(&tardias,__ATOMIC_ACQUIRE)==1,28);
    EXIGIR(!nxk_espacio_destruir(id) && !nxk_paginas_liberar_lista(reserva,4) &&
           nxk_paginas_libres()==libres,29);
    informar("TLB SMP OK: 2 CPU, 4 IPI confirmadas y 1 tardía, cambio de marco, RAM recuperada\n");
    salir(16);
}
