/* Memoria virtual privada x86: base para futuros procesos, no planificador.
 * Puente C con exclusión de mapas. Fuera de IRQ y tareas. Punteros del núcleo. */
#ifndef NXK_ESPACIOS_H
#define NXK_ESPACIOS_H
#include "nxk.h"
#define NXK_ESPACIOS_MAX 4u
#define NXK_ESPACIO_CODIGO 0x400000u
#define NXK_ESPACIO_PILA 0x401000u
#include "espacio_datos.h"
struct nxk_espacio_info { uint32_t id, directorio, codigo_fisico, pila_fisica, paginas_datos, cuota_datos;
    uint32_t fin_codigo,inicio_pila,fin_pila; /* Solo pila ya respaldada, fin exclusivo. */
};
#if defined(__i386__)
/* Solo cargador NXE3. Adopta los marcos de código ya verificados al tener
 * éxito. En error el cargador conserva su propiedad y la salida queda intacta. */
int nxk_espacio_crear_nxe3(const uint32_t *marcos,unsigned paginas,uint32_t *id);
int nxk_espacio_crear_dinamico(const uint32_t *marcos,unsigned paginas,uint32_t *id);
/* Solo desde #PF de escritura CPL3 en el CR3 activo. Uno reintenta la
 * instrucción, cero mantiene el fallo. No concede más de una página. */
int nxk_espacio_crecer_pila(uint32_t id,uint32_t esp,uint32_t direccion);
/* INT 81h. ESP lo aporta la CPU. Devuelve páginas recuperadas o -1. */
int nxk_espacio_recortar_pila(uint32_t id,uint32_t esp);
#endif
/* Coste físico de un espacio gestionado sin datos: 4 páginas en clásico,
 * 5 con PAE y 0 en arquitecturas donde no hay espacios gestionados. */
unsigned nxk_espacio_paginas_base(void);
/* Cuota inicial según el perfil, solo reducciones. Conserva las páginas en uso.
 * 0 exito,-1 ID/contrato,-2 inferior al uso,-3 contexto,-5 ampliacion.
 * Solo CR3 kernel o propio, fuera de tarea/IRQ. Consulta conserva salida
 * al fallar;0 es una cuota valida. No incluye las paginas base. */
int nxk_espacio_limitar_datos(uint32_t id,uint32_t cuota);
#if defined(__i386__)
/* Capacidad fija del perfil en páginas, independiente de reducciones de
 * cuota. Cero si el ID o el contexto son inválidos. */
uint32_t nxk_espacio_capacidad(uint32_t id);
#endif
int nxk_espacio_cuota(uint32_t id,uint32_t *salida);
/* Crear: 1..4096 bytes, codigo RO, pila RW en cero; salida intacta al fallar.
 * Las páginas físicas pueden estar separadas. Un fallo conserva las reservas,
 * el slot y su generación.
 * 0 exito; -1 contrato/ID; -2 tabla llena/activo al destruir;
 * -3 contexto no permitido; -4 memoria fisica insuficiente. */
int nxk_espacio_crear(const void *codigo,size_t longitud,uint32_t *id);
/* Perfiles de cuatro, 24 o 128 páginas. Solo el extendido usa la ventana alta. */
int nxk_espacio_crear_con_capacidad(const void *codigo,size_t longitud,unsigned capacidad,uint32_t *id);
int nxk_espacio_consultar(uint32_t id,struct nxk_espacio_info *salida);
/* Slot0..3: -2 vacio; -1 contrato. Errores conservan salida. */
int nxk_espacio_enumerar(unsigned slot,struct nxk_espacio_info *salida);
/* Una pagina RW propia de 4096 bytes, en cero, hasta la cuota del espacio.
 * Elige la primera direccion libre; salida intacta al rechazar.
 * 0 exito; -1 ID/null, -2 cuota, -3 contexto, -4 sin memoria fisica.
 * Solo CR3 kernel o el de este ID, fuera de tareas/IRQ; no hay reservas implicitas. */
int nxk_espacio_reservar_pagina(uint32_t id,uint32_t *direccion);
/* Lote dentro de la capacidad en VA contigua (fisicas independientes), sin publicacion parcial.
 * Mismos errores de reservar_pagina; -2 incluye fragmentacion virtual/cuota.
 * Salida intacta al fallar. Liberar valida todo antes de tocar mapas/datos;
 * -1 rango/hueco,-3 contexto,-4 asignador corrupto,-5 alguna pagina retenida. */
int nxk_espacio_reservar_paginas(uint32_t id,uint32_t cantidad,uint32_t *direccion);
int nxk_espacio_liberar_paginas(uint32_t id,uint32_t direccion,uint32_t cantidad);
/* Regiones en bytes, en la misma cuota de datos. La reserva entrega una base
 * alineada. Cambiar tamaño exige la base exacta; cero libera toda la región.
 * -1 contrato, -2 cuota o extensión ocupada, -3 contexto, -4 asignador,
 * -5 salida pendiente en una página cuyo contenido se limpia o libera.
 * El crecimiento usa páginas RW en cero y conserva el permiso anterior. */
int nxk_espacio_reservar_region(uint32_t id,uint32_t longitud,uint32_t *direccion);
int nxk_espacio_redimensionar_region(uint32_t id,uint32_t direccion,uint32_t longitud);
int nxk_espacio_tamano_region(uint32_t id,uint32_t direccion,uint32_t *longitud);
/* Direccion inicial exacta de una pagina reservada; -1 ID/direccion/reserva,
 * -3 contexto, -4 fallo del gestor fisico, -5 buffer IPC pendiente sobre ella.
 * Invalida el TLB antes de devolver. */
int nxk_espacio_liberar_pagina(uint32_t id,uint32_t direccion);
/* Solo datos reservados: escritura0 RO,1 RW; rango de páginas alineado.
 * Valida todo antes de tocar permisos.0 exito,-1 ID/rango/hueco/bandera,
 * -3 contexto,-5 si retirar escritura afecta una salida IPC retenida.
 * Solo CR3 kernel o propio, fuera de tareas/IRQ. Sin asignaciones ni copia.
 * Consulta exige direccion exacta de pagina y conserva salida al rechazar. */
int nxk_espacio_proteger_paginas(uint32_t id,uint32_t direccion,uint32_t cantidad,uint32_t escritura);
int nxk_espacio_escritura(uint32_t id,uint32_t direccion,uint32_t *salida);
/* Comprueba todo el rango sin copiar ni modificar datos. Solo CR3 kernel o
 * el del mismo espacio, fuera de tarea/IRQ; escritura debe ser0 o1.
 * 0 exito; -1 ID/bandera, -2 rango/hueco/escritura en RO, -3 contexto. n0 permite huecos
 * desde el minimo (codigo para leer/pila para escribir) hasta el fin del perfil. */
int nxk_espacio_validar_rango(uint32_t id,uint32_t virtual,size_t longitud,int escritura);
/* Copias solo desde CR3 kernel, buffers kernel confiables sin solaparse con
 * tablas ni codigo del espacio, ni con sus paginas adicionales. Leer codigo,
 * pila o datos reservados; escribir pila o datos RW. Valida tambien todos los
 * huecos antes de copiar, aunque el respaldo fisico no sea contiguo.
 * 0 exito, -1 ID/buffer, -2 rango, -3 contexto. Rechazo no copia parcialmente.
 * Longitud cero admite null y cualquier inicio desde el minimo permitido
 * hasta el fin del perfil inclusive, incluso si no hay datos reservados. */
int nxk_espacio_leer(uint32_t id,uint32_t virtual,void *destino,size_t longitud);
int nxk_espacio_escribir(uint32_t id,uint32_t virtual,const void *origen,size_t longitud);
/* Activa desde kernel u otro espacio gestionado. Comparte las guardas del kernel.
 * NO cambia registros CPU, TSS ni pila de retorno de un proceso. */
int nxk_espacio_activar(uint32_t id);
int nxk_espacio_restaurar(void);
/* Destruir: -2 si la raíz está activa en cualquier CPU registrada.
 * -5 si un observador de proceso retiene el resultado de este ID.
 * Debe consumir su espera o cancelarla antes de liberar el destino.
 * Valida todas sus paginas antes de borrarlas; -4 conserva el espacio. */
int nxk_espacio_destruir(uint32_t id);
int nxk_espacios_demo(void);
#ifdef NXK_TEST
void nxk_prueba_medida_mapas(uint32_t paginas,uint32_t preparaciones);
int nxk_espacios_probar(void *pagina_guarda);
#endif
#endif
