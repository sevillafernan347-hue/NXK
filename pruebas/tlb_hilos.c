/* Ejecuta kernel/tlb.c con hilos reales. Un registro por hilo sustituye
 * a CR3 y eventos de Windows entregan los avisos en lugar de una IPI. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include "tlb.h"

enum { A=0x800000, B=0x801000, VUELTAS=128 };
#define DESTINOS ((1u<<1)|(1u<<31))
#define EXIGIR(x) do { if (!(x)) { printf("TLB fallo en línea %d\n",__LINE__); ExitProcess(1); } } while (0)
static _Thread_local unsigned cpu;
static _Thread_local uint32_t registro=NXK_RAIZ_KERNEL;
static HANDLE aviso[32],listo[32],hilos[32];
static uint32_t vistos[32],version,omitidos,erroneos,notificados,terminar;
static int resultado[32];

static unsigned indice(void) { return cpu; }
uint32_t nxk_tlb_leer(void) { return registro; }
void nxk_tlb_cargar(uint32_t raiz) {
    registro=raiz;
    if (cpu && raiz==A) vistos[cpu]=version;
}
static void avisar(uint32_t mascara) {
    notificados=mascara;
    for (unsigned i=1;i<32;++i)
        if ((mascara&~omitidos)&(1u<<i)) EXIGIR(SetEvent(aviso[i]));
}
static void cambiar(uint32_t raiz) {
    NXK_MAPAS();
    EXIGIR(!nxk_tlb_cambiar(raiz));
}
static DWORD WINAPI receptor(void *arg) {
    cpu=(unsigned)(uintptr_t)arg;
    cambiar(cpu==2 ? B : A);
    EXIGIR(SetEvent(listo[cpu]));
    for (;;) {
        EXIGIR(WaitForSingleObject(aviso[cpu],10000)==WAIT_OBJECT_0);
        if (terminar) break;
        uint32_t anterior=registro;
        if (erroneos&(1u<<cpu)) registro=B;
        resultado[cpu]=nxk_tlb_atender();
        if (erroneos&(1u<<cpu)) registro=anterior;
        EXIGIR(registro==anterior);
        EXIGIR(SetEvent(listo[cpu]));
    }
    cambiar(NXK_RAIZ_KERNEL);
    return 0;
}
static void esperar(unsigned i) {
    EXIGIR(WaitForSingleObject(listo[i],5000)==WAIT_OBJECT_0);
}
static int modificar(void) {
    NXK_MAPAS();
    EXIGIR(nxk_tlb_usuarios(A)==(DESTINOS|1u) && nxk_tlb_usuarios(B)==4);
    if (nxk_tlb_apartar(A)) return -3;
    EXIGIR(nxk_tlb_cambiar(B)==-3 && registro==A);
    ++version;
    return 0;
}
int main(void) {
    EXIGIR(nxk_tlb_conectar(33,indice,avisar)==-1);
    EXIGIR(nxk_tlb_conectar(2,indice,NULL)==-1);
    EXIGIR(!nxk_tlb_conectar(32,indice,avisar));
    EXIGIR(nxk_tlb_conectar(32,indice,avisar)==-1);
    {
        NXK_MAPAS();
        cpu=32;
        EXIGIR(nxk_tlb_cambiar(A)==-3 && nxk_tlb_atender()==-1);
        cpu=0;
        EXIGIR(nxk_tlb_cambiar(A+1)==-3 && nxk_tlb_apartar(NXK_RAIZ_KERNEL)==-3);
    }
    cambiar(A);
    const unsigned indices[]={1,2,31};
    for (unsigned j=0;j<3;++j) {
        unsigned i=indices[j];
        aviso[i]=CreateEventA(NULL,FALSE,FALSE,NULL);
        listo[i]=CreateEventA(NULL,FALSE,FALSE,NULL);
        EXIGIR(aviso[i] && listo[i]);
        hilos[i]=CreateThread(NULL,0,receptor,(void *)(uintptr_t)i,0,NULL);
        EXIGIR(hilos[i]);
        esperar(i);
    }
    /* Un destino no contesta. Cancelar sin publicar nada y soltar al otro. */
    omitidos=1u<<31;
    EXIGIR(modificar()==-3 && !version && notificados==DESTINOS);
    esperar(1);
    omitidos=0;
    avisar(1u<<31);
    esperar(31);
    EXIGIR(resultado[31]==0);
    /* Un CR3 inesperado no cuenta como confirmación. */
    erroneos=1u<<31;
    EXIGIR(modificar()==-3 && !version);
    esperar(1); esperar(31);
    EXIGIR(resultado[31]==-1);
    erroneos=0;
    for (unsigned j=1;j<=VUELTAS;++j) {
        EXIGIR(!modificar() && notificados==DESTINOS);
        esperar(1); esperar(31);
        EXIGIR(resultado[1]==1 && resultado[31]==1);
        EXIGIR(vistos[1]==j && vistos[31]==j && !vistos[2]);
    }
    terminar=1;
    avisar(DESTINOS|4u);
    cambiar(NXK_RAIZ_KERNEL);
    for (unsigned j=0;j<3;++j) {
        unsigned i=indices[j];
        EXIGIR(WaitForSingleObject(hilos[i],5000)==WAIT_OBJECT_0);
        CloseHandle(hilos[i]); CloseHandle(aviso[i]); CloseHandle(listo[i]);
    }
    {
        NXK_MAPAS();
        EXIGIR(!nxk_tlb_usuarios(A) && !nxk_tlb_usuarios(B));
        notificados=0;
        EXIGIR(!nxk_tlb_apartar(A) && !notificados);
    }
    printf("TLB HOST OK: %d rondas, dos receptores, otra raíz, plazo y aviso tardío.\n",VUELTAS);
    return 0;
}
