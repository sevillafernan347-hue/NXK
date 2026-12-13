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
#endif
