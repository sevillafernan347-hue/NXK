/* Cuatro mapas privados sin consumir heap. Cada uno posee su raíz, tablas,
 * código y pila. El perfil extendido añade dos tablas para sus datos.
 * Los datos y sus tablas adicionales se reservan y devuelven juntos.
 * Nunca liberar un CR3 activo. Solo codigo, pila y datos propios son usuario.
 * Orden: cerrojo de espacios, confirmación TLB y asignador físico. */
#include "espacios.h"
#include "paginas.h"
#include "tareas.h"
#include "paginacion.h"
#include "procesos.h"
#if defined(__i386__)
#include "tlb.h"
#define KERNEL_CR3 NXK_RAIZ_KERNEL
struct espacio {
    uint32_t generacion,id,base,apoyo,tabla;
    uint32_t codigo[NXK_NXE3_CODIGO_PAGINAS],pila[NXK_PILA_MAX_PAGINAS];
    uint8_t paginas_codigo,paginas_pila,dinamica;
    uint32_t base_datos, tablas_extra[2], apoyo_datos;
    uint32_t datos[NXK_ESPACIO_DATOS_EXTENDIDO];
    uint32_t solo_lectura[NXK_ESPACIO_DATOS_EXTENDIDO/32];
    uint8_t regiones[NXK_ESPACIO_DATOS_EXTENDIDO]; /* Páginas solo en la cabecera. */
    uint16_t colas[NXK_ESPACIO_DATOS_EXTENDIDO]; /* Bytes válidos en la última página si es parcial. */
    unsigned capacidad,cuota;
    uint8_t ocupadas[2]; /* Los perfiles bajos solo usan el primer contador. */
};
static struct espacio espacios[NXK_ESPACIOS_MAX];
enum { MARCOS_BASE_EXTENDIDA_MAX=6+NXK_NXE3_CODIGO_PAGINAS+NXK_PILA_MAX_PAGINAS,
       CORTE=(0x40400000u-NXK_ESPACIO_EXTENDIDO_BASE)/4096u };
_Static_assert(CORTE>=NXK_ESPACIO_DATOS_AMPLIO && CORTE<NXK_ESPACIO_DATOS_EXTENDIDO &&
    (NXK_ESPACIO_EXTENDIDO_BASE&4095u)==0, "Corte de hojas incompatible");
static unsigned usadas(const struct espacio *e) {
    return e->ocupadas[0]+e->ocupadas[1];
}
_Static_assert(NXK_ESPACIO_DATOS_EXTENDIDO<=UINT8_MAX &&
    NXK_ESPACIO_DATOS_EXTENDIDO%32==0 &&
    MARCOS_BASE_EXTENDIDA_MAX+NXK_ESPACIO_DATOS_EXTENDIDO<=NXK_PAGINAS_LISTA_MAX,
    "Perfil fuera del asignador");
_Static_assert(NXK_ESPACIO_EXTENDIDO_BASE>=0x40000000u &&
    (NXK_ESPACIO_EXTENDIDO_BASE>>30)==((NXK_ESPACIO_EXTENDIDO_FIN-1)>>30) &&
    ((NXK_ESPACIO_EXTENDIDO_BASE>>21)+1)==((NXK_ESPACIO_EXTENDIDO_FIN-1)>>21) &&
    ((NXK_ESPACIO_EXTENDIDO_BASE>>22)+1)==((NXK_ESPACIO_EXTENDIDO_FIN-1)>>22),
    "La ventana extendida requiere dos hojas y ningún alias de identidad");
static int dato_ro(const struct espacio *e,unsigned i) {
    return (e->solo_lectura[i/32]>>(i%32))&1u;
}
static void poner_ro(struct espacio *e,unsigned i,int ro) {
    uint32_t bit=1u<<(i%32);
    if (ro) e->solo_lectura[i/32]|=bit;
    else e->solo_lectura[i/32]&=~bit;
}
static uint32_t cr3(void) { return nxk_tlb_leer(); }
static int paginado(void) { uint32_t n; __asm__ volatile("mov %%cr0,%0":"=r"(n)); return (n&0x80000000u)!=0; }
static struct espacio *buscar(uint32_t id) {
    unsigned i=(id&255u)-1;
    return i<NXK_ESPACIOS_MAX && espacios[i].base && espacios[i].id==id ? &espacios[i] : 0;
}
static int contexto(void) {
    if (!paginado() || nxk_tarea_actual()) return 0;
    uint32_t actual=cr3(); if (actual==KERNEL_CR3) return 1;
    for (unsigned i=0;i<NXK_ESPACIOS_MAX;++i)
        if (espacios[i].base && espacios[i].base==actual) return 1;
    return 0;
}
/* La tabla de hojas inferior cubre código, pila y datos clásicos. El heap
 * (1..1,5 MiB) y sus guardas quedan en tablas compartidas en ambos modos. */
_Static_assert(NXK_ESPACIO_CODIGO>=0x400000u &&
    (NXK_ESPACIO_CODIGO>>21)==((NXK_ESPACIO_DATOS_FIN-1)>>21),
    "La ventana privada debe caber en una tabla y quedar fuera del heap");
unsigned nxk_espacio_paginas_base(void) { return nxk_paginacion_nx() ? 5u : 4u; }

_Static_assert(NXK_ESPACIO_CODIGO+NXK_NXE3_ARCHIVO_MAX+4096u==NXK_NXE3_PILA &&
    NXK_PILA_DINAMICA_TOPE+4096u<=NXK_ESPACIO_DATOS_FIN, "Guardas fuera de la tabla privada");
static uint32_t inicio_pila(const struct espacio *e) {
    if (e->dinamica) return NXK_PILA_DINAMICA_TOPE-4096u*e->paginas_pila;
    return e->paginas_pila==1 ? NXK_ESPACIO_PILA : NXK_NXE3_PILA;
}
/* La pila dinámica ocupa el sufijo de la tabla. Crecer no mueve datos
 * ni cambia los índices de los marcos existentes. */
static unsigned primera_pila(const struct espacio *e) {
    return e->dinamica ? NXK_PILA_MAX_PAGINAS-e->paginas_pila : 0;
}
static uint32_t fin_codigo(const struct espacio *e) {
    return NXK_ESPACIO_CODIGO+4096u*e->paginas_codigo;
}
static void actualizar_dato(struct espacio *e,unsigned i) {
    nxk_paginacion_pagina_usuario(e->base,e->base_datos+i*4096,e->datos[i],!dato_ro(e,i),0);
}
int nxk_espacio_crear(const void *codigo,size_t n,uint32_t *id) {
    return nxk_espacio_crear_con_capacidad(codigo,n,NXK_ESPACIO_DATOS_MAX,id);
}
/* NXE2 recibe bytes. NXE3 recibe las páginas preparadas por el cargador
 * sin duplicar la imagen ni exigir RAM física contigua. */
__attribute__((minsize)) static int crear_mapa(const void *codigo,size_t n,unsigned capacidad,
                                              const uint32_t *marcos,unsigned paginas,int dinamica,uint32_t *id) {
    NXK_MAPAS();
    int extendido=capacidad==NXK_ESPACIO_DATOS_EXTENDIDO;
    if (!id || (!extendido && capacidad!=NXK_ESPACIO_DATOS_MAX && capacidad!=NXK_ESPACIO_DATOS_AMPLIO)) return -1;
    if (marcos) {
        if (!extendido || !paginas || paginas>NXK_NXE3_CODIGO_PAGINAS) return -1;
    } else if (!codigo || !n || n>4096) return -1;
    if (!contexto() || cr3()!=KERNEL_CR3) return -3;
    unsigned i;
    for (i=0;i<NXK_ESPACIOS_MAX;++i) if (!espacios[i].base && espacios[i].generacion<0xffffffu) break;
    if (i==NXK_ESPACIOS_MAX) return -2;
    unsigned pilas=marcos && !dinamica ? NXK_NXE3_PILA_PAGINAS : 1;
    uint32_t temporales[4+NXK_NXE3_PILA_PAGINAS];
    /* Raíz, tabla baja, pila, directorio PAE opcional y código solo en NXE2. */
    unsigned cantidad=2u+pilas+(nxk_paginacion_nx()!=0)+!marcos;
    if (nxk_paginas_reservar_lista(temporales,cantidad)) return -4;
    struct espacio *e=&espacios[i];
    e->capacidad=e->cuota=capacidad;
    e->base_datos=extendido ? NXK_ESPACIO_EXTENDIDO_BASE : NXK_ESPACIO_DATOS;
    ++e->generacion;
    e->id=(e->generacion<<8)|(i+1);
    uint32_t raiz=temporales[0];
    e->tabla=temporales[1];
    unsigned t=2;
    e->paginas_codigo=paginas;
    e->paginas_pila=pilas;
    e->dinamica=dinamica;
    if (marcos) memcpy(e->codigo,marcos,paginas*sizeof(*marcos));
    else {
        e->codigo[0]=temporales[t++];
        memcpy((void *)(uintptr_t)e->codigo[0],codigo,n);
    }
    unsigned primera=primera_pila(e);
    for (unsigned j=0;j<pilas;++j) e->pila[primera+j]=temporales[t++];
    if (nxk_paginacion_nx()) e->apoyo=temporales[t];
    nxk_paginacion_preparar_usuario(raiz,e->apoyo,e->tabla,NXK_ESPACIO_CODIGO);
    for (unsigned j=0;j<paginas;++j)
        nxk_paginacion_pagina_usuario(raiz,NXK_ESPACIO_CODIGO+j*4096u,e->codigo[j],0,1);
    for (unsigned j=0;j<pilas;++j)
        nxk_paginacion_pagina_usuario(raiz,inicio_pila(e)+j*4096u,e->pila[primera+j],1,0);
    if (marcos) {
        /* Retirar también los alias supervisores heredados de las
         * páginas futuras para que fallen por ausencia. */
        for (uint32_t v=NXK_NXE3_PILA-4096u;v<inicio_pila(e);v+=4096u)
            nxk_paginacion_guarda_usuario(raiz,v);
        nxk_paginacion_guarda_usuario(raiz,dinamica ? NXK_PILA_DINAMICA_TOPE : NXK_NXE3_TOPE);
    }
    e->base=raiz;
    *id=e->id; return 0;
}
int nxk_espacio_crear_con_capacidad(const void *codigo,size_t n,unsigned capacidad,uint32_t *id) {
    return crear_mapa(codigo,n,capacidad,0,1,0,id);
}
int nxk_espacio_crear_nxe3(const uint32_t *marcos,unsigned paginas,uint32_t *id) {
    return crear_mapa(0,0,NXK_ESPACIO_DATOS_EXTENDIDO,marcos,paginas,0,id);
}
int nxk_espacio_crear_dinamico(const uint32_t *marcos,unsigned paginas,uint32_t *id) {
    return crear_mapa(0,0,NXK_ESPACIO_DATOS_EXTENDIDO,marcos,paginas,1,id);
}
/* Una CPU, interrupciones bloqueadas por la puerta de excepción. Solo se
 * acepta la página siguiente al borde actual. PUSH y PUSHAD pueden escribir
 * hasta 32 bytes por debajo del ESP anterior a la instrucción. */
int nxk_espacio_crecer_pila(uint32_t id,uint32_t esp,uint32_t direccion) {
    NXK_MAPAS();
    struct espacio *e=buscar(id);
    if (!e || !e->dinamica || e->paginas_pila>=NXK_PILA_MAX_PAGINAS ||
        cr3()!=e->base || nxk_tarea_actual()) return 0;
    uint32_t borde=inicio_pila(e),pagina=borde-4096u;
    if (esp<pagina || esp>borde+32u || (direccion&~4095u)!=pagina ||
        direccion<esp-32u || nxk_paginacion_entrada(e->base,pagina)) return 0;
    if (nxk_tlb_apartar(e->base)) return 0;
    uint32_t marco=(uint32_t)(uintptr_t)nxk_pagina_reservar();
    if (!marco) return 0;
    if (nxk_paginacion_pagina_usuario(e->base,pagina,marco,1,0)) {
        nxk_pagina_liberar((void *)(uintptr_t)marco);
        return 0;
    }
    ++e->paginas_pila;
    e->pila[primera_pila(e)]=marco;
    return 1;
}
struct recorte_pila { struct espacio *e; unsigned cantidad; };
/* El lote ya está validado. Romper cada traducción antes de que el
 * asignador borre y publique el primer marco. No reentrar al asignador. */
static void retirar_pila(void *contexto) {
    struct recorte_pila *r=contexto;
    struct espacio *e=r->e;
    unsigned primero=primera_pila(e);
    uint32_t borde=inicio_pila(e);
    for (unsigned i=0;i<r->cantidad;++i) {
        nxk_paginacion_guarda_usuario(e->base,borde+i*4096u);
        e->pila[primero+i]=0;
    }
    e->paginas_pila-=r->cantidad;
}
/* Solo a petición del proceso, nunca al cambiar de turno. Conservar
 * el marco activo, 32 bytes de margen para PUSHAD y la página superior. */
int nxk_espacio_recortar_pila(uint32_t id,uint32_t esp) {
    NXK_MAPAS();
    struct espacio *e=buscar(id);
    if (!e || !e->dinamica || cr3()!=e->base || nxk_tarea_actual() ||
        esp>NXK_PILA_DINAMICA_TOPE || esp<inicio_pila(e)) return -1;
    uint32_t borde=inicio_pila(e);
    if (esp-borde<4096u+32u) return 0;
    unsigned n=(esp-borde-32u)/4096u;
    uint32_t *marcos=e->pila+primera_pila(e);
    if (n>=e->paginas_pila || nxk_paginacion_tabla_privada(e->base,borde)!=e->tabla) return -1;
    for (unsigned i=0;i<n;++i) {
        uint32_t v=borde+i*4096u;
        uint64_t pte=nxk_paginacion_entrada(e->base,v);
        /* Ignorar únicamente los bits de acceso y escritura de la CPU. */
        uint64_t esperado=marcos[i]|7u|(nxk_paginacion_nx() ? NXK_PAGINA_NX : 0);
        if ((pte&~(uint64_t)0x60u)!=esperado || nxk_proceso_pagina_viva_retenida(id,v)) return -1;
    }
    if (nxk_tlb_apartar(e->base)) return -1;
    struct recorte_pila r={e,n};
    return nxk_paginas_liberar_mapeadas(marcos,n,retirar_pila,&r) ? -1 : (int)n;
}
static int consultar(uint32_t id,struct nxk_espacio_info *salida) {
    struct espacio *e=buscar(id); if (!e || !salida) return -1;
    uint32_t cantidad=usadas(e);
    uint32_t cuota=e->cuota;
    if (cuota>e->capacidad || cantidad>cuota) return -1;
    *salida=(struct nxk_espacio_info){e->id,e->base,e->codigo[0],e->pila[primera_pila(e)],cantidad,cuota,
        fin_codigo(e),inicio_pila(e),inicio_pila(e)+e->paginas_pila*4096u};
    return 0;
}
int nxk_espacio_consultar(uint32_t id,struct nxk_espacio_info *salida) {
    NXK_MAPAS();
    return consultar(id,salida);
}
int nxk_espacio_enumerar(unsigned slot,struct nxk_espacio_info *salida) {
    NXK_MAPAS();
    if (slot>=NXK_ESPACIOS_MAX || !salida) return -1;
    if (!espacios[slot].base) return -2;
    return consultar(espacios[slot].id,salida);
}
/* Cambiar una PTE del espacio propio tambien funciona durante INT81: el
 * kernel conserva acceso supervisor al alias fisico. Otro CR3 privado no
 * puede reservar ni liberar paginas de este ID. No toca el directorio kernel. */
static int contexto_datos(const struct espacio *e) {
    return paginado() && !nxk_tarea_actual() && (cr3()==KERNEL_CR3 || cr3()==e->base);
}
uint32_t nxk_espacio_capacidad(uint32_t id) {
    NXK_MAPAS();
    struct espacio *e=buscar(id);
    return e && contexto_datos(e) ? e->capacidad : 0;
}
__attribute__((minsize)) int nxk_espacio_cuota(uint32_t id,uint32_t *salida) {
    NXK_MAPAS();
    struct espacio *e=buscar(id); if (!e || !salida || e->cuota>e->capacidad) return -1;
    *salida=e->cuota; return 0;
}
__attribute__((minsize)) int nxk_espacio_limitar_datos(uint32_t id,uint32_t cuota) {
    NXK_MAPAS();
    struct espacio *e=buscar(id); if (!e || cuota>e->capacidad) return -1;
    if (!contexto_datos(e)) return -3;
    uint32_t anterior=e->cuota;
    if (anterior>e->capacidad) return -1;
    if (cuota>anterior) return -5;
    if (cuota<usadas(e)) return -2;
    e->cuota=cuota; return 0;
}
static int cuota_disponible(const struct espacio *e,uint32_t cantidad) {
    if (e->cuota>e->capacidad) return -1;
    unsigned n=usadas(e);
    return n<=e->cuota && cantidad<=e->cuota-n ? 0 : -2;
}

/* El límite de 0x40400000 coincide en clásico y PAE. */
static unsigned en_primera(unsigned inicio,unsigned cantidad) {
    if (inicio>=CORTE) return 0;
    return cantidad<CORTE-inicio ? cantidad : CORTE-inicio;
}
static void sincronizar(struct espacio *e) {
    nxk_paginacion_tablas_datos(e->base,e->apoyo_datos,e->tablas_extra);
}

__attribute__((minsize)) static int reservar_en(struct espacio *e,unsigned inicio,unsigned cantidad) {
    uint32_t temporales[NXK_ESPACIO_DATOS_EXTENDIDO+3];
    unsigned primera=en_primera(inicio,cantidad);
    int alta=e->capacidad==NXK_ESPACIO_DATOS_EXTENDIDO;
    int a=alta && primera && !e->tablas_extra[0];
    int b=alta && cantidad>primera && !e->tablas_extra[1];
    int directorio=alta && !e->apoyo_datos && nxk_paginacion_nx();
    /* Hasta aquí no se cambia el mapa. Si falta un marco para las tablas,
     * el asignador tampoco entrega las páginas de datos del lote. */
    if (nxk_paginas_reservar_lista(temporales,cantidad+a+b+directorio)) return -4;
    unsigned t=cantidad;
    if (a) e->tablas_extra[0]=temporales[t++];
    if (b) e->tablas_extra[1]=temporales[t++];
    if (directorio) e->apoyo_datos=temporales[t++];
    if (a || b) sincronizar(e);
    e->ocupadas[0]+=primera;
    e->ocupadas[1]+=cantidad-primera;
    for (unsigned j=0;j<cantidad;++j) {
        unsigned i=inicio+j;
        e->datos[i]=temporales[j];
        poner_ro(e,i,0);
        actualizar_dato(e,i);
    }
    return 0;
}

__attribute__((minsize)) static int reservar_paginas(uint32_t id,uint32_t cantidad,uint32_t *direccion) {
    struct espacio *e=buscar(id);
    if (!e || !direccion || !cantidad || cantidad>e->capacidad) return -1;
    if (!contexto_datos(e) || nxk_tlb_apartar(e->base)) return -3;
    int r=cuota_disponible(e,cantidad);
    if (r) return r;
    unsigned libres=0;
    for (unsigned i=0;i<e->capacidad;++i) {
        if (e->datos[i]) libres=0;
        else if (++libres==cantidad) {
            unsigned inicio=i+1-cantidad;
            r=reservar_en(e,inicio,cantidad);
            if (!r) *direccion=e->base_datos+inicio*4096u;
            return r;
        }
    }
    return -2;
}
int nxk_espacio_reservar_paginas(uint32_t id,uint32_t cantidad,uint32_t *direccion) {
    NXK_MAPAS();
    return reservar_paginas(id,cantidad,direccion);
}
int nxk_espacio_reservar_pagina(uint32_t id,uint32_t *direccion) {
    return nxk_espacio_reservar_paginas(id,1,direccion);
}
struct recorte {
    struct espacio *e;
    unsigned inicio,cantidad,restan[2];
};
/* El asignador ya validó todos los marcos y aún no ha borrado ninguno. */
__attribute__((minsize)) static void retirar(void *contexto) {
    const struct recorte *r=contexto;
    struct espacio *e=r->e;
    int cambio=0;
    for (unsigned h=0;h<2;++h) {
        e->ocupadas[h]=r->restan[h];
        if (!r->restan[h] && e->tablas_extra[h]) {
            e->tablas_extra[h]=0;
            cambio=1;
        }
    }
    if (cambio) {
        if (!usadas(e)) e->apoyo_datos=0;
        sincronizar(e);
    }
    for (unsigned i=r->inicio;i<r->inicio+r->cantidad;++i) {
        e->datos[i]=0;
        poner_ro(e,i,0);
        /* Una hoja retirada completa ya quedó fuera del mapa y de la TLB. */
        if (e->capacidad!=NXK_ESPACIO_DATOS_EXTENDIDO || e->tablas_extra[i>=CORTE])
            actualizar_dato(e,i);
    }
}

__attribute__((minsize)) static int liberar_en(struct espacio *e,unsigned i,unsigned cantidad) {
    uint32_t virtual=e->base_datos+i*4096u;
    uint32_t paginas[NXK_ESPACIO_DATOS_EXTENDIDO+3];
    for (unsigned j=0;j<cantidad;++j) {
        if (!e->datos[i+j]) return -1;
        if (nxk_proceso_pagina_viva_retenida(e->id,virtual+j*4096)) return -5;
        paginas[j]=e->datos[i+j];
    }
    unsigned primera=en_primera(i,cantidad);
    if (primera>e->ocupadas[0] || cantidad-primera>e->ocupadas[1]) return -4;
    struct recorte r={e,i,cantidad,{e->ocupadas[0]-primera,e->ocupadas[1]-(cantidad-primera)}};
    unsigned n=cantidad;
    for (unsigned h=0;h<2;++h)
        if (!r.restan[h] && e->tablas_extra[h]) paginas[n++]=e->tablas_extra[h];
    if (!r.restan[0] && !r.restan[1] && e->apoyo_datos) paginas[n++]=e->apoyo_datos;
    return nxk_paginas_liberar_mapeadas(paginas,n,retirar,&r) ? -4 : 0;
}
/* Convertir la direccion solo despues de comprobar limites/alineacion evita
 * indices envueltos. La consulta y el cambio comparten ese mismo contrato. */
static int indice_dato(const struct espacio *e,uint32_t virtual) {
    if (!e || virtual<e->base_datos || (virtual&4095u) ||
        virtual>=e->base_datos+e->capacidad*4096) return -1;
    return (int)((virtual-e->base_datos)/4096);
}
static unsigned paginas_region(uint32_t bytes) {
    return (bytes+4095u)/4096u;
}

__attribute__((minsize)) int nxk_espacio_liberar_paginas(uint32_t id,uint32_t virtual,uint32_t cantidad) {
    NXK_MAPAS();
    struct espacio *e=buscar(id);
    int inicio=indice_dato(e,virtual);
    if (inicio<0 || !cantidad || cantidad>e->capacidad-(unsigned)inicio) return -1;
    if (!contexto_datos(e) || nxk_tlb_apartar(e->base)) return -3;
    unsigned i=(unsigned)inicio;
    /* La API por páginas no puede cortar una reserva administrada en bytes. */
    for (unsigned j=0;j<i+cantidad;++j)
        if (e->regiones[j] && j+e->regiones[j]>i) return -1;
    return liberar_en(e,i,cantidad);
}

int nxk_espacio_liberar_pagina(uint32_t id,uint32_t virtual) {
    return nxk_espacio_liberar_paginas(id,virtual,1);
}

int nxk_espacio_reservar_region(uint32_t id,uint32_t longitud,uint32_t *direccion) {
    NXK_MAPAS();
    struct espacio *e=buscar(id);
    if (!e || !longitud || longitud>e->capacidad*4096u) return -1;
    int r=reservar_paginas(id,paginas_region(longitud),direccion);
    if (r) return r;
    unsigned i=(*direccion-e->base_datos)/4096u;
    e->regiones[i]=(uint8_t)paginas_region(longitud);
    e->colas[i+e->regiones[i]-1]=(uint16_t)(longitud%4096u);
    return 0;
}

/* La última página ya guarda los bytes válidos para comprobar los búferes.
 * Una cola cero indica una página completa. Solo llamar sobre una cabecera. */
static uint32_t bytes_region(const struct espacio *e,unsigned i) {
    unsigned completas=e->regiones[i]-1u;
    unsigned cola=e->colas[i+completas];
    return completas*4096u+(cola ? cola : 4096u);
}

int nxk_espacio_tamano_region(uint32_t id,uint32_t virtual,uint32_t *longitud) {
    NXK_MAPAS();
    struct espacio *e=buscar(id);
    int i=indice_dato(e,virtual);
    if (i<0 || !longitud || !e->regiones[i]) return -1;
    if (!contexto_datos(e)) return -3;
    *longitud=bytes_region(e,(unsigned)i);
    return 0;
}

__attribute__((minsize)) int nxk_espacio_redimensionar_region(uint32_t id,uint32_t virtual,uint32_t longitud) {
    NXK_MAPAS();
    struct espacio *e=buscar(id);
    int indice=indice_dato(e,virtual);
    if (indice<0 || !e->regiones[indice]) return -1;
    if (!contexto_datos(e) || nxk_tlb_apartar(e->base)) return -3;
    unsigned i=(unsigned)indice;
    if (longitud>e->capacidad*4096u) return -1;
    uint32_t anterior=bytes_region(e,i);
    if (anterior==longitud) return 0;
    unsigned viejas=e->regiones[i], nuevas=paginas_region(longitud);
    uint32_t corte=anterior<longitud ? anterior : longitud;
    unsigned desplazamiento=corte%4096u;
    unsigned parcial=i+corte/4096u;
    /* No borrar bytes de una página que contiene una salida pendiente. */
    if (desplazamiento && nxk_proceso_pagina_viva_retenida(id,virtual+(corte&~4095u))) return -5;
    if (nuevas>viejas) {
        if (nuevas>e->capacidad-i) return -2;
        int r=cuota_disponible(e,nuevas-viejas);
        if (r) return r;
        for (unsigned j=viejas;j<nuevas;++j) if (e->datos[i+j]) return -2;
        r=reservar_en(e,i+viejas,nuevas-viejas);
        if (r) return r;
    } else if (nuevas<viejas) {
        int r=liberar_en(e,i+nuevas,viejas-nuevas);
        if (r) return r;
    }
    /* Alias supervisor: conserva RO de usuario. Después de reservar o liberar
     * el lote completo ya no queda ninguna operación falible. */
    if (desplazamiento)
        memset((void *)(uintptr_t)(e->datos[parcial]+desplazamiento),0,4096u-desplazamiento);
    e->colas[i+viejas-1]=0;
    if (nuevas) e->colas[i+nuevas-1]=(uint16_t)(longitud%4096u);
    e->regiones[i]=(uint8_t)nuevas;
    return 0;
}
__attribute__((minsize)) int nxk_espacio_escritura(uint32_t id,uint32_t virtual,uint32_t *salida) {
    NXK_MAPAS();
    struct espacio *e=buscar(id); int i=indice_dato(e,virtual);
    if (!e || i<0 || !salida || !e->datos[i]) return -1;
    if (!contexto_datos(e)) return -3;
    *salida=!dato_ro(e,(unsigned)i); return 0;
}
__attribute__((minsize)) int nxk_espacio_proteger_paginas(uint32_t id,uint32_t virtual,uint32_t cantidad,uint32_t escritura) {
    NXK_MAPAS();
    struct espacio *e=buscar(id); int indice=indice_dato(e,virtual);
    if (!e || indice<0 || !cantidad || cantidad>e->capacidad || escritura>1) return -1;
    unsigned i=(unsigned)indice;
    if (cantidad>e->capacidad-i) return -1;
    if (!contexto_datos(e) || nxk_tlb_apartar(e->base)) return -3;
    /* No publicar una proteccion parcial si una pagina posterior es hueco o
     * salida pendiente: el gestor aun debe poder completar la copia IPC. */
    for (unsigned j=0;j<cantidad;++j) {
        if (!e->datos[i+j]) return -1;
        if (!escritura && nxk_proceso_pagina_viva_retenida(id,virtual+j*4096)) return -5;
    }
    for (unsigned j=0;j<cantidad;++j) {
        poner_ro(e,i+j,!escritura); actualizar_dato(e,i+j);
    }
    return 0;
}
/* Restar despues de validar el inicio evita overflow de direccion+longitud.
 * Devuelve el alias fisico de la pagina propia; cero identifica un hueco. */
static uint32_t respaldo(const struct espacio *e,uint32_t virtual) {
    uint32_t pagina=virtual&~4095u;
    unsigned c=(pagina-NXK_ESPACIO_CODIGO)/4096u;
    if (c<e->paginas_codigo) return e->codigo[c];
    unsigned p=(pagina-inicio_pila(e))/4096u;
    if (p<e->paginas_pila) return e->pila[primera_pila(e)+p];
    int i=indice_dato(e,pagina);
    return i<0 ? 0 : e->datos[i];
}
static int validar_rango(uint32_t id,uint32_t virtual,size_t n,int escritura) {
    struct espacio *e=buscar(id); if (!e || (escritura!=0 && escritura!=1)) return -1;
    if (!contexto_datos(e)) return -3;
    uint32_t minimo=escritura ? inicio_pila(e) : NXK_ESPACIO_CODIGO;
    uint32_t fin=e->base_datos+e->capacidad*4096u;
    if (virtual<minimo || virtual>fin || n>fin-virtual) return -2;
    for (uint32_t p=virtual&~4095u;n && p<virtual+n;p+=4096) {
        if (p<e->base_datos) {
            if (p>=fin_codigo(e) && (p<inicio_pila(e) ||
                p>=inicio_pila(e)+4096u*e->paginas_pila)) return -2;
        } else {
            unsigned i=(p-e->base_datos)/4096u;
            if (!e->datos[i] || (escritura && dato_ro(e,i)) ||
                (e->colas[i] && virtual+n>p+e->colas[i])) return -2;
        }
    }
    return 0;
}
int nxk_espacio_validar_rango(uint32_t id,uint32_t virtual,size_t n,int escritura) {
    NXK_MAPAS();
    return validar_rango(id,virtual,n,escritura);
}
static int copiar(uint32_t id,uint32_t virtual,void *buffer,size_t n,int escritura) {
    NXK_MAPAS();
    struct espacio *e=buscar(id); if (!e || (!buffer && n)) return -1;
    if (cr3()!=KERNEL_CR3) return -3;
    int r=validar_rango(id,virtual,n,escritura); if (r) return r;
    if (n && nxk_tlb_apartar(e->base)) return -3;
    while (n) {
        size_t tramo=4096-(virtual&4095u); if (tramo>n) tramo=n;
        void *fisico=(void *)(uintptr_t)(respaldo(e,virtual)+(virtual&4095u));
        if (escritura) memmove(fisico,buffer,tramo); else memmove(buffer,fisico,tramo);
        virtual+=(uint32_t)tramo; buffer=(unsigned char *)buffer+tramo; n-=tramo;
    }
    return 0;
}
int nxk_espacio_leer(uint32_t id,uint32_t virtual,void *destino,size_t n) { return copiar(id,virtual,destino,n,0); }
int nxk_espacio_escribir(uint32_t id,uint32_t virtual,const void *origen,size_t n) { return copiar(id,virtual,(void *)origen,n,1); }
int nxk_espacio_activar(uint32_t id) {
    NXK_MAPAS();
    struct espacio *e=buscar(id); if (!e) return -1;
    if (!contexto()) return -3;
    /* Las PTE de datos se mantienen al reservar, proteger y liberar. */
    return nxk_tlb_cambiar(e->base);
}
int nxk_espacio_restaurar(void) {
    NXK_MAPAS();
    if (!contexto()) return -3;
    return nxk_tlb_cambiar(KERNEL_CR3);
}
int nxk_espacio_destruir(uint32_t id) {
    NXK_MAPAS();
    struct espacio *e=buscar(id); if (!e) return -1;
    if (nxk_tlb_usuarios(e->base) || (paginado() && cr3()==e->base)) return -2;
    if (!contexto() || cr3()!=KERNEL_CR3) return -3;
    /* Un observador conserva el resultado de este ID hasta consumirlo o
     * cancelar su espera, tambien si entra por la API antigua de espacios. */
    for (unsigned i=0;i<NXK_ESPACIOS_MAX;++i)
        if (espacios[i].base && nxk_proceso_observa(espacios[i].id,id)) return -5;
    uint32_t paginas[MARCOS_BASE_EXTENDIDA_MAX+NXK_ESPACIO_DATOS_EXTENDIDO];
    paginas[0]=e->base; paginas[1]=e->tabla;
    unsigned cantidad=2;
    for (unsigned i=0;i<e->paginas_codigo;++i) paginas[cantidad++]=e->codigo[i];
    for (unsigned i=0;i<e->paginas_pila;++i) paginas[cantidad++]=e->pila[primera_pila(e)+i];
    if (e->apoyo) paginas[cantidad++]=e->apoyo;
    for (unsigned h=0;h<2;++h)
        if (e->tablas_extra[h]) paginas[cantidad++]=e->tablas_extra[h];
    if (e->apoyo_datos) paginas[cantidad++]=e->apoyo_datos;
    for (unsigned i=0;i<e->capacidad;++i)
        if (e->datos[i]) paginas[cantidad++]=e->datos[i];
    /* Validar todo antes de liberar: un fallo conserva tablas, datos e ID. */
    if (nxk_paginas_liberar_lista(paginas,cantidad)) return -4;
    uint32_t generacion=e->generacion;
    memset(e,0,sizeof(*e)); e->generacion=generacion; return 0;
}
/* Demostracion kernel: cuatro pilas en la misma VA, contenido independiente.
 * Toda salida de error restaura CR3 y devuelve reservas adquiridas. */
int nxk_espacios_demo(void) {
    uint32_t ids[NXK_ESPACIOS_MAX]={0}, libres=nxk_paginas_libres();
    size_t heap=nxk_heap_used(); int r=0;
    if (!contexto() || cr3()!=KERNEL_CR3) return -3;
    for (unsigned i=0;i<NXK_ESPACIOS_MAX;++i) {
        unsigned char codigo=(unsigned char)(0xa0+i);
        if (nxk_espacio_crear(&codigo,1,&ids[i])) { r=1; break; }
    }
    for (unsigned vuelta=0;!r && vuelta<3;++vuelta) for (unsigned i=0;i<NXK_ESPACIOS_MAX;++i) {
        if (nxk_espacio_activar(ids[i])) { r=2; break; }
        volatile unsigned char *codigo=(void *)NXK_ESPACIO_CODIGO;
        volatile uint32_t *pila=(void *)NXK_ESPACIO_PILA;
        if (*codigo!=0xa0+i || *pila!=(vuelta ? 100+i : 0)) { r=3; break; }
        *pila=100+i;
        if (nxk_espacio_destruir(ids[i])!=-2) { r=4; break; }
    }
    if (nxk_espacio_restaurar()) r=5;
    for (unsigned i=0;i<NXK_ESPACIOS_MAX;++i) if (ids[i] && nxk_espacio_destruir(ids[i])) r=6;
    return r || nxk_paginas_libres()!=libres || nxk_heap_used()!=heap ? -1 : 0;
}
#ifdef NXK_TEST
/* Agotar RAM solo en configuraciones pequenas: deja una pagina fisica libre
 * y pide dos marcos. El fallo debe conservar el mapa y los datos previos. */
__attribute__((minsize)) static int probar_lote_sin_ram(uint32_t id,uint32_t base) {
    uint32_t libres=nxk_paginas_libres(),cabeza=0,salida=0xdeadbeef;
    if (libres>8192) return 0;
    void *pagina;
    while ((pagina=nxk_pagina_reservar())) {
        *(uint32_t *)pagina=cabeza; cabeza=(uint32_t)(uintptr_t)pagina;
    }
    if (!cabeza) return 1;
    uint32_t unica=cabeza; cabeza=*(uint32_t *)(uintptr_t)cabeza;
    int fallo=nxk_pagina_liberar((void *)(uintptr_t)unica);
    if (base) {
        /* Hay RAM para un dato más, pero falta la segunda hoja. Conservar
         * la región anterior, su cola parcial y su último byte válido. */
        struct espacio *e=buscar(id);
        uint32_t n=CORTE*4096u-1,marca=123,leido=0;
        if (nxk_espacio_redimensionar_region(id,base,n) ||
            nxk_espacio_escribir(id,base+n-4,&marca,4) ||
            nxk_espacio_redimensionar_region(id,base,n+2)!=-4 ||
            nxk_paginas_libres()!=1 || nxk_paginacion_tabla(e->base,base+n+1) ||
            nxk_espacio_tamano_region(id,base,&salida) || salida!=n ||
            nxk_espacio_leer(id,base+n-4,&leido,4) || leido!=marca ||
            nxk_espacio_validar_rango(id,base+n,1,0)!=-2) fallo=1;
    } else if (nxk_espacio_reservar_paginas(id,2,&salida)!=-4 || salida!=0xdeadbeef ||
        nxk_paginas_libres()!=1 || nxk_espacio_validar_rango(id,NXK_ESPACIO_DATOS,1,1)!=-2) fallo=1;
    while (cabeza) {
        uint32_t siguiente=*(uint32_t *)(uintptr_t)cabeza;
        if (nxk_pagina_liberar((void *)(uintptr_t)cabeza)) fallo=1;
        cabeza=siguiente;
    }
    return fallo || nxk_paginas_libres()!=libres;
}
/* La imagen de pruebas cede una página propia del heap. Instalar su guarda
 * después de crear los cuatro mapas y comprobar la tabla de cada proceso. */
static int probar_guarda(const uint32_t *ids,void *pagina) {
    uint32_t va=(uint32_t)(uintptr_t)pagina;
    uint32_t guardas=nxk_paginacion_guardas();
    uint32_t tabla=nxk_paginacion_tabla(KERNEL_CR3,va);
    if (!tabla || nxk_paginacion_es_guarda(pagina) || nxk_paginacion_guarda(pagina) ||
        nxk_paginacion_guarda(pagina) || nxk_paginacion_guardas()!=guardas+1) return 1;
    for (unsigned i=0;i<NXK_ESPACIOS_MAX;++i) {
        if (nxk_espacio_activar(ids[i])) return 1;
        uint32_t raiz=cr3();
        int fallo=nxk_paginacion_tabla(raiz,va)!=tabla ||
            (nxk_paginacion_entrada(raiz,va)&1u) || nxk_paginacion_guarda(pagina)!=-1;
        if (nxk_espacio_restaurar() || fallo) return 1;
    }
    return nxk_paginacion_guardas()!=guardas+1;
}
__attribute__((minsize)) static int probar_copias(uint32_t a,uint32_t b) {
    unsigned char salida[4]={0xa5,0xa5,0xa5,0xa5}, valor=0x7b;
    uint32_t base=NXK_ESPACIO_CODIGO,pila=NXK_ESPACIO_PILA,fin=pila+4096;
    if (nxk_espacio_leer(a,base,salida,1) || salida[0]!=0xc3 ||
        nxk_espacio_escribir(a,pila,&valor,1) || nxk_espacio_leer(a,pila-1,salida,2) ||
        salida[0] || salida[1]!=valor || nxk_espacio_leer(b,pila,salida,1) || salida[0]) return 1;
    memset(salida,0xa5,sizeof(salida));
    if (nxk_espacio_leer(a,fin-1,salida,2)!=-2 || nxk_espacio_leer(a,UINT32_MAX,salida,1)!=-2 ||
        nxk_espacio_leer(a,base,salida,(size_t)-1)!=-2 || nxk_espacio_leer(a,base-1,salida,1)!=-2 ||
        nxk_espacio_escribir(a,base,&valor,1)!=-2 || nxk_espacio_escribir(a,pila-1,&valor,1)!=-2 ||
        nxk_espacio_escribir(a,fin-1,&valor,2)!=-2 || nxk_espacio_leer(a,pila,0,1)!=-1 ||
        nxk_espacio_escribir(a,pila,0,1)!=-1) return 2;
    for (unsigned i=0;i<sizeof(salida);++i) if (salida[i]!=0xa5) return 3;
    if (nxk_espacio_leer(a,fin,0,0) || nxk_espacio_escribir(a,fin,0,0) ||
        nxk_espacio_leer(a,pila,salida,1) || salida[0]!=valor ||
        nxk_espacio_leer(a,base,salida,1) || salida[0]!=0xc3 || nxk_espacio_activar(a)) return 4;
    int r=nxk_espacio_leer(b,pila,salida,1);
    int w=nxk_espacio_escribir(b,pila,&valor,1);
    if (nxk_espacio_restaurar() || r!=-3 || w!=-3) return 5;
    return 0;
}
/* Prueba pequena de cuota, copia atomica y CR3 propio. La cobertura extensa
 * usa NXE externos para conservar el limite de RAM de la imagen de pruebas. */
__attribute__((minsize)) static int probar_datos(uint32_t a,uint32_t b) {
    uint32_t paginas[4]={0},otra=0,salida=0xdeadbeef,libres=nxk_paginas_libres();
    uint32_t origen[2]={0x11223344,0x55667788},destino[2];
    int fallo=1;
    if (nxk_espacio_reservar_pagina(a,&paginas[0]) ||
        nxk_espacio_reservar_pagina(b,&otra)) goto limpiar;
    /* La reserva intercalada de b separa fisicamente las dos primeras de a. */
    for (unsigned i=1;i<4;++i)
        if (nxk_espacio_reservar_pagina(a,&paginas[i])) goto limpiar;
    if (nxk_espacio_reservar_pagina(a,&salida)!=-2 || salida!=0xdeadbeef ||
        nxk_paginas_libres()!=libres-5 ||
        nxk_espacio_escribir(a,paginas[0]+4092,origen,8) ||
        nxk_espacio_leer(a,paginas[0]+4092,destino,8) ||
        destino[0]!=origen[0] || destino[1]!=origen[1] ||
        nxk_espacio_liberar_pagina(a,paginas[1])) goto limpiar;
    destino[0]=destino[1]=0xa5a5a5a5;
    if (nxk_espacio_leer(a,paginas[0]+4092,destino,8)!=-2 ||
        nxk_espacio_escribir(a,paginas[0]+4092,destino,8)!=-2 ||
        destino[0]!=0xa5a5a5a5 || destino[1]!=0xa5a5a5a5 ||
        nxk_espacio_leer(a,paginas[0]+4092,destino,4) || destino[0]!=origen[0] ||
        nxk_espacio_activar(a) || nxk_espacio_liberar_pagina(b,otra)!=-3 ||
        nxk_espacio_reservar_pagina(b,&salida)!=-3 ||
        nxk_espacio_reservar_pagina(a,&salida) || salida!=paginas[1]) goto limpiar;
    for (unsigned i=0;i<4096;++i)
        if (((volatile unsigned char *)(uintptr_t)salida)[i]) goto limpiar;
    fallo=0;
limpiar:
    if (nxk_espacio_restaurar()) return 1;
    for (unsigned i=0;i<4;++i) if (paginas[i]) {
        int r=nxk_espacio_liberar_pagina(a,paginas[i]); if (r && r!=-1) fallo=1;
    }
    if (otra && nxk_espacio_liberar_pagina(b,otra)) fallo=1;
    if (nxk_paginas_libres()!=libres) fallo=1;
    return fallo;
}
/* Copia cruzada RW/RO: rechazar antes de modificar siquiera la parte RW.
 * Reabrir, reactivar y reciclar deben conservar/resetear la politica exacta. */
__attribute__((minsize)) static int probar_proteccion(uint32_t a,uint32_t b) {
    uint32_t base=0,otra=0,estado=0xdeadbeef,libres=nxk_paginas_libres();
    uint32_t origen[2]={0x11223344,0x55667788},destino[2]={0};
    int fallo=1;
    if (nxk_espacio_reservar_paginas(a,2,&base) || nxk_espacio_reservar_pagina(b,&otra) ||
        nxk_espacio_escribir(a,base+4092,origen,8) ||
        nxk_espacio_escritura(a,base+1,&estado)!=-1 || estado!=0xdeadbeef ||
        nxk_espacio_escritura(a,base,&estado) || estado!=1 ||
        nxk_espacio_proteger_paginas(a,base+4096,1,0) ||
        nxk_espacio_escritura(a,base+4096,&estado) || estado ||
        nxk_espacio_escribir(a,base+4092,destino,8)!=-2 ||
        nxk_espacio_leer(a,base+4092,destino,8) ||
        destino[0]!=origen[0] || destino[1]!=origen[1] ||
        nxk_espacio_proteger_paginas(a,base,3,0)!=-1 ||
        nxk_espacio_escritura(a,base,&estado) || estado!=1 ||
        nxk_espacio_proteger_paginas(a,base,2,2)!=-1 ||
        nxk_espacio_activar(a)) goto limpiar;
    struct espacio *e=buscar(a);
    uint64_t entrada=nxk_paginacion_entrada(e->base,base+4096);
    if ((entrada&7u)!=5u || !!(entrada&NXK_PAGINA_NX)!=nxk_paginacion_nx()) goto limpiar;
    estado=0xdeadbeef;
    if (nxk_espacio_escritura(b,otra,&estado)!=-3 || estado!=0xdeadbeef ||
        nxk_espacio_proteger_paginas(b,otra,1,0)!=-3 ||
        nxk_espacio_proteger_paginas(a,base,2,0) ||
        nxk_espacio_validar_rango(a,base,8192,0) ||
        nxk_espacio_validar_rango(a,base,8192,1)!=-2 ||
        nxk_espacio_proteger_paginas(a,base,2,1) ||
        nxk_espacio_validar_rango(a,base,8192,1) || nxk_espacio_restaurar() ||
        nxk_espacio_proteger_paginas(a,base,2,0) ||
        nxk_espacio_liberar_paginas(a,base,2) ||
        nxk_espacio_reservar_paginas(a,2,&base) ||
        nxk_espacio_escritura(a,base+4096,&estado) || estado!=1 ||
        nxk_espacio_leer(a,base+4092,destino,8) || destino[0] || destino[1]) goto limpiar;
    fallo=0;
limpiar:
    if (nxk_espacio_restaurar()) return 1;
    if (base && nxk_espacio_liberar_paginas(a,base,2)) fallo=1;
    if (otra && nxk_espacio_liberar_pagina(b,otra)) fallo=1;
    return fallo || nxk_paginas_libres()!=libres;
}
/* Una pagina mal registrada al final no debe destruir las anteriores.
 * Inyeccion exclusiva de pruebas, restaurada antes de consultar o continuar. */
__attribute__((minsize)) static int probar_destruccion_atomica(uint32_t id) {
    uint32_t virtual=0,libres=nxk_paginas_libres();
    if (nxk_espacio_reservar_paginas(id,2,&virtual)) return 1;
    struct espacio *e=buscar(id);
    struct espacio anterior=*e;
    uint32_t valor=0x12345678,leido=0;
    if (nxk_espacio_escribir(id,virtual,&valor,4) ||
        nxk_espacio_escribir(id,virtual+4096,&valor,4)) return 2;
    uint32_t pagina=e->datos[1]/4096;
    volatile unsigned char *mapa=(void *)(uintptr_t)(0x608000+pagina/8);
    unsigned char guardado=*mapa;
    *mapa=(unsigned char)(guardado&~(1u<<(pagina%8)));
    int lote=nxk_espacio_liberar_paginas(id,virtual,2);
    int r=nxk_espacio_destruir(id);
    *mapa=guardado;
    if (lote!=-4 || r!=-4 || nxk_paginas_libres()!=libres-2) return 3;
    for (unsigned i=0;i<sizeof(anterior);++i)
        if (((unsigned char *)e)[i]!=((unsigned char *)&anterior)[i]) return 4;
    for (unsigned i=0;i<2;++i)
        if (nxk_espacio_leer(id,virtual+i*4096,&leido,4) || leido!=valor) return 5;
    if (nxk_espacio_liberar_paginas(id,virtual,2) || nxk_paginas_libres()!=libres) return 6;
    return 0;
}
/* Cubre todas las cabeceras, la última cola y la destrucción con solo
 * la hoja superior presente. Cada región tiene una longitud distinta. */
__attribute__((minsize)) static int probar_regiones_vecinas(void) {
    const unsigned n=NXK_ESPACIO_DATOS_EXTENDIDO;
    const uint32_t base=NXK_ESPACIO_EXTENDIDO_BASE;
    uint32_t libres=nxk_paginas_libres(),id,p,bytes;
    unsigned char codigo=0xc3;
    if (nxk_espacio_crear_con_capacidad(&codigo,1,n,&id)) return 1;
    int fallo=1;
    for (unsigned i=0;i<n;++i) {
        if (nxk_espacio_reservar_region(id,i+1,&p) || p!=base+i*4096) goto limpiar;
    }
    if (nxk_espacio_reservar_region(id,1,&p)!=-2 ||
        nxk_espacio_liberar_paginas(id,base,n)!=-1) goto limpiar;
    for (unsigned i=0;i<n;++i) {
        p=base+i*4096;
        if (nxk_espacio_tamano_region(id,p,&bytes) || bytes!=i+1 ||
            nxk_espacio_validar_rango(id,p+i,1,1) ||
            nxk_espacio_validar_rango(id,p+i+1,1,0)!=-2 ||
            nxk_espacio_redimensionar_region(id,p,i<CORTE ? 0 : 4096)) goto limpiar;
    }
    struct nxk_espacio_info info;
    if (nxk_espacio_consultar(id,&info) || info.paginas_datos!=n-CORTE ||
        nxk_paginacion_tabla(info.directorio,base) ||
        !nxk_paginacion_tabla(info.directorio,p) ||
        nxk_espacio_tamano_region(id,p,&bytes) || bytes!=4096) goto limpiar;
    fallo=0;
limpiar:
    return nxk_espacio_destruir(id) || nxk_paginas_libres()!=libres || fallo;
}

__attribute__((minsize)) static int probar_ventana_extendida(void) {
    uint32_t libres=nxk_paginas_libres(),id=0,base;
    unsigned char codigo=0xc3;
    if (nxk_espacio_crear_con_capacidad(&codigo,1,NXK_ESPACIO_DATOS_EXTENDIDO,&id)) return 1;
    struct nxk_espacio_info info;
    uint32_t cruce=NXK_ESPACIO_EXTENDIDO_BASE+32u*4096u;
    uint32_t antes=0x12345678u,despues=0;
    uint64_t nx=nxk_paginacion_nx() ? NXK_PAGINA_NX : 0;
    int fallo=1;
    if (nxk_paginas_libres()!=libres-nxk_espacio_paginas_base() ||
        nxk_espacio_consultar(id,&info) ||
        nxk_paginacion_tabla(info.directorio,cruce-1) || nxk_paginacion_tabla(info.directorio,cruce) ||
        nxk_espacio_reservar_region(id,33u*4096u,&base) || base!=NXK_ESPACIO_EXTENDIDO_BASE ||
        nxk_paginas_libres()!=libres-33u-(nx ? 8u : 6u) ||
        nxk_espacio_escribir(id,cruce-2,&antes,4) || nxk_espacio_leer(id,cruce-2,&despues,4) ||
        antes!=despues || nxk_espacio_proteger_paginas(id,cruce,1,0)) goto limpiar;
    uint32_t a=nxk_paginacion_tabla(info.directorio,cruce-1), b=nxk_paginacion_tabla(info.directorio,cruce);
    if (!a || !b || a==b || nxk_paginacion_entrada(NXK_RAIZ_KERNEL,cruce) ||
        (nxk_paginacion_entrada(info.directorio,cruce-1)&(NXK_PAGINA_NX|7u))!=(nx|7u) ||
        (nxk_paginacion_entrada(info.directorio,cruce)&(NXK_PAGINA_NX|7u))!=(nx|5u) ||
        nxk_espacio_validar_rango(id,cruce-2,4,1)!=-2 ||
        nxk_espacio_redimensionar_region(id,base,32u*4096u) ||
        nxk_paginacion_entrada(info.directorio,cruce) || nxk_paginacion_tabla(info.directorio,cruce) ||
        nxk_paginas_libres()!=libres-32u-(nx ? 7u : 5u) ||
        probar_lote_sin_ram(id,base) ||
        nxk_espacio_redimensionar_region(id,base,0) ||
        nxk_paginas_libres()!=libres-nxk_espacio_paginas_base() ||
        nxk_paginacion_tabla(info.directorio,base)) goto limpiar;
    fallo=0;
limpiar:
    return nxk_espacio_destruir(id) || nxk_paginas_libres()!=libres || fallo;
}

__attribute__((minsize)) int nxk_espacios_probar(void *pagina_guarda) {
    if (probar_ventana_extendida()) return 90;
    if (probar_regiones_vecinas()) return 91;
    uint32_t ids[NXK_ESPACIOS_MAX]={0}, salida=0xdeadbeef, libres=nxk_paginas_libres();
    size_t heap=nxk_heap_used(); unsigned char codigo=0xc3;
    if (nxk_espacio_crear(0,1,&salida)!=-1 || nxk_espacio_crear(&codigo,0,&salida)!=-1 ||
        nxk_espacio_crear(&codigo,4097,&salida)!=-1 || nxk_espacio_crear(&codigo,1,0)!=-1 || salida!=0xdeadbeef) return 1;
    for (unsigned i=0;i<NXK_ESPACIOS_MAX;++i) if (nxk_espacio_crear(&codigo,1,&ids[i])) return 2;
    if (nxk_paginas_libres()!=libres-NXK_ESPACIOS_MAX*nxk_espacio_paginas_base() || nxk_espacio_crear(&codigo,1,&salida)!=-2 || salida!=0xdeadbeef) return 3;
    for (unsigned i=0;i<NXK_ESPACIOS_MAX;++i) {
        struct nxk_espacio_info info;
        if (nxk_espacio_consultar(ids[i],&info)) return 4;
        uint64_t codigo=nxk_paginacion_entrada(info.directorio,NXK_ESPACIO_CODIGO);
        uint64_t pila=nxk_paginacion_entrada(info.directorio,NXK_ESPACIO_PILA);
        if (nxk_paginacion_entrada(info.directorio,0) ||
            (codigo&~UINT64_C(0x60))!=(info.codigo_fisico|5u) ||
            (pila&~UINT64_C(0x60))!=((nxk_paginacion_nx() ? NXK_PAGINA_NX : 0) | info.pila_fisica | 7u)) return 5;
        for (uint32_t v=NXK_ESPACIO_DATOS;v<0x800000u;v+=4096)
            if (nxk_paginacion_entrada(info.directorio,v)&4u) return 6;
        for (uint32_t v=0;v<NXK_ESPACIO_CODIGO;v+=4096)
            if (nxk_paginacion_entrada(info.directorio,v)&4u) return 7;
        for (unsigned j=1;j<4096;++j) if (((unsigned char *)(uintptr_t)info.codigo_fisico)[j]) return 8;
        for (unsigned j=0;j<4096;++j) if (((unsigned char *)(uintptr_t)info.pila_fisica)[j]) return 9;
    }
    /* Cada cambio debe retirar la raíz previa y conservar la actual
     * incluso si se rechaza su destrucción. */
    struct nxk_espacio_info actual,previo;
    if (nxk_espacio_consultar(ids[0],&previo)) return 25;
    /* Medir el coste de despacho con cuatro mapas ya creados. */
    uint32_t antes=nxk_prueba_preparaciones;
    for (unsigned turno=0;turno<32;++turno) {
        unsigned i=turno%NXK_ESPACIOS_MAX;
        if (nxk_espacio_consultar(ids[i],&actual) || nxk_espacio_activar(ids[i])) return 21;
        {
            NXK_MAPAS();
            if (nxk_tlb_usuarios(actual.directorio)!=1 || cr3()!=actual.directorio ||
                (turno && nxk_tlb_usuarios(previo.directorio))) return 26;
        }
        previo=actual;
        if (nxk_espacio_destruir(ids[i])!=-2) return 27;
        volatile uint32_t *marca=(void *)NXK_ESPACIO_PILA;
        if (*marca!=(turno<NXK_ESPACIOS_MAX ? 0u : turno+1-NXK_ESPACIOS_MAX)) return 22;
        *marca=turno+1;
    }
    if (nxk_espacio_restaurar()) return 23;
    {
        NXK_MAPAS();
        if (nxk_tlb_usuarios(previo.directorio) || cr3()!=KERNEL_CR3) return 28;
    }
    nxk_prueba_medida_mapas(libres-nxk_paginas_libres(),nxk_prueba_preparaciones-antes);
    for (unsigned i=0;i<NXK_ESPACIOS_MAX;++i) {
        uint32_t cero=0;
        if (nxk_espacio_escribir(ids[i],NXK_ESPACIO_PILA,&cero,sizeof(cero))) return 24;
    }
    if (probar_guarda(ids,pagina_guarda)) return 14;
    if (probar_copias(ids[0],ids[1])) return 15;
    if (probar_datos(ids[0],ids[1])) return 16;
    if (probar_lote_sin_ram(ids[0],0)) return 18;
    if (probar_proteccion(ids[0],ids[1])) return 19;
    if (probar_destruccion_atomica(ids[0])) return 20;
    uint32_t viejo=ids[0];
    /* Destruir debe recuperar reservas que el propietario no libero. */
    if (nxk_espacio_reservar_pagina(ids[0],&salida) ||
        nxk_espacio_proteger_paginas(ids[0],salida,1,0) ||
        nxk_espacio_reservar_pagina(ids[1],&salida)) return 17;
    for (unsigned i=0;i<NXK_ESPACIOS_MAX;++i) if (nxk_espacio_destruir(ids[i])) return 10;
    struct nxk_espacio_info info; memset(&info,0xa5,sizeof(info));
    salida=0xdeadbeef;
    if (nxk_espacio_reservar_pagina(viejo,&salida)!=-1 || salida!=0xdeadbeef ||
        nxk_espacio_liberar_pagina(viejo,NXK_ESPACIO_DATOS)!=-1 ||
        nxk_espacio_enumerar(0,&info)!=-2 || nxk_espacio_enumerar(NXK_ESPACIOS_MAX,&info)!=-1 ||
        nxk_espacio_enumerar(0,0)!=-1 || nxk_espacio_consultar(viejo,&info)!=-1 || nxk_espacio_activar(viejo)!=-1 || nxk_espacio_destruir(viejo)!=-1) return 11;
    for (unsigned i=0;i<sizeof(info);++i) if (((unsigned char *)&info)[i]!=0xa5) return 12;
    if (nxk_espacio_crear(&codigo,1,&ids[0]) || ids[0]==viejo || nxk_espacio_destruir(ids[0]) ||
        nxk_espacios_demo() || nxk_espacios_demo() || nxk_paginas_libres()!=libres || nxk_heap_used()!=heap) return 13;
    extern int nxk_espacios_fragmentados_probar(void);
    int fragmentacion=nxk_espacios_fragmentados_probar();
    if (fragmentacion) return 100+fragmentacion;
    return 0;
}
#endif
#else
unsigned nxk_espacio_paginas_base(void) { return 0; }
int nxk_espacio_reservar_region(uint32_t id,uint32_t n,uint32_t *p) { (void)id;(void)n;(void)p;return -64; }
int nxk_espacio_redimensionar_region(uint32_t id,uint32_t p,uint32_t n) { (void)id;(void)p;(void)n;return -64; }
int nxk_espacio_tamano_region(uint32_t id,uint32_t p,uint32_t *n) { (void)id;(void)p;(void)n;return -64; }
int nxk_espacio_proteger_paginas(uint32_t id,uint32_t p,uint32_t n,uint32_t e) { (void)id;(void)p;(void)n;(void)e;return -64; }
int nxk_espacio_escritura(uint32_t id,uint32_t p,uint32_t *s) { (void)id;(void)p;(void)s;return -64; }
int nxk_espacio_reservar_paginas(uint32_t id,uint32_t n,uint32_t *p) { (void)id;(void)n;(void)p;return -64; }
int nxk_espacio_liberar_paginas(uint32_t id,uint32_t p,uint32_t n) { (void)id;(void)p;(void)n;return -64; }
int nxk_espacio_limitar_datos(uint32_t id,uint32_t n) { (void)id;(void)n;return -64; }
int nxk_espacio_cuota(uint32_t id,uint32_t *n) { (void)id;(void)n;return -64; }
int nxk_espacio_crear_con_capacidad(const void *c,size_t n,unsigned capacidad,uint32_t *id) {
    (void)c;(void)n;(void)capacidad;(void)id;return -64;
}
int nxk_espacio_crear(const void *c,size_t n,uint32_t *id) { (void)c;(void)n;(void)id;return -64; }
int nxk_espacio_consultar(uint32_t id,struct nxk_espacio_info *s) { (void)id;(void)s;return -64; }
int nxk_espacio_enumerar(unsigned i,struct nxk_espacio_info *s) { (void)i;(void)s;return -64; }
int nxk_espacio_reservar_pagina(uint32_t id,uint32_t *v) { (void)id;(void)v;return -64; }
int nxk_espacio_liberar_pagina(uint32_t id,uint32_t v) { (void)id;(void)v;return -64; }
int nxk_espacio_validar_rango(uint32_t id,uint32_t v,size_t n,int e) { (void)id;(void)v;(void)n;(void)e;return -64; }
int nxk_espacio_leer(uint32_t id,uint32_t v,void *p,size_t n) { (void)id;(void)v;(void)p;(void)n;return -64; }
int nxk_espacio_escribir(uint32_t id,uint32_t v,const void *p,size_t n) { (void)id;(void)v;(void)p;(void)n;return -64; }
int nxk_espacio_activar(uint32_t id) { (void)id;return -64; }
int nxk_espacio_restaurar(void) { return -64; }
int nxk_espacio_destruir(uint32_t id) { (void)id;return -64; }
int nxk_espacios_demo(void) { return -64; }
#endif
