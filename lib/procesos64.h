/* Procesos integrados del BSP x64. Llamar desde la consola, fuera de IRQ. */
#ifndef NXK_PROCESOS64_H
#define NXK_PROCESOS64_H
#include <stdint.h>
enum { NXK_P64_MAX=4, P64_LIBRE=0, P64_LISTO, P64_EJECUTANDO, P64_FIN, P64_FALLO };
struct nxk_info64 {
    uint32_t id,estado,desalojos,vector;
    uint64_t resultado,error,direccion;
};
int nxk_proceso64_crear(uint32_t pulsos,uint32_t *id);
int nxk_proceso64_info(unsigned indice,struct nxk_info64 *info);
int nxk_proceso64_liberar(uint32_t id);
int nxk_procesos64_limpiar(void);
int nxk_procesos64_diagnostico(void);
/* Presupuesto de eventos. 0 sin pendientes, 1 quedan listos, negativo error. */
int nxk_procesos64_ejecutar(unsigned presupuesto);
int nxk_procesos64_demo(int fallos);
#endif
