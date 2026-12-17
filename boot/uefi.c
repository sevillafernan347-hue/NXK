/* Puente UEFI IA32 y x64. Las firmas y posiciones son las de UEFI 2.10.
 * El kernel embebido es el mismo binario que se usa para el arranque BIOS. */
#include <stdint.h>
#include <stddef.h>
#include "crc32_uefi.h"
#if defined(__x86_64__)
#include "../lib/arranque_gop.h"
#endif
typedef __CHAR16_TYPE__ char16_t;
typedef uintptr_t estado;
#define ERROR_EFI (UINTPTR_MAX/2+1)
#define EXITO 0u
#define PARAMETRO (ERROR_EFI|2u)
#define INCOMPATIBLE (ERROR_EFI|3u)
#define INVALIDO (ERROR_EFI|33u)
struct cabecera { uint64_t firma; uint32_t revision,tamano,crc,reservado; };
struct consola { void *reiniciar; estado (*escribir)(void *,const char16_t *); };
struct servicios {
    struct cabecera h;
    void *tpl[2];
    estado (*reservar)(unsigned,unsigned,size_t,uint64_t *);
    estado (*liberar)(uint64_t,size_t);
    estado (*mapa)(size_t *,void *,size_t *,size_t *,uint32_t *);
    void *intermedios[21]; /* AllocatePool .. UnloadImage */
    estado (*salir)(void *,size_t);
#if defined(__x86_64__)
    void *posteriores[10]; /* GetNextMonotonicCount .. LocateHandleBuffer */
    estado (*localizar)(const void *,void *,void **);
#endif
};
struct sistema {
    struct cabecera h;
    void *fabricante; uint32_t revision;
    void *entrada_handle,*entrada,*salida_handle;
    struct consola *salida;
    void *error_handle,*error,*runtime;
    struct servicios *boot;
};
struct descriptor {
    uint32_t tipo,relleno;
    uint64_t base,virtual,paginas,atributos;
};
_Static_assert(offsetof(struct servicios,salir)==24+26*sizeof(void *),"ABI ExitBootServices");
_Static_assert(offsetof(struct sistema,boot)==(sizeof(void *)==8 ? 96 : 60),"ABI SystemTable");
#if defined(__x86_64__)
_Static_assert(offsetof(struct servicios,localizar)==24+37*8,"ABI LocateProtocol");
#endif
struct region { uint64_t base,longitud; uint32_t tipo; } __attribute__((packed));
struct mapa_nxk { uint16_t cantidad,valido; uint8_t reservado[12]; struct region regiones[32]; };

extern const unsigned char carga_inicio[], carga_fin[];
extern const uint32_t carga_crc;
extern _Noreturn void entrar_nxk(void);
static unsigned char descriptores[65536] __attribute__((aligned(8)));
struct reserva { uint32_t base,paginas,tipo; };
/* Las direcciones proceden del enlace del kernel y de su mapa físico x86.
 * Reservar el código y los datos por separado del mapa y la pila. */
static const struct reserva fijas[]={
#if defined(__x86_64__)
    {0x5000,7,2},{0x10000,48,2},{0x80000,16,2},{0x100000,0x100,2}
#else
    {0x5000,1,2},{0x10000,48,2},{0x80000,16,2},{0x100000,0x700,2}
#endif
};
static void aviso(struct sistema *s,const char16_t *m) {
    if (s->salida) s->salida->escribir(s->salida,m);
}
static void aviso_direccion(struct sistema *s,uint32_t direccion) {
    static char16_t texto[]=u"00000000.\r\n";
    const char *digitos="0123456789abcdef";
    for (unsigned i=0;i<8;++i) texto[7-i]=digitos[(direccion>>(i*4))&15];
    aviso(s,texto);
}
#if defined(__i386__)
/* Solo se entrega RAM convencional. El área fija 1..8 MiB, reservada por
 * nosotros, debe figurar como RAM para que NXK valide sus tablas y mapas.
 * El asignador del kernel excluye los primeros 8 MiB por diseño. */
static int construir_mapa(size_t bytes,size_t paso,uint32_t version) {
    struct mapa_nxk *m=(void *)0x5000;
    m->valido=0;
    if (version!=1 || paso<sizeof(struct descriptor) || paso%8 || bytes>sizeof descriptores ||
        !bytes || bytes%paso) return 0;
    unsigned n=1;
    m->regiones[0]=(struct region){0x100000,0x700000,1};
    for (size_t pos=0;pos<bytes;pos+=paso) {
        const struct descriptor *d=(const void *)(descriptores+pos);
        if (d->tipo!=7 || d->atributos>>63 || d->base>=0x40000000u || !d->paginas) continue;
        if ((d->base&4095u) || d->paginas>(UINT64_MAX-d->base)/4096u) return 0;
        uint64_t fin=d->base+d->paginas*4096u;
        uint64_t inicio=d->base<0x800000u ? 0x800000u : d->base;
        if (fin>0x40000000u) fin=0x40000000u;
        if (fin<=inicio) continue;
        struct region *ultima=&m->regiones[n-1];
        if (ultima->base+ultima->longitud==inicio) ultima->longitud=fin-ultima->base;
        else {
            if (n==32) return 0;
            m->regiones[n++]=(struct region){inicio,fin-inicio,1};
        }
    }
    if (n==1 && m->regiones[0].longitud==0x700000) return 0;
    m->cantidad=(uint16_t)n;
    m->valido=1;
    return 1;
}

#else
extern const unsigned char fin_transicion[];
struct gop_informacion {
    uint32_t version,ancho,alto,formato,mascaras[4],paso;
};
struct gop_modo {
    uint32_t maximo,actual;
    const struct gop_informacion *info;
    size_t tamano;
    uint64_t base;
    size_t bytes;
};
struct protocolo_gop { void *operaciones[3]; const struct gop_modo *modo; };
struct guid { uint32_t a; uint16_t b,c; uint8_t d[8]; };
static void obtener_gop(const struct servicios *bs,volatile struct nxk_gop *g) {
    static const struct guid protocolo={
        0x9042a9de,0x23dc,0x4a38,{0x96,0xfb,0x7a,0xde,0xd0,0x80,0x51,0x6a}
    };
    void *interfaz=0;
    g->base=0;
    if (bs->localizar(&protocolo,0,&interfaz)!=EXITO || !interfaz) return;
    const struct gop_modo *m=((const struct protocolo_gop *)interfaz)->modo;
    if (!m || !m->info || m->actual>=m->maximo || m->tamano<sizeof(*m->info)) return;
    const struct gop_informacion *i=m->info;
    if (i->version!=0) return;
    g->bytes=m->bytes; g->ancho=i->ancho; g->alto=i->alto;
    g->paso=i->paso; g->formato=i->formato;
    g->base=m->base;
}
static void mapear_2m(uint64_t base,uint64_t flags) {
    volatile uint64_t *pdpt=(void *)0x7000;
    unsigned banco=(unsigned)(base>>30);
    uintptr_t dir=0x8000+banco*0x1000;
    pdpt[banco]=dir|3;
    volatile uint64_t *pde=(void *)dir;
    pde[(base>>21)&511]=base|0x83|flags;
}

static int preparar_tablas(const struct servicios *bs) {
    uintptr_t inicio=(uintptr_t)entrar_nxk, fin=(uintptr_t)fin_transicion;
    uintptr_t cr4;
    __asm__ volatile("mov %%cr4,%0":"=r"(cr4));
    if ((cr4&(1u<<12)) || fin<=inicio || fin>0x100000000ull) return 0;
    volatile uint64_t *pml4=(void *)0x6000;
    for (unsigned i=0;i<6*512;++i) pml4[i]=0;
    pml4[0]=0x7003;
    mapear_2m(0,0);
    /* La transición sigue ejecutándose en el PE durante el cambio de CR3. */
    mapear_2m(inicio&~0x1fffffull,0);
    mapear_2m((fin-1)&~0x1fffffull,0);
    struct nxk_gop *g=(void *)NXK_ARRANQUE_GOP;
    obtener_gop(bs,g);
    uint64_t bytes=nxk_gop_bytes_visibles(g);
    uint64_t primero=g->base&~0x1fffffull;
    uint64_t ultimo=bytes ? (g->base+bytes-1)&~0x1fffffull : 0;
    if (!bytes || (primero<=((fin-1)&~0x1fffffull) && ultimo>=(inicio&~0x1fffffull))) {
        g->base=0;
        return 1;
    }
    /* El framebuffer es E/S. Marcar PCD/PWT en las páginas de su ventana. */
    for (uint64_t base=primero;base<=ultimo;base+=0x200000) mapear_2m(base,0x18);
    return 1;
}
#endif

estado efi_main(void *imagen,struct sistema *s) {
    uintptr_t longitud=(uintptr_t)carga_fin-(uintptr_t)carga_inicio;
    if (!s || s->h.firma!=0x5453595320494249ULL || !s->boot) return INCOMPATIBLE;
#if defined(__x86_64__)
    const size_t maximo=57344;
#else
    const size_t maximo=122880;
#endif
    if (!longitud || longitud>maximo || nxk_crc32_uefi(carga_inicio,longitud)!=carga_crc) {
        aviso(s,u"NXK UEFI: kernel danado.\r\n");
        return INVALIDO;
    }
    struct servicios *bs=s->boot;
    unsigned tomadas=0;
    estado r;
    for (;tomadas<sizeof fijas/sizeof fijas[0];++tomadas) {
        uint64_t base=fijas[tomadas].base;
        r=bs->reservar(2,fijas[tomadas].tipo,fijas[tomadas].paginas,&base);
        if (r!=EXITO) {
            aviso(s,u"NXK UEFI: memoria fija no disponible en ");
            aviso_direccion(s,fijas[tomadas].base);
            goto liberar;
        }
    }
    uint64_t *gdt=(void *)0x5400;
    gdt[0]=0; gdt[1]=0x00cf9a000000ffffULL; gdt[2]=0x00cf92000000ffffULL;
#if defined(__x86_64__)
    gdt[1]=0x00af9a000000ffffULL;
    if (!preparar_tablas(bs)) {
        aviso(s,u"NXK UEFI x64: paginacion de firmware incompatible.\r\n");
        r=INCOMPATIBLE;
        goto liberar;
    }
    aviso(s,u"NXK UEFI x64: kernel verificado.\r\n");
#else
    aviso(s,u"NXK UEFI IA32: kernel verificado.\r\n");
#endif
    for (unsigned intento=0;intento<3;++intento) {
        size_t bytes=sizeof descriptores,clave=0,paso=0;
        uint32_t version=0;
        r=bs->mapa(&bytes,descriptores,&clave,&paso,&version);
#if defined(__i386__)
        if (r==EXITO && !construir_mapa(bytes,paso,version)) r=INCOMPATIBLE;
#endif
        if (r!=EXITO) {
            if (intento) break;
            aviso(s,u"NXK UEFI: mapa de memoria incompatible.\r\n");
            goto liberar;
        }
        r=bs->salir(imagen,clave);
        if (r==EXITO) entrar_nxk();
        if (r!=PARAMETRO) break;
    }
    /* Tras el primer intento de salida, el firmware puede estar parcialmente
     * detenido. Evitar volver a su consola o devolverle el control. */
    for (;;) __asm__ volatile("cli; hlt");
liberar:
    while (tomadas) {
        --tomadas;
        bs->liberar(fijas[tomadas].base,fijas[tomadas].paginas);
    }
    return r;
}
