/* Buzón interno por CPU, inicializado a cero. Solo trabajo de núcleo.
 * El productor avisa tras publicar. Un consumidor fijo por buzón.
 * Liberar el contexto solo tras recoger o confirmar la cancelación. */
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
    b->argumento=b->resultado=0;
    b->estado=NXK_LIBRE;
    return 1;
}
/* 1 cancelado sin iniciar, 0 ya tomado (hay que recoger), -1 turno
 * desconocido. El mismo cerrojo decide la carrera con el consumidor. */
static inline int nxk_trabajo_cancelar(struct nxk_buzon_smp *b,uint32_t turno) {
    if (!b || !turno) return -1;
    NXK_GUARDIA(g,&b->acceso);
    if (b->estado==NXK_LIBRE || b->turno!=turno) return -1;
    if (b->estado!=NXK_PENDIENTE) return 0;
    b->funcion=0;
    b->argumento=b->resultado=0;
    b->estado=NXK_LIBRE;
    return 1;
}

/* Inicialización única tras cerrar la admisión. La tabla y la máscara son
 * inmutables durante el reparto. El bit i representa el índice lógico i. */
struct nxk_reparto_smp {
    struct nxk_buzon_smp *buzones;
    uint32_t cantidad, admitidas;
    struct nxk_cerrojo acceso;
    uint32_t siguiente;
};
struct nxk_turno_smp { uint32_t cpu,turno; };
/* 1 reservado, 0 sin destino libre, -1 contrato inválido. Salida intacta
 * al fallar. Orden de cerrojos: reparto y después un único buzón.
 * El llamador conserva el turno y envía la IPI al volver de esta función. */
static inline int nxk_trabajo_repartir(struct nxk_reparto_smp *r,uint32_t afinidad,
        nxk_funcion_smp f,uint32_t argumento,struct nxk_turno_smp *salida) {
    if (!r || !r->buzones || !r->cantidad || r->cantidad>32 || !f || !salida ||
        !afinidad || (r->cantidad<32 && (r->admitidas>>r->cantidad))) return -1;
    uint32_t destinos=r->admitidas&afinidad;
    if (!destinos) return 0;
    NXK_GUARDIA(g,&r->acceso);
    unsigned i=r->siguiente;
    if (i>=r->cantidad) return -1;
    for (unsigned n=0;n<r->cantidad;++n) {
        unsigned proximo=i+1==r->cantidad ? 0 : i+1;
        if (destinos&(1u<<i)) {
            uint32_t turno=nxk_trabajo_enviar(&r->buzones[i],f,argumento);
            if (turno) {
                r->siguiente=proximo;
                *salida=(struct nxk_turno_smp){i,turno};
                return 1;
            }
        }
        i=proximo;
    }
    return 0;
}
#endif
