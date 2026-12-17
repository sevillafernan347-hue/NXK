/* Puente UEFI IA32. Las firmas y posiciones son las de UEFI 2.10.
 * El kernel embebido es el mismo binario que se usa para el arranque BIOS. */
#include <stdint.h>
#include <stddef.h>
#include "crc32_uefi.h"
typedef __CHAR16_TYPE__ char16_t;
typedef uint32_t estado;
enum { EXITO=0, PARAMETRO=0x80000002u, INCOMPATIBLE=0x80000003u, INVALIDO=0x80000021u };
struct cabecera { uint64_t firma; uint32_t revision,tamano,crc,reservado; };
struct consola { void *reiniciar; estado (*escribir)(void *,const char16_t *); };
struct servicios {
    struct cabecera h;
    void *tpl[2];
    estado (*reservar)(unsigned,unsigned,unsigned,uint64_t *);
    estado (*liberar)(uint64_t,unsigned);
    estado (*mapa)(size_t *,void *,size_t *,size_t *,uint32_t *);
    void *intermedios[21]; /* AllocatePool .. UnloadImage */
    estado (*salir)(void *,size_t);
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
_Static_assert(offsetof(struct servicios,salir)==24+26*4,"ABI ExitBootServices IA32");
_Static_assert(offsetof(struct sistema,boot)==60,"ABI SystemTable IA32");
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
    {0x5000,1,2},{0x10000,48,2},{0x80000,16,2},{0x100000,0x700,2}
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

estado efi_main(void *imagen,struct sistema *s) {
    uintptr_t longitud=(uintptr_t)carga_fin-(uintptr_t)carga_inicio;
    if (!s || s->h.firma!=0x5453595320494249ULL || !s->boot) return INCOMPATIBLE;
    if (!longitud || longitud>122880 || nxk_crc32_uefi(carga_inicio,longitud)!=carga_crc) {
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
    aviso(s,u"NXK UEFI IA32: kernel verificado.\r\n");
    for (unsigned intento=0;intento<3;++intento) {
        size_t bytes=sizeof descriptores,clave=0,paso=0;
        uint32_t version=0;
        r=bs->mapa(&bytes,descriptores,&clave,&paso,&version);
        if (r==EXITO && !construir_mapa(bytes,paso,version)) r=INCOMPATIBLE;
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
