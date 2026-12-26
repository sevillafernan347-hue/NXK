/* Persistencia original NXPD1: snapshot doble con cabecera de commit al final.
 * Puente C. FNV detecta corrupcion accidental, no es autenticacion.
 * No se escribe el disco de arranque ni se formatea desde el kernel. */
#include "persistencia.h"
#include "archivos.h"
#include "ata.h"
#include "tareas.h"
#if defined(__i386__) || defined(NXK_PERSISTENCIA_PRUEBA_HOST)
static unsigned char datos[2][4096];
static struct nxk_archivo_imagen imagen[8];
static uint32_t generaciones[2];
static int validos[2];
/* Una cabecera emitida puede llegar al medio aunque ATA indique un error.
 * Conservamos las identidades de ambas instantáneas mientras lo resolvemos. */
static struct {
    uint32_t anterior,huella_anterior,nueva,huella_nueva;
    unsigned banco, reparacion;
} pendiente;
static uint32_t u32(const unsigned char *p) { return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24; }
static void poner(unsigned char *p,uint32_t n) { for (unsigned i=0;i<4;++i) p[i]=(unsigned char)(n>>(i*8)); }
static uint32_t huella(const unsigned char *p,unsigned n) { uint32_t h=2166136261u; while(n--) h=(h^*p++)*16777619u; return h; }
static int cero(const unsigned char *p,unsigned n) { while(n--) if (*p++) return 0; return 1; }
/* Las cadenas de la consola terminan en NUL sin relleno obligatorio. */
static unsigned longitud_nombre(const unsigned char *p) {
    if (!p) return 0;
    for (unsigned j=0;j<24;++j) {
        unsigned c=p[j];
        if (!c) return j;
        if (!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='.'||c=='_'||c=='-')) return 0;
    }
    return 0;
}
static int nombre(const unsigned char *p) {
    unsigned n=longitud_nombre(p);
    return n && cero(p+n,24-n);
}
/* Retorna cantidad o -1. Exige formato canonico antes de importar RAM. */
static int validar_datos(unsigned banco) {
    unsigned n=0;
    for (unsigned i=0;i<8;++i) {
        const unsigned char *p=datos[banco]+512*i;
        if (!p[0]) { if (!cero(p,512)) return -1; continue; }
        uint32_t longitud=u32(p+24);
        if (!nombre(p) || longitud>256 || !cero(p+28,4) || !cero(p+32+longitud,480-longitud)) return -1;
        for (unsigned j=0;j<i;++j)
            if (nxk_equal((const char *)p,(const char *)datos[banco]+512*j)) return -1;
        ++n;
    }
    return (int)n;
}
/* Solo en el primer guardado. La marca ocupa el sector de cabecera A
 * hasta que se publica NXPS. Nunca es una instantánea importable. */
enum { INICIO=0xa5 };
static void cabecera(unsigned char *h,uint32_t gen,unsigned n,uint32_t suma) {
    memset(h,0,512);
    poner(h,0x5350584e); poner(h+4,1); poner(h+8,gen); poner(h+12,n);
    poner(h+16,suma); poner(h+508,huella(h,508));
}
static int inicio_interrumpido(const unsigned char *h) {
    unsigned i=0;
    while (i<512 && h[i]==INICIO) ++i;
    if (i==512) return 1;
    /* Marca cortada antes de que se escriban datos. */
    if (i && cero(h+i,512-i) && cero(datos[0],4096)) return 1;
    /* Una cabecera parcialmente publicada debe coincidir con los datos
     * ya sincronizados. Exigir marca en la zona reservada, no solo CRC. */
    unsigned fin=512;
    while (fin && h[fin-1]==INICIO) --fin;
    if (!fin || fin>507) return 0;
    int n=validar_datos(0);
    if (n<0) return 0;
    unsigned char esperado[512];
    cabecera(esperado,1,(unsigned)n,huella(datos[0],4096));
    for (;i<fin;++i) if (h[i]!=esperado[i]) return 0;
    return 1;
}
/* Lee siempre ambos bancos; un error de E/S no equivale a banco invalido.
 * -1 disco, -2 formato, -3 sin copia valida/ambiguo, -4 E/S. */
static int inspeccionar_estado(int *actual,struct nxk_estado_persistencia *salida) {
    struct nxk_ata_info info; unsigned char h[512];
    if (nxk_ata_identificar(1,&info)) return -1;
    if (info.sectores!=19) return -2;
    if (nxk_ata_leer_sector(1,0,h)) return -4;
    if (u32(h)!=0x4450584eu || u32(h+4)!=0x31303030u || u32(h+8)!=1 ||
        u32(h+12)!=19 || u32(h+16)!=8 || u32(h+20)!=512 ||
        !cero(h+24,484) || u32(h+508)!=huella(h,508)) return -2;
    int vacios=0, inicio=0;
    for (unsigned b=0;b<2;++b) {
        validos[b]=0; generaciones[b]=0;
        if (nxk_ata_leer_sector(1,1+9*b,h)) return -4;
        for (unsigned i=0;i<8;++i)
            if (nxk_ata_leer_sector(1,2+9*b+i,datos[b]+512*i)) return -4;
        if (cero(h,512) && cero(datos[b],4096)) { ++vacios; continue; }
        if (!b && inicio_interrumpido(h)) { inicio=1; continue; }
        int n=validar_datos(b);
        if (u32(h)!=0x5350584eu || u32(h+4)!=1 || !u32(h+8) || n<0 || u32(h+12)!=(uint32_t)n ||
            u32(h+16)!=huella(datos[b],4096) || !cero(h+20,488) || u32(h+508)!=huella(h,508)) continue;
        validos[b]=1; generaciones[b]=u32(h+8);
    }
    *actual=-1;
    if (validos[0] && validos[1] && generaciones[0]==generaciones[1]) return -3;
    if (validos[0]) *actual=0;
    if (validos[1] && (*actual<0 || generaciones[1]>generaciones[0])) *actual=1;
    /* La única excepción al rechazo de medios ambiguos exige B vacío. */
    if (*actual<0 && vacios!=2 && !(inicio && vacios==1)) return -3;
    if (salida) {
        struct nxk_estado_persistencia estado={0};
        if (*actual>=0) {
            estado.actual=generaciones[*actual];
            estado.anterior=generaciones[1-*actual];
            estado.banco_danado=!estado.anterior && !vacios;
        } else estado.inicio_interrumpido=inicio;
        *salida=estado;
    }
    return 0;
}
static int inspeccionar(int *actual) {
    return inspeccionar_estado(actual,0);
}
int nxk_persistencia_consultar(struct nxk_estado_persistencia *salida) {
    if (!salida) return -1;
    if (nxk_tarea_actual()) return -7;
    if (pendiente.nueva) return NXK_PERSISTENCIA_INCIERTA;
    int actual;
    return inspeccionar_estado(&actual,salida);
}
/* El orden de los huecos en RAM no cambia el contenido de un archivo.
 * Contar por nombre y comparar también bytes posteriores a un NUL. */
int nxk_persistencia_comparar(struct nxk_diferencias *salida) {
    if (!salida) return -1;
    if (nxk_tarea_actual()) return -7;
    if (pendiente.nueva) return NXK_PERSISTENCIA_INCIERTA;
    int actual,r=inspeccionar(&actual); if (r) return r;
    if (actual<0) return 1;
    if (nxk_archivos_exportar(imagen)) return -6;
    struct nxk_diferencias d={0};
    unsigned vistos=0;
    for (unsigned i=0;i<8;++i) {
        const struct nxk_archivo_imagen *a=&imagen[i];
        if (!a->nombre[0]) continue;
        unsigned j=0;
        for (;j<8;++j) {
            const unsigned char *p=datos[actual]+512*j;
            if (!nxk_equal(a->nombre,(const char *)p)) continue;
            vistos|=1u<<j;
            if (a->longitud!=u32(p+24)) ++d.modificados;
            else for (unsigned k=0;k<a->longitud;++k)
                if (a->datos[k]!=p[32+k]) { ++d.modificados; break; }
            break;
        }
        if (j==8) ++d.nuevos;
    }
    for (unsigned i=0;i<8;++i)
        if (datos[actual][512*i] && !(vistos&(1u<<i))) ++d.ausentes;
    *salida=d;
    return 0;
}
static int resultado_confirmacion(int actual) {
    if (actual>=0) {
        uint32_t h=huella(datos[actual],4096);
        if ((unsigned)actual==pendiente.banco && generaciones[actual]==pendiente.nueva &&
            h==pendiente.huella_nueva) return 0;
        if ((unsigned)actual!=pendiente.banco && generaciones[actual]==pendiente.anterior &&
            h==pendiente.huella_anterior) return NXK_PERSISTENCIA_ANTERIOR;
    } else if (!pendiente.anterior) {
        return NXK_PERSISTENCIA_ANTERIOR;
    }
    return NXK_PERSISTENCIA_INCIERTA;
}
/* La confirmación de la réplica no basta si se perdió el origen. */
static int completar(int resultado) {
    if (resultado<0) return resultado;
    pendiente.nueva=0;
    if (!resultado && pendiente.reparacion) {
        if (generaciones[1-pendiente.banco]!=pendiente.anterior) return -9;
        for (unsigned i=0;i<4096;++i)
            if (datos[0][i]!=datos[1][i]) return -9;
    }
    return resultado;
}
int nxk_persistencia_resolver(void) {
    if (nxk_tarea_actual()) return -7;
    if (!pendiente.nueva) return NXK_PERSISTENCIA_SIN_PENDIENTE;
    int actual;
    if (inspeccionar(&actual) || resultado_confirmacion(actual)<0)
        return NXK_PERSISTENCIA_INCIERTA;
    /* Una lectura puede devolver bytes de la caché. Exigir una nueva
     * barrera antes de atribuir durabilidad a la instantánea observada. */
    if (nxk_ata_sincronizar(1) || inspeccionar(&actual)) return NXK_PERSISTENCIA_INCIERTA;
    return completar(resultado_confirmacion(actual));
}
static int guardar(int reparar) {
    if (nxk_tarea_actual()) return -7;
    if (pendiente.nueva) return NXK_PERSISTENCIA_INCIERTA;
    int actual,r=inspeccionar(&actual); if (r) return r;
    uint32_t gen=actual<0 ? 0 : generaciones[actual];
    if (gen==UINT32_MAX) return -5; /* No volver a una generacion vieja. */
    unsigned banco=actual<0 ? 0 : 1u-(unsigned)actual;
    if (reparar) {
        if (actual<0) return 1;
        if (validos[banco]) return 2;
        memcpy(datos[banco],datos[actual],4096);
    } else {
        if (nxk_archivos_exportar(imagen)) return -6;
        memset(datos[banco],0,4096);
        for (unsigned i=0;i<8;++i) {
            unsigned char *p=datos[banco]+i*512;
            if (!imagen[i].nombre[0]) continue;
            memcpy(p,imagen[i].nombre,24); poner(p+24,imagen[i].longitud);
            memcpy(p+32,imagen[i].datos,256);
        }
    }
    int cantidad=validar_datos(banco);
    if (cantidad<0) return -6;
    unsigned n=(unsigned)cantidad;
    unsigned char h[512];
    if (actual<0) {
        /* Antes de tocar los datos, exigir marca durable y relectura exacta.
         * Repetir la barrera al reintentar tras un fallo de caché. */
        memset(h,INICIO,512);
        if (nxk_ata_escribir_sector(1,1,h) || nxk_ata_sincronizar(1) ||
            nxk_ata_leer_sector(1,1,h)) return -4;
        for (unsigned j=0;j<512;++j) if (h[j]!=INICIO) return -4;
    } else if (!validos[banco]) {
        /* Una cabecera huérfana podría volver a ser válida al restaurar
         * los datos, incluso con una generación mayor. Anularla primero.
         * Repetir la barrera aunque la caché muestre ceros al reintentar. */
        memset(h,0,512);
        if (nxk_ata_escribir_sector(1,1+9*banco,h) || nxk_ata_sincronizar(1) ||
            nxk_ata_leer_sector(1,1+9*banco,h) || !cero(h,512)) return -4;
    }
    /* Escribir solo el banco inactivo. La cabecera anterior sigue intacta. */
    for (unsigned i=0;i<8;++i)
        if (nxk_ata_escribir_sector(1,2+9*banco+i,datos[banco]+i*512)) return -4;
    if (nxk_ata_sincronizar(1)) return -4;
    /* Una escritura aceptada puede devolver datos distintos. Comprobar
     * cada sector antes de emitir la cabecera, reutilizando su búfer.
     * La relectura no sustituye a ninguna de las dos barreras de disco. */
    for (unsigned i=0;i<8;++i) {
        if (nxk_ata_leer_sector(1,2+9*banco+i,h)) return -4;
        for (unsigned j=0;j<512;++j)
            if (h[j]!=datos[banco][512*i+j]) return -4;
    }
    pendiente.anterior=gen;
    pendiente.huella_anterior=actual<0 ? 0 : huella(datos[actual],4096);
    pendiente.nueva=gen+1;
    pendiente.huella_nueva=huella(datos[banco],4096);
    pendiente.banco=banco;
    pendiente.reparacion=(unsigned)reparar;
    cabecera(h,gen+1,n,pendiente.huella_nueva);
    if (nxk_ata_escribir_sector(1,1+9*banco,h) || nxk_ata_sincronizar(1))
        return NXK_PERSISTENCIA_INCIERTA;
    int comprobado;
    if (inspeccionar(&comprobado) || resultado_confirmacion(comprobado))
        return NXK_PERSISTENCIA_INCIERTA;
    return completar(0);
}
int nxk_persistencia_guardar(void) { return guardar(0); }
int nxk_persistencia_reparar(void) { return guardar(1); }
static int seleccionar(int anterior,int *banco) {
    if (anterior!=0 && anterior!=1) return NXK_ARGUMENTO_INVALIDO;
    if (nxk_tarea_actual()) return -7;
    if (pendiente.nueva) return NXK_PERSISTENCIA_INCIERTA;
    int actual,r=inspeccionar(&actual); if (r) return r;
    if (actual<0 || (anterior && !validos[1-actual])) return NXK_SIN_COPIA;
    *banco=anterior ? 1-actual : actual;
    return 0;
}
int nxk_persistencia_listar(int anterior,struct nxk_catalogo_persistencia *salida) {
    if (!salida) return NXK_ARGUMENTO_INVALIDO;
    int banco,r=seleccionar(anterior,&banco);
    if (r) return r;
    /* Ambos bancos ya se leyeron. No publicar un listado parcial por fallo ATA. */
    memset(salida,0,sizeof(*salida));
    salida->generacion=generaciones[banco];
    for (unsigned i=0;i<8;++i) {
        const unsigned char *p=datos[banco]+512*i;
        if (!p[0]) continue;
        unsigned j=salida->cantidad++;
        memcpy(salida->archivos[j].nombre,p,24);
        salida->archivos[j].longitud=u32(p+24);
    }
    return 0;
}
int nxk_persistencia_recuperar(int anterior,const char *origen,const char *destino) {
    unsigned n=longitud_nombre((const unsigned char *)destino);
    if (!n || !longitud_nombre((const unsigned char *)origen)) return NXK_ARGUMENTO_INVALIDO;
    int banco,r=seleccionar(anterior,&banco);
    if (r) return r;
    const unsigned char *registro=0;
    for (unsigned i=0;i<8;++i) {
        const unsigned char *p=datos[banco]+512*i;
        if (nxk_equal(origen,(const char *)p)) { registro=p; break; }
    }
    if (!registro) return NXK_SIN_ARCHIVO;
    /* Preparar en el búfer existente. Buscar colisiones incluso después del
     * primer hueco y publicar una sola vez con la validación de RAMFS. */
    if (nxk_archivos_exportar(imagen)) return -6;
    struct nxk_archivo_imagen *libre=0;
    for (unsigned i=0;i<8;++i) {
        if (nxk_equal(destino,imagen[i].nombre)) return NXK_DESTINO_OCUPADO;
        if (!libre && !imagen[i].nombre[0]) libre=&imagen[i];
    }
    if (!libre) return NXK_RAM_LLENA;
    memset(libre,0,sizeof(*libre));
    memcpy(libre->nombre,destino,n);
    libre->longitud=u32(registro+24);
    memcpy(libre->datos,registro+32,libre->longitud);
    return nxk_archivos_importar(imagen) ? -6 : 0;
}
static int cargar(int anterior) {
    int actual,r=seleccionar(anterior,&actual);
    if (r) return r;
    memset(imagen,0,sizeof(imagen));
    for (unsigned i=0;i<8;++i) {
        const unsigned char *p=datos[actual]+i*512;
        memcpy(imagen[i].nombre,p,24); imagen[i].longitud=u32(p+24);
        memcpy(imagen[i].datos,p+32,256);
    }
    return nxk_archivos_importar(imagen) ? -6 : 0;
}
int nxk_persistencia_cargar(void) { return cargar(0); }
int nxk_persistencia_cargar_anterior(void) { return cargar(1); }
#else
int nxk_persistencia_guardar(void) { return -64; }
int nxk_persistencia_cargar(void) { return -64; }
int nxk_persistencia_resolver(void) { return -64; }
#endif
