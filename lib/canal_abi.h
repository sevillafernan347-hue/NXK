/* Operaciones no bloqueantes del servicio de canales para NXE2 gestionado. */
#ifndef NXK_CANAL_ABI_H
#define NXK_CANAL_ABI_H
#define NXK_SERVICIO_CANAL 28u
enum nxk_canal_operacion {
    NXK_CANAL_CREAR, NXK_CANAL_AUTORIZAR, NXK_CANAL_ENVIAR,
    NXK_CANAL_RECIBIR, NXK_CANAL_CERRAR
};
#endif
