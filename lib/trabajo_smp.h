/* Buzón interno por CPU, inicializado a cero. Solo trabajo de núcleo.
 * El productor avisa tras publicar. Un consumidor fijo por buzón.
 * No reciclar el buzón ni liberar el contexto antes de recoger. */
#ifndef NXK_TRABAJO_SMP_H
#define NXK_TRABAJO_SMP_H
#include "cerrojo.h"
typedef uint32_t (*nxk_funcion_smp)(unsigned cpu,uint32_t argumento);
struct nxk_buzon_smp {
    struct nxk_cerrojo acceso;
    uint32_t estado,turno,argumento,resultado;
    nxk_funcion_smp funcion;
} __attribute__((aligned(64)));
enum { NXK_LIBRE, NXK_PENDIENTE, NXK_EJECUTANDO, NXK_TERMINADO };

/* Devuelve turno no nulo, o cero si está ocupado, agotado o es inválido. */
static inline uint32_t nxk_trabajo_enviar(struct nxk_buzon_smp *b,nxk_funcion_smp f,uint32_t a) {
    if (!b || !f) return 0;
    NXK_GUARDIA(g,&b->acceso);
    if (b->estado!=NXK_LIBRE || b->turno==UINT32_MAX) return 0;
    b->funcion=f;
    b->argumento=a;
    b->estado=NXK_PENDIENTE;
    return ++b->turno;
}
/* Con IF=0, consultar antes de STI/HLT para evitar despertares perdidos. */
static inline int nxk_trabajo_pendiente(struct nxk_buzon_smp *b) {
    NXK_GUARDIA(g,&b->acceso);
    return b->estado==NXK_PENDIENTE;
}
/* Ejecutar fuera del cerrojo y del manejador de interrupción. */
static inline int nxk_trabajo_ejecutar(struct nxk_buzon_smp *b,unsigned cpu) {
    nxk_funcion_smp f;
    uint32_t a;
    if (!b) return 0;
    {
        NXK_GUARDIA(g,&b->acceso);
        if (b->estado!=NXK_PENDIENTE) return 0;
        b->estado=NXK_EJECUTANDO;
        f=b->funcion;
        a=b->argumento;
    }
    uint32_t valor=f(cpu,a);
    NXK_GUARDIA(g,&b->acceso);
    b->resultado=valor;
    b->funcion=0;
    b->estado=NXK_TERMINADO;
    return 1;
}
/* 1 recogido una vez, 0 en curso, -1 inválido o ya retirado. */
static inline int nxk_trabajo_recoger(struct nxk_buzon_smp *b,uint32_t turno,uint32_t *salida) {
    if (!b || !salida || !turno) return -1;
    NXK_GUARDIA(g,&b->acceso);
    if (b->estado==NXK_LIBRE || b->turno!=turno) return -1;
    if (b->estado!=NXK_TERMINADO) return 0;
    *salida=b->resultado;
    b->estado=NXK_LIBRE;
    return 1;
}
#endif
