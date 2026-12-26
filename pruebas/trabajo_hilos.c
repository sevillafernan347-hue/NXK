/* Prueba nativa. Cuatro emisores compiten por el mismo buzón de núcleo. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include "trabajo_smp.h"
#include "admision_smp.h"

enum { EMISORES=4, VUELTAS=1024 };
#define EXIGIR(x) do { if (!(x)) { printf("Buzón, fallo en línea %d\n",__LINE__); ExitProcess(1); } } while (0)
static struct nxk_buzon_smp buzon;
static HANDLE comienzo;
static unsigned ejecutados;

static uint32_t operacion(unsigned cpu,uint32_t argumento) {
    EXIGIR(cpu==7 && !nxk_trabajo_pendiente(&buzon));
    EXIGIR(!nxk_trabajo_enviar(&buzon,operacion,0));
    EXIGIR(!nxk_trabajo_ejecutar(&buzon,cpu));
    ++ejecutados;
    return argumento^0x55aa55aau;
}
static DWORD WINAPI emisor(void *arg) {
    EXIGIR(WaitForSingleObject(comienzo,5000)==WAIT_OBJECT_0);
    for (unsigned i=0;i<VUELTAS;++i) {
        uint32_t dato=(uintptr_t)arg*VUELTAS+i,turno,valor=0;
        while (!(turno=nxk_trabajo_enviar(&buzon,operacion,dato))) SwitchToThread();
        EXIGIR(nxk_trabajo_recoger(&buzon,turno-1,&valor)==-1 && !valor);
        int estado;
        while (!(estado=nxk_trabajo_recoger(&buzon,turno,&valor))) SwitchToThread();
        EXIGIR(estado==1 && valor==(dato^0x55aa55aau));
        EXIGIR(nxk_trabajo_recoger(&buzon,turno,&valor)==-1);
    }
    return 0;
}
/* El índice 31 obliga a cubrir el bit alto. El 2 se admite pero su
 * contador está agotado. Ningún trabajo debe volver a ese buzón. */
static struct nxk_buzon_smp varios[32];
static struct nxk_reparto_smp reparto={
    .buzones=varios,.cantidad=32,.admitidas=0x80000015u
};
static volatile LONG marcas[EMISORES*VUELTAS],finales;
static unsigned completados;
static uint32_t ejecutar_reparto(unsigned cpu,uint32_t dato) {
    EXIGIR(cpu==0 || cpu==4 || cpu==31);
    struct nxk_buzon_smp *b=varios+cpu;
    EXIGIR(!nxk_trabajo_cancelar(b,b->turno));
    EXIGIR(dato<EMISORES*VUELTAS && InterlockedCompareExchange(&marcas[dato],1,0)==0);
    ++completados;
    return (dato<<8)|cpu;
}
static DWORD WINAPI repartir(void *arg) {
    EXIGIR(WaitForSingleObject(comienzo,5000)==WAIT_OBJECT_0);
    for (unsigned i=0;i<VUELTAS;++i) {
        uint32_t dato=(uintptr_t)arg*VUELTAS+i;
        uint32_t mascara=i%3 ? UINT32_MAX : 1u<<31;
        struct nxk_turno_smp t;
        int r;
        while (!(r=nxk_trabajo_repartir(&reparto,mascara,ejecutar_reparto,dato,&t)))
            SwitchToThread();
        EXIGIR(r==1 && t.cpu<32 && (mascara&(1u<<t.cpu)));
        struct nxk_buzon_smp *b=varios+t.cpu;
        uint32_t valor=0xdeadbeefu;
        if (i%2) {
            r=nxk_trabajo_cancelar(b,t.turno);
            EXIGIR(r==1 || r==0);
            if (r==1) {
                EXIGIR(!InterlockedCompareExchange(&marcas[dato],2,0));
                EXIGIR(nxk_trabajo_recoger(b,t.turno,&valor)==-1 && valor==0xdeadbeefu);
                continue;
            }
        }
        while (!(r=nxk_trabajo_recoger(b,t.turno,&valor))) SwitchToThread();
        EXIGIR(r==1 && valor==((dato<<8)|t.cpu));
        EXIGIR(nxk_trabajo_cancelar(b,t.turno)==-1);
    }
    InterlockedIncrement(&finales);
    return 0;
}
static void probar_reparto(void) {
    struct nxk_turno_smp t={44,77};
    varios[2].turno=UINT32_MAX;
    EXIGIR(nxk_trabajo_cancelar(NULL,1)==-1 && nxk_trabajo_cancelar(varios,0)==-1);
    EXIGIR(nxk_trabajo_repartir(NULL,1,operacion,0,&t)==-1);
    EXIGIR(nxk_trabajo_repartir(&reparto,0,operacion,0,&t)==-1);
    EXIGIR(nxk_trabajo_repartir(&reparto,1,NULL,0,&t)==-1);
    EXIGIR(nxk_trabajo_repartir(&reparto,1,operacion,0,NULL)==-1);
    reparto.cantidad=31;
    EXIGIR(nxk_trabajo_repartir(&reparto,1,operacion,0,&t)==-1);
    reparto.cantidad=32;
    EXIGIR(!nxk_trabajo_repartir(&reparto,6,operacion,0,&t));
    EXIGIR(t.cpu==44 && t.turno==77 && !reparto.siguiente);
    const unsigned orden[]={0,4,31,0,4,31};
    for (unsigned i=0;i<6;++i) {
        EXIGIR(nxk_trabajo_repartir(&reparto,UINT32_MAX,operacion,i,&t)==1);
        EXIGIR(t.cpu==orden[i] && t.turno==1+i/3);
        struct nxk_buzon_smp *b=varios+t.cpu;
        EXIGIR(nxk_trabajo_cancelar(b,t.turno-1)==-1 && nxk_trabajo_pendiente(b));
        EXIGIR(nxk_trabajo_cancelar(b,t.turno)==1 && !nxk_trabajo_ejecutar(b,t.cpu));
        EXIGIR(!b->argumento && !b->funcion && !b->resultado);
    }
    HANDLE hilos[EMISORES];
    EXIGIR(ResetEvent(comienzo));
    for (unsigned i=0;i<EMISORES;++i) {
        hilos[i]=CreateThread(NULL,0,repartir,(void *)(uintptr_t)i,0,NULL);
        EXIGIR(hilos[i]);
    }
    EXIGIR(SetEvent(comienzo));
    while (InterlockedCompareExchange(&finales,0,0)!=EMISORES) {
        int progreso=0;
        for (unsigned i=0;i<3;++i)
            progreso|=nxk_trabajo_ejecutar(varios+orden[i],orden[i]);
        if (!progreso) SwitchToThread();
    }
    EXIGIR(WaitForMultipleObjects(EMISORES,hilos,TRUE,5000)==WAIT_OBJECT_0);
    for (unsigned i=0;i<EMISORES;++i) CloseHandle(hilos[i]);
    unsigned cancelados=0;
    for (unsigned i=0;i<EMISORES*VUELTAS;++i) {
        EXIGIR(marcas[i]==1 || marcas[i]==2);
        cancelados+=marcas[i]==2;
    }
    for (unsigned i=0;i<32;++i) EXIGIR(varios[i].estado==NXK_LIBRE);
    EXIGIR(completados+cancelados==EMISORES*VUELTAS && varios[2].turno==UINT32_MAX);
    printf("REPARTO HOST OK: %u ejecutados, %u cancelados, cada trabajo resuelto una vez\n",
           completados,cancelados);
}
int main(void) {
    struct nxk_admision_smp a={.previstos=0x80000006u};
    EXIGIR(!nxk_admitir_ap(&a,0) && !nxk_admitir_ap(&a,32) && !nxk_admitir_ap(&a,3));
    EXIGIR(nxk_admitir_ap(&a,31) && !nxk_admitir_ap(&a,31) && nxk_admitir_ap(&a,1));
    EXIGIR(nxk_admision_cerrar(&a)==0x80000002u && !nxk_admitir_ap(&a,2));
    EXIGIR(nxk_admision_cerrar(&a)==0x80000002u);
    HANDLE hilos[EMISORES];
    comienzo=CreateEventA(NULL,TRUE,FALSE,NULL);
    EXIGIR(comienzo);
    for (unsigned i=0;i<EMISORES;++i) {
        hilos[i]=CreateThread(NULL,0,emisor,(void *)(uintptr_t)i,0,NULL);
        EXIGIR(hilos[i]);
    }
    EXIGIR(SetEvent(comienzo));
    while (ejecutados<EMISORES*VUELTAS)
        if (!nxk_trabajo_ejecutar(&buzon,7)) SwitchToThread();
    EXIGIR(WaitForMultipleObjects(EMISORES,hilos,TRUE,5000)==WAIT_OBJECT_0);
    for (unsigned i=0;i<EMISORES;++i) CloseHandle(hilos[i]);
    probar_reparto();
    CloseHandle(comienzo);
    EXIGIR(buzon.turno==ejecutados && buzon.estado==NXK_LIBRE);
    printf("SMP HOST OK: %u trabajos, %u emisores, recogida unica\n",ejecutados,EMISORES);
    return 0;
}
