/* Gestor inicial de paginas fisicas. Puente C pendiente de migrar a NEXTRY.
 * Reserva los primeros 8 MiB: BIOS, kernel, pilas, heap, NXE, PE32 y metadatos.
 * Dos mapas de bits distinguen paginas libres de paginas entregadas.
 * Las regiones reservadas del BIOS prevalecen incluso si se solapan con RAM.
 * Cerrojo único para mapas, pista y contadores. No reentrar desde retiradas.
 */
#include "paginas.h"
#define LIMITE NXK_LIMITE_RAM
#define PRIMERA (0x800000u/4096)
#define CANTIDAD (LIMITE/4096)
#define BYTES (CANTIDAD/8)
static uint32_t libres, total;
#if defined(__i386__) || defined(__x86_64__)
#include "cerrojo.h"
static struct nxk_cerrojo gestor;
static uint32_t pista=PRIMERA, entregas_activas, techo;
static int iniciado;
#if __STDC_HOSTED__
/* El proceso de pruebas no controla qué direcciones ocupa Windows. */
static unsigned char disponibles[BYTES], entregadas[BYTES];
#else
static unsigned char *const disponibles=(void *)0x600000;
static unsigned char *const entregadas=(void *)(0x600000+BYTES);
#endif
static struct nxk_region_ram copia[32];
static int bit(const unsigned char *mapa, uint32_t n) { return !!(mapa[n/8] & (1u<<(n%8))); }
static void marcar(unsigned char *mapa, uint32_t n, int valor) {
    if (valor) mapa[n/8]|=(unsigned char)(1u<<(n%8));
    else mapa[n/8]&=(unsigned char)~(1u<<(n%8));
}
#endif
int nxk_paginas_iniciar(const struct nxk_region_ram *mapa, unsigned cantidad) {
#if defined(__i386__) || defined(__x86_64__)
    NXK_GUARDIA(guardia,&gestor);
    /* No reinicializar mientras alguien conserve paginas del gestor anterior. */
    if (!mapa || !cantidad || cantidad>32 || entregas_activas) return -1;
    memcpy(copia,mapa,cantidad*sizeof(*mapa));
    for (unsigned i=0;i<cantidad;++i) {
        uint64_t a=copia[i].base, n=copia[i].longitud;
        if (n>UINT64_MAX-a) return -2;
        uint64_t b=a+n;
        if (n && copia[i].tipo!=1 && a<NXK_MAPAS_FIN && b>0x600000) return -3;
    }
    /* Ordenar copia local permite reunir fragmentos contiguos de RAM util.
       Las reservas se aplicaran despues y siguen teniendo prioridad. */
    for (unsigned i=1;i<cantidad;++i) {
        struct nxk_region_ram actual=copia[i]; unsigned j=i;
        while (j && copia[j-1].base>actual.base) { copia[j]=copia[j-1]; --j; }
        copia[j]=actual;
    }
    /* La union de regiones utilizables debe cubrir todos los metadatos,
       incluso cuando el BIOS los parte en una direccion no alineada. */
    uint64_t cubierto=0x600000;
    for (unsigned i=0;i<cantidad && cubierto<NXK_MAPAS_FIN;++i) {
        uint64_t a=copia[i].base, b=a+copia[i].longitud;
        if (copia[i].tipo!=1 || b<=cubierto) continue;
        if (a>cubierto) break;
        cubierto=b;
    }
    if (cubierto<NXK_MAPAS_FIN) return -4;
    /* Solo ahora podemos escribir en la zona destinada a los mapas de bits. */
    memset(disponibles,0,BYTES); memset(entregadas,0,BYTES);
    uint64_t inicio=0, fin=0; int hay=0;
    for (unsigned i=0;i<=cantidad;++i) {
        int util=i<cantidad && copia[i].tipo==1 && copia[i].longitud;
        uint64_t a=util ? copia[i].base : 0, b=util ? a+copia[i].longitud : 0;
        if (util && hay && a<=fin) { if (b>fin) fin=b; continue; }
        if (util && !hay) { inicio=a; fin=b; hay=1; continue; }
        /* Una entrada reservada intercalada no termina la union de RAM. */
        if (i<cantidad && !util) continue;
        if (hay && inicio<LIMITE) {
            uint64_t extremo=fin<LIMITE ? fin : LIMITE;
            uint32_t primero=(uint32_t)((inicio+4095)/4096), despues=(uint32_t)(extremo/4096);
            if (primero<PRIMERA) primero=PRIMERA;
            for (uint32_t p=primero;p<despues;++p) marcar(disponibles,p,1);
        }
        hay=util; if (util) { inicio=a; fin=b; }
    }
    /* Cada pagina tocada por una reserva queda excluida aun si habia RAM. */
    for (unsigned i=0;i<cantidad;++i) {
        if (copia[i].tipo==1 || !copia[i].longitud || copia[i].base>=LIMITE) continue;
        uint64_t a=copia[i].base, b=a+copia[i].longitud;
        if (b>LIMITE) b=LIMITE;
        uint32_t primero=(uint32_t)(a/4096), despues=(uint32_t)((b+4095)/4096);
        if (primero<PRIMERA) primero=PRIMERA;
        for (uint32_t p=primero;p<despues;++p) marcar(disponibles,p,0);
    }
#if defined(__x86_64__)
    /* Nunca prestar la ventana de vídeo y PCI, aunque el firmware
     * describa RAM utilizable en parte de ese intervalo. */
    memset(disponibles+NXK_FIN_BAJA/4096/8,0,(NXK_INICIO_ALTA-NXK_FIN_BAJA)/4096/8);
#endif
    total=0; techo=PRIMERA;
    for (uint32_t p=PRIMERA;p<CANTIDAD;++p) {
#if defined(__x86_64__)
        /* Un byte completo representa ocho marcos. No recorrer los ocho
         * bits de bancos ausentes ni de tramos completamente libres. */
        if (!(p&7u) && (disponibles[p/8]==0 || disponibles[p/8]==255)) {
            if (disponibles[p/8]) { total+=8; techo=p+8; }
            p+=7;
            continue;
        }
#endif
        if (bit(disponibles,p)) { ++total; techo=p+1; }
    }
    libres=total; pista=PRIMERA;
    /* Evitar recorrer todo el hueco bajo cuando solo quedan marcos altos. */
    while (pista<techo && !bit(disponibles,pista)) ++pista;
    entregas_activas=0; iniciado=1;
    return 0;
#else
    (void)mapa; (void)cantidad; return -64;
#endif
}
int nxk_paginas_bios(void) {
#if defined(__i386__) || defined(__x86_64__)
    volatile const uint16_t *cabecera=(const void *)0x5000;
    if (cabecera[1]!=1) return -1;
    return nxk_paginas_iniciar((const void *)0x5010,cabecera[0]);
#else
    return -64;
#endif
}
#if defined(__i386__) || defined(__x86_64__)
static uint32_t siguiente_libre(uint32_t p) {
    while (p<techo && !bit(disponibles,p)) ++p;
    return p<techo ? p : CANTIDAD;
}
static void prestar(uint32_t p) {
    marcar(disponibles,p,0);
    marcar(entregadas,p,1);
    memset((void *)((uintptr_t)p*4096),0,4096);
}
#endif
void *nxk_pagina_reservar(void) {
#if defined(__i386__) || defined(__x86_64__)
    NXK_GUARDIA(guardia,&gestor);
    if (!iniciado || !libres) return 0;
    uint32_t p=siguiente_libre(pista);
    if (p<CANTIDAD) {
        prestar(p);
        --libres;
        ++entregas_activas;
        pista=p+1;
        return (void *)((uintptr_t)p*4096);
    }
#endif
    return 0;
}
#if defined(__x86_64__)
int nxk_paginas_reservar_lista(uintptr_t *salida,uint32_t cantidad) {
    return nxk_paginas_desde(salida,cantidad,0);
}
int nxk_paginas_desde(uintptr_t *salida,uint32_t cantidad,uintptr_t base) {
    if ((base&4095u) || base>=LIMITE) return -1;
#else
int nxk_paginas_reservar_lista(uintptr_t *salida,uint32_t cantidad) {
#endif
#if defined(__i386__) || defined(__x86_64__)
    NXK_GUARDIA(guardia,&gestor);
    if (!iniciado) return -3;
    if (!salida || !cantidad || cantidad>NXK_PAGINAS_LISTA_MAX) return -1;
    if (cantidad>libres) return -4;
    uintptr_t inicio=(uintptr_t)salida;
    uintptr_t bytes=(uintptr_t)cantidad*sizeof(*salida);
    if (inicio>UINTPTR_MAX-bytes) return -1;
    uintptr_t fin=inicio+bytes;
    if (inicio<NXK_MAPAS_FIN && fin>0x600000u) return -1;
    uint32_t indices[NXK_PAGINAS_LISTA_MAX],siguiente=pista;
#if defined(__x86_64__)
    if (base/4096u>siguiente) siguiente=base/4096u;
    uint32_t inicial=siguiente;
#endif
    /* Encontrar el conjunto completo antes de tocar bytes, mapas o salida. */
    for (uint32_t i=0;i<cantidad;++i) {
        uint32_t p=siguiente_libre(siguiente);
        if (p==CANTIDAD) return -4;
        uintptr_t pagina=(uintptr_t)p*4096u;
        if (inicio<pagina+4096u && fin>pagina) return -1;
        indices[i]=p;
        siguiente=p+1;
    }
    for (uint32_t i=0;i<cantidad;++i) {
        prestar(indices[i]);
        salida[i]=(uintptr_t)indices[i]*4096;
    }
#if defined(__x86_64__)
    if (inicial==pista)
#endif
        pista=siguiente;
    libres-=cantidad;
    entregas_activas+=cantidad;
    return 0;
#else
    (void)salida; (void)cantidad; return -64;
#endif
}
int nxk_pagina_liberar(void *direccion) {
#if defined(__i386__) || defined(__x86_64__)
    NXK_GUARDIA(guardia,&gestor);
    if (!iniciado) return -3;
    uintptr_t a=(uintptr_t)direccion;
    if ((a&4095) || a<0x800000 || a>=LIMITE || !total) return -1;
    uint32_t p=(uint32_t)(a/4096);
    if (!bit(entregadas,p)) return -2;
    /* Borrar antes de marcarla libre para que el siguiente uso no vea restos. */
    memset((void *)a,0,4096);
    marcar(entregadas,p,0); marcar(disponibles,p,1); ++libres; --entregas_activas;
    if (p<pista) pista=p;
    return 0;
#else
    (void)direccion; return -64;
#endif
}
int nxk_paginas_reservar_region(uintptr_t inicio, uintptr_t longitud) {
#if defined(__i386__) || defined(__x86_64__)
    NXK_GUARDIA(guardia,&gestor);
    /* Nunca acceder a metadatos fijos antes de validar su RAM mediante BIOS. */
    if (!iniciado) return -3;
    if (!longitud) return 0;
    if (inicio>=LIMITE || longitud>LIMITE-inicio) return -1;
    uint64_t fin=(uint64_t)inicio+longitud;
    uint32_t primero=inicio/4096, despues=(uint32_t)((fin+4095)/4096);
    if (primero<PRIMERA) primero=PRIMERA;
    /* Validacion previa: si alguna pagina esta en manos de un llamador,
       no cambiamos ninguna parte del rango. */
    for (uint32_t p=primero;p<despues;++p)
        if (bit(entregadas,p)) return -2;
    for (uint32_t p=primero;p<despues;++p) {
        if (bit(disponibles,p)) { marcar(disponibles,p,0); --libres; }
    }
    if (pista>=primero && pista<despues) {
        pista=despues;
        while (pista<CANTIDAD && !bit(disponibles,pista)) ++pista;
    }
    return 0;
#else
    (void)inicio; (void)longitud; return -64;
#endif
}
/* Busca una corrida completa antes de tocar los mapas. */
void *nxk_paginas_reservar_bloque(uint32_t cantidad,uint32_t alineacion) {
#if defined(__i386__) || defined(__x86_64__)
    NXK_GUARDIA(guardia,&gestor);
    if (!iniciado || !cantidad || cantidad>libres || !alineacion ||
        alineacion>CANTIDAD || (alineacion&(alineacion-1))) return 0;
    uint32_t p=(pista+alineacion-1)&~(alineacion-1);
    while (p<=techo-cantidad) {
        uint32_t n=0;
        while (n<cantidad && bit(disponibles,p+n)) ++n;
        if (n==cantidad) {
            for (uint32_t i=0;i<cantidad;++i) {
                marcar(disponibles,p+i,0); marcar(entregadas,p+i,1);
            }
            libres-=cantidad; entregas_activas+=cantidad;
            void *base=(void *)((uintptr_t)p*4096);
            memset(base,0,(size_t)cantidad*4096);
            return base;
        }
        /* Ningun inicio hasta la pagina ocupada puede alojar este bloque. */
        p=(p+n+1+alineacion-1)&~(alineacion-1);
    }
#else
    (void)cantidad; (void)alineacion;
#endif
    return 0;
}
int nxk_paginas_liberar_bloque(void *inicio,uint32_t cantidad) {
#if defined(__i386__) || defined(__x86_64__)
    NXK_GUARDIA(guardia,&gestor);
    uintptr_t a=(uintptr_t)inicio;
    if (!iniciado || !cantidad || (a&4095) || a<0x800000 || a>=LIMITE) return -1;
    uint32_t p=(uint32_t)(a/4096);
    if (cantidad>CANTIDAD-p) return -1;
    for (uint32_t i=0;i<cantidad;++i) if (!bit(entregadas,p+i)) return -2;
    memset(inicio,0,(size_t)cantidad*4096);
    for (uint32_t i=0;i<cantidad;++i) {
        marcar(entregadas,p+i,0); marcar(disponibles,p+i,1);
    }
    libres+=cantidad; entregas_activas-=cantidad;
    if (p<pista) pista=p;
    return 0;
#else
    (void)inicio; (void)cantidad; return -64;
#endif
}
uint32_t nxk_paginas_libres(void) {
#if defined(__i386__) || defined(__x86_64__)
    NXK_GUARDIA(guardia,&gestor);
#endif
    return libres;
}
int nxk_paginas_liberar_lista(const uintptr_t *paginas,uint32_t cantidad) {
    return nxk_paginas_liberar_mapeadas(paginas,cantidad,0,0);
}
int nxk_paginas_liberar_mapeadas(const uintptr_t *paginas,uint32_t cantidad,
                                 void (*retirar)(void *),void *contexto) {
#if defined(__i386__) || defined(__x86_64__)
    NXK_GUARDIA(guardia,&gestor);
    if (!iniciado) return -3;
    if (!paginas || !cantidad || cantidad>NXK_PAGINAS_LISTA_MAX) return -1;
    /* La entrada puede estar en una de las paginas que vamos a borrar.
     * Conservar todas las direcciones antes de validar o liberar ninguna. */
    uintptr_t lista[NXK_PAGINAS_LISTA_MAX];
    memcpy(lista,paginas,cantidad*sizeof(*paginas));
    for (uint32_t i=0;i<cantidad;++i) {
        uintptr_t a=lista[i];
        if ((a&4095u) || a<0x800000u || a>=LIMITE) return -1;
        for (uint32_t j=0;j<i;++j) if (lista[j]==a) return -1;
    }
    for (uint32_t i=0;i<cantidad;++i)
        if (!bit(entregadas,lista[i]/4096)) return -2;
    if (retirar) retirar(contexto);
    /* Ningun miembro se publica libre mientras quede contenido por borrar. */
    for (uint32_t i=0;i<cantidad;++i)
        memset((void *)(uintptr_t)lista[i],0,4096);
    for (uint32_t i=0;i<cantidad;++i) {
        uint32_t p=lista[i]/4096;
        marcar(entregadas,p,0); marcar(disponibles,p,1);
        if (p<pista) pista=p;
    }
    libres+=cantidad; entregas_activas-=cantidad;
    return 0;
#else
    (void)paginas; (void)cantidad; (void)retirar; (void)contexto; return -64;
#endif
}
uint32_t nxk_paginas_total(void) {
#if defined(__i386__) || defined(__x86_64__)
    NXK_GUARDIA(guardia,&gestor);
#endif
    return total;
}
int nxk_paginas_diagnostico(struct nxk_diagnostico_paginas *salida) {
#if defined(__i386__) || defined(__x86_64__)
    NXK_GUARDIA(guardia,&gestor);
    if (!salida) return -1;
    if (!iniciado) return -3;
    struct nxk_diagnostico_paginas d={0};
    uint32_t corrida=0;
    d.total=total;
    for (uint32_t p=PRIMERA;p<CANTIDAD;++p) {
#if defined(__x86_64__)
        /* Solo agrupar si no hay marcos prestados. En los bordes y
         * ante posibles contradicciones se conserva el examen por bit. */
        if (!(p&7u) && !entregadas[p/8]) {
            unsigned byte=disponibles[p/8];
            if (!byte) { corrida=0; p+=7; continue; }
            if (byte==255) {
                if (!corrida) ++d.bloques_libres;
                d.libres+=8;
                corrida+=8;
                if (corrida>d.mayor_bloque) d.mayor_bloque=corrida;
                p+=7;
                continue;
            }
        }
#endif
        int libre=bit(disponibles,p), prestada=bit(entregadas,p);
        /* Una pagina no puede estar disponible y en uso a la vez. */
        if (libre && prestada) return -2;
        d.prestadas+=(uint32_t)prestada;
        if (libre) {
            ++d.libres;
            if (!corrida) ++d.bloques_libres;
            if (++corrida>d.mayor_bloque) d.mayor_bloque=corrida;
        } else corrida=0;
    }
    /* No confundir los huecos de RAM con reservas posteriores al inicio.
     * Los recuentos estan acotados por CANTIDAD; su suma no desborda. */
    if (d.total>CANTIDAD-PRIMERA || d.libres!=libres ||
        d.prestadas!=entregas_activas || d.libres+d.prestadas>d.total) return -2;
    d.excluidas=d.total-d.libres-d.prestadas;
    *salida=d; /* Publicar solo despues de validar la instantanea completa. */
    return 0;
#else
    (void)salida; return -64;
#endif
}
