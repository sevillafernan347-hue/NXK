/* Volumenes NXFS1/NXFS2 y catalogos dobles NXFC1 de solo lectura.
 * FNV detecta corrupcion accidental; no autentica archivos ni firma codigo. */
#include "volumen.h"
#include "ata.h"
#define FNV_INICIO 2166136261u
#define NXFS1 1u
#define NXFS2 2u
#define TAMANO_TRAMO 4096u
struct entrada { char nombre[24]; uint32_t longitud,lba,huella,version; };
static struct entrada archivos[8];
static unsigned cantidad;
static int montado;
static unsigned char *temporal;
/* El mismo buffer es una copia verificada solo para el siguiente tramo.
 * Este estado nunca reemplaza la validacion del nombre/rango del llamador. */
static const struct entrada *serie;
static uint32_t siguiente,revision_serie,serie_inicio,serie_fin;
static int serie_extensa;
static const struct entrada *tabla_verificada;
static uint32_t revision_tabla;
#if defined(__i386__) || defined(NXK_VOLUMEN_PRUEBA_HOST)
static uint32_t generacion_montada;
static struct nxk_volumen_catalogo catalogo;
static struct {
    struct nxk_volumen_tarea progreso;
    uint32_t lba,esperada,huella,revision,version,fase,tabla_avance,
             tabla_huella,sector_indice,huella_sector,tabla_lba_cache;
    const struct entrada *archivo;
    int tabla_cache_valida;
    unsigned char sector_datos[512],sector_tabla[512];
} tarea;
/* Una reserva adicional reutilizable. La ruta sincrona conserva su copia. */
static struct {
    uint32_t id,lba,revision,avance,huella,siguiente,version,fase,
             tabla_avance,tabla_huella,tabla_lba_cache,posicion,cantidad,
             primer_sector,sectores_solicitados,sector_actual,ultimo_sector_verificado;
    const struct entrada *archivo;
    int tabla_cache_valida,solicitud_activa;
    unsigned char sector_tabla[512],sector_datos[2][512];
    unsigned char *datos;
} lector;
#endif
static uint32_t u32(const unsigned char *p) { return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24; }
static uint32_t acumular_huella(uint32_t h,const unsigned char *p,size_t n) {
    while (n--) h=(h^*p++)*16777619u;
    return h;
}
static uint32_t huella(const unsigned char *p,size_t n) {
    return acumular_huella(FNV_INICIO,p,n);
}
static int todo_cero(const unsigned char *p,size_t n) {
    while (n--) if (*p++) return 0;
    return 1;
}
static uint32_t sectores_archivo(uint32_t longitud) {
    return longitud/512u + (longitud%512u!=0);
}
static uint32_t sectores_datos(const struct entrada *a) {
    uint32_t n=sectores_archivo(a->longitud);
    return n ? n : 1;
}
static uint32_t bytes_tabla(const struct entrada *a) {
    return a->version==NXFS2 ? sectores_archivo(a->longitud)*4u : 0;
}
static uint32_t sectores_tabla(const struct entrada *a) {
    uint32_t n=bytes_tabla(a);
    return n/512u + (n%512u!=0);
}
static uint32_t lba_tabla(const struct entrada *a) {
    return a->lba+sectores_datos(a);
}
static uint32_t sectores_intervalo(const struct entrada *a) {
    return sectores_datos(a)+sectores_tabla(a);
}
void nxk_volumen_desmontar(void) {
#if defined(__i386__) || defined(NXK_VOLUMEN_PRUEBA_HOST)
    if (tarea.progreso.estado==NXK_VOLUMEN_TAREA_PENDIENTE)
        tarea.progreso.estado=NXK_VOLUMEN_TAREA_INVALIDADA;
    nxk_volumen_lectura_olvidar(lector.id);
#endif
    /* El buffer del heap fijo se reutiliza, pero sus bytes ya no son validos. */
    serie=0; tabla_verificada=0; serie_extensa=0;
    cantidad=0;
    montado=0;
}

static void comprobar_generacion(void) {
#if defined(__i386__) || defined(NXK_VOLUMEN_PRUEBA_HOST)
    if (montado && generacion_montada!=nxk_ata_generacion_canal())
        nxk_volumen_desmontar();
#endif
}

int nxk_volumen_estado(void) {
    comprobar_generacion();
    return montado ? (int)cantidad : -1;
}

/* Devuelve la cantidad o un error. Solo el llamador publica el resultado. */
static int decodificar_catalogo(const unsigned char cabecera[512],uint32_t capacidad,
                                uint32_t primer_lba,struct entrada nuevas[8]) {
    uint32_t version=u32(cabecera+4);
    if (u32(cabecera+8)>8 || huella(cabecera,508)!=u32(cabecera+508)) return -2;
    if (primer_lba==1) {
        if (u32(cabecera)!=0x5346584eu || (version!=NXFS1 && version!=NXFS2) ||
            u32(cabecera+12)) return -2;
    } else if (u32(cabecera)!=0x4243584eu || version!=NXFS2 || !u32(cabecera+12)) {
        return -2;
    }
    unsigned n=u32(cabecera+8);
    /* El encabezado conserva la tabla de ocho entradas de 40 bytes en ambas
     * versiones. Exigir ceros mantiene una representacion canonica. */
    unsigned fin_tabla=16+n*40;
    if (!todo_cero(cabecera+fin_tabla,508-fin_tabla)) return -2;
    for (unsigned i=0;i<n;++i) {
        const unsigned char *p=cabecera+16+i*40; unsigned fin=24;
        for (unsigned j=0;j<24;++j) {
            unsigned char c=p[j];
            if (!c) { fin=j; break; }
            if (!((c>='a' && c<='z') || (c>='0' && c<='9') || c=='.' || c=='_' || c=='-')) return -3;
        }
        if (!fin || fin==24) return -3;
        if (!todo_cero(p+fin+1,23-fin) || u32(p+36)) return -2;
        memcpy(nuevas[i].nombre,p,sizeof(nuevas[i].nombre));
        nuevas[i].longitud=u32(p+24); nuevas[i].lba=u32(p+28); nuevas[i].huella=u32(p+32);
        nuevas[i].version=version;
        uint32_t sectores=sectores_intervalo(&nuevas[i]);
        if ((version==NXFS1 && nuevas[i].longitud>TAMANO_TRAMO) ||
            nuevas[i].lba<primer_lba || nuevas[i].lba>=capacidad ||
            sectores>capacidad-nuevas[i].lba ||
            (version==NXFS2 && !nuevas[i].longitud && nuevas[i].huella!=FNV_INICIO)) return -4;
        for (unsigned j=0;j<i;++j) {
            uint32_t prev=sectores_intervalo(&nuevas[j]);
            if (nxk_equal(nuevas[i].nombre,nuevas[j].nombre) ||
                (nuevas[i].lba<nuevas[j].lba+prev && nuevas[j].lba<nuevas[i].lba+sectores)) return -5;
        }
    }
    return (int)n;
}

#if defined(__i386__) || defined(NXK_VOLUMEN_PRUEBA_HOST)
const struct nxk_volumen_catalogo *nxk_volumen_catalogo_actual(void) {
    comprobar_generacion();
    return montado && catalogo.generacion ? &catalogo : 0;
}

static int montar_doble(unsigned char sector[512],uint32_t capacidad,struct entrada nuevas[8],
                        int anterior) {
    if (capacidad<3 || u32(sector+4)!=1 || u32(sector+8)!=capacidad ||
        !todo_cero(sector+12,496) || huella(sector,508)!=u32(sector+508)) return -2;

    int elegidos=-1;
    enum nxk_volumen_copia estado[2];
    for (unsigned banco=0;banco<2;++banco) {
        if (nxk_ata_leer_sector(1,1+banco,sector)) {
            estado[banco]=NXK_COPIA_ILEGIBLE;
            continue;
        }
        int n=decodificar_catalogo(sector,capacidad,3,nuevas);
        if (n<0) {
            estado[banco]=NXK_COPIA_INVALIDA;
            continue;
        }
        estado[banco]=NXK_COPIA_VALIDA;
        uint32_t generacion=u32(sector+12);
        if (generacion==catalogo.generacion) return -2;
        if (elegidos<0 || (anterior ? generacion<catalogo.generacion : generacion>catalogo.generacion)) {
            catalogo.generacion=generacion;
            catalogo.banco=banco;
            elegidos=n;
            memcpy(archivos,nuevas,(unsigned)n*sizeof(*archivos));
        }
    }
    if (elegidos<0)
        return estado[0]==NXK_COPIA_ILEGIBLE || estado[1]==NXK_COPIA_ILEGIBLE ? -1 : -2;
    catalogo.otra=estado[1-catalogo.banco];
    if (anterior && catalogo.otra!=NXK_COPIA_VALIDA) return -2;
    return elegidos;
}
#endif

static int montar(int anterior) {
    /* Mientras montado sea cero, ningún lector puede observar el candidato. */
    nxk_volumen_desmontar();
#if defined(__i386__) || defined(NXK_VOLUMEN_PRUEBA_HOST)
    catalogo=(struct nxk_volumen_catalogo){0};
    uint32_t generacion=nxk_ata_generacion_canal();
    if (generacion==UINT32_MAX) return -1;
#endif
    struct nxk_ata_info info;
    unsigned char sector[512];
    struct entrada nuevas[8];
    if (nxk_ata_identificar(1,&info) || nxk_ata_leer_sector(1,0,sector)) return -1;
    int n;
#if defined(__i386__) || defined(NXK_VOLUMEN_PRUEBA_HOST)
    if (u32(sector)==0x4346584eu) n=montar_doble(sector,info.sectores,nuevas,anterior);
    else
#endif
    {
        if (anterior) return -2;
        n=decodificar_catalogo(sector,info.sectores,1,nuevas);
        if (n>=0) memcpy(archivos,nuevas,(unsigned)n*sizeof(*archivos));
    }
    if (n<0) return n;
    cantidad=(unsigned)n;
#if defined(__i386__) || defined(NXK_VOLUMEN_PRUEBA_HOST)
    generacion_montada=generacion;
#endif
    montado=1;
    return 0;
}
int nxk_volumen_montar(void) { return montar(0); }
#if defined(__i386__) || defined(NXK_VOLUMEN_PRUEBA_HOST)
int nxk_volumen_montar_anterior(void) { return montar(1); }
#endif

const char *nxk_volumen_nombre(unsigned i) {
    comprobar_generacion();
    return i<cantidad ? archivos[i].nombre : 0;
}
static const struct entrada *buscar(const char *nombre) {
    comprobar_generacion();
    for (unsigned i=0;i<cantidad;++i)
        if (nxk_equal(nombre,archivos[i].nombre)) return &archivos[i];
    return 0;
}

/* El índice NXFS2 se valida completo antes de confiar en una de sus huellas. */
static int verificar_tabla(const struct entrada *a) {
    uint32_t total=bytes_tabla(a),h=FNV_INICIO;
    if (!total) return a->huella==FNV_INICIO ? 0 : NXK_VOLUMEN_HUELLA_INVALIDA;
    unsigned char sector[512];
    for (uint32_t pos=0;pos<total;pos+=512) {
        if (nxk_ata_leer_sector(1,lba_tabla(a)+pos/512,sector)) return NXK_VOLUMEN_ERROR_ATA;
        uint32_t n=total-pos; if (n>512) n=512;
        h=acumular_huella(h,sector,n);
        if (n<512 && !todo_cero(sector+n,512-n)) return NXK_VOLUMEN_HUELLA_INVALIDA;
    }
    return h==a->huella ? 0 : NXK_VOLUMEN_HUELLA_INVALIDA;
}

static int asegurar_tabla(const struct entrada *a,uint32_t revision) {
    if (revision!=UINT32_MAX && tabla_verificada==a && revision_tabla==revision) return 0;
    int r=verificar_tabla(a);
    if (!r && revision!=UINT32_MAX) {
        tabla_verificada=a;
        revision_tabla=revision;
    }
    return r;
}

/* sector_tabla conserva el último sector del índice usado por el lector. */
static int comprobar_sector_v2(const struct entrada *a,uint32_t indice,
                               unsigned char sector_datos[512],
                               unsigned char sector_tabla[512],
                               uint32_t *tabla_lba_cache,int *tabla_cache_valida) {
    uint32_t lba=lba_tabla(a)+indice/128u;
    if (!*tabla_cache_valida || *tabla_lba_cache!=lba) {
        if (nxk_ata_leer_sector(1,lba,sector_tabla)) return NXK_VOLUMEN_ERROR_ATA;
        *tabla_lba_cache=lba;
        *tabla_cache_valida=1;
    }
    uint32_t esperado=u32(sector_tabla+(indice%128u)*4u);
    uint32_t inicio=indice*512u;
    uint32_t n=a->longitud-inicio; if (n>512) n=512;
    return huella(sector_datos,n)==esperado ? 0 : NXK_VOLUMEN_HUELLA_INVALIDA;
}

#if defined(__i386__) || defined(NXK_VOLUMEN_PRUEBA_HOST)
static void comprobar_tarea(void) {
    if (tarea.progreso.estado!=NXK_VOLUMEN_TAREA_PENDIENTE) return;
    comprobar_generacion();
    if (tarea.revision!=nxk_ata_revision_esclavo())
        tarea.progreso.estado=NXK_VOLUMEN_TAREA_INVALIDADA;
}

static void terminar_tarea(void) {
    tarea.progreso.estado=tarea.huella==tarea.esperada ?
        NXK_VOLUMEN_TAREA_VERIFICADA : NXK_VOLUMEN_HUELLA_INVALIDA;
}

int nxk_volumen_tarea_iniciar(const char *nombre) {
    if (!nombre) return -1;
    comprobar_tarea();
    if (tarea.progreso.estado==NXK_VOLUMEN_TAREA_PENDIENTE) return -3;
    const struct entrada *a=buscar(nombre);
    if (!a) return NXK_VOLUMEN_SIN_ENTRADA;
    uint32_t revision=nxk_ata_revision_esclavo();
    if (a->longitud && revision==UINT32_MAX) return NXK_VOLUMEN_TAREA_INVALIDADA;
    tarea.progreso=(struct nxk_volumen_tarea){0,a->longitud,NXK_VOLUMEN_TAREA_PENDIENTE};
    tarea.lba=a->lba;
    tarea.esperada=a->huella;
    tarea.huella=FNV_INICIO;
    tarea.revision=revision;
    tarea.version=a->version;
    tarea.archivo=a;
    tarea.fase=0;
    tarea.tabla_avance=0;
    tarea.tabla_huella=FNV_INICIO;
    tarea.sector_indice=0;
    tarea.tabla_cache_valida=0;
    if (a->version==NXFS2) {
        tarea.fase=1; /* Comprobar primero el índice completo. */
        if (!bytes_tabla(a)) {
            if (a->huella!=FNV_INICIO) tarea.progreso.estado=NXK_VOLUMEN_HUELLA_INVALIDA;
            else {
                tabla_verificada=a; revision_tabla=revision;
                tarea.progreso.estado=NXK_VOLUMEN_TAREA_VERIFICADA;
            }
        }
    } else if (!a->longitud) terminar_tarea();
    return 0;
}

void nxk_volumen_tarea_paso(void) {
    comprobar_tarea();
    if (tarea.progreso.estado!=NXK_VOLUMEN_TAREA_PENDIENTE) return;
    if (tarea.version==NXFS2) {
        const struct entrada *a=tarea.archivo;
        unsigned char sector[512];
        if (tarea.fase==1) {
            uint32_t total=bytes_tabla(a),pos=tarea.tabla_avance;
            if (nxk_ata_leer_sector(1,lba_tabla(a)+pos/512,sector)) {
                tarea.progreso.estado=NXK_VOLUMEN_ERROR_ATA;
                return;
            }
            uint32_t n=total-pos; if (n>512) n=512;
            tarea.tabla_huella=acumular_huella(tarea.tabla_huella,sector,n);
            if (n<512 && !todo_cero(sector+n,512-n)) {
                tarea.progreso.estado=NXK_VOLUMEN_HUELLA_INVALIDA;
                return;
            }
            tarea.tabla_avance+=n;
            if (tarea.tabla_avance==total) {
                if (tarea.tabla_huella!=tarea.esperada) {
                    tarea.progreso.estado=NXK_VOLUMEN_HUELLA_INVALIDA;
                    return;
                }
                tabla_verificada=a; revision_tabla=tarea.revision;
                tarea.fase=2;
                if (!a->longitud) tarea.progreso.estado=NXK_VOLUMEN_TAREA_VERIFICADA;
            }
            return;
        }
        if (tarea.fase==2) {
            uint32_t i=tarea.sector_indice;
            if (nxk_ata_leer_sector(1,a->lba+i,tarea.sector_datos)) {
                tarea.progreso.estado=NXK_VOLUMEN_ERROR_ATA;
                return;
            }
            tarea.huella_sector=huella(tarea.sector_datos,
                a->longitud-i*512u>512u ? 512u : a->longitud-i*512u);
            tarea.fase=3;
            return;
        }
        if (tarea.fase==3) {
            uint32_t i=tarea.sector_indice,lba=lba_tabla(a)+i/128u;
            if (!tarea.tabla_cache_valida || tarea.tabla_lba_cache!=lba) {
                if (nxk_ata_leer_sector(1,lba,tarea.sector_tabla)) {
                    tarea.progreso.estado=NXK_VOLUMEN_ERROR_ATA;
                    return;
                }
                tarea.tabla_lba_cache=lba;
                tarea.tabla_cache_valida=1;
                return;
            }
            if (tarea.huella_sector!=u32(tarea.sector_tabla+(i%128u)*4u)) {
                tarea.progreso.estado=NXK_VOLUMEN_HUELLA_INVALIDA;
                return;
            }
            uint32_t n=a->longitud-i*512u; if (n>512) n=512;
            tarea.progreso.leidos+=n;
            ++tarea.sector_indice;
            tarea.fase=2;
            if (tarea.sector_indice==sectores_archivo(a->longitud))
                tarea.progreso.estado=NXK_VOLUMEN_TAREA_VERIFICADA;
        }
        return;
    }
    /* El sector vive en esta llamada. La copia verificada de las lecturas
     * sincronas sigue intacta aunque el sector de esta tarea falle. */
    unsigned char sector[512];
    uint32_t pos=tarea.progreso.leidos;
    if (nxk_ata_leer_sector(1,tarea.lba+pos/512,sector)) {
        tarea.progreso.estado=NXK_VOLUMEN_ERROR_ATA;
        return;
    }
    uint32_t n=tarea.progreso.total-pos;
    if (n>512) n=512;
    tarea.huella=acumular_huella(tarea.huella,sector,n);
    tarea.progreso.leidos+=n;
    if (tarea.progreso.leidos==tarea.progreso.total) terminar_tarea();
}

void nxk_volumen_tarea_cancelar(void) {
    comprobar_tarea();
    if (tarea.progreso.estado==NXK_VOLUMEN_TAREA_PENDIENTE)
        tarea.progreso.estado=NXK_VOLUMEN_TAREA_CANCELADA;
}

struct nxk_volumen_tarea nxk_volumen_tarea_consultar(void) {
    comprobar_tarea();
    return tarea.progreso;
}

int nxk_volumen_lectura_preparar(const char *nombre,struct nxk_volumen_lectura *salida) {
    if (!nombre || !salida) return -1;
    const struct entrada *a=buscar(nombre);
    uint32_t revision=nxk_ata_revision_esclavo();
    if (!a || revision==UINT32_MAX) return -1;
    *salida=(struct nxk_volumen_lectura){a->lba,a->longitud,a->huella,revision};
    return 0;
}

static const struct entrada *buscar_descriptor(const struct nxk_volumen_lectura *a) {
    if (!a) return 0;
    for (unsigned i=0;i<cantidad;++i)
        if (archivos[i].lba==a->lba && archivos[i].longitud==a->longitud &&
            archivos[i].huella==a->huella) return &archivos[i];
    return 0;
}

void nxk_volumen_lectura_olvidar(uint32_t id) {
    if (id && lector.id==id) {
        nxk_ata_lectura_descartar();
        lector.id=0;
        lector.archivo=0;
        lector.solicitud_activa=0;
        lector.tabla_cache_valida=0;
    }
}

static void lector_iniciar(uint32_t id,const struct entrada *e,
                           const struct nxk_volumen_lectura *a,uint32_t posicion) {
    nxk_volumen_lectura_olvidar(lector.id);
    lector.id=id;
    lector.lba=a->lba;
    lector.revision=a->revision;
    lector.version=e->version;
    lector.archivo=e;
    lector.siguiente=posicion;
    lector.ultimo_sector_verificado=UINT32_MAX;
    lector.solicitud_activa=0;
    lector.tabla_cache_valida=0;
    if (e->version==NXFS1) {
        lector.avance=0;
        lector.huella=FNV_INICIO;
        lector.fase=0;
    } else {
        lector.tabla_avance=0;
        lector.tabla_huella=FNV_INICIO;
        lector.fase=tabla_verificada==e && revision_tabla==a->revision ? 2u : 1u;
    }
}

static int lectura_v2_paso(uint32_t id,const struct entrada *e,
                           const struct nxk_volumen_lectura *a,
                           uint32_t posicion,uint32_t capacidad,void *salida) {
    uint32_t n=a->longitud-posicion;
    if (n>capacidad) n=capacidad;
    int reiniciar=lector.id!=id || lector.archivo!=e || lector.revision!=a->revision ||
        (lector.solicitud_activa ?
            lector.posicion!=posicion || lector.cantidad!=n : posicion!=lector.siguiente);
    if (reiniciar) lector_iniciar(id,e,a,posicion);
    if (!lector.solicitud_activa) {
        lector.posicion=posicion;
        lector.cantidad=n;
        lector.primer_sector=posicion/512u;
        lector.sectores_solicitados=(posicion+n-1)/512u-lector.primer_sector+1u;
        lector.sector_actual=0;
        lector.solicitud_activa=1;
        if (lector.fase!=1) lector.fase=2;
    }

    if (lector.fase==1) {
        uint32_t total=bytes_tabla(e),pos=lector.tabla_avance;
        if (!total) {
            if (e->huella!=FNV_INICIO) {
                nxk_volumen_lectura_olvidar(id);
                return -1;
            }
            tabla_verificada=e; revision_tabla=a->revision;
            lector.fase=2;
        } else {
            uint32_t lba=lba_tabla(e)+pos/512u;
            int r=nxk_ata_lectura_paso(1,lba,lector.sector_tabla);
            if (r==NXK_ATA_LECTURA_PENDIENTE) return NXK_VOLUMEN_LECTURA_PENDIENTE;
            if (r<0) { nxk_volumen_lectura_olvidar(id); return -1; }
            uint32_t k=total-pos; if (k>512) k=512;
            lector.tabla_huella=acumular_huella(lector.tabla_huella,lector.sector_tabla,k);
            if ((k<512 && !todo_cero(lector.sector_tabla+k,512-k)) ||
                lector.tabla_avance>total-k) {
                nxk_volumen_lectura_olvidar(id);
                return -1;
            }
            lector.tabla_lba_cache=lba;
            lector.tabla_cache_valida=1;
            lector.tabla_avance+=k;
            if (lector.tabla_avance==total) {
                if (lector.tabla_huella!=e->huella) {
                    nxk_volumen_lectura_olvidar(id);
                    return -1;
                }
                tabla_verificada=e; revision_tabla=a->revision;
                lector.fase=2;
            }
            return NXK_VOLUMEN_LECTURA_PENDIENTE;
        }
    }

    uint32_t indice=lector.primer_sector+lector.sector_actual;
    uint32_t tabla_lba=lba_tabla(e)+indice/128u;
    if (lector.fase==2 && (!lector.tabla_cache_valida || lector.tabla_lba_cache!=tabla_lba)) {
        int r=nxk_ata_lectura_paso(1,tabla_lba,lector.sector_tabla);
        if (r==NXK_ATA_LECTURA_PENDIENTE) return NXK_VOLUMEN_LECTURA_PENDIENTE;
        if (r<0) { nxk_volumen_lectura_olvidar(id); return -1; }
        lector.tabla_lba_cache=tabla_lba;
        lector.tabla_cache_valida=1;
        return NXK_VOLUMEN_LECTURA_PENDIENTE;
    }
    if (lector.fase==2) lector.fase=3;
    if (lector.fase==3) {
        /* Dos sectores vecinos nunca comparten ranura. Una petición que cruza
         * el límite puede conservar ambos hasta completar la copia. */
        if (lector.ultimo_sector_verificado!=indice) {
            unsigned char *sector=lector.sector_datos[indice%2u];
            int r=nxk_ata_lectura_paso(1,e->lba+indice,sector);
            if (r==NXK_ATA_LECTURA_PENDIENTE) return NXK_VOLUMEN_LECTURA_PENDIENTE;
            if (r<0) { nxk_volumen_lectura_olvidar(id); return -1; }
            uint32_t bytes_sector=e->longitud-indice*512u;
            if (bytes_sector>512) bytes_sector=512;
            uint32_t esperado=u32(lector.sector_tabla+(indice%128u)*4u);
            if (huella(sector,bytes_sector)!=esperado) { nxk_volumen_lectura_olvidar(id); return -1; }
            lector.ultimo_sector_verificado=indice;
        }
        ++lector.sector_actual;
        if (lector.sector_actual<lector.sectores_solicitados) {
            lector.fase=2;
            return NXK_VOLUMEN_LECTURA_PENDIENTE;
        }
        uint32_t copiados=0,desde=posicion%512u;
        for (uint32_t i=0;i<lector.sectores_solicitados;++i) {
            uint32_t inicio_sector=i ? 0u : desde;
            uint32_t disponibles=512u-inicio_sector,restantes=n-copiados;
            uint32_t parte=disponibles<restantes ? disponibles : restantes;
            uint32_t ranura=(lector.primer_sector+i)%2u;
            memcpy((unsigned char *)salida+copiados,lector.sector_datos[ranura]+inicio_sector,parte);
            copiados+=parte;
        }
        lector.siguiente=posicion+n;
        lector.solicitud_activa=0;
        if (lector.siguiente==a->longitud) lector.id=0;
        else lector.fase=2;
        return (int)n;
    }
    return NXK_VOLUMEN_LECTURA_PENDIENTE;
}

int nxk_volumen_lectura_paso(uint32_t id,const struct nxk_volumen_lectura *a,
                            uint32_t posicion,uint32_t capacidad,void *salida) {
    comprobar_generacion();
    const struct entrada *e=buscar_descriptor(a);
    if (!id || !a || !salida || !montado || !e ||
        a->revision!=nxk_ata_revision_esclavo() || posicion>=a->longitud ||
        !capacidad || capacidad>256) {
        nxk_volumen_lectura_olvidar(id);
        return -1;
    }
    if (e->version==NXFS2)
        return lectura_v2_paso(id,e,a,posicion,capacidad,salida);
    if (a->longitud>TAMANO_TRAMO) {
        nxk_volumen_lectura_olvidar(id);
        return -1;
    }
    if (!lector.datos) lector.datos=nxk_alloc(4096);
    if (!lector.datos) return -1;
    if (lector.id!=id || lector.lba!=a->lba || lector.revision!=a->revision || lector.archivo!=e ||
        (lector.avance==a->longitud && (!posicion || posicion!=lector.siguiente))) {
        nxk_volumen_lectura_olvidar(lector.id);
        lector.id=id;
        lector.lba=a->lba;
        lector.revision=a->revision;
        lector.version=e->version;
        lector.archivo=e;
        lector.avance=0;
        lector.huella=FNV_INICIO;
    }
    if (lector.avance<a->longitud) {
        unsigned char *sector=lector.datos+lector.avance;
        int r=nxk_ata_lectura_paso(1,a->lba+lector.avance/512,sector);
        if (r==NXK_ATA_LECTURA_PENDIENTE) return NXK_VOLUMEN_LECTURA_PENDIENTE;
        if (r<0) {
            nxk_volumen_lectura_olvidar(id);
            return -1;
        }
        uint32_t n=a->longitud-lector.avance;
        if (n>512) n=512;
        lector.huella=acumular_huella(lector.huella,sector,n);
        lector.avance+=n;
        if (lector.avance<a->longitud) return NXK_VOLUMEN_LECTURA_PENDIENTE;
        if (lector.huella!=a->huella) {
            lector.id=0;
            return -1;
        }
    }
    uint32_t n=a->longitud-posicion;
    if (n>capacidad) n=capacidad;
    memcpy(salida,lector.datos+posicion,n);
    lector.siguiente=posicion+n;
    if (lector.siguiente==a->longitud) lector.id=0;
    return (int)n;
}
#endif

int nxk_volumen_tamano(const char *nombre,uint32_t *salida) {
    if (!nombre || !salida) return -1;
    const struct entrada *a=buscar(nombre);
    if (!a) return -2;
    *salida=a->longitud;
    return 0;
}

/* NXFS1 conserva el archivo completo en el buffer de 4 KiB. NXFS2 verifica
 * el índice y cada sector por separado, sin reservar memoria según su tamaño. */
static int verificar(const struct entrada *a) {
    serie=0; serie_extensa=0; /* Una lectura nueva nunca reutiliza bytes previos. */
    if (a->version==NXFS2) {
        uint32_t revision=nxk_ata_revision_esclavo(),cache_lba=0;
        int cache_valida=0,r=asegurar_tabla(a,revision);
        if (r) return r;
        unsigned char datos[512],tabla[512];
        for (uint32_t i=0;i<sectores_archivo(a->longitud);++i) {
            if (nxk_ata_leer_sector(1,a->lba+i,datos)) return NXK_VOLUMEN_ERROR_ATA;
            r=comprobar_sector_v2(a,i,datos,tabla,&cache_lba,&cache_valida);
            if (r) return r;
        }
        return 0;
    }
    if (!a->longitud)
        return a->huella==FNV_INICIO ? 0 : NXK_VOLUMEN_HUELLA_INVALIDA;
    if (!temporal) temporal=nxk_alloc(4096);
    if (!temporal) return NXK_VOLUMEN_SIN_MEMORIA;
    for (uint32_t pos=0;pos<a->longitud;pos+=512)
        if (nxk_ata_leer_sector(1,a->lba+pos/512,temporal+pos))
            return NXK_VOLUMEN_ERROR_ATA;
    return huella(temporal,a->longitud)==a->huella ? 0 : NXK_VOLUMEN_HUELLA_INVALIDA;
}

int nxk_volumen_verificar(unsigned indice) {
    comprobar_generacion();
    if (indice>=cantidad) return NXK_VOLUMEN_SIN_ENTRADA;
    /* Una verificación explícita vuelve a leer el índice y su relleno. */
    tabla_verificada=0;
    return verificar(&archivos[indice]);
}

/* Registra el prefijo verificado en el buffer interno. Quien exige el
 * rango completo comprueba el retorno antes de publicar los bytes. */
static int cargar_ventana_v2(const struct entrada *a,uint32_t inicio,uint32_t longitud,
                             unsigned char *destino,uint32_t *verificados) {
    if (verificados) *verificados=0;
    if (!longitud) return 0;
    uint32_t fin=inicio+longitud,primero=inicio/512u,ultimo=(fin-1u)/512u;
    uint32_t cache_lba=0; int cache_valida=0;
    unsigned char datos[512],tabla[512];
    for (uint32_t i=primero;i<=ultimo;++i) {
        if (nxk_ata_leer_sector(1,a->lba+i,datos)) return NXK_VOLUMEN_ERROR_ATA;
        int r=comprobar_sector_v2(a,i,datos,tabla,&cache_lba,&cache_valida);
        if (r) return r;
        uint32_t sector_inicio=i*512u;
        uint32_t desde=inicio>sector_inicio ? inicio-sector_inicio : 0;
        uint32_t disponibles=a->longitud-sector_inicio;
        if (disponibles>512) disponibles=512;
        uint32_t hasta=fin<sector_inicio+disponibles ? fin-sector_inicio : disponibles;
        memcpy(destino+(sector_inicio+desde-inicio),datos+desde,hasta-desde);
        if (verificados) *verificados=sector_inicio+hasta-inicio;
    }
    return 0;
}

static int leer_rango_v2(const struct entrada *a,void *destino,size_t capacidad,
                         uint32_t desplazamiento,int completo) {
    uint32_t longitud=a->longitud;
    if (desplazamiento>longitud || (completo && capacidad<longitud) ||
        (completo && longitud>TAMANO_TRAMO)) return -3;
    size_t copiar=longitud-desplazamiento;
    if (copiar>capacidad) copiar=capacidad;
    if (!copiar && longitud) return 0;
    if (!copiar) return verificar(a);
    if (!destino || copiar>TAMANO_TRAMO) return -3;
    uint32_t revision=nxk_ata_revision_esclavo();
    if (serie==a && serie_extensa && revision!=UINT32_MAX && revision==revision_serie &&
        desplazamiento==siguiente && desplazamiento>=serie_inicio &&
        desplazamiento+copiar<=serie_fin) {
        memcpy(destino,temporal+(desplazamiento-serie_inicio),copiar);
        siguiente=desplazamiento+(uint32_t)copiar;
        if (completo || siguiente==longitud) { serie=0; serie_extensa=0; }
        return (int)copiar;
    }
    serie=0; serie_extensa=0;
    int r=asegurar_tabla(a,revision);
    if (r) return r;
    if (!temporal) temporal=nxk_alloc(TAMANO_TRAMO);
    if (!temporal) return NXK_VOLUMEN_SIN_MEMORIA;
    uint32_t ventana=longitud-desplazamiento;
    if (ventana>TAMANO_TRAMO) ventana=TAMANO_TRAMO;
    uint32_t verificados;
    r=cargar_ventana_v2(a,desplazamiento,ventana,temporal,&verificados);
    /* Un fallo más allá de lo pedido recorta la precarga. Un fallo dentro
     * de la petición no publica nada, ni siquiera el prefijo sano. */
    if (r && verificados<copiar) return r;
    memcpy(destino,temporal,copiar);
    siguiente=desplazamiento+(uint32_t)copiar;
    revision_serie=revision;
    serie_inicio=desplazamiento;
    serie_fin=desplazamiento+verificados;
    serie_extensa=!completo && siguiente<longitud;
    serie=serie_extensa ? a : 0;
    return (int)copiar;
}

static int leer_rango(const char *nombre,void *destino,size_t capacidad,uint32_t desplazamiento,int completo) {
    if (!nombre || (!destino && capacidad)) return -1;
    const struct entrada *a=buscar(nombre);
    if (!a) return -2;
    if (a->version==NXFS2)
        return leer_rango_v2(a,destino,capacidad,desplazamiento,completo);
    uint32_t n=a->longitud;
    if (desplazamiento>n || (completo && capacidad<n)) return -3;
    size_t copiar=n-desplazamiento; if (copiar>capacidad) copiar=capacidad;
    if (!copiar && n) return 0;
    if (!copiar) return verificar(a);
    uint32_t revision=nxk_ata_revision_esclavo();
    if (!desplazamiento || serie!=a || siguiente!=desplazamiento ||
        revision==UINT32_MAX || revision!=revision_serie) {
        int r=verificar(a);
        if (r) return r;
    }
    memcpy(destino,temporal+desplazamiento,copiar);
    siguiente=desplazamiento+(uint32_t)copiar;
    revision_serie=revision;
    serie=!completo && siguiente<n ? a : 0;
    return (int)copiar;
}

int nxk_volumen_visitar(const char *nombre,void (*visitar)(const unsigned char *,size_t)) {
    if (!nombre || !visitar) return -1;
    const struct entrada *a=buscar(nombre);
    if (!a) return -2;
    if (a->version==NXFS2 && a->longitud && a->longitud<=TAMANO_TRAMO) {
        /* La ventana completa es privada hasta verificar el último sector. */
        serie=0; serie_extensa=0;
        int r=asegurar_tabla(a,nxk_ata_revision_esclavo());
        if (r) return r;
        if (!temporal) temporal=nxk_alloc(TAMANO_TRAMO);
        if (!temporal) return NXK_VOLUMEN_SIN_MEMORIA;
        r=cargar_ventana_v2(a,0,a->longitud,temporal,0);
        if (r) return r;
        visitar(temporal,a->longitud);
        return 0;
    }
    int r=verificar(a);
    if (r) return r;
    if (a->version==NXFS2 && a->longitud>TAMANO_TRAMO) {
        if (!temporal) temporal=nxk_alloc(TAMANO_TRAMO);
        if (!temporal) return NXK_VOLUMEN_SIN_MEMORIA;
        for (uint32_t pos=0;pos<a->longitud;) {
            uint32_t n=a->longitud-pos;
            if (n>TAMANO_TRAMO) n=TAMANO_TRAMO;
            r=cargar_ventana_v2(a,pos,n,temporal,0);
            if (r) return r;
            visitar(temporal,n);
            pos+=n;
        }
        return 0;
    }
    visitar(a->longitud ? temporal : 0,a->longitud);
    return 0;
}

int nxk_volumen_leer(const char *n,void *d,size_t c) { return leer_rango(n,d,c,0,1); }
int nxk_volumen_leer_parte(const char *n,void *d,size_t c,uint32_t p) { return leer_rango(n,d,c,p,0); }
