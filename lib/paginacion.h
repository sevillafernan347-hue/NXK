/* Operaciones internas de paginacion x86; solo kernel y una CPU. */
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
/* Raíz y tabla privadas alineadas. PAE requiere además una página de apoyo
 * para su directorio. En modo clásico se ignora apoyo (puede ser cero). */
void nxk_paginacion_preparar_usuario(uint32_t raiz,uint32_t apoyo,uint32_t tabla,uint32_t codigo);
/* Instala tablas de usuario en una zona previamente ausente del mapa kernel.
 * tabla y apoyo son páginas en cero. En PAE ambas hojas pueden compartir
 * el mismo directorio de apoyo si están en el mismo intervalo de 1 GiB.
 * Solo al crear un espacio inactivo. */
void nxk_paginacion_agregar_tabla_usuario(uint32_t raiz,uint32_t apoyo,uint32_t tabla,uint32_t virtual);
/* Con fisica=0 recupera la entrada supervisor. Los datos siempre llevan NX
 * cuando se admite, incluso si escritura es falso. */
void nxk_paginacion_pagina_usuario(uint32_t raiz,uint32_t virtual,uint32_t fisica,
                                  int escritura,int ejecutable);
/* Inspeccion de hojas o entradas de pagina grande. La direccion de tabla
 * es 0 cuando la entrada de directorio esta ausente o es una pagina grande. */
uint64_t nxk_paginacion_entrada(uint32_t raiz,uint32_t virtual);
uint32_t nxk_paginacion_tabla(uint32_t raiz,uint32_t virtual);
#endif
