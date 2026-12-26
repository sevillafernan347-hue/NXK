/* Paginación x86. El llamador mantiene la exclusión de la raíz privada
 * y aparta las CPU remotas antes de modificar entradas compartidas. */
#ifndef NXK_PAGINACION_H
#define NXK_PAGINACION_H
#include "nxk.h"
#define NXK_RAIZ_KERNEL 0x200000u
#define NXK_PAGINA_NX (UINT64_C(1)<<63)
/* Inicializacion unica: -1 mapa BIOS invalido, -2 si ya esta activa. */
int nxk_paginacion_iniciar(void);
#ifdef NXK_TEST
int nxk_paginacion_probar(void);
extern uint32_t nxk_prueba_preparaciones;
#endif
/* Marca una pagina del heap como ausente. Solo CR3 kernel; no libera reserva. */
int nxk_paginacion_guarda(void *pagina);
int nxk_paginacion_es_guarda(void *pagina);
uint32_t nxk_paginacion_guardas(void);
int nxk_paginacion_nx(void);
#if defined(__i386__)
/* Solo en la raíz del núcleo, fuera de interrupciones y sin mutar mapas.
 * 0 correcto, -1 control, -2 jerarquía, -3 permisos, -4 guardas. */
int nxk_paginacion_diagnostico(void);
#define NXK_PILAS_AP_MAX 7u
#define NXK_PILA_AP_BYTES 16384u
/* Solo BSP, raíz del núcleo. El sondeo devuelve toda la RAM sin publicar.
 * Instalar una vez, antes de crear raíces privadas y con IRQ desactivadas.
 * Base de la primera guarda, seguida de 12 KiB útiles por CPU. En error
 * se conserva la salida. -1 contrato, -2 sin bloque, -3 mapa inesperado. */
int nxk_pilas_ap_sondear(unsigned cantidad);
int nxk_pilas_ap_instalar(unsigned cantidad,uint32_t *base);
#endif
/* Raíz y tabla privadas alineadas. PAE requiere además una página de apoyo
 * para su directorio. En modo clásico se ignora apoyo (puede ser cero). */
void nxk_paginacion_preparar_usuario(uint32_t raiz,uint32_t apoyo,uint32_t tabla,uint32_t codigo);
/* Sincroniza la ventana alta de un espacio privado. Cero retira una hoja.
 * En PAE, apoyo existe exactamente mientras quede alguna hoja presente.
 * Los marcos nuevos llegan en cero. Se permite el CR3 activo local. */
void nxk_paginacion_tablas_datos(uint32_t raiz,uint32_t apoyo,const uint32_t hojas[2]);
/* Quita una entrada privada e invalida la traducción local si está activa.
 * Exige propiedad exclusiva de la raíz. No toca tablas compartidas. */
void nxk_paginacion_guarda_usuario(uint32_t raiz,uint32_t virtual);
/* Con fisica=0 recupera la entrada supervisor. Los datos siempre llevan NX
 * cuando se admite, incluso si escritura es falso. Devuelve 0 al instalar y
 * -1 si la tabla no pertenece a la ventana privada. */
int nxk_paginacion_pagina_usuario(uint32_t raiz,uint32_t virtual,uint32_t fisica,
                                  int escritura,int ejecutable);
/* Inspeccion de hojas o entradas de pagina grande. La direccion de tabla
 * es 0 cuando la entrada de directorio esta ausente o es una pagina grande. */
uint64_t nxk_paginacion_entrada(uint32_t raiz,uint32_t virtual);
uint32_t nxk_paginacion_tabla(uint32_t raiz,uint32_t virtual);
uint32_t nxk_paginacion_tabla_privada(uint32_t raiz,uint32_t virtual);
#endif
