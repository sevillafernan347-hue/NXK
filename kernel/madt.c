/* Lectura sin alineación obligatoria. ACPI 6.5, sección 5.2.12. */
#include "madt.h"

static uint32_t leer32(const uint8_t *p) {
    return p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}

int nxk_madt_leer(const void *tabla,size_t disponibles,struct nxk_madt *salida) {
    const uint8_t *p=tabla;
    if (!p || !salida || disponibles<44 || p[0]!='A' || p[1]!='P' ||
        p[2]!='I' || p[3]!='C') return -1;
    uint32_t n=leer32(p+4);
    if (n<44 || n>disponibles) return -1;
    uint8_t suma=0;
    for (uint32_t i=0;i<n;++i) suma+=p[i];
    if (suma) return -1;

    struct nxk_madt resultado={0};
    for (uint32_t i=44;i<n;) {
        if (n-i<2) return -1;
        const uint8_t *e=p+i;
        unsigned largo=e[1];
        if (largo<2 || largo>n-i) return -1;
        i+=largo;
        /* APIC local y x2APIC. Omitir otras estructuras y CPU apagadas. */
        if (e[0]!=0 && e[0]!=9) continue;
        if (largo<(e[0]==0 ? 8u : 16u)) return -1;
        if (!(leer32(e+(e[0]==0 ? 4 : 8))&1u)) continue;
        uint32_t id=e[0]==0 ? e[3] : leer32(e+4);
        for (unsigned j=0;j<resultado.cantidad;++j)
            if (resultado.ids[j]==id) return -1;
        if (resultado.cantidad==32) return -2;
        resultado.ids[resultado.cantidad++]=id;
    }
    if (!resultado.cantidad) return -3;
    *salida=resultado;
    return 0;
}
