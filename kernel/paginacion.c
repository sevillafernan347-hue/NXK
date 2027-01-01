/* Paginacion x86, puente C. Identidad 0..1 GiB, solo supervisor.
 * Tablas iniciales en RAM reservada bajo 8 MiB. El laboratorio x86 añade
 * una tabla dinámica al preparar las pilas de los secundarios en PAE.
 * PAE conserva paginas pequenas en la zona que admite mapas privados. */
#include "paginas.h"
#include "paginacion.h"
#include "espacio_datos.h"
#include "madt.h"
#if defined(__i386__)
extern unsigned char __sololectura_fin[];
static int activa,pae_nx;
static uint32_t guardas;
/* Una marca independiente por cada una de las 128 páginas del heap. */
static uint32_t protegidas[4];
enum { DIRECTORIO_PAE=0x201000, TABLAS_PAE=0x202000, TABLAS_CLASICAS=0x201000,
       CANTIDAD_TABLAS_PAE=3, CANTIDAD_TABLAS_CLASICAS=256,
       FIN_PAE=TABLAS_PAE+CANTIDAD_TABLAS_PAE*4096,
       FIN_CLASICA=TABLAS_CLASICAS+CANTIDAD_TABLAS_CLASICAS*4096 };

static uint32_t cpuid(uint32_t hoja,uint32_t *caracteristicas) {
    uint32_t ebx,ecx;
    __asm__ volatile("cpuid":"+a"(hoja),"=b"(ebx),"=c"(ecx),"=d"(*caracteristicas));
    return hoja;
}

static int tiene_cpuid(void) {
    uint32_t original,cambio,edx;
    __asm__ volatile("pushfl; popl %0; movl %0,%1; xorl $0x200000,%1; pushl %1; popfl; "
                     "pushfl; popl %1; pushl %0; popfl"
                     :"=&r"(original),"=&r"(cambio)::"cc");
    return ((original^cambio)&0x200000u) && cpuid(0,&edx)>=1;
}
/* Solo lectura desde el procesador de arranque. No activar APIC por software. */
int nxk_xapic_detectar(const struct nxk_madt *m,struct nxk_xapic *salida) {
    uint32_t firma=1,ebx,ecx,edx,bajo,alto;
    if (!tiene_cpuid()) return -1;
    __asm__ volatile("cpuid":"+a"(firma),"=b"(ebx),"=c"(ecx),"=d"(edx));
    if (((firma>>8)&15u)<6 || (edx&0x220u)!=0x220u) return -1;
    __asm__ volatile("rdmsr":"=a"(bajo),"=d"(alto):"c"(0x1bu));
    return nxk_madt_xapic(m,ebx>>24,bajo|((uint64_t)alto<<32),salida);
}
static int cpu_admite_nx(void) {
    uint32_t edx;
    if (!tiene_cpuid()) return 0;
    cpuid(1,&edx);
    if ((edx&0x60u)!=0x60u || cpuid(0x80000000u,&edx)<0x80000001u) return 0;
    cpuid(0x80000001u,&edx);
    return (edx&0x100000u)!=0;
}

static uint64_t leer_entrada(uint32_t tabla,unsigned i) {
    const volatile uint32_t *palabras=(const void *)(uintptr_t)tabla;
    if (!pae_nx) return palabras[i];
    return (uint64_t)palabras[i*2+1]<<32 | palabras[i*2];
}

static void escribir_entrada(uint32_t tabla,unsigned i,uint64_t entrada) {
    volatile uint32_t *palabras=(void *)(uintptr_t)tabla;
    if (!pae_nx) { palabras[i]=(uint32_t)entrada; return; }
    /* Una CPU: retirar Present antes de cambiar la mitad alta, instalarlo
     * de ultimo y purgar la TLB si se modifica el mapa activo. */
    palabras[i*2]=0;
    palabras[i*2+1]=(uint32_t)(entrada>>32);
    palabras[i*2]=(uint32_t)entrada;
}

static uint64_t entrada_directorio(uint32_t raiz,uint32_t virtual) {
    if (!pae_nx) return leer_entrada(raiz,virtual>>22);
    uint32_t directorio=(uint32_t)leer_entrada(raiz,virtual>>30);
    return (directorio&1u) ? leer_entrada(directorio&~4095u,(virtual>>21)&511u) : 0;
}
static unsigned indice_tabla(uint32_t virtual) {
    return (virtual>>12)&(pae_nx ? 511u : 1023u);
}
uint32_t nxk_paginacion_tabla(uint32_t raiz,uint32_t virtual) {
    uint64_t e=entrada_directorio(raiz,virtual);
    return (e&0x81u)==1u ? (uint32_t)e&~4095u : 0;
}
uint64_t nxk_paginacion_entrada(uint32_t raiz,uint32_t virtual) {
    uint32_t tabla=nxk_paginacion_tabla(raiz,virtual);
    return tabla ? leer_entrada(tabla,indice_tabla(virtual)) : entrada_directorio(raiz,virtual);
}
int nxk_paginacion_nx(void) { return pae_nx; }
/* Comprobar la union de RAM util, sin asignar ni modificar el mapa BIOS.
 * Basta un byte reservado o un hueco para rechazar la zona de tablas. */
static int mapa_cubre_tablas(const struct nxk_region_ram *m,unsigned n,uint32_t fin_tablas) {
    if (!m || !n || n>32) return 0;
    for (unsigned i=0;i<n;++i) {
        uint64_t a=m[i].base,longitud=m[i].longitud;
        if (longitud>UINT64_MAX-a) return 0;
        if (longitud && m[i].tipo!=1 && a<fin_tablas && a+longitud>NXK_RAIZ_KERNEL) return 0;
    }
    uint64_t cubierto=NXK_RAIZ_KERNEL;
    /* Cada vuelta extiende el prefijo por al menos una region nueva.
     * Los datos pueden llegar desordenados o partidos dentro de una pagina. */
    for (unsigned vuelta=0;vuelta<n && cubierto<fin_tablas;++vuelta) {
        uint64_t anterior=cubierto;
        for (unsigned i=0;i<n;++i) {
            uint64_t a=m[i].base,fin=a+m[i].longitud;
            if (m[i].tipo==1 && a<=cubierto && fin>cubierto) cubierto=fin;
        }
        if (cubierto==anterior) return 0;
    }
    return cubierto>=fin_tablas;
}
static int ram_tablas(uint32_t fin_tablas) {
    volatile const uint16_t *h=(const void *)0x5000;
    if (h[1]!=1) return 0;
    return mapa_cubre_tablas((const void *)0x5010,h[0],fin_tablas);
}
static uint32_t atributos_identidad(uint32_t direccion) {
    return direccion>=0x10000 && direccion<(uintptr_t)__sololectura_fin ? 1u : 3u;
}

static void iniciar_clasica(void) {
    uint32_t *directorio=(void *)NXK_RAIZ_KERNEL, *tablas=(void *)TABLAS_CLASICAS;
    memset(directorio,0,4096);
    for (uint32_t i=0;i<CANTIDAD_TABLAS_CLASICAS*1024u;++i) {
        uint32_t a=i*4096;
        tablas[i]=a|atributos_identidad(a);
    }
    tablas[0]=0; /* Detectar accesos nulos; VGA y BIOS siguen mapeados. */
    for (unsigned i=0;i<CANTIDAD_TABLAS_CLASICAS;++i) directorio[i]=(TABLAS_CLASICAS+i*4096)|3;
}

static void iniciar_pae(void) {
    uint64_t *raiz=(void *)NXK_RAIZ_KERNEL, *directorio=(void *)DIRECTORIO_PAE;
    uint64_t *tablas=(void *)TABLAS_PAE;
    memset(raiz,0,4096);
    raiz[0]=DIRECTORIO_PAE|1u; /* En el PDPT solo se requiere Present. */
    for (unsigned i=0;i<512;++i) {
        if (i<CANTIDAD_TABLAS_PAE) directorio[i]=(TABLAS_PAE+i*4096)|3u;
        else directorio[i]=NXK_PAGINA_NX | (i<<21) | 0x83u;
    }
    for (uint32_t i=0;i<CANTIDAD_TABLAS_PAE*512u;++i) {
        uint32_t a=i*4096;
        tablas[i]=a|atributos_identidad(a);
    }
    tablas[0]=0;
    uint32_t bajo,alto,cr4;
    __asm__ volatile("rdmsr":"=a"(bajo),"=d"(alto):"c"(0xc0000080u));
    __asm__ volatile("wrmsr"::"a"(bajo|0x800u),"d"(alto),"c"(0xc0000080u):"memory");
    __asm__ volatile("mov %%cr4,%0":"=r"(cr4));
    __asm__ volatile("mov %0,%%cr4"::"r"(cr4|0x20u):"memory");
}

int nxk_paginacion_iniciar(void) {
    /* Nunca reconstruir tablas activas: borraria guardas y permisos. */
    if (activa) return -2;
    int usar_pae=cpu_admite_nx();
    if (!ram_tablas(usar_pae ? FIN_PAE : FIN_CLASICA)) return -1;
    pae_nx=usar_pae;
    if (pae_nx) iniciar_pae();
    else iniciar_clasica();
    uint32_t control;
    __asm__ volatile("mov %0,%%cr3" :: "r"(NXK_RAIZ_KERNEL) : "memory");
    __asm__ volatile("mov %%cr0,%0":"=r"(control));
    control|=0x80010000u; /* PG y WP: incluso ring0 respeta solo lectura. */
    __asm__ volatile("mov %0,%%cr0" :: "r"(control) : "memory");
    activa=1;
    return 0;
}

#ifdef NXK_TEST
/* Cuenta construcciones completas únicamente en la imagen de pruebas. */
uint32_t nxk_prueba_preparaciones;
#endif
void nxk_paginacion_preparar_usuario(uint32_t raiz,uint32_t apoyo,uint32_t tabla,uint32_t codigo) {
#ifdef NXK_TEST
    ++nxk_prueba_preparaciones;
#endif
    uint32_t origen=nxk_paginacion_tabla(NXK_RAIZ_KERNEL,codigo);
    memcpy((void *)(uintptr_t)tabla,(const void *)(uintptr_t)origen,4096);
    memcpy((void *)(uintptr_t)raiz,(const void *)NXK_RAIZ_KERNEL,4096);
    if (pae_nx) {
        memcpy((void *)(uintptr_t)apoyo,(const void *)DIRECTORIO_PAE,4096);
        escribir_entrada(apoyo,codigo>>21,tabla|7u);
        escribir_entrada(raiz,0,apoyo|1u);
    } else {
        /* El directorio ya apunta a tablas supervisoras compartidas. Solo
         * se sustituye la tabla que contiene la ventana de esta aplicación. */
        escribir_entrada(raiz,codigo>>22,tabla|7u);
    }
}

void nxk_paginacion_tablas_datos(uint32_t raiz,uint32_t apoyo,const uint32_t hojas[2]) {
    if (raiz==NXK_RAIZ_KERNEL) return;
    if (!pae_nx || apoyo) {
        for (unsigned i=0;i<2;++i) {
            uint32_t v=i ? NXK_ESPACIO_EXTENDIDO_FIN-1 : NXK_ESPACIO_EXTENDIDO_BASE;
            unsigned indice=pae_nx ? (v>>21)&511u : v>>22;
            escribir_entrada(pae_nx ? apoyo : raiz,indice,hojas[i] ? hojas[i]|7u : 0);
        }
    }
    if (pae_nx) escribir_entrada(raiz,NXK_ESPACIO_EXTENDIDO_BASE>>30,apoyo ? apoyo|1u : 0);
    /* El procesador conserva las entradas del PDPT. Recargar también las
     * traducciones del mapa activo antes de reutilizar una tabla retirada. */
    uint32_t actual;
    __asm__ volatile("mov %%cr3,%0":"=r"(actual));
    if (actual==raiz) __asm__ volatile("mov %0,%%cr3"::"r"(raiz):"memory");
}

/* Para raíces gestionadas, espacios ya apartó las demás CPU. Completar
 * la invalidación local antes de devolver el marco al asignador. */
static void invalidar_local(uint32_t raiz,uint32_t virtual) {
    uint32_t actual;
    __asm__ volatile("mov %%cr3,%0":"=r"(actual)::"memory");
    if (actual==raiz) __asm__ volatile("invlpg (%0)"::"r"(virtual):"memory");
}
uint32_t nxk_paginacion_tabla_privada(uint32_t raiz,uint32_t virtual) {
    uint64_t e=entrada_directorio(raiz,virtual);
    return raiz!=NXK_RAIZ_KERNEL && (e&0x87u)==7u ? (uint32_t)e&~4095u : 0;
}
void nxk_paginacion_guarda_usuario(uint32_t raiz,uint32_t virtual) {
    uint32_t tabla=nxk_paginacion_tabla_privada(raiz,virtual);
    if (tabla) {
        escribir_entrada(tabla,indice_tabla(virtual),0);
        invalidar_local(raiz,virtual);
    }
}

int nxk_paginacion_pagina_usuario(uint32_t raiz,uint32_t virtual,uint32_t fisica,
                                  int escritura,int ejecutable) {
    uint32_t tabla=nxk_paginacion_tabla_privada(raiz,virtual);
    if (!tabla) return -1;
    uint64_t entrada=fisica ? fisica | (escritura ? 7u : 5u)
                            : nxk_paginacion_entrada(NXK_RAIZ_KERNEL,virtual);
    if (fisica && pae_nx && !ejecutable) entrada|=NXK_PAGINA_NX;
    escribir_entrada(tabla,indice_tabla(virtual),entrada);
    invalidar_local(raiz,virtual);
    return 0;
}
uint32_t nxk_paginacion_guardas(void) { return guardas; }
static int pagina_heap(uintptr_t a) {
    return activa && !(a&4095) && a>=0x100000 && a<0x180000 &&
        a+4096<=0x100000+nxk_heap_used();
}
/* Verificar direcciones conocidas antes de leer la tabla. Ignorar únicamente
 * los bits de acceso y escritura que la propia CPU puede activar. */
static uint32_t tabla_baja(void) {
    uint32_t directorio=NXK_RAIZ_KERNEL;
    if (pae_nx) {
        /* QEMU puede marcar Accedido también en el primer nivel PAE. */
        if ((leer_entrada(NXK_RAIZ_KERNEL,0)&~UINT64_C(0x20))!=(DIRECTORIO_PAE|1u)) return 0;
        directorio=DIRECTORIO_PAE;
    }
    uint32_t tabla=pae_nx ? TABLAS_PAE : TABLAS_CLASICAS;
    return (leer_entrada(directorio,0)&~UINT64_C(0x60))==(tabla|3u) ? tabla : 0;
}
/* Solo el BSP puede publicar este mapa. El bloque queda reservado incluso
 * si una CPU tarda en arrancar: podría consumir su pila después del plazo. */
static int pilas_instaladas;
static int preparar_pilas(unsigned cantidad,uint32_t *salida) {
    uint32_t cr3,flags;
    __asm__ volatile("mov %%cr3,%0; pushfl; popl %1":"=r"(cr3),"=r"(flags));
    if (!activa || pilas_instaladas || !cantidad || cantidad>NXK_PILAS_AP_MAX ||
        cr3!=NXK_RAIZ_KERNEL || (salida && (flags&0x200u))) return -1;
    if (!tabla_baja()) return -3;

    /* Alinear a una potencia de dos evita cruzar el límite de una hoja de
     * 2 MiB sin exigir que toda la región de 2 MiB esté disponible. */
    unsigned paginas=cantidad*(NXK_PILA_AP_BYTES/4096u)+pae_nx,alineacion=1;
    while (alineacion<paginas) alineacion*=2;
    void *bloque=nxk_paginas_reservar_bloque(paginas,alineacion);
    if (!bloque) return -2;
    uint32_t base=(uintptr_t)bloque,tabla;
    unsigned primero=indice_tabla(base);
    int estado=-3;
    if (pae_nx) {
        uint32_t inicio=base&~0x1fffffu;
        if ((leer_entrada(DIRECTORIO_PAE,base>>21)&~UINT64_C(0x60))!=
            (NXK_PAGINA_NX|inicio|0x83u)) goto devolver;
        /* Construir la tabla fuera del mapa activo. Conservar NX y acceso
         * supervisor de todas las páginas vecinas, incluida la propia tabla. */
        tabla=base+cantidad*NXK_PILA_AP_BYTES;
        for (unsigned i=0;i<512;++i)
            escribir_entrada(tabla,i,NXK_PAGINA_NX|(inicio+i*4096u)|3u);
    } else {
        tabla=TABLAS_CLASICAS+(base>>22)*4096u;
        if ((leer_entrada(NXK_RAIZ_KERNEL,base>>22)&~UINT64_C(0x60))!=(tabla|3u))
            goto devolver;
        for (unsigned i=0;i<paginas;++i)
            if ((leer_entrada(tabla,primero+i)&~UINT64_C(0x60))!=((base+i*4096u)|3u))
                goto devolver;
    }
    estado=0;
    if (!salida) goto devolver;
    /* Desde aquí no hay operaciones que puedan devolver error. */
    for (unsigned i=0;i<cantidad;++i)
        escribir_entrada(tabla,primero+i*(NXK_PILA_AP_BYTES/4096u),0);
    if (pae_nx) escribir_entrada(DIRECTORIO_PAE,base>>21,tabla|3u);
    __asm__ volatile("mov %0,%%cr3"::"r"(NXK_RAIZ_KERNEL):"memory");
    pilas_instaladas=1;
    *salida=base;
    return 0;
devolver:
    return nxk_paginas_liberar_bloque(bloque,paginas) ? -3 : estado;
}
int nxk_pilas_ap_sondear(unsigned cantidad) { return preparar_pilas(cantidad,0); }
int nxk_pilas_ap_instalar(unsigned cantidad,uint32_t *base) {
    return base ? preparar_pilas(cantidad,base) : -1;
}

static uint32_t marca_guarda(uint32_t a) {
    unsigned n=(a-0x100000u)>>12;
    return (protegidas[n/32]>>(n%32))&1u;
}
static int coincide_hoja(uint32_t tabla,uint32_t a,int ausente) {
    uint64_t esperada=a|atributos_identidad(a);
    if (ausente) esperada&=~UINT64_C(1);
    return (leer_entrada(tabla,a>>12)&~UINT64_C(0x60))==esperada;
}
int nxk_paginacion_diagnostico(void) {
    uint32_t cr0,cr3,cr4;
    __asm__ volatile("mov %%cr0,%0; mov %%cr3,%1; mov %%cr4,%2"
                     :"=r"(cr0),"=r"(cr3),"=r"(cr4));
    if (!activa || (cr0&0x80010000u)!=0x80010000u || cr3!=NXK_RAIZ_KERNEL ||
        !!(cr4&32u)!=pae_nx) return -1;
    if (pae_nx) {
        uint32_t bajo,alto;
        __asm__ volatile("rdmsr":"=a"(bajo),"=d"(alto):"c"(0xc0000080u));
        if (!(bajo&0x800u)) return -1;
    }
    uint32_t tabla=tabla_baja(),cantidad=0;
    if (!tabla) return -2;
    if (leer_entrada(tabla,0)) return -3;
    for (uint32_t a=0x10000;a<0x40000;a+=4096)
        if (!coincide_hoja(tabla,a,0)) return -3;
    for (uint32_t a=0x100000;a<0x180000;a+=4096) {
        unsigned marcada=marca_guarda(a);
        if ((marcada && !pagina_heap(a)) || !coincide_hoja(tabla,a,marcada)) return -4;
        cantidad+=marcada;
    }
    return cantidad==guardas ? 0 : -4;
}
int nxk_paginacion_guarda(void *pagina) {
    uintptr_t a=(uintptr_t)pagina;
    uint32_t cr0,cr3;
    __asm__ volatile("mov %%cr0,%0":"=r"(cr0));
    __asm__ volatile("mov %%cr3,%0":"=r"(cr3));
    /* Las guardas se instalan desde la raíz kernel. Los procesos gestionados
     * comparten esta tabla; sus traducciones se renuevan al cambiar de CR3. */
    if (!pagina_heap(a) || !(cr0&0x80000000u) || cr3!=NXK_RAIZ_KERNEL) return -1;
    uint32_t tabla=tabla_baja();
    if (!tabla || !coincide_hoja(tabla,a,marca_guarda(a))) return -1;
    if (marca_guarda(a)) return 0;
    unsigned i=indice_tabla(a),n=(a-0x100000u)>>12;
    uint64_t entrada=leer_entrada(tabla,i);
    protegidas[n/32]|=1u<<(n%32);
    ++guardas;
    escribir_entrada(tabla,i,entrada&~UINT64_C(1));
    __asm__ volatile("invlpg (%0)" :: "r"(a) : "memory");
    return 0;
}
int nxk_paginacion_es_guarda(void *pagina) {
    uintptr_t a=(uintptr_t)pagina;
    if (!pagina_heap(a)) return 0;
    uint32_t tabla=tabla_baja();
    return tabla && marca_guarda(a) && coincide_hoja(tabla,a,1);
}

#ifdef NXK_TEST
static uint32_t huella_tablas(void) {
    volatile const uint32_t *p=(const void *)0x200000;
    uint32_t h=2166136261u;
    unsigned palabras=((pae_nx ? FIN_PAE : FIN_CLASICA)-NXK_RAIZ_KERNEL)/4;
    for (unsigned i=0;i<palabras;++i)
        /* La CPU puede cambiar accessed/dirty mientras se lee el mapa. */
        h=(h^(p[i]&~0x60u))*16777619u;
    return h;
}
int nxk_paginacion_probar(void) {
    struct nxk_region_ram m[]={
        {0x280123,0x80edd,1}, {0x200000,0x123,1},
        {0x200123,0x80000,1}, {0x200800,0,2}
    };
    if (!mapa_cubre_tablas(m,4,FIN_CLASICA) || mapa_cubre_tablas(0,4,FIN_CLASICA) ||
        mapa_cubre_tablas(m,0,FIN_CLASICA) || mapa_cubre_tablas(m,33,FIN_CLASICA)) return 1;
    m[2].base++; m[2].longitud--;
    if (mapa_cubre_tablas(m,4,FIN_CLASICA)) return 2; /* Hueco de un byte. */
    m[2].base--; m[2].longitud++;
    m[3].longitud=1;
    if (mapa_cubre_tablas(m,4,FIN_CLASICA)) return 3; /* Reserva de un byte prevalece. */
    m[3]=(struct nxk_region_ram){0x301000,4096,2};
    if (!mapa_cubre_tablas(m,4,FIN_CLASICA)) return 4; /* Reserva fuera del limite. */
    m[3]=(struct nxk_region_ram){UINT64_MAX,1,1};
    if (mapa_cubre_tablas(m,4,FIN_CLASICA)) return 5;
    m[3]=(struct nxk_region_ram){0x200000,0x101000,1};
    if (!mapa_cubre_tablas(m,4,FIN_CLASICA)) return 6; /* Solapamiento util completo. */
    /* Una reserva externa a PAE puede estar dentro del mapa clásico. */
    m[3]=(struct nxk_region_ram){FIN_PAE,1,2};
    if (!mapa_cubre_tablas(m,4,FIN_PAE) || mapa_cubre_tablas(m,4,FIN_CLASICA)) return 11;
    --m[3].base;
    if (mapa_cubre_tablas(m,4,FIN_PAE)) return 12;
    m[0]=(struct nxk_region_ram){NXK_RAIZ_KERNEL,FIN_PAE-NXK_RAIZ_KERNEL,1};
    if (!mapa_cubre_tablas(m,1,FIN_PAE) || mapa_cubre_tablas(m,1,FIN_CLASICA)) return 13;
    --m[0].longitud;
    if (mapa_cubre_tablas(m,1,FIN_PAE)) return 14;
    if (!activa) return 7;
    if (nxk_paginacion_diagnostico()) return 15;
    /* Desajustar solo el registro auxiliar sin tocar las protecciones reales. */
    protegidas[0]^=1u;
    int fallo=nxk_paginacion_diagnostico();
    protegidas[0]^=1u;
    if (fallo!=-4 || nxk_paginacion_diagnostico()) return 16;
    if (pae_nx) {
        uint32_t bajo,alto,cr4;
        __asm__ volatile("mov %%cr4,%0":"=r"(cr4));
        __asm__ volatile("rdmsr":"=a"(bajo),"=d"(alto):"c"(0xc0000080u));
        if (!(cr4&0x20u) || !(bajo&0x800u) ||
            !(nxk_paginacion_entrada(NXK_RAIZ_KERNEL,0x800000u)&NXK_PAGINA_NX) ||
            (nxk_paginacion_entrada(NXK_RAIZ_KERNEL,0x10000u)&NXK_PAGINA_NX)) return 10;
    }
    uint32_t antes=huella_tablas(), g=guardas, cr3, cr0;
    __asm__ volatile("mov %%cr3,%0":"=r"(cr3));
    __asm__ volatile("mov %%cr0,%0":"=r"(cr0));
    if (nxk_paginacion_iniciar()!=-2 || guardas!=g || huella_tablas()!=antes) return 8;
    uint32_t despues3,despues0;
    __asm__ volatile("mov %%cr3,%0":"=r"(despues3));
    __asm__ volatile("mov %%cr0,%0":"=r"(despues0));
    return cr3!=despues3 || cr0!=despues0 ? 9 : 0;
}
#endif

#else
#include "excepciones64.h"
/* Modo largo. Las dos entradas de arranque construyen sus propias raíces.
 * BIOS usa 0x1000 y UEFI 0x6000. Conservar las ventanas de vídeo UEFI. */
extern unsigned char __sololectura_fin[];
#include "smp64.h"
static uint32_t fisica_apic;
static uint64_t nx64;
uintptr_t nxk_base_ap;
static unsigned numero_ap,sellada_ap;
static uint64_t entrada_pila(unsigned i) {
    unsigned n=i/27, j=i%27;
    uintptr_t a=nxk_base_ap+i*4096;
    if (n<numero_ap) {
        if (j>=1 && j<=22 && (j-1)%3==0) return 0;
        if (!j && (__atomic_load_n(&sellada_ap,__ATOMIC_ACQUIRE)&(1u<<n))) return a|1u|nx64;
    }
    return a|3u|nx64;
}
static uintptr_t raiz64;
uintptr_t nxk_tope_guarda64;
static uintptr_t control64(void) {
    uintptr_t cr3;
    __asm__ volatile("mov %%cr3,%0":"=r"(cr3));
    return cr3;
}
static uint64_t entrada64(uintptr_t tabla,unsigned i) {
    return ((const volatile uint64_t *)tabla)[i]&~UINT64_C(0x60);
}
static int jerarquia64(uintptr_t raiz) {
    return (raiz==0x1000 || raiz==0x6000) &&
        entrada64(raiz,0)==raiz+0x1003 && entrada64(raiz+4096,0)==raiz+0x2003;
}
/* Guardas permanentes en el heap lineal, reutilizadas por cada ranura de
 * tarea. Solo el BSP escribe estas marcas, nunca el manejador de IRQ. */
static uint64_t marcas_heap[2];
static unsigned guardas_heap;
static int guarda64(uintptr_t a) {
    if (a>=0x100000 && a<0x180000 && !(a&4095u)) {
        unsigned n=(a-0x100000u)>>12;
        return (marcas_heap[n/64]>>(n%64))&1u;
    }
    uintptr_t desplazamiento=a-(uintptr_t)nxk_ist64;
    return a+4096==nxk_tope_guarda64 || (desplazamiento<sizeof(nxk_ist64) &&
                                 !(desplazamiento%NXK_IST_BYTES));
}
static uint64_t hoja64(unsigned i) {
    uintptr_t a=i*4096u;
    if (!a || guarda64(a)) return 0;
    if (a==(uintptr_t)&nxk_tablas64) return a|1u|nx64;
    if (a>=0x10000 && a<(uintptr_t)__sololectura_fin) return a|1u;
    /* NXE1 carga código y datos juntos en 128 KiB. */
    return a|3u|((a>=0x180000 && a<0x1a0000) ? 0 : nx64);
}
/* Los directorios adicionales ocupan páginas de la reserva 1..2 MiB.
 * Evitar escribir sobre las tablas de la transición UEFI. */
_Static_assert(NXK_DESPACHOS_AP+4096<=0x200000u,"Despachos fuera de la reserva baja");
_Static_assert(NXK_MAPAS_FIN<=0x800000u,"Mapas sobre las páginas asignables");
_Static_assert(NXK_PD_BANCOS+(NXK_BANCO_APIC-2)*4096u<=NXK_DESPACHOS_AP,
               "Los directorios solapan las copias de despacho");
static uintptr_t directorio64(uintptr_t raiz,unsigned banco) {
    if (!banco) return raiz+8192;
    /* El directorio de GOP (banco 3) sigue en su dirección de arranque. */
    return NXK_PD_BANCOS+(banco<3 ? banco-1 : banco-2)*4096u;
}
static int ampliar64(uintptr_t raiz) {
    volatile uint64_t *pdpt=(void *)(raiz+4096);
    for (unsigned b=1;b<NXK_BANCO_APIC;++b) {
        if (b==3) continue; /* Conservar el vídeo de la transición UEFI. */
        uintptr_t anterior=0x8000u+b*4096u;
        uint64_t entrada=entrada64(raiz+4096,b);
        if (entrada && (b>=4 || raiz!=0x6000 || entrada!=(anterior|3u))) return -1;
        uint64_t *pd=(void *)directorio64(raiz,b);
        for (unsigned j=0;j<512;++j) {
            uint64_t base=((uint64_t)b<<30)|((uint64_t)j<<21);
            uint64_t vieja=entrada ? entrada64(anterior,j) : 0;
            if (vieja && (vieja&~UINT64_C(0x18))!=(base|0x83u)) return -1;
            /* Mantener los atributos de caché del framebuffer GOP. */
            pd[j]=nx64|base|0x83u|(vieja&0x18u);
        }
        pdpt[b]=(uintptr_t)pd|3u;
    }
    return 0;
}
static uintptr_t tabla64(uintptr_t raiz) { return raiz==0x1000 ? 0x4000 : 0xc000; }
/* PDPT[NXK_BANCO_APIC] da una sola página de MMIO sin caché y solo supervisor.
 * Se instala una vez, antes de arrancar el AP o publicar trabajos. */
int nxk_mapear_apic64(uint32_t base,unsigned numero) {
    if (!nx64 || fisica_apic || base!=0xfee00000u || nxk_paginacion_diagnostico()) return -1;
    uint64_t *pdpt=(void *)(raiz64+4096),*pd=(void *)NXK_PD_APIC,*pt=(void *)NXK_PT_APIC;
    if (pdpt[NXK_BANCO_APIC] || !numero || numero>=NXK_CPU_MAX) return -1;
    /* Dividir una sola hoja de 2 MiB. Las páginas restantes conservan
     * su identidad y siguen disponibles para el asignador. */
    nxk_base_ap=(uintptr_t)nxk_paginas_reservar_bloque(27*numero,512);
    if (!nxk_base_ap) return -1;
    numero_ap=numero;
    uint64_t *pilas=(void *)NXK_PT_PILAS;
    for (unsigned i=0;i<512;++i) pilas[i]=entrada_pila(i);
    uint64_t *dir=(void *)directorio64(raiz64,nxk_base_ap>>30);
    dir[(nxk_base_ap>>21)&511]=NXK_PT_PILAS|3u;
    memset(pd,0,4096); memset(pt,0,4096);
    pt[0]=base|0x1bu|nx64;
    pd[0]=NXK_PT_APIC|3u;
    pdpt[NXK_BANCO_APIC]=NXK_PD_APIC|3u;
    fisica_apic=base;
    __asm__ volatile("mov %0,%%cr3"::"r"(raiz64):"memory");
    return nxk_paginacion_diagnostico();
}
void nxk_sellar_ap64(unsigned cpu) {
    uint64_t *pt=(void *)NXK_PT_PILAS;
    pt[(cpu-1)*27]=NXK_TABLAS_AP(cpu)|1u|nx64;
    __asm__ volatile("invlpg (%0)"::"r"((uintptr_t)NXK_TABLAS_AP(cpu)):"memory");
    __atomic_fetch_or(&sellada_ap,1u<<(cpu-1),__ATOMIC_RELEASE);
}
int nxk_paginacion_iniciar(void) {
    if (raiz64) return -2;
    uintptr_t raiz=control64(),cr0;
    if (!jerarquia64(raiz) || entrada64(raiz+8192,0)!=0x83) return -1;
    volatile uint64_t *pd=(void *)(raiz+8192),*pt=(void *)tabla64(raiz);
    for (unsigned i=1;i<512;++i) {
        uint64_t e=entrada64(raiz+8192,i);
        if (e && (e&~UINT64_C(0x18))!=((i<<21)|0x83u)) return -1;
    }
    uint32_t a,b,c,d;
    __asm__ volatile("cpuid":"=a"(a),"=b"(b),"=c"(c),"=d"(d):"a"(0x80000001u));
    if (d&(1u<<20)) {
        __asm__ volatile("rdmsr":"=a"(a),"=d"(d):"c"(0xc0000080u));
        __asm__ volatile("wrmsr"::"a"(a|0x800u),"d"(d),"c"(0xc0000080u):"memory");
        nx64=NXK_PAGINA_NX;
    }
    if (ampliar64(raiz)) return -1;
    uint32_t tope=raiz==0x6000 ? *(volatile uint32_t *)0x5008 : 0x90000;
    if (tope!=0x90000 && tope!=0x80000) return -1;
    nxk_tope_guarda64=tope-0xf000;
    for (unsigned i=0;i<512;++i) pt[i]=hoja64(i);
    for (unsigned i=1;i<512;++i)
        pd[i]=nx64|(i<<21)|0x83u|(pd[i]&0x18u);
    pd[0]=(uintptr_t)pt|3u;
    __asm__ volatile("mov %0,%%cr3"::"r"(raiz):"memory");
    __asm__ volatile("mov %%cr0,%0":"=r"(cr0));
    __asm__ volatile("mov %0,%%cr0"::"r"(cr0|0x10000u):"memory");
    raiz64=raiz;
    return 0;
}
int nxk_paginacion_diagnostico(void) {
    uintptr_t cr0;
    __asm__ volatile("mov %%cr0,%0":"=r"(cr0));
    if (!raiz64 || control64()!=raiz64 || !(cr0&0x10000u)) return -1;
    uintptr_t tabla=tabla64(raiz64);
    if (!jerarquia64(raiz64) || entrada64(raiz64+8192,0)!=(tabla|3u)) return -2;
    if (((const volatile uint64_t *)tabla)[0]) return -3;
    if (!fisica_apic && entrada64(raiz64+4096,NXK_BANCO_APIC)) return -5;
    if (fisica_apic) {
        if (entrada64(raiz64+4096,NXK_BANCO_APIC)!=(NXK_PD_APIC|3u) ||
            entrada64(NXK_PD_APIC,0)!=(NXK_PT_APIC|3u) ||
            entrada64(NXK_PT_APIC,0)!=(fisica_apic|0x1bu|nx64)) return -5;
        for (unsigned i=1;i<512;++i)
            if (entrada64(NXK_PD_APIC,i) || entrada64(NXK_PT_APIC,i)) return -5;
    }
    unsigned cantidad=0;
    for (uintptr_t a=0x100000u;a<0x180000u;a+=4096u) {
        if (!guarda64(a)) continue;
        if (a+4096u>0x100000u+nxk_heap_used()) return -4;
        ++cantidad;
    }
    if (cantidad!=guardas_heap) return -4;
    for (unsigned i=1;i<512;++i)
        if (entrada64(tabla,i)!=hoja64(i)) return -3;
    for (unsigned b=0;b<NXK_BANCO_APIC;++b) {
        if (b==3) continue;
        uintptr_t dir=directorio64(raiz64,b);
        if (entrada64(raiz64+4096,b)!=(dir|3u)) return -7;
        for (unsigned i=!b;i<512;++i) {
            uintptr_t a=((uintptr_t)b<<30)|((uintptr_t)i<<21);
            uint64_t e=entrada64(dir,i);
            if (a==nxk_base_ap) {
                if (e!=(NXK_PT_PILAS|3u)) return -6;
                for (unsigned j=0;j<512;++j)
                    if (entrada64(NXK_PT_PILAS,j)!=entrada_pila(j)) return -6;
            } else if ((e&~UINT64_C(0x18))!=(nx64|a|0x83u)) return -3;
        }
    }
    return 0;
}
int nxk_paginacion_nx(void) { return nx64!=0; }
uint32_t nxk_paginacion_guardas(void) {
    return raiz64 ? NXK_IST_CANTIDAD+1+guardas_heap+numero_ap*(NXK_IST_CANTIDAD+1) : 0;
}
int nxk_paginacion_guarda(void *p) {
    uintptr_t a=(uintptr_t)p;
    if (a<0x100000u || a>=0x180000u || (a&4095u) ||
        a+4096u>0x100000u+nxk_heap_used() || !raiz64 || control64()!=raiz64) return -1;
    uintptr_t tabla=tabla64(raiz64);
    if (!jerarquia64(raiz64) || entrada64(raiz64+8192,0)!=(tabla|3u) ||
        entrada64(tabla,a>>12)!=hoja64(a>>12)) return -1;
    if (guarda64(a)) return 0;
    unsigned n=(a-0x100000u)>>12;
    marcas_heap[n/64]|=UINT64_C(1)<<(n%64);
    ++guardas_heap;
    ((volatile uint64_t *)tabla)[a>>12]=0;
    __asm__ volatile("invlpg (%0)"::"r"(a):"memory");
    return 0;
}
int nxk_paginacion_es_guarda(void *p) {
    uintptr_t a=(uintptr_t)p;
    return raiz64 && guarda64(a) && !entrada64(tabla64(raiz64),a>>12);
}
#endif
