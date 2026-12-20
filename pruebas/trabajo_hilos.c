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
    CloseHandle(comienzo);
    EXIGIR(buzon.turno==ejecutados && buzon.estado==NXK_LIBRE);
    printf("SMP HOST OK: %u trabajos, %u emisores, recogida unica\n",ejecutados,EMISORES);
    return 0;
}
