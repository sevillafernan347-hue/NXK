#ifndef NXK_MADT_H
#define NXK_MADT_H
#include <stdint.h>
#include <stddef.h>

/* IDs físicos de APIC. La posición no indica cuál CPU inició el sistema. */
struct nxk_madt {
    uint32_t cantidad, ids[32];
};
/* 0 éxito, -1 tabla inválida, -2 capacidad excedida, -3 sin CPU habilitada.
 * En error no se modifica la salida. El llamador garantiza el rango legible. */
int nxk_madt_leer(const void *tabla,size_t disponibles,struct nxk_madt *salida);
#endif
