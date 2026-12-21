/* Instantaneas NXPD1: disco dedicado IDE esclavo, 8 archivos RAM de 256 B.
 * Solo consola/kernel exterior a tareas, una CPU, fuera de IRQ. */
#ifndef NXK_PERSISTENCIA_H
#define NXK_PERSISTENCIA_H
#include "nxk.h"
enum {
    NXK_PERSISTENCIA_ANTERIOR=1,
    NXK_PERSISTENCIA_SIN_PENDIENTE=2,
    NXK_PERSISTENCIA_INCIERTA=-8
};
/* 0 éxito, 1 disco vacío al cargar. -8 suspende guardar/cargar hasta resolver.
 * Otros negativos: disco/formato/corrupción/E/S,
 * generacion agotada, RAM invalida/sin memoria, contexto de tarea. */
int nxk_persistencia_guardar(void);
int nxk_persistencia_cargar(void);
/* No modifica archivos RAM. 0 confirma el guardado, 1 conserva el estado
 * anterior, 2 no había guardado pendiente, -8 sigue incierto, -7 tarea. */
int nxk_persistencia_resolver(void);
#if defined(__i386__) || defined(NXK_PERSISTENCIA_PRUEBA_HOST)
struct nxk_estado_persistencia {
    uint32_t actual, anterior; /* Cero si no hay esa generación. */
    unsigned inicio_interrumpido, banco_danado;
};
/* Salida intacta en error. No escribe sectores ni reemplaza archivos. */
int nxk_persistencia_consultar(struct nxk_estado_persistencia *salida);
/* Solo reemplaza RAM si hay dos copias válidas. 1 si falta la anterior. */
int nxk_persistencia_cargar_anterior(void);
/* Diferencias respecto al disco. 1 sin copia, salida intacta si no hay éxito. */
struct nxk_diferencias { unsigned nuevos, modificados, ausentes; };
int nxk_persistencia_comparar(struct nxk_diferencias *salida);
/* Reconstruir desde disco sin exportar ni reemplazar la RAM.
 * 1 sin origen, 2 ya hay redundancia, -9 confirmada pero sin dos copias. */
int nxk_persistencia_reparar(void);
#endif
#endif
