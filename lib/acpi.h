#ifndef NXK_ACPI_H
#define NXK_ACPI_H
#include "madt.h"
#define NXK_ACPI_EFI 0xac32u
#define NXK_ACPI_BASE 0x5600u
struct nxk_acpi {
    uint32_t rsdp,cantidad;
    struct { uint32_t inicio,fin; } rangos[32];
};
int nxk_acpi_detectar(struct nxk_madt *salida);
#endif
