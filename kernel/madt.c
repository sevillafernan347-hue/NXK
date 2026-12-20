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

    struct nxk_madt resultado={.apic_local=leer32(p+36)};
    int sustituida=0;
    for (uint32_t i=44;i<n;) {
        if (n-i<2) return -1;
        const uint8_t *e=p+i;
        unsigned largo=e[1];
        if (largo<2 || largo>n-i) return -1;
        i+=largo;
        /* La entrada 5 reemplaza el campo de 32 bits de la cabecera. */
        if (e[0]==5) {
            if (sustituida || largo!=12) return -1;
            sustituida=1;
            resultado.apic_local=leer32(e+4)|((uint64_t)leer32(e+8)<<32);
            continue;
        }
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

int nxk_madt_xapic(const struct nxk_madt *m,uint32_t id,uint64_t msr,struct nxk_xapic *salida) {
    /* BSP (8), x2APIC desactivado (10) y APIC habilitado (11).
     * El puente solo admite MMIO de 32 bits fuera de la identidad de RAM. */
    if (!m || !salida || !m->cantidad || m->cantidad>32 ||
        (msr&0xd00u)!=0x900u || m->apic_local<0x40000000u ||
        m->apic_local>UINT32_MAX || (msr&~UINT64_C(4095))!=m->apic_local) return -1;
    unsigned encontrado=0;
    uint32_t otro=UINT32_MAX;
    for (unsigned i=0;i<m->cantidad;++i) {
        /* 255 es difusión en xAPIC. Nunca truncar un ID de x2APIC. */
        if (m->ids[i]>=255) return -1;
        if (m->ids[i]==id) ++encontrado;
        else otro=m->ids[i];
    }
    if (encontrado!=1) return -1;
    *salida=(struct nxk_xapic){(uint32_t)m->apic_local,id,otro};
    return 0;
}
