/* Canales internos para procesos gestionados. Puente C solo supervisor. */
#ifndef NXK_CANALES_H
#define NXK_CANALES_H
#include "procesos.h"
#define NXK_CANALES_MAX 4u
#define NXK_CANAL_COLA_MAX 4u
/* Solo desde el contexto kernel fuera del planificador. Los IDs de actor
 * los proporciona el llamador de confianza. 0 éxito; -1 ID o argumento,
 * -2 sin cupo, cola vacía o actor finalizado; -3 contexto; -5 permiso. */
int nxk_canal_crear(uint32_t dueno,uint32_t *id);
int nxk_canal_autorizar(uint32_t dueno,uint32_t id,uint32_t emisor,int permitir);
int nxk_canal_enviar(uint32_t emisor,uint32_t id,uint32_t valor);
int nxk_canal_recibir(uint32_t dueno,uint32_t id,struct nxk_proceso_mensaje *mensaje);
int nxk_canal_cerrar(uint32_t dueno,uint32_t id);
#if defined(__i386__)
/* Solo el despacho INT 0x81 llama con el actor del marco activo.
 * La salida es un registro kernel, nunca un puntero directo de usuario. */
uint32_t nxk_canal_operar_actual(uint32_t actor,uint32_t op,uint32_t canal,
                                 uint32_t argumento,uint32_t permiso,struct nxk_proceso_mensaje *salida);
int nxk_canales_probar(void);
#endif
#endif
