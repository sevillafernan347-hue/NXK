/* Ejecutar el mismo recorrido de tablas sobre direcciones locales de 32 bits.
 * Incluir el módulo permite probar su lector interno sin exponer otra API. */
#include <assert.h>
#include <stdio.h>
#include "../kernel/acpi.c"

static void guardar(uint8_t *p,uint32_t v) {
    for (unsigned i=0;i<4;++i) p[i]=(uint8_t)(v>>(i*8));
}
static void sellar(uint8_t *p,unsigned n,unsigned posicion) {
    p[posicion]=0;
    unsigned suma=0;
    for (unsigned i=0;i<n;++i) suma+=p[i];
    p[posicion]=(uint8_t)(0u-suma);
}
int main(void) {
    _Static_assert(sizeof(void *)==4,"Prueba x86");
    static uint8_t datos[256];
    uint8_t *rsdp=datos,*xsdt=datos+49,*madt=datos+129;
    uint32_t base=(uintptr_t)datos;
    struct nxk_acpi a={base,1,{{base,base+sizeof datos}}};
    struct nxk_madt r={0};
    guardar(rsdp,0x20445352); guardar(rsdp+4,0x20525450);
    rsdp[15]=2; guardar(rsdp+20,36); guardar(rsdp+24,(uintptr_t)xsdt);
    sellar(rsdp,20,8); sellar(rsdp,36,32);
    guardar(xsdt,0x54445358); guardar(xsdt+4,44);
    guardar(xsdt+36,(uintptr_t)madt); sellar(xsdt,44,9);
    guardar(madt,0x43495041); guardar(madt+4,52);
    madt[45]=8; madt[47]=12; madt[48]=1; sellar(madt,52,9);
    assert(!raiz(&a,base,36,&r) && r.cantidad==1 && r.ids[0]==12);
    assert(raiz(&a,base,35,&r)==-1);
    rsdp[32]++;
    assert(raiz(&a,base,36,&r)==-1);
    rsdp[32]--;
    xsdt[9]++;
    assert(raiz(&a,base,36,&r)==-1);
    xsdt[9]--;
    a.rangos[0].fin=(uintptr_t)madt+51;
    assert(raiz(&a,base,36,&r)==-1);
    a.rangos[0].fin=base+sizeof datos;
    guardar(xsdt+40,1); sellar(xsdt,44,9);
    assert(raiz(&a,base,36,&r)==-1);
    guardar(xsdt+40,0); guardar(xsdt+36,0xfffffff0u); sellar(xsdt,44,9);
    assert(raiz(&a,base,36,&r)==-1 && r.ids[0]==12);
    rsdp[15]=0; guardar(rsdp+16,(uintptr_t)xsdt); sellar(rsdp,20,8);
    guardar(xsdt,0x54445352); guardar(xsdt+4,40);
    guardar(xsdt+36,(uintptr_t)madt); sellar(xsdt,40,9);
    assert(!raiz(&a,base,20,&r) && r.cantidad==1);
    puts("ACPI OK: RSDT, XSDT, limites, direccion alta y sumas.");
}
