/* QEMU pc. Seleccionar todos los participantes mediante la MADT del firmware.
 * Ensayo de las funciones de espacios, paginación y TLB del núcleo normal.
 * Las direcciones bajas de esta prueba son exclusivas de la imagen efímera. */
#include "espacios.h"
#include "acpi.h"
#include "paginas.h"
#include "tlb.h"
#include "trabajo_smp.h"
#include "admision_smp.h"

static struct nxk_admision_smp admision;
#ifdef NXK_PROBAR_AUSENCIAS
static uint32_t descartadas;
#endif

enum { MAX_CPU=8, TRABAJO=0xf2, RONDAS=16 };
extern void entrada_trabajo(void),entrada_fallo(void);
extern uint32_t sondear_guarda(uint32_t direccion);
uint32_t nxk_pilas_ap[256];
static uint32_t fisicos[MAX_CPU],total,todos,listas,habilitadas,restauradas;
static struct nxk_buzon_smp buzones[MAX_CPU];
static uint64_t gdt[MAX_CPU][6] __attribute__((aligned(16)));
static uint32_t tss[MAX_CPU][26];
static uint32_t base_pilas;
static uint32_t base_pila(unsigned cpu) { return base_pilas+(cpu-1)*NXK_PILA_AP_BYTES; }

enum { VECTOR=0xf1, MMIO=0x5c000, MARCA=0x1234abcd, NUEVA=0x5678abcd };
extern const unsigned char ap_inicio[],ap_fin[];
extern void entrada_ipi(void),entrada_espuria(void);
static volatile uint32_t *const apic=(void *)MMIO;
static uint64_t idt[256] __attribute__((aligned(16)));
static uint32_t raiz,id,dato,fase,atendidas,tardias;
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
static void marcar(uint32_t *m,unsigned cpu) {
    __atomic_fetch_or(m,1u<<cpu,__ATOMIC_ACQ_REL);
}
static void esperar_bits(uint32_t *m,uint32_t bits) {
    for (unsigned i=0;i<20000000;++i) {
        if ((__atomic_load_n(m,__ATOMIC_ACQUIRE)&bits)==bits) return;
        __asm__ volatile("pause");
    }
    salir(55);
}
static struct nxk_xapic par;
static unsigned indice(void) {
    if (total==1) return 0;
    unsigned fisico=apic[0x20/4]>>24;
    for (unsigned i=0;i<total;++i) if (fisicos[i]==fisico) return i;
    return NXK_TLB_CPU_MAX;
}
static void esperar_icr(void) {
    for (unsigned i=0;i<1000000;++i) {
        if (!(apic[0x300/4]&0x1000u)) return;
        __asm__ volatile("pause");
    }
    salir(31);
}
static void enviar(unsigned cpu,uint32_t bajo) {
    esperar_icr();
    apic[0x310/4]=fisicos[cpu]<<24;
    apic[0x300/4]=bajo;
    esperar_icr();
}
static void avisar(uint32_t destino) {
    EXIGIR(destino && !(destino&~todos),32);
    for (;destino;destino&=destino-1) enviar(__builtin_ctz(destino),VECTOR);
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
    else marcar(&tardias,indice());
}
/* Segmentos planos y TSS de 32 bits con mapa de E/S fuera del límite. */
static void instalar_tss(unsigned cpu,uint32_t cima) {
    uint32_t p=(uintptr_t)tss[cpu];
    tss[cpu][1]=cima;
    tss[cpu][2]=16;
    tss[cpu][25]=sizeof(tss[cpu])<<16;
    gdt[cpu][1]=0x00cf9a000000ffffULL;
    gdt[cpu][2]=0x00cf92000000ffffULL;
    gdt[cpu][4]=0x00cffa000000ffffULL;
    gdt[cpu][5]=0x00cff2000000ffffULL;
    gdt[cpu][3]=0x890000000067ULL|((uint64_t)(p&0xffffff)<<16)|((uint64_t)(p>>24)<<56);
    struct __attribute__((packed)) { uint16_t fin; uint32_t base; }
        gd={sizeof(gdt[cpu])-1,(uintptr_t)gdt[cpu]},leida;
    uint16_t tr=24;
    __asm__ volatile("lgdt %2; ltr %0; str %0; sgdt %1":"+r"(tr),"=m"(leida):"m"(gd):"memory");
    EXIGIR(tr==24 && leida.base==gd.base && leida.fin==gd.fin,43);
}
static void comprobar_pila(unsigned cpu) {
    uint32_t base=base_pila(cpu),esp;
    __asm__ volatile("mov %%esp,%0":"=r"(esp));
    EXIGIR(esp>base+4096 && esp<base+NXK_PILA_AP_BYTES &&
           *(volatile uint32_t *)(base+4096)==(MARCA^cpu) &&
           !nxk_paginacion_entrada(nxk_tlb_leer(),base),44);
    for (unsigned j=4096;j<NXK_PILA_AP_BYTES;j+=4096) {
        uint64_t hoja=nxk_paginacion_entrada(nxk_tlb_leer(),base+j);
        uint64_t esperada=(base+j)|3u;
        if (nxk_paginacion_nx()) esperada|=NXK_PAGINA_NX;
        EXIGIR((hoja&~UINT64_C(0x60))==esperada,89);
    }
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
    unsigned cpu=indice();
    EXIGIR(cpu && cpu<total,35);
    instalar_tss(cpu,base_pila(cpu)+NXK_PILA_AP_BYTES);
    comprobar_pila(cpu);
    EXIGIR(sondear_guarda(base_pila(cpu))==base_pila(cpu),71);
    /* Ningún AP toca raíces privadas antes de que el BSP selle el grupo. */
#ifdef NXK_PROBAR_AUSENCIAS
    if (cpu==1)
        while (!(nxk_admision_leer(&admision)&1u)) __asm__ volatile("pause");
#endif
    if (!nxk_admitir_ap(&admision,cpu)) {
#ifdef NXK_PROBAR_AUSENCIAS
        marcar(&descartadas,cpu);
#endif
        for (;;) __asm__ volatile("cli; hlt");
    }
    esperar(1);
    apic[0xf0/4]=0x1ff;
    EXIGIR(!nxk_espacio_activar(id) && nxk_tlb_leer()==raiz,36);
    comprobar_pila(cpu);
    EXIGIR(sondear_guarda(base_pila(cpu))==base_pila(cpu),72);
    EXIGIR(*(volatile uint32_t *)(uintptr_t)dato==MARCA,45);
    marcar(&listas,cpu);
    esperar(2);
    __asm__ volatile("sti":::"memory");
    esperar_bits(&tardias,1u<<cpu);
    EXIGIR(*(volatile uint32_t *)(uintptr_t)dato==MARCA,39);
    marcar(&habilitadas,cpu);
    esperar(4);
    EXIGIR(*(volatile uint32_t *)(uintptr_t)dato==NUEVA,46);
    EXIGIR(nxk_tlb_leer()==raiz && !nxk_espacio_restaurar(),37);
    marcar(&restauradas,cpu);
    for (;;) {
        /* Verificar con IF=0 y dormir sin perder una IPI entre prueba y HLT. */
        __asm__ volatile("cli":::"memory");
        if (!nxk_trabajo_pendiente(&buzones[cpu])) {
            __asm__ volatile("sti; hlt":::"memory");
            continue;
        }
        __asm__ volatile("sti":::"memory");
        /* El productor puede cancelar entre el sondeo y la toma.
         * Una IPI tardía no obliga a ejecutar un trabajo ya retirado. */
        nxk_trabajo_ejecutar(&buzones[cpu],cpu);
    }
}
static uint32_t *marcos[MAX_CPU],escritos,leidos;
static uint32_t trabajo(unsigned cpu,uint32_t ronda) {
    EXIGIR(cpu==indice() && nxk_tlb_leer()==NXK_RAIZ_KERNEL,48);
    if (cpu) comprobar_pila(cpu);
    uint32_t *p=nxk_pagina_reservar();
    EXIGIR(p,49);
    marcos[cpu]=p;
    for (unsigned j=0;j<1024;++j) {
        EXIGIR(!p[j],50);
        p[j]=(ronda<<16)|(cpu<<12)|j;
    }
    /* Nadie libera su página hasta que el vecino la haya comprobado. */
    marcar(&escritos,cpu);
    esperar_bits(&escritos,todos|1);
    unsigned vecino=cpu;
    do { vecino=(vecino+1)%total; } while (!((todos|1u)&(1u<<vecino)));
    for (unsigned i=0;i<total;++i)
        if ((todos|1u)&(1u<<i)) EXIGIR(i==cpu || marcos[i]!=p,51);
    for (unsigned j=0;j<1024;++j)
        EXIGIR(marcos[vecino][j]==((ronda<<16)|(vecino<<12)|j),52);
    marcar(&leidos,cpu);
    esperar_bits(&leidos,todos|1);
    EXIGIR(!nxk_pagina_liberar(p),53);
    if (cpu) comprobar_pila(cpu);
    return (ronda<<8)|cpu;
}
static struct nxk_reparto_smp reparto;
static void lotes(uint32_t libres) {
    reparto.buzones=buzones;
    reparto.cantidad=total;
    reparto.admitidas=todos|1u;
    /* Retirar antes de tomar y comprobar que el turno antiguo caducó.
     * El BSP es el único consumidor local, por lo que el caso es determinista. */
    struct nxk_turno_smp local;
    uint32_t centinela=MARCA;
    EXIGIR(nxk_trabajo_repartir(&reparto,1,trabajo,0,&local)==1 && !local.cpu &&
           nxk_trabajo_cancelar(buzones,local.turno)==1 &&
           nxk_trabajo_recoger(buzones,local.turno,&centinela)==-1 &&
           centinela==MARCA && !nxk_trabajo_ejecutar(buzones,0),87);
    struct nxk_buzon_smp agotado={.turno=UINT32_MAX};
    EXIGIR(!nxk_trabajo_enviar(&agotado,trabajo,1) &&
           !nxk_trabajo_enviar(buzones,0,1) && !nxk_trabajo_ejecutar(buzones,0),54);
    for (unsigned r=1;r<=RONDAS;++r) {
        escritos=leidos=0;
        uint32_t valor=0,asignadas=0;
        /* Una vuelta debe cubrir exactamente el conjunto admitido, aun
         * con huecos. Ninguna CPU termina hasta recibir la tanda completa. */
        for (uint32_t quedan=todos;quedan;quedan&=quedan-1) {
            struct nxk_turno_smp t;
            EXIGIR(nxk_trabajo_repartir(&reparto,todos,trabajo,r,&t)==1 &&
                   t.cpu<total && (todos&(1u<<t.cpu)) && !(asignadas&(1u<<t.cpu)),88);
            asignadas|=1u<<t.cpu;
            struct nxk_buzon_smp *b=&buzones[t.cpu];
            EXIGIR(t.turno==r && !nxk_trabajo_enviar(b,trabajo,r) &&
                   nxk_trabajo_recoger(b,r-1,&valor)==-1 &&
                   !nxk_trabajo_recoger(b,r,&valor),56);
            enviar(t.cpu,TRABAJO);
        }
        EXIGIR(asignadas==todos && nxk_trabajo_repartir(&reparto,1,trabajo,r,&local)==1 &&
               !local.cpu && local.turno==r+1 && nxk_trabajo_cancelar(buzones,r)==-1 &&
               !nxk_trabajo_repartir(&reparto,UINT32_MAX,trabajo,r,&local) &&
               nxk_trabajo_ejecutar(buzones,0) && !nxk_trabajo_cancelar(buzones,local.turno) &&
               nxk_trabajo_recoger(buzones,local.turno,&valor)==1 && valor==(r<<8),57);
        for (unsigned i=1;i<total;++i) {
            if (!(todos&(1u<<i))) continue;
            int estado;
            unsigned espera=0;
            while (!(estado=nxk_trabajo_recoger(&buzones[i],r,&valor))) {
                EXIGIR(++espera<20000000,58);
                __asm__ volatile("pause");
            }
            EXIGIR(estado==1 && valor==((r<<8)|i) &&
                   nxk_trabajo_recoger(&buzones[i],r,&valor)==-1,59);
        }
        EXIGIR(nxk_paginas_libres()==libres,60);
    }
    informar("REPARTO SMP OK: afinidad, saturacion y cancelacion\n");
}
extern const unsigned char usuario_inicio[],usuario_fin[];
extern uint32_t ejecutar_usuario(uint32_t *esp0,uint32_t probar_permiso);
extern void retorno_usuario(void);
static uint32_t grupo,activos,terminados;
static uint32_t usuario_ap(unsigned cpu,uint32_t espacio) {
    EXIGIR(cpu==indice() && !nxk_espacio_activar(espacio),76);
    marcar(&activos,cpu);
    esperar_bits(&activos,grupo);
    uint32_t *esp0=&tss[cpu][1],cima=*esp0;
    uint32_t resultado=ejecutar_usuario(esp0,0);
    EXIGIR(resultado==MARCA+cpu+1 && ejecutar_usuario(esp0,1)==UINT32_MAX,77);
    EXIGIR(ejecutar_usuario(esp0,2)==UINT32_MAX-1,85);
    if (nxk_paginacion_nx()) EXIGIR(ejecutar_usuario(esp0,3)==UINT32_MAX-2,86);
    *esp0=cima;
    marcar(&terminados,cpu);
    esperar_bits(&terminados,grupo);
    EXIGIR(!nxk_espacio_restaurar(),78);
    comprobar_pila(cpu);
    return resultado;
}
static void usuarios(uint32_t libres) {
    uint32_t ids[MAX_CPU],turnos[MAX_CPU];
    size_t n=(uintptr_t)usuario_fin-(uintptr_t)usuario_inicio;
    /* Cada tanda cubre como máximo los cuatro espacios que admite NXK. */
    for (uint32_t faltan=todos;faltan;) {
        grupo=activos=terminados=0;
        for (unsigned k=0;k<NXK_ESPACIOS_MAX && faltan;++k) {
            unsigned i=__builtin_ctz(faltan);
            faltan&=faltan-1;
            grupo|=1u<<i;
            uint32_t dir,valor=MARCA+i;
            EXIGIR(!nxk_espacio_crear(usuario_inicio,n,&ids[i]) &&
                   !nxk_espacio_reservar_pagina(ids[i],&dir) && dir==NXK_ESPACIO_DATOS &&
                   !nxk_espacio_escribir(ids[i],dir,&valor,4),79);
        }
        for (uint32_t m=grupo;m;m&=m-1) {
            unsigned i=__builtin_ctz(m);
            struct nxk_turno_smp t;
            EXIGIR(nxk_trabajo_repartir(&reparto,1u<<i,usuario_ap,ids[i],&t)==1 &&
                   t.cpu==i,80);
            turnos[i]=t.turno;
            enviar(i,TRABAJO);
        }
        for (uint32_t m=grupo;m;m&=m-1) {
            unsigned i=__builtin_ctz(m),espera=0;
            uint32_t valor,copia,pila;
            int estado;
            while (!(estado=nxk_trabajo_recoger(&buzones[i],turnos[i],&valor))) {
                EXIGIR(++espera<20000000,81);
                __asm__ volatile("pause");
            }
            EXIGIR(estado==1 && valor==MARCA+i+1 &&
                   !nxk_espacio_leer(ids[i],NXK_ESPACIO_DATOS,&copia,4) && copia==valor &&
                   !nxk_espacio_leer(ids[i],NXK_ESPACIO_PILA+4092,&pila,4) && pila==valor-1,82);
            EXIGIR(!nxk_espacio_destruir(ids[i]) && nxk_espacio_activar(ids[i])==-1,83);
        }
        EXIGIR(nxk_paginas_libres()==libres,84);
    }
    informar(nxk_paginacion_nx() ? "CPL3 RO NX OK\n" : "CPL3 RO OK\n");
    informar("CPL3 SMP: aislamiento, pila y fallo supervisor OK\n");
}
void prueba_principal(void) {
    informar("BSP\n");
    struct nxk_madt cpus;
    EXIGIR(!nxk_acpi_detectar(&cpus),41);
    EXIGIR(cpus.cantidad && cpus.cantidad<=MAX_CPU,42);
    if (cpus.cantidad==1) {
        /* Sin secundarios no hace falta mapear ni habilitar el APIC. */
        total=1;
        EXIGIR(!nxk_paginas_bios() && !nxk_paginacion_iniciar(),17);
        informar(nxk_paginacion_nx() ? "PAE NX\n" : "CLASICA\n");
        lotes(nxk_paginas_libres());
        informar("CPU UNICA: 16 rondas de memoria OK\n");
        salir(16);
    }
    EXIGIR(!nxk_xapic_detectar(&cpus,&par) && par.secundario!=UINT32_MAX,41);
    fisicos[total++]=par.arranque;
    for (unsigned i=0;i<cpus.cantidad;++i)
        if (cpus.ids[i]!=par.arranque) fisicos[total++]=cpus.ids[i];
    EXIGIR(total==cpus.cantidad,47);
    admision.previstos=(1u<<total)-2;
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
    uint32_t antes=nxk_paginas_libres(),base_rechazada=MARCA;
    EXIGIR(nxk_pilas_ap_instalar(0,&base_rechazada)==-1 &&
           nxk_pilas_ap_instalar(NXK_PILAS_AP_MAX+1,&base_rechazada)==-1 &&
           nxk_pilas_ap_instalar(1,0)==-1 && base_rechazada==MARCA,90);
    /* Limitar temporalmente el gestor a sus metadatos, sin marcos libres.
     * Recuperar después el mapa original del firmware y reintentar. */
    const struct nxk_region_ram minima={0x600000,0x10000,1};
    EXIGIR(!nxk_paginas_iniciar(&minima,1) && !nxk_paginas_libres() &&
           nxk_pilas_ap_instalar(total-1,&base_rechazada)==-2 && base_rechazada==MARCA &&
           !nxk_paginas_bios() && antes==nxk_paginas_libres(),96);
    EXIGIR(!nxk_pilas_ap_sondear(total-1) && antes==nxk_paginas_libres(),91);
    /* Ocupar el primer marco: la dirección no puede suponerse constante. */
    volatile uint32_t *testigo=nxk_pagina_reservar();
    EXIGIR(testigo,92);
    *testigo=MARCA;
    EXIGIR(!nxk_pilas_ap_instalar(total-1,&base_pilas) && base_pilas>=0x800000 &&
           !(base_pilas&4095u),93);
    EXIGIR(nxk_pilas_ap_instalar(1,&base_rechazada)==-1 && base_rechazada==MARCA &&
           *testigo==MARCA && !nxk_pagina_liberar((void *)testigo),94);
    EXIGIR(nxk_paginas_libres()==antes-4*(total-1)-nxk_paginacion_nx(),95);
    /* Verificar la región completa, incluidas las páginas ajenas al bloque.
     * Solo la primera página de cada pila debe haber desaparecido. */
    uint32_t region=base_pilas&~0x1fffffu;
    for (uint32_t a=region;a<region+0x200000u;a+=4096u) {
        uint32_t offset=a-base_pilas;
        int guarda=offset<(total-1)*NXK_PILA_AP_BYTES && !(offset%NXK_PILA_AP_BYTES);
        uint64_t esperado=(nxk_paginacion_nx() ? NXK_PAGINA_NX : 0)|a|3u;
        EXIGIR((nxk_paginacion_entrada(NXK_RAIZ_KERNEL,a)&~UINT64_C(0x60))==
               (guarda ? 0 : esperado),97);
    }
    informar("PILAS AP DINAMICAS OK\n");
    for (unsigned i=1;i<total;++i) {
        uint32_t base=base_pila(i);
        *(volatile uint32_t *)(base+4096)=MARCA^i;
        nxk_pilas_ap[fisicos[i]]=base+NXK_PILA_AP_BYTES;
    }
    nxk_tlb_cargar(NXK_RAIZ_KERNEL);
    salida(0x21,255); salida(0xa1,255);
    EXIGIR(indice()==0 && !nxk_tlb_conectar(total,indice,avisar),19);
    apic[0xf0/4]=0x1ff;
    uint32_t libres=nxk_paginas_libres(),valor=MARCA;
    unsigned char codigo=0xc3;
    struct nxk_espacio_info info;
    EXIGIR(!nxk_espacio_crear_con_capacidad(&codigo,1,NXK_ESPACIO_DATOS_EXTENDIDO,&id) &&
           !nxk_espacio_consultar(id,&info),20);
    raiz=info.directorio;
    EXIGIR(!nxk_espacio_reservar_pagina(id,&dato) && !nxk_espacio_escribir(id,dato,&valor,4),21);
    idt[0x82]=puerta(retorno_usuario)|(UINT64_C(3)<<45);
    idt[14]=puerta(entrada_fallo);
    idt[TRABAJO]=puerta(entrada_trabajo);
    idt[VECTOR]=puerta(entrada_ipi); idt[255]=puerta(entrada_espuria);
    size_t n=(uintptr_t)ap_fin-(uintptr_t)ap_inicio;
    EXIGIR(n && n<=4096,22);
    memcpy((void *)0x5d000,ap_inicio,n);
    for (unsigned i=1;i<total;++i) {
#ifdef NXK_PROBAR_AUSENCIAS
        if (i==2) continue; /* Sin INIT ni SIPI para este destino. */
#endif
        enviar(i,0xc500); demora(12000);
        enviar(i,0x65d); demora(250);
        enviar(i,0x65d); demora(250);
    }
    /* Presupuesto común de unos 100 ms de PIT tras el último SIPI. */
    for (unsigned n=0;n<100 && nxk_admision_leer(&admision)!=admision.previstos;++n)
        demora(1193);
    todos=nxk_admision_cerrar(&admision);
#ifdef NXK_PROBAR_AUSENCIAS
    esperar_bits(&descartadas,2);
    EXIGIR(todos==(admision.previstos&~6u) && nxk_admision_leer(&admision)==(todos|1u),74);
    informar("AP TARDIO AISLADO OK\n");
#endif
    if (todos!=admision.previstos) informar("GRUPO REDUCIDO\n");
    if (!todos) {
        EXIGIR(!nxk_espacio_destruir(id) && nxk_paginas_libres()==libres,75);
        lotes(libres);
        informar("BSP SOLO: 16 rondas de memoria OK\n");
        salir(16);
    }
    publicar(1);
    esperar_bits(&listas,todos);
    EXIGIR(nxk_espacio_destruir(id)==-2,23);
    informar("GUARDAS PF OK\nAP CR3 OK\n");
    uint32_t disponibles=nxk_paginas_libres();
    uint64_t entrada=nxk_paginacion_entrada(raiz,dato);
    EXIGIR(nxk_espacio_liberar_pagina(id,dato)==-3 &&
           nxk_paginas_libres()==disponibles && nxk_paginacion_entrada(raiz,dato)==entrada,40);
    publicar(2);
    esperar_bits(&habilitadas,todos);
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
    esperar_bits(&restauradas,todos);
    EXIGIR(__atomic_load_n(&atendidas,__ATOMIC_ACQUIRE)==4u*__builtin_popcount(todos) &&
           __atomic_load_n(&tardias,__ATOMIC_ACQUIRE)==todos,28);
    EXIGIR(!nxk_espacio_destruir(id) && !nxk_paginas_liberar_lista(reserva,4) &&
           nxk_paginas_libres()==libres,29);
    informar("TLB SMP OK: 4 IPI confirmadas y 1 tardía por AP, cambio de marco, RAM recuperada\n");
    lotes(libres);
    usuarios(libres);
    char mensaje[]="SMP 0 CPU: pilas, TSS y 16 rondas de memoria OK\n";
    mensaje[4]=(char)('1'+__builtin_popcount(todos));
    informar(mensaje);
    salir(16);
}
