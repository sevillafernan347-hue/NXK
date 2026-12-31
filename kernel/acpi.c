/* Puente x86 previo a la paginación y x64 con identidad baja. Direcciones físicas de 32 bits.
 * ACPI 6.5, secciones 5.2.5 a 5.2.8 y 5.2.12. */
#include "acpi.h"
#include "paginas.h"

static uint32_t u32(const uint8_t *p) {
    return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
}
static int suma_valida(const uint8_t *p,uint32_t n) {
    uint8_t suma=0;
    for (uint32_t i=0;i<n;++i) suma+=p[i];
    return suma==0;
}
static int cubre(const struct nxk_acpi *a,uint32_t base,uint32_t n) {
    if (base<0x100000u || n>UINT32_MAX-base) return 0;
    for (unsigned i=0;i<a->cantidad;++i)
        if (base>=a->rangos[i].inicio && base+n<=a->rangos[i].fin) return 1;
    return 0;
}
static const uint8_t *tabla(const struct nxk_acpi *a,uint32_t base,uint32_t firma) {
    const uint8_t *p=(const void *)(uintptr_t)base;
    if (!cubre(a,base,36) || u32(p)!=firma) return 0;
    uint32_t n=u32(p+4);
    return n>=36 && n<=65536 && cubre(a,base,n) && suma_valida(p,n) ? p : 0;
}
static int recorrer(const struct nxk_acpi *a,uint32_t base,unsigned paso,struct nxk_madt *r) {
    const uint8_t *p=tabla(a,base,paso==8 ? 0x54445358u : 0x54445352u);
    if (!p) return -1;
    uint32_t n=u32(p+4);
    if ((n-36)%paso || (n-36)/paso>256) return -1;
    for (uint32_t i=36;i<n;i+=paso) {
        if (paso==8 && u32(p+i+4)) continue;
        const uint8_t *m=tabla(a,u32(p+i),0x43495041u);
        if (m) return nxk_madt_leer(m,u32(m+4),r);
    }
    return -1;
}
static int raiz(const struct nxk_acpi *a,uint32_t base,uint32_t limite,struct nxk_madt *r) {
    const uint8_t *p=(const void *)(uintptr_t)base;
    if (limite<20 || u32(p)!=0x20445352u || u32(p+4)!=0x20525450u || !suma_valida(p,20)) return -1;
    if (p[15]>=2) {
        if (limite<36 || u32(p+20)<36 || u32(p+20)>limite ||
            u32(p+20)>4096 || !suma_valida(p,u32(p+20))) return -1;
        if (!u32(p+28) && u32(p+24)) return recorrer(a,u32(p+24),8,r);
    }
    return recorrer(a,u32(p+16),4,r);
}
static int explorar(const struct nxk_acpi *a,uint32_t base,uint32_t fin,struct nxk_madt *r) {
    for (;base+20<=fin;base+=16)
        if (!raiz(a,base,fin-base,r)) return 0;
    return -1;
}
int nxk_acpi_detectar(struct nxk_madt *r) {
    const volatile uint16_t *h=(const void *)0x5000;
    if (!r || h[1]!=1 || !h[0] || h[0]>32) return -1;
    if (h[2]==NXK_ACPI_EFI) {
        const struct nxk_acpi *a=(const void *)NXK_ACPI_BASE;
#if defined(__x86_64__)
        if (a->cantidad>32) return -1;
        for (unsigned i=0;i<a->cantidad;++i)
            if (a->rangos[i].inicio<4096 || a->rangos[i].fin>NXK_LIMITE_RAM) return -1;
#endif
        if (a->cantidad>32 || !cubre(a,a->rsdp,20)) return -1;
        for (unsigned i=0;i<a->cantidad;++i)
            if (a->rsdp>=a->rangos[i].inicio && a->rsdp<a->rangos[i].fin)
                return raiz(a,a->rsdp,a->rangos[i].fin-a->rsdp,r);
        return -1;
    }
    if (h[2]) return -1;
    const struct nxk_region_ram *mapa=(const void *)0x5010;
    struct nxk_acpi a;
    a.cantidad=0;
    for (unsigned i=0;i<h[0];++i) {
        uint64_t b=mapa[i].base,n=mapa[i].longitud;
        if (!n || b>=UINT32_MAX || n>UINT32_MAX-b) continue;
        /* SeaBIOS sitúa las tablas en una reserva contigua a la RAM.
         * Excluir otras reservas genéricas, especialmente las de MMIO. */
#if defined(__x86_64__)
        if (b<4096 || b+n>NXK_LIMITE_RAM) continue;
#endif
        if (mapa[i].tipo==2) {
            if (!i || mapa[i-1].tipo!=1 || b+n>NXK_LIMITE_RAM || n>0x100000u ||
                mapa[i-1].base>=b || mapa[i-1].longitud!=b-mapa[i-1].base) continue;
        } else if (mapa[i].tipo!=3 && mapa[i].tipo!=4) continue;
        a.rangos[a.cantidad].inicio=(uint32_t)b;
        a.rangos[a.cantidad++].fin=(uint32_t)(b+n);
    }
#if defined(__x86_64__)
    /* La página cero ya está ausente. BIOS conservó el segmento EBDA. */
    uint32_t ebda=h[3]*16u;
#else
    uint32_t ebda=*(volatile const uint16_t *)0x40e*16u;
#endif
    if (ebda>=0x80000 && ebda<=0x9fc00 && !explorar(&a,ebda,ebda+1024,r)) return 0;
    return explorar(&a,0xe0000,0x100000,r);
}
