/* Pruebas kernel de paginas aisladas. Solo se enlaza en NXK_TEST.
 * No consume heap: la lista de reservas ocupa las propias paginas retenidas. */
#include "espacios.h"
#include "paginas.h"
#include "paginacion.h"
#if defined(__i386__)
static int mismo_diagnostico(const struct nxk_diagnostico_paginas *a,
                             const struct nxk_diagnostico_paginas *b) {
    return a->total==b->total && a->libres==b->libres && a->prestadas==b->prestadas &&
        a->excluidas==b->excluidas && a->mayor_bloque==b->mayor_bloque &&
        a->bloques_libres==b->bloques_libres;
}
static int en_cero(uint32_t fisica,unsigned desde) {
    for (unsigned i=desde;i<4096;++i)
        if (((const unsigned char *)(uintptr_t)fisica)[i]) return 0;
    return 1;
}
/* Cada respaldo debe pertenecer al conjunto aislado que cedió la prueba.
 * Solo PAE posee una página física adicional para su directorio. */
static int paginas_esperadas(const struct nxk_espacio_info *info,const uint32_t *huecos) {
    unsigned base=nxk_espacio_paginas_base();
    const uint32_t *raiz=(const void *)(uintptr_t)info->directorio;
    int pertenece=0;
    for (unsigned i=0;i<base;++i) pertenece|=info->directorio==huecos[i];
    if (!pertenece) return 0;
    int nx=nxk_paginacion_nx();
    uint32_t alta=nxk_paginacion_tabla(info->directorio,NXK_ESPACIO_CODIGO);
    uint32_t fisicas[5]={info->directorio,alta,info->codigo_fisico,info->pila_fisica};
    if (nx) fisicas[4]=raiz[0]&~4095u;
    for (unsigned i=0;i<base;++i) {
        pertenece=0;
        for (unsigned j=0;j<base;++j) pertenece|=fisicas[i]==huecos[j];
        if (!pertenece) return 0;
        for (unsigned j=0;j<i;++j)
            if (fisicas[i]==fisicas[j] || fisicas[i]+4096==fisicas[j] ||
                fisicas[j]+4096==fisicas[i]) return 0;
    }
    uint64_t codigo=nxk_paginacion_entrada(info->directorio,NXK_ESPACIO_CODIGO);
    uint64_t pila=nxk_paginacion_entrada(info->directorio,NXK_ESPACIO_PILA);
    if (nxk_paginacion_entrada(info->directorio,0) ||
        (codigo&~UINT64_C(0x60))!=(info->codigo_fisico|5u) ||
        (pila&~UINT64_C(0x60))!=((nx ? NXK_PAGINA_NX : 0) | info->pila_fisica | 7u)) return 0;
    for (uint32_t v=0;v<4*1024*1024u;v+=4096)
        if (nxk_paginacion_entrada(info->directorio,v)&4u) return 0;
    uint32_t fin=NXK_ESPACIO_CODIGO+(nx ? 0x200000u : 0x400000u);
    for (uint32_t v=NXK_ESPACIO_DATOS;v<fin;v+=4096)
        if (nxk_paginacion_entrada(info->directorio,v)&4u) return 0;
    return en_cero(info->codigo_fisico,1) && en_cero(info->pila_fisica,0);
}
#endif
__attribute__((minsize)) int nxk_espacios_fragmentados_probar(void) {
#if defined(__i386__)
    struct nxk_diagnostico_paginas inicial,antes,despues;
    struct nxk_espacio_info info;
    uint32_t actual;
    __asm__ volatile("mov %%cr3,%0":"=r"(actual));
    if (actual!=0x200000 || nxk_paginas_diagnostico(&inicial)) return 1;
    /* La matriz de 32 MiB ejecuta el agotamiento; las mayores evitan otro
     * barrido con borrado de hasta 1 GiB. No se sustituye el mapa BIOS. */
    if (inicial.libres>8192) return 0;
    unsigned base=nxk_espacio_paginas_base();
    if (inicial.libres<2*(base+1)) return 2;
    for (unsigned i=0;i<NXK_ESPACIOS_MAX;++i)
        if (nxk_espacio_enumerar(i,&info)!=-2) return 3;
    size_t heap=nxk_heap_used();
    uint32_t huecos[6]={0},guardas[6]={0},cabeza=0,id=0,referencia=0,liberados=0;
    unsigned char codigo=0xc3,cruce[2];
    uint32_t valor=0x11223344,leido=0,dato=0;
    int fallo=4;
    if (nxk_espacio_crear(&codigo,1,&id)) goto limpiar;
    referencia=id;
    if (nxk_espacio_destruir(id)) goto limpiar;
    id=0;
    /* Conservar una pagina entre huecos impide que puedan formar un bloque. */
    for (unsigned i=0;i<=base;++i) {
        huecos[i]=(uint32_t)(uintptr_t)nxk_pagina_reservar();
        guardas[i]=(uint32_t)(uintptr_t)nxk_pagina_reservar();
        if (!huecos[i] || !guardas[i]) goto limpiar;
    }
    void *pagina;
    while ((pagina=nxk_pagina_reservar())) {
        *(uint32_t *)pagina=cabeza; cabeza=(uint32_t)(uintptr_t)pagina;
    }
    fallo=5;
    for (unsigned i=0;i<base;++i) {
        if (nxk_paginas_diagnostico(&antes) || antes.libres!=i ||
            antes.mayor_bloque!=(i ? 1u : 0u) || antes.bloques_libres!=i) goto limpiar;
        uint32_t salida=0xdeadbeef;
        int r=nxk_espacio_crear(&codigo,1,&salida);
        if (!r) id=salida;
        if (r!=-4 || salida!=0xdeadbeef || nxk_paginas_diagnostico(&despues) ||
            !mismo_diagnostico(&antes,&despues) ||
            nxk_espacio_enumerar((referencia&255u)-1,&info)!=-2) goto limpiar;
        if (nxk_pagina_liberar((void *)(uintptr_t)huecos[i])) goto limpiar;
        liberados|=1u<<i;
    }
    fallo=6;
    /* Con solo los marcos base se crea incluso el perfil alto. Un marco
     * adicional alcanza para el dato, pero falta como mínimo la hoja. */
    uint32_t salida_extendida=0xdeadbeef;
    if (nxk_espacio_crear_con_capacidad(&codigo,1,NXK_ESPACIO_DATOS_EXTENDIDO,&id) ||
        id!=referencia+256 || nxk_paginas_libres() ||
        nxk_pagina_liberar((void *)(uintptr_t)huecos[base])) goto limpiar;
    liberados|=1u<<base;
    if (nxk_espacio_reservar_pagina(id,&salida_extendida)!=-4 ||
        salida_extendida!=0xdeadbeef || nxk_paginas_libres()!=1 ||
        nxk_espacio_consultar(id,&info) || info.paginas_datos ||
        nxk_paginacion_tabla(info.directorio,NXK_ESPACIO_EXTENDIDO_BASE)) goto limpiar;
    huecos[base]=(uint32_t)(uintptr_t)nxk_pagina_reservar();
    liberados&=~(1u<<base);
    referencia=id;
    if (!huecos[base] || nxk_espacio_destruir(id)) goto limpiar;
    id=0;
    if (nxk_paginas_diagnostico(&antes) || antes.libres!=base ||
        antes.mayor_bloque!=1 || antes.bloques_libres!=base ||
        nxk_espacio_crear(&codigo,1,&id) || id!=referencia+256 || nxk_paginas_libres() ||
        nxk_espacio_consultar(id,&info) || !paginas_esperadas(&info,huecos)) goto limpiar;
    fallo=7;
    if (nxk_espacio_escribir(id,NXK_ESPACIO_PILA,&valor,4) ||
        nxk_espacio_leer(id,NXK_ESPACIO_PILA-1,cruce,2) || cruce[0] || cruce[1]!=0x44 ||
        nxk_espacio_escribir(id,NXK_ESPACIO_CODIGO,&valor,1)!=-2 ||
        nxk_espacio_activar(id)) goto limpiar;
    if (*(volatile unsigned char *)NXK_ESPACIO_CODIGO!=codigo ||
        *(volatile uint32_t *)NXK_ESPACIO_PILA!=valor || nxk_espacio_destruir(id)!=-2) goto limpiar;
    *(volatile uint32_t *)(NXK_ESPACIO_PILA+4092)=0x88776655;
    if (nxk_espacio_restaurar() || nxk_espacio_leer(id,NXK_ESPACIO_PILA+4092,&leido,4) ||
        leido!=0x88776655) goto limpiar;
    fallo=8;
    if (nxk_pagina_liberar((void *)(uintptr_t)huecos[base])) goto limpiar;
    liberados|=1u<<base;
    if (nxk_espacio_reservar_pagina(id,&dato) || dato!=NXK_ESPACIO_DATOS ||
        nxk_paginas_libres() || !en_cero(huecos[base],0) ||
        nxk_espacio_escribir(id,dato,&valor,4) || nxk_espacio_proteger_paginas(id,dato,1,0) ||
        nxk_espacio_escribir(id,dato,&leido,4)!=-2 || nxk_espacio_limitar_datos(id,1)) goto limpiar;
    /* Refrescar dos veces debe conservar la PTE RO y su direccion fisica. */
    for (unsigned i=0;i<2;++i) {
        if (nxk_espacio_activar(id)) goto limpiar;
        uint64_t entrada=nxk_paginacion_entrada(info.directorio,dato);
        uint64_t esperada=(nxk_paginacion_nx() ? NXK_PAGINA_NX : 0) | huecos[base] | 5u;
        if ((entrada&~UINT64_C(0x60))!=esperada ||
            *(volatile uint32_t *)dato!=valor || nxk_espacio_restaurar()) goto limpiar;
    }
    fallo=9;
    referencia=id;
    if (nxk_espacio_destruir(id)) goto limpiar;
    id=0;
    for (unsigned i=0;i<=base;++i) if (!en_cero(huecos[i],0)) goto limpiar;
    if (nxk_paginas_diagnostico(&despues) || despues.libres!=base+1 ||
        despues.mayor_bloque!=1 || despues.bloques_libres!=base+1 ||
        nxk_espacio_crear(&codigo,1,&id) || id!=referencia+256 ||
        nxk_espacio_consultar(id,&info) || info.paginas_datos || info.cuota_datos!=4 ||
        !paginas_esperadas(&info,huecos) || nxk_espacio_consultar(referencia,&info)!=-1) goto limpiar;
    fallo=0;
limpiar:
    if (nxk_espacio_restaurar()) return 10;
    if (id && nxk_espacio_destruir(id)) fallo=11;
    for (unsigned i=0;i<=base;++i) {
        if (huecos[i] && !(liberados&(1u<<i)) &&
            nxk_pagina_liberar((void *)(uintptr_t)huecos[i])) fallo=12;
        if (guardas[i] && nxk_pagina_liberar((void *)(uintptr_t)guardas[i])) fallo=12;
    }
    while (cabeza) {
        uint32_t siguiente=*(uint32_t *)(uintptr_t)cabeza;
        if (nxk_pagina_liberar((void *)(uintptr_t)cabeza)) fallo=12;
        cabeza=siguiente;
    }
    if (nxk_paginas_diagnostico(&despues) || !mismo_diagnostico(&inicial,&despues) ||
        nxk_heap_used()!=heap) fallo=13;
    return fallo;
#else
    return 0;
#endif
}
