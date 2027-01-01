/* Procesos x64. Solo el titular modifica el grupo. Llamar desde la consola, fuera de IRQ. */
#ifndef NXK_PROCESOS64_H
#define NXK_PROCESOS64_H
#include <stdint.h>
enum { NXK_P64_MAX=8, P64_LIBRE=0, P64_LISTO, P64_EJECUTANDO, P64_FIN, P64_FALLO, P64_AISLADO, P64_ESPERA, P64_IPC };
struct nxk_info64 {
    uint32_t id,estado,desalojos,vector;
    uint64_t resultado,error,direccion;
    uint32_t cpu,servicios,banco;
    uint32_t destino,pendientes,remitente,estado_ipc;
    char texto[129];
};
/* El monitor concede un destino por PID completo. Cero revoca el enlace. */
int nxk_proceso64_enlazar(uint32_t origen,uint32_t destino);
int nxk_proceso64_cargar(const char *nombre,uint32_t *id);
int nxk_proceso64_crear(uint32_t pulsos,uint32_t *id);
int nxk_proceso64_info(unsigned indice,struct nxk_info64 *info);
int nxk_proceso64_liberar(uint32_t id);
int nxk_procesos64_limpiar(void);
int nxk_procesos64_diagnostico(void);
/* Entre rondas. El bit cero representa los marcos retenidos del BSP. */
unsigned nxk_procesos64_retenidos(void);
int nxk_procesos64_recoger(void);
/* Solo el titular recién elegido, antes de abrir la consola de recuperación. */
int nxk_procesos64_continuar(void);
#ifdef NXK_PRUEBA_RELEVO
enum nxk_prueba64 {
    PRUEBA_PROCESO=1, PRUEBA_RETORNO, PRUEBA_ESPERA,
    PRUEBA_RONDA, PRUEBA_RONDA_TARDIA, PRUEBA_ESPERA_AP, PRUEBA_DOBLE
};
void nxk_procesos64_inyectar(enum nxk_prueba64 caso);
unsigned nxk_procesos64_prueba_espera(unsigned cpu);
#endif
/* Presupuesto de eventos. 0 sin pendientes, 1 quedan listos, negativo error. */
int nxk_procesos64_ejecutar(unsigned presupuesto);
int nxk_procesos64_demo(int fallos);
#endif
