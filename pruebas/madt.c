/* Tablas de prueba construidas a partir del formato ACPI. */
#include "madt.h"
#include <assert.h>
#include <stdio.h>

static void sellar(uint8_t *p,unsigned n) {
    p[4]=n; p[5]=n>>8; p[9]=0;
    unsigned suma=0;
    for (unsigned i=0;i<n;++i) suma+=p[i];
    p[9]=(uint8_t)(0u-suma);
}
int main(void) {
    uint8_t p[44+33*8]={'A','P','I','C',
        [44]=0,8,0,7,1,0,0,0, 0,8,1,8,2,0,0,0,
        200,3,0, 9,16,0,0,0,1,0,0,1};
    struct nxk_madt r={0};
    sellar(p,79);
    assert(!nxk_madt_leer(p,sizeof p,&r) && r.cantidad==2 && r.ids[0]==7 && r.ids[1]==256);
    for (unsigned n=0;n<79;++n) assert(nxk_madt_leer(p,n,&r)==-1);
    p[9]++;
    assert(nxk_madt_leer(p,79,&r)==-1);
    p[64]=0; sellar(p,79);
    assert(nxk_madt_leer(p,79,&r)==-1);
    p[64]=16; sellar(p,78);
    assert(nxk_madt_leer(p,78,&r)==-1);
    p[67]=7; p[68]=0; sellar(p,79);
    assert(nxk_madt_leer(p,79,&r)==-1);
    sellar(p,44);
    assert(nxk_madt_leer(p,44,&r)==-3 && r.cantidad==2 && r.ids[1]==256);
    for (unsigned i=0;i<33;++i) {
        uint8_t *e=p+44+i*8;
        e[0]=0; e[1]=8; e[3]=i; e[4]=1;
    }
    sellar(p,300);
    assert(!nxk_madt_leer(p,300,&r) && r.cantidad==32);
    sellar(p,308);
    assert(nxk_madt_leer(p,308,&r)==-2 && r.cantidad==32);
    /* El BSP puede estar en medio de una lista dispersa. */
    struct nxk_madt m={.cantidad=3,.ids={2,9,17},.apic_local=0xfee00000u};
    struct nxk_xapic x;
    assert(!nxk_madt_xapic(&m,9,0xfee00900u,&x) && x.arranque==9 && x.secundario==17);
    assert(nxk_madt_xapic(&m,1,0xfee00900u,&x)==-1);
    assert(nxk_madt_xapic(&m,9,0xfed00900u,&x)==-1);
    assert(nxk_madt_xapic(&m,9,0xfee00800u,&x)==-1);
    assert(nxk_madt_xapic(&m,9,0xfee00d00u,&x)==-1);
    assert(nxk_madt_xapic(&m,9,0xfee00100u,&x)==-1);
    m.ids[2]=255;
    assert(nxk_madt_xapic(&m,9,0xfee00900u,&x)==-1 && x.secundario==17);
    m.cantidad=1;
    assert(!nxk_madt_xapic(&m,2,0xfee00900u,&x) && x.secundario==UINT32_MAX);
    uint8_t a[76]={'A','P','I','C',[38]=0xe0,0xfe,[44]=0,8,0,2,1,
                   [52]=5,12,0,0,0,0,0xd0,0xfe,[64]=5,12};
    sellar(a,52);
    assert(!nxk_madt_leer(a,52,&m) && m.apic_local==0xfee00000u);
    sellar(a,64);
    assert(!nxk_madt_leer(a,64,&m) && m.apic_local==0xfed00000u);
    a[60]=1; sellar(a,64);
    assert(!nxk_madt_leer(a,64,&m) && m.apic_local==UINT64_C(0x1fed00000));
    assert(nxk_madt_xapic(&m,2,UINT64_C(0x1fed00900),&x)==-1);
    sellar(a,76);
    assert(nxk_madt_leer(a,76,&m)==-1);
    a[53]=8; sellar(a,60);
    assert(nxk_madt_leer(a,60,&m)==-1);
    puts("MADT OK");
}
