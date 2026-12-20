/* INT 81h/29 de procesos gestionados. EBX operación, ECX argumento, EDX bytes al redimensionar. */
#ifndef NXK_REGION_ABI_H
#define NXK_REGION_ABI_H
#define NXK_SERVICIO_REGION 29u
enum { NXK_REGION_RESERVAR, NXK_REGION_REDIMENSIONAR, NXK_REGION_TAMANO, NXK_REGION_CAPACIDAD,
       NXK_REGION_RECORTAR_PILA = 4 };
#endif
