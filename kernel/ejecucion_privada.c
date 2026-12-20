/* Demostracion y pruebas de ejecucion CPL3 con espacios conservados.
 * Puente C sobre entrada/salida NEXTRY ASM. Una CPU, llamadas desde consola.
 * Cada turno empieza en codigo400000/ESP402000; no reanuda registros anteriores. */
#include "usuario.h"
#include "region_abi.h"
#include "espacios.h"
#include "paginas.h"
#include "paginacion.h"
#include "tareas.h"
#if defined(__i386__)
static uint32_t cr3_actual(void) {
    uint32_t cr3; __asm__ volatile("mov %%cr3,%0":"=r"(cr3)); return cr3;
}
static int contexto_demo(void) {
    uint32_t flags; __asm__ volatile("pushfl; popl %0":"=r"(flags));
    return cr3_actual()==0x200000u && (flags&0x200u) && !nxk_tarea_actual();
}
static int normal(uint32_t id,uint32_t salida) {
    struct nxk_usuario_resultado r;
    return nxk_usuario_ejecutar_espacio(id,&r) || r.fallo || r.salida!=salida ||
        r.vector || r.error || r.direccion;
}
/* No dejar reservas al fallar una comprobacion o al encontrar el pool lleno. */
static int limpiar(uint32_t *ids,unsigned n) {
    int r=nxk_espacio_restaurar();
    for (unsigned i=0;i<n;++i)
        if (ids[i] && nxk_espacio_destruir(ids[i])) r=-1;
    return r;
}
int nxk_usuario_espacios_demo(void) {
    if (!contexto_demo()) return -2;
    /* A/B conservan contadores distintos en la misma direccion virtual. */
    static const unsigned char a[]={0xa1,0,0x10,0x40,0,0x83,0xc0,1,0xa3,0,0x10,0x40,0,0xcd,0x80};
    static const unsigned char b[]={0xa1,0,0x10,0x40,0,0x83,0xc0,10,0xa3,0,0x10,0x40,0,0xcd,0x80};
    static const unsigned char c[]={0xc7,5,0,0,0x40,0,1,0,0,0,0xcd,0x80};
    static const unsigned char d[]={0xeb,0xfe};
    const unsigned char *codigos[]={a,b,c,d};
    const size_t longitudes[]={sizeof(a),sizeof(b),sizeof(c),sizeof(d)};
    uint32_t ids[4]={0}, libres=nxk_paginas_libres(), guardas=nxk_paginacion_guardas();
    int fallo=0; struct nxk_usuario_resultado r;
    for (unsigned i=0;i<4;++i)
        if (nxk_espacio_crear(codigos[i],longitudes[i],&ids[i])) { fallo=1; break; }
    if (!fallo && (normal(ids[0],1) || normal(ids[1],10) || normal(ids[0],2))) fallo=2;
    if (!fallo && (nxk_usuario_ejecutar_espacio(ids[2],&r) || !r.fallo ||
        r.vector!=14 || r.error!=7 || r.direccion!=NXK_ESPACIO_CODIGO)) fallo=3;
    if (!fallo && (nxk_usuario_ejecutar_espacio(ids[3],&r) || !r.fallo ||
        r.vector!=32 || r.error || r.direccion)) fallo=4;
    if (!fallo && normal(ids[0],3)) fallo=5;
    if (!fallo) for (unsigned i=0;i<4;++i) {
        uint32_t dato;
        if (nxk_espacio_leer(ids[i],NXK_ESPACIO_PILA,&dato,sizeof(dato)) ||
            dato!=(i==0 ? 3u : i==1 ? 10u : 0u)) { fallo=6; break; }
    }
    if (!fallo) {
        unsigned char codigo[sizeof(c)];
        if (nxk_espacio_leer(ids[2],NXK_ESPACIO_CODIGO,codigo,sizeof(codigo))) fallo=7;
        for (unsigned i=0;!fallo && i<sizeof(codigo);++i) if (codigo[i]!=c[i]) fallo=7;
    }
    if (limpiar(ids,4)) fallo=8;
    if (nxk_paginas_libres()!=libres || nxk_paginacion_guardas()!=guardas || cr3_actual()!=0x200000u) fallo=9;
    return fallo ? -fallo : 0;
}
#ifdef NXK_TEST
static int intacto(const struct nxk_usuario_resultado *r) {
    const unsigned char *p=(const void *)r;
    for (unsigned i=0;i<sizeof(*r);++i) if (p[i]!=0xa5) return 0;
    return 1;
}
/* También se ejecuta en el arranque de prueba IA32. El código de la
 * cuarta página intenta cruzar cada guarda desde CPL3. */
__attribute__((minsize)) static int probar_pila_protegida(void) {
    uint32_t marcos[4],id,datos,libres=nxk_paginas_libres();
    if (nxk_paginas_reservar_lista(marcos,4)) return 1;
    unsigned char *codigo=(void *)(uintptr_t)marcos[3];
    codigo[0]=0x50; /* PUSH EAX con ESP en el primer byte de la pila. */
    codigo[1]=0x89; codigo[2]=0x04; codigo[3]=0x24; /* MOV [ESP], EAX */
    if (nxk_espacio_crear_nxe3(marcos,4,&id)) {
        nxk_paginas_liberar_lista(marcos,4);
        return 1;
    }
    int fallo=1;
    struct nxk_espacio_info mapa;
    if (nxk_espacio_consultar(id,&mapa) || mapa.inicio_pila!=NXK_NXE3_PILA ||
        mapa.fin_pila!=NXK_NXE3_TOPE || mapa.fin_codigo!=NXK_ESPACIO_CODIGO+16384u ||
        nxk_paginacion_entrada(mapa.directorio,mapa.inicio_pila-1) ||
        nxk_paginacion_entrada(mapa.directorio,mapa.fin_pila)) goto limpiar;
    uint64_t nx=nxk_paginacion_nx() ? NXK_PAGINA_NX : 0;
    for (unsigned j=0;j<4;++j) {
        uint64_t c=nxk_paginacion_entrada(mapa.directorio,NXK_ESPACIO_CODIGO+4096u*j);
        uint64_t p=nxk_paginacion_entrada(mapa.directorio,mapa.inicio_pila+4096u*j);
        if ((c&(NXK_PAGINA_NX|7u))!=5u || (p&(NXK_PAGINA_NX|7u))!=(nx|7u)) goto limpiar;
    }
    uint32_t marca=0x12345678,lectura=0,cruce=mapa.inicio_pila+4094;
    if (nxk_espacio_escribir(id,cruce,&marca,4) || nxk_espacio_leer(id,cruce,&lectura,4) ||
        lectura!=marca || nxk_espacio_escribir(id,mapa.fin_pila-2,&marca,4)!=-2 ||
        nxk_espacio_reservar_paginas(id,NXK_ESPACIO_DATOS_EXTENDIDO,&datos)) goto limpiar;
    uint32_t m[17]={51,51,51,51},cedido,plazo;
    struct nxk_usuario_resultado r;
    m[12]=mapa.fin_codigo; m[15]=mapa.fin_pila;
    if (nxk_usuario_reanudar_espacio(id,m,&r,&cedido,&plazo)!=-6) goto limpiar;
    m[12]=mapa.fin_codigo-4096; m[15]=mapa.inicio_pila-1;
    if (nxk_usuario_reanudar_espacio(id,m,&r,&cedido,&plazo)!=-6) goto limpiar;
    for (unsigned i=0;i<2;++i) {
        m[12]=mapa.fin_codigo-4096+i;
        m[15]=i ? mapa.fin_pila : mapa.inicio_pila;
        if (nxk_usuario_reanudar_espacio(id,m,&r,&cedido,&plazo) || cedido ||
            !r.fallo || r.vector!=14 || r.error!=6 ||
            r.direccion!=(i ? mapa.fin_pila : mapa.inicio_pila-4)) goto limpiar;
    }
    fallo=0;
limpiar:
    return nxk_espacio_destruir(id) || nxk_paginas_libres()!=libres || fallo;
}

/* Ejecutar PUSH real en cada borde, incluido el último. El lote final
 * contiene hasta 154 marcos cuando también se ocupa la ventana alta. */
static int empujar(uint32_t id,uint32_t borde,int debe_fallar) {
    uint32_t m[17]={51,51,51,51},cedido,plazo;
    struct nxk_usuario_resultado r;
    m[11]=0x12345678u; m[12]=NXK_ESPACIO_CODIGO; m[15]=borde;
    if (nxk_usuario_reanudar_espacio(id,m,&r,&cedido,&plazo) || cedido) return 1;
    if (debe_fallar) return !r.fallo || r.vector!=14 || r.error!=6 || r.direccion!=borde-4;
    uint32_t leido;
    return r.fallo || r.salida!=m[11] ||
        nxk_espacio_leer(id,borde-4,&leido,4) || leido!=m[11];
}

static int probar_pila_dinamica(void) {
    uint32_t libres=nxk_paginas_libres(),marcos[4],id,datos,cabeza=0;
    if (nxk_paginas_reservar_lista(marcos,4)) return 1;
    unsigned char *codigo=(void *)(uintptr_t)marcos[0];
    codigo[0]=0x50; codigo[1]=0xcd; codigo[2]=0x80; /* PUSH EAX, INT 80h */
    codigo[3]=0xcd; codigo[4]=0x81; codigo[5]=0xcd; codigo[6]=0x80;
    if (nxk_espacio_crear_dinamico(marcos,4,&id)) {
        nxk_paginas_liberar_lista(marcos,4);
        return 1;
    }
    struct nxk_espacio_info mapa;
    uint32_t borde=NXK_PILA_DINAMICA_TOPE-4096;
    int fallo=1;
    if (nxk_espacio_consultar(id,&mapa) || mapa.inicio_pila!=borde ||
        mapa.fin_pila!=NXK_PILA_DINAMICA_TOPE ||
        nxk_paginacion_entrada(mapa.directorio,borde-1) ||
        nxk_espacio_validar_rango(id,borde-4,8,1)!=-2 ||
        nxk_espacio_reservar_paginas(id,NXK_ESPACIO_DATOS_EXTENDIDO,&datos)) goto limpiar;
    /* Con 32 MiB, agotar la RAM y comprobar que un rechazo conserva
     * el borde y la ausencia de la PTE. Reintentar con RAM disponible. */
    if (libres<=8192) {
        void *p;
        while ((p=nxk_pagina_reservar())) {
            *(uint32_t *)p=cabeza;
            cabeza=(uint32_t)(uintptr_t)p;
        }
        int error=nxk_paginas_libres() || empujar(id,borde,1) ||
            nxk_espacio_consultar(id,&mapa) || mapa.inicio_pila!=borde ||
            nxk_paginacion_entrada(mapa.directorio,borde-1);
        while (cabeza) {
            uint32_t siguiente=*(uint32_t *)(uintptr_t)cabeza;
            if (nxk_pagina_liberar((void *)(uintptr_t)cabeza)) error=1;
            cabeza=siguiente;
        }
        if (error) goto limpiar;
    }
    uint64_t esperado=7u|(nxk_paginacion_nx() ? NXK_PAGINA_NX : 0);
    while (borde>NXK_NXE3_PILA) {
        uint32_t antes=nxk_paginas_libres();
        if (empujar(id,borde,0) || nxk_paginas_libres()!=antes-1 ||
            nxk_espacio_validar_rango(id,borde-4,8,1)) goto limpiar;
        borde-=4096;
        if (nxk_espacio_consultar(id,&mapa) || mapa.inicio_pila!=borde ||
            (nxk_paginacion_entrada(mapa.directorio,borde)&(NXK_PAGINA_NX|7u))!=esperado ||
            nxk_paginacion_entrada(mapa.directorio,borde-1)) goto limpiar;
    }
    if (empujar(id,borde,1) || nxk_paginacion_entrada(mapa.directorio,borde-1) ||
        nxk_paginacion_entrada(mapa.directorio,mapa.fin_pila)) goto limpiar;
    /* Solicitar la devolución desde CPL3 y volver a cruzar el borde. */
    uint32_t antes=nxk_paginas_libres(),cedido,plazo,m[17]={51,51,51,51};
    struct nxk_usuario_resultado r;
    m[11]=NXK_SERVICIO_REGION; m[8]=NXK_REGION_RECORTAR_PILA;
    m[12]=NXK_ESPACIO_CODIGO+3; m[15]=mapa.fin_pila;
    if (nxk_usuario_reanudar_espacio(id,m,&r,&cedido,&plazo) || cedido || r.fallo ||
        r.salida!=NXK_PILA_MAX_PAGINAS-1 || nxk_paginas_libres()!=antes+r.salida ||
        nxk_espacio_consultar(id,&mapa) || mapa.inicio_pila!=mapa.fin_pila-4096u ||
        nxk_espacio_validar_rango(id,borde,4,0)!=-2 || !contexto_demo()) goto limpiar;
    for (;borde<mapa.inicio_pila;borde+=4096u)
        if (nxk_paginacion_entrada(mapa.directorio,borde)) goto limpiar;
    if (empujar(id,borde,0) || nxk_paginas_libres()!=antes+r.salida-1) goto limpiar;
    fallo=0;
limpiar:
    return nxk_espacio_destruir(id) || nxk_paginas_libres()!=libres || fallo;
}

int nxk_usuario_espacios_probar(void) {
    if (!contexto_demo()) return 1;
    uint32_t id=0, libres=nxk_paginas_libres(), guardas=nxk_paginacion_guardas();
    struct nxk_usuario_resultado r; memset(&r,0xa5,sizeof(r));
    size_t heap=nxk_heap_used(); unsigned historial=nxk_usuario_historial_cantidad();
    /* Rechazos previos a ejecutar no consumen heap ni publican resultados. */
    if (nxk_usuario_ejecutar_espacio(0,&r)!=-1 || !intacto(&r) ||
        nxk_heap_used()!=heap || nxk_usuario_historial_cantidad()!=historial) return 2;
    static const unsigned char salida_alta[]={0xb8,0xff,0xff,0xff,0xff,0xcd,0x80};
    if (nxk_espacio_crear(salida_alta,sizeof(salida_alta),&id)) return 3;
    int fallo=0;
    if (nxk_usuario_ejecutar_espacio(id,0)!=-1 || nxk_heap_used()!=heap) fallo=4;
    if (!fallo) {
        uint32_t flags; __asm__ volatile("pushfl; popl %0; cli":"=r"(flags)::"memory");
        int rechazo=nxk_usuario_ejecutar_espacio(id,&r);
        __asm__ volatile("pushl %0; popfl"::"r"(flags):"memory","cc");
        if (rechazo!=-2 || !intacto(&r) || nxk_heap_used()!=heap) fallo=5;
    }
    if (!fallo) {
        if (nxk_espacio_activar(id)) fallo=6;
        else {
            int rechazo=nxk_usuario_ejecutar_espacio(id,&r);
            if (nxk_espacio_restaurar() || rechazo!=-2 || !intacto(&r)) fallo=7;
        }
    }
    /* Un EAX con bit31 no es un fallo: la autoridad es el campo fallo. */
    if (!fallo && normal(id,UINT32_MAX)) fallo=8;
    if (limpiar(&id,1)) fallo=9;
    if (!fallo) {
        memset(&r,0xa5,sizeof(r)); heap=nxk_heap_used();
        if (nxk_usuario_ejecutar_espacio(id,&r)!=-1 || !intacto(&r) || nxk_heap_used()!=heap) fallo=10;
    }
    /* La primera ejecucion reserva una pila kernel de retorno reutilizable. */
    if (!fallo && nxk_usuario_espacios_demo()) fallo=11;
    heap=nxk_heap_used();
    if (!fallo && (nxk_usuario_espacios_demo() || nxk_usuario_espacios_demo() || nxk_heap_used()!=heap)) fallo=12;
    if (!fallo && probar_pila_protegida()) fallo=14;
    if (!fallo && probar_pila_dinamica()) fallo=15;
    if (nxk_paginas_libres()!=libres || nxk_paginacion_guardas()!=guardas || cr3_actual()!=0x200000u) fallo=13;
    return fallo;
}
#endif
#else
int nxk_usuario_espacios_demo(void) { return -64; }
#endif
