#ifndef NXK_MADT_H
#define NXK_MADT_H
#include <stdint.h>
#include <stddef.h>

/* IDs físicos de APIC. La posición no indica cuál CPU inició el sistema. */
struct nxk_madt {
    uint32_t cantidad, ids[32];
    uint64_t apic_local;
};
/* 0 éxito, -1 tabla inválida, -2 capacidad excedida, -3 sin CPU habilitada.
 * En error no se modifica la salida. El llamador garantiza el rango legible. */
int nxk_madt_leer(const void *tabla,size_t disponibles,struct nxk_madt *salida);
/* El ID de arranque se verifica independientemente del orden de la MADT.
 * El destino secundario es UINT32_MAX si solo existe un procesador. */
struct nxk_xapic { uint32_t base, arranque, secundario; };
int nxk_madt_xapic(const struct nxk_madt *m,uint32_t id,uint64_t msr,struct nxk_xapic *salida);
int nxk_xapic_detectar(const struct nxk_madt *m,struct nxk_xapic *salida);
#endif
