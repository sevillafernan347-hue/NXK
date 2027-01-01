/* Prueba nativa x86 y x64 de las operaciones reales de kernel/paginas.c.
 * Las únicas direcciones tocadas se reservan dentro de este ejecutable. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include "paginas.h"

enum { HILOS=6, VUELTAS=1200, MARCOS=64 };
static HANDLE inicio;
static uintptr_t base;
static uint32_t dueno[MARCOS];

static DWORD WINAPI carrera(void *arg) {
    uint32_t id=(uint32_t)(uintptr_t)arg;
    if (WaitForSingleObject(inicio,10000)!=WAIT_OBJECT_0) return 1;
    for (unsigned j=0;j<VUELTAS;++j) {
        uintptr_t p[3];
        uint32_t modo=(id+j)%3,n=modo+1;
        if (!modo) p[0]=(uintptr_t)nxk_pagina_reservar();
        else if (modo==1) {
            p[0]=(uintptr_t)nxk_paginas_reservar_bloque(n,2);
            if (p[0]&8191u) return 2;
            p[1]=p[0]+4096;
        } else if (nxk_paginas_reservar_lista(p,n)) return 3;
        for (unsigned i=0;i<n;++i) {
            if ((p[i]&4095u) || p[i]<base || p[i]>=base+MARCOS*4096u) return 4;
            uint32_t k=(p[i]-base)>>12;
            if (__atomic_exchange_n(&dueno[k],id,__ATOMIC_ACQ_REL)) return 5;
            volatile uint32_t *mem=(void *)(uintptr_t)p[i];
            if (mem[0] || mem[1023]) return 6;
            mem[0]=id; mem[1023]=j+1;
        }
        if (!(j%97)) {
            uintptr_t duplicado[]={p[0],p[0]};
            if (nxk_paginas_liberar_lista(duplicado,2)!=-1) return 7;
            SwitchToThread();
        }
        if (!(j%400)) {
            struct nxk_diagnostico_paginas d;
            if (nxk_paginas_diagnostico(&d) || d.total!=MARCOS ||
                d.libres+d.prestadas!=MARCOS || d.excluidas) return 8;
        }
        for (unsigned i=0;i<n;++i) {
            volatile uint32_t *mem=(void *)(uintptr_t)p[i];
            if (mem[0]!=id || mem[1023]!=j+1) return 9;
            if (__atomic_exchange_n(&dueno[(p[i]-base)>>12],0,__ATOMIC_ACQ_REL)!=id) return 10;
        }
        int r=modo==0 ? nxk_pagina_liberar((void *)(uintptr_t)p[0]) :
              modo==1 ? nxk_paginas_liberar_bloque((void *)(uintptr_t)p[0],n) :
                        nxk_paginas_liberar_lista(p,n);
        if (r) return 11;
    }
    return 0;
}

int main(void) {
    const DWORD flags=MEM_RESERVE|MEM_COMMIT;
#if defined(__x86_64__)
    const uintptr_t primera=NXK_BANCO_DIECISEIS+0x800000;
#else
    const uintptr_t primera=0x800000;
#endif
    for (base=primera;base<=NXK_LIMITE_RAM-MARCOS*4096u;base+=MARCOS*4096u)
        if (VirtualAlloc((void *)base,MARCOS*4096u,flags,PAGE_READWRITE)) break;
    if (base>NXK_LIMITE_RAM-MARCOS*4096u) return 2;
    struct nxk_region_ram mapa[]={{0x600000,NXK_MAPAS_BYTES,1},{base,MARCOS*4096u,1},
#if defined(__x86_64__)
        /* Una reserva gana aunque solape un solo byte de una página alta.
         * El hueco PCI y las páginas fuera de la ventana no se prestan. */
        {NXK_FIN_BAJA,4096,1},{NXK_LIMITE_RAM,4096,1},{base+8191,1,2}
#endif
    };
#if defined(__x86_64__)
    /* Comprobar los dos extremos del mapa sin tocar memoria física.
     * La última página dentro de la ventana es válida, la siguiente no. */
    struct nxk_region_ram bordes[]={
        {0x600000,NXK_MAPAS_BYTES-1,1},{NXK_LIMITE_RAM-4096,8192,1}
    };
    if (nxk_paginas_iniciar(bordes,2)!=-4) return 12;
    ++bordes[0].longitud;
    if (nxk_paginas_iniciar(bordes,2) || nxk_paginas_libres()!=1 ||
        nxk_paginas_reservar_region(NXK_LIMITE_RAM-1,2)!=-1 ||
        nxk_paginas_reservar_region(NXK_LIMITE_RAM-1,1) || nxk_paginas_libres()) return 13;
    /* Windows reserva en múltiplos de 64 KiB. Si el extremo está libre
     * en este proceso se prueba con datos, además de verificar el mapa. */
    uintptr_t fin=NXK_LIMITE_RAM-65536,ultima=NXK_LIMITE_RAM-4096;
    void *extremo=VirtualAlloc((void *)fin,65536,flags,PAGE_READWRITE);
    if (extremo) {
        uintptr_t salidas[2]={0,0};
        if ((uintptr_t)extremo!=fin || nxk_paginas_iniciar(bordes,2) ||
            nxk_paginas_desde(salidas,2,ultima)!=-4 || salidas[0] || salidas[1] ||
            nxk_paginas_desde(salidas,1,ultima) || salidas[0]!=ultima ||
            nxk_paginas_libres() || nxk_pagina_reservar()) return 14;
        volatile unsigned char *bytes=(void *)ultima;
        for (unsigned i=0;i<4096;++i) bytes[i]=(unsigned char)(1+i%255);
        if (nxk_paginas_liberar_lista(salidas,1) || nxk_paginas_libres()!=1) return 15;
        for (unsigned i=0;i<4096;++i) if (bytes[i]) return 16;
        if ((uintptr_t)nxk_pagina_reservar()!=ultima || nxk_pagina_liberar((void *)ultima) ||
            !VirtualFree(extremo,0,MEM_RELEASE)) return 17;
        printf("ULTIMA PAGINA OK: escritura, borrado y reutilizacion hasta 32 GiB.\n");
    } else printf("ULTIMA PAGINA OMITIDA: direccion virtual ocupada en el anfitrion.\n");
    /* Los marcos 1 y 7 separan tres tramos libres de 1, 5 y 56.
     * El diagnóstico agrupado debe respetar los bordes de cada byte. */
    struct nxk_diagnostico_paginas tramos;
    if (nxk_paginas_iniciar(mapa,5) || nxk_paginas_reservar_region(base+7*4096u,1) ||
        nxk_paginas_diagnostico(&tramos) || tramos.libres!=62 || tramos.excluidas!=1 ||
        tramos.bloques_libres!=3 || tramos.mayor_bloque!=56) return 11;
    uintptr_t lista[2]={0};
    if (nxk_paginas_iniciar(mapa,5) || nxk_paginas_libres()!=MARCOS-1 ||
        nxk_paginas_desde(lista,2,NXK_BANCO_DIECISEIS) || lista[0]!=base || lista[1]!=base+8192 ||
        nxk_paginas_reservar_region(base,1)!=-2 ||
        nxk_pagina_liberar((void *)(uintptr_t)(uint32_t)base)!=-2 ||
        nxk_paginas_iniciar(mapa,2)!=-1 || nxk_paginas_liberar_lista(lista,2)) return 10;
    printf("PAGINAS ALTAS OK: sobre 16 GiB, reserva parcial, hueco PCI y alias bajo.\n");
#endif
    if (nxk_paginas_iniciar(mapa,2) || nxk_paginas_libres()!=MARCOS) return 3;
    inicio=CreateEventA(NULL,TRUE,FALSE,NULL);
    if (!inicio) return 4;
    HANDLE h[HILOS];
    for (unsigned i=0;i<HILOS;++i) {
        h[i]=CreateThread(NULL,0,carrera,(void *)(uintptr_t)(i+1),0,NULL);
        if (!h[i]) return 5;
    }
    if (!SetEvent(inicio) || WaitForMultipleObjects(HILOS,h,TRUE,30000)!=WAIT_OBJECT_0) return 6;
    for (unsigned i=0;i<HILOS;++i) {
        DWORD r;
        if (!GetExitCodeThread(h[i],&r)) return 7;
        if (r) { printf("Hilo %u, error %lu\n",i,r); return 8; }
        CloseHandle(h[i]);
    }
    CloseHandle(inicio);
    struct nxk_diagnostico_paginas d;
    if (nxk_paginas_diagnostico(&d) || d.libres!=MARCOS || d.prestadas ||
        d.bloques_libres!=1 || d.mayor_bloque!=MARCOS) return 9;
    printf("PAGINAS HOST OK: %d hilos, %d ciclos, %d marcos libres.\n",HILOS,HILOS*VUELTAS,MARCOS);
    return 0;
}
