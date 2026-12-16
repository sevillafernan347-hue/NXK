/* Prueba NXFS2 real con disco simulado, archivo mayor a 4 KiB y corrupciones. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ata.h"
#include "volumen.h"

#define MAX_SECTORES 4096u
#define TAMANO_SECTOR 512u
#define TAMANO_ARCHIVO 70000u

static unsigned char disco[MAX_SECTORES][TAMANO_SECTOR];
static unsigned char reservas[2][4096];
static uint32_t sectores,revision=10,generacion;
static unsigned cantidad_reservas,sectores_leidos;
static unsigned lecturas_por_lba[MAX_SECTORES];
static int lectura_pendiente_unica;
static uint32_t fallar_lba=UINT32_MAX;
static uint32_t bytes_visitados;
static uint32_t hash_visitado=2166136261u;
static unsigned visitas;

int nxk_ata_identificar(unsigned unidad,struct nxk_ata_info *info) {
    assert(unidad==1);
    info->sectores=sectores;
    if (revision!=UINT32_MAX) ++revision;
    return 0;
}

uint32_t nxk_ata_revision_esclavo(void) { return revision; }
uint32_t nxk_ata_generacion_canal(void) { return generacion; }

int nxk_ata_leer_sector(unsigned unidad,uint32_t lba,void *destino) {
    assert(unidad==1 && lba<sectores);
    ++sectores_leidos;
    ++lecturas_por_lba[lba];
    if (lba==fallar_lba) return -3;
    memcpy(destino,disco[lba],TAMANO_SECTOR);
    return 0;
}

int nxk_ata_lectura_paso(unsigned unidad,uint32_t lba,void *destino) {
    if (lectura_pendiente_unica) {
        lectura_pendiente_unica=0;
        return NXK_ATA_LECTURA_PENDIENTE;
    }
    return nxk_ata_leer_sector(unidad,lba,destino);
}

void nxk_ata_lectura_descartar(void) { }
void nxk_ata_lectura_drenar(void) { }

void *nxk_alloc(size_t bytes) {
    assert(bytes==sizeof(reservas[0]) && cantidad_reservas<2);
    return reservas[cantidad_reservas++];
}

int nxk_equal(const char *a,const char *b) { return strcmp(a,b)==0; }

static uint32_t leer32(const unsigned char *p) {
    return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
}

static void escribir32(unsigned char *p,uint32_t x) {
    p[0]=(unsigned char)x;
    p[1]=(unsigned char)(x>>8);
    p[2]=(unsigned char)(x>>16);
    p[3]=(unsigned char)(x>>24);
}

static uint32_t fnv(uint32_t h,const unsigned char *p,size_t n) {
    while (n--) h=(h^*p++)*16777619u;
    return h;
}

static void sellar_cabecera(void) {
    escribir32(disco[0]+508,fnv(2166136261u,disco[0],508));
}

static unsigned char dato_esperado(uint32_t posicion) {
    return (unsigned char)(posicion%251u);
}

static void comprobar_bytes(const unsigned char *datos,uint32_t inicio,uint32_t n) {
    for (uint32_t i=0;i<n;++i) assert(datos[i]==dato_esperado(inicio+i));
}

static void visitar(const unsigned char *datos,size_t n) {
    assert(n<=4096 && (datos || !n));
    hash_visitado=fnv(hash_visitado,datos,n);
    bytes_visitados+=(uint32_t)n;
    ++visitas;
}

static void probar_precarga_y_visita(uint32_t lba_grande,uint32_t lba_corto) {
    unsigned char salida[64];
    for (unsigned caso=0;caso<2;++caso) {
        assert(!nxk_volumen_montar());
        if (caso) disco[lba_grande+1][0]^=1;
        else fallar_lba=lba_grande+1;
        assert(nxk_volumen_leer_parte("grande",salida,sizeof(salida),0)==sizeof(salida));
        comprobar_bytes(salida,0,sizeof(salida));
        int error=caso ? NXK_VOLUMEN_HUELLA_INVALIDA : NXK_VOLUMEN_ERROR_ATA;
        memset(salida,0xa5,sizeof(salida));
        assert(nxk_volumen_leer_parte("grande",salida,sizeof(salida),500)==error);
        for (unsigned i=0;i<sizeof(salida);++i) assert(salida[i]==0xa5);
        if (caso) disco[lba_grande+1][0]^=1;
        fallar_lba=UINT32_MAX;
        assert(nxk_volumen_leer_parte("grande",salida,sizeof(salida),500)==sizeof(salida));
        comprobar_bytes(salida,500,sizeof(salida));
    }
    bytes_visitados=0; visitas=0; hash_visitado=2166136261u;
    unsigned anterior=lecturas_por_lba[lba_corto];
    assert(!nxk_volumen_visitar("corto",visitar));
    assert(visitas==1 && bytes_visitados==5 && lecturas_por_lba[lba_corto]==anterior+1);
    assert(hash_visitado==fnv(2166136261u,(const unsigned char *)"NXFS2",5));
    disco[lba_corto][0]^=1;
    assert(nxk_volumen_visitar("corto",visitar)==NXK_VOLUMEN_HUELLA_INVALIDA);
    assert(visitas==1);
    disco[lba_corto][0]^=1;
    puts("NXFS2 VENTANA OK: precarga aislada, destino intacto y visita corta de una sola lectura.");
}

static void probar_lectura_diferida(uint32_t longitud) {
    struct nxk_volumen_lectura archivo;
    unsigned char salida[258];
    const uint32_t posiciones[]={65526u,69900u};
    const uint32_t longitudes[]={256u,100u};
    assert(!nxk_volumen_lectura_preparar("grande",&archivo));
    for (unsigned caso=0;caso<2;++caso) {
        uint32_t posicion=posiciones[caso],esperados=longitudes[caso];
        assert(posicion< longitud && esperados<=longitud-posicion);
        memset(salida,0xa5,sizeof(salida));
        lectura_pendiente_unica=1;
        int r=nxk_volumen_lectura_paso(100u+caso,&archivo,posicion,esperados,salida+1);
        assert(r==NXK_VOLUMEN_LECTURA_PENDIENTE);
        for (unsigned i=0;i<sizeof(salida);++i) assert(salida[i]==0xa5);
        for (unsigned intento=0;intento<32 && r==NXK_VOLUMEN_LECTURA_PENDIENTE;++intento) {
            r=nxk_volumen_lectura_paso(100u+caso,&archivo,posicion,esperados,salida+1);
            if (r==NXK_VOLUMEN_LECTURA_PENDIENTE)
                for (unsigned i=0;i<sizeof(salida);++i) assert(salida[i]==0xa5);
        }
        if (r!=(int)esperados) fprintf(stderr,"Lectura diferida caso %u devolvio %d (esperaba %u)\n",caso,r,esperados);
        assert(r==(int)esperados);
        comprobar_bytes(salida+1,posicion,esperados);
        for (unsigned i=esperados;i<256;++i) assert(salida[i+1]==0xa5);
        assert(salida[0]==0xa5 && salida[257]==0xa5);
        nxk_volumen_lectura_olvidar(100u+caso);
    }
}

static void verificar_catalogo_mutado(void) {
    int n=nxk_volumen_estado();
    assert(n>=0 && n<=8);
    for (int i=0;i<n;++i) {
        assert(nxk_volumen_nombre((unsigned)i));
        int r=nxk_volumen_verificar((unsigned)i);
        assert(r==0 || r==NXK_VOLUMEN_ERROR_ATA || r==NXK_VOLUMEN_HUELLA_INVALIDA);
    }
}

/* Cuenta solo los accesos a datos. El índice se comprueba por separado. */
static void probar_serie_completa(uint32_t base) {
    struct nxk_volumen_lectura archivo;
    unsigned char tramo[258];
    assert(!nxk_volumen_montar() && !nxk_volumen_lectura_preparar("grande",&archivo));
    memset(lecturas_por_lba,0,sizeof(lecturas_por_lba));
    for (uint32_t pos=0;pos<archivo.longitud;) {
        uint32_t cantidad=archivo.longitud-pos;
        if (cantidad>256) cantidad=256;
        memset(tramo,0xa5,sizeof(tramo));
        int r;
        unsigned pasos=0;
        do {
            assert(++pasos<=8);
            r=nxk_volumen_lectura_paso(82,&archivo,pos,256,tramo+1);
        } while (r==NXK_VOLUMEN_LECTURA_PENDIENTE);
        assert(r==(int)cantidad && tramo[0]==0xa5 && tramo[cantidad+1]==0xa5);
        comprobar_bytes(tramo+1,pos,cantidad);
        pos+=cantidad;
    }
    unsigned n=(archivo.longitud+511u)/512u;
    for (unsigned i=0;i<n;++i) assert(lecturas_por_lba[base+i]==1);
    printf("NXFS2 SERIE OK: %u sectores de datos, una lectura ATA por sector.\n",n);
}

/* Un sector confirmado pertenece a un lector, su archivo y su revisión. */
static int leer_hasta_fin_del_paso(unsigned id,const struct nxk_volumen_lectura *a,
                                  unsigned pos,unsigned char *salida) {
    for (unsigned paso=0;paso<8;++paso) {
        int r=nxk_volumen_lectura_paso(id,a,pos,16,salida);
        if (r!=NXK_VOLUMEN_LECTURA_PENDIENTE) return r;
    }
    assert(0 && "lectura pendiente sin progreso");
    return -1;
}

static void probar_vigencia_sector(uint32_t base) {
    struct nxk_volumen_lectura archivo;
    unsigned char salida[16];
    assert(!nxk_volumen_montar() && !nxk_volumen_lectura_preparar("grande",&archivo));
    assert(leer_hasta_fin_del_paso(82,&archivo,0,salida)==16);
    fallar_lba=base;
    assert(leer_hasta_fin_del_paso(82,&archivo,16,salida)==16);
    comprobar_bytes(salida,16,16);
    memset(salida,0xa5,sizeof(salida));
    assert(leer_hasta_fin_del_paso(83,&archivo,32,salida)==-1);
    for (unsigned i=0;i<sizeof(salida);++i) assert(salida[i]==0xa5);
    fallar_lba=UINT32_MAX;
    assert(leer_hasta_fin_del_paso(82,&archivo,32,salida)==16);
    ++revision;
    memset(salida,0xa5,sizeof(salida));
    assert(leer_hasta_fin_del_paso(82,&archivo,48,salida)==-1);
    for (unsigned i=0;i<sizeof(salida);++i) assert(salida[i]==0xa5);
    assert(!nxk_volumen_lectura_preparar("grande",&archivo));
    assert(leer_hasta_fin_del_paso(82,&archivo,48,salida)==16);
    nxk_volumen_lectura_olvidar(82);
    fallar_lba=base;
    assert(leer_hasta_fin_del_paso(82,&archivo,64,salida)==-1);
    fallar_lba=UINT32_MAX;
}

static uint32_t siguiente_aleatorio(uint32_t *estado) {
    uint32_t x=*estado;
    x^=x<<13; x^=x>>17; x^=x<<5;
    *estado=x;
    return x;
}

/* Recorre todos los cambios de un bit y combinaciones reproducibles del encabezado. */
static void probar_mutaciones_cabecera(void) {
    unsigned char original[TAMANO_SECTOR];
    memcpy(original,disco[0],sizeof(original));
    unsigned aceptadas=0;
    for (unsigned i=0;i<TAMANO_SECTOR*8u;++i) {
        memcpy(disco[0],original,sizeof(original));
        unsigned desplazamiento=i/8u;
        disco[0][desplazamiento]^=(unsigned char)(1u<<(i%8u));
        if (desplazamiento<508u) sellar_cabecera();
        int r=nxk_volumen_montar();
        if (!r) { ++aceptadas; verificar_catalogo_mutado(); }
        else assert(r>=-5 && r<=-2);
    }

    uint32_t aleatorio=0x4e584653u;
    for (unsigned caso=0;caso<1024;++caso) {
        memcpy(disco[0],original,sizeof(original));
        unsigned cambios=1u+siguiente_aleatorio(&aleatorio)%4u;
        for (unsigned i=0;i<cambios;++i) {
            uint32_t x=siguiente_aleatorio(&aleatorio);
            unsigned desplazamiento=x%508u;
            disco[0][desplazamiento]=(unsigned char)(x>>16);
        }
        sellar_cabecera();
        int r=nxk_volumen_montar();
        if (!r) { ++aceptadas; verificar_catalogo_mutado(); }
        else assert(r>=-5 && r<=-2);
    }
    assert(aceptadas && aceptadas<5120);
    memcpy(disco[0],original,sizeof(original));
    assert(!nxk_volumen_montar());
    printf("NXFS2 MUTACIONES OK: 4096 bits y 1024 combinaciones, %u cabeceras montables.\n",aceptadas);
}

static void cargar_imagen(const char *ruta) {
    FILE *f=fopen(ruta,"rb");
    assert(f && !fseek(f,0,SEEK_END));
    long bytes=ftell(f);
    assert(bytes>0 && bytes%(long)TAMANO_SECTOR==0);
    sectores=(uint32_t)(bytes/TAMANO_SECTOR);
    assert(sectores<=MAX_SECTORES && !fseek(f,0,SEEK_SET));
    assert(fread(disco,1,(size_t)bytes,f)==(size_t)bytes);
    assert(!fclose(f));
}

static void sellar_sector(unsigned lba) {
    escribir32(disco[lba]+508,fnv(2166136261u,disco[lba],508));
}

/* Dos entradas con contenido idéntico y nombres distintos revelan qué catálogo
 * se publicó. Un resultado fallido nunca debe dejar el nombre anterior visible. */
static void comprobar_banco(unsigned lba,uint32_t generacion_banco,
                            enum nxk_volumen_copia otra) {
    assert(!nxk_volumen_montar());
    unsigned antes=sectores_leidos;
    const struct nxk_volumen_catalogo *info=nxk_volumen_catalogo_actual();
    assert(info && info->banco+1==lba && info->generacion==generacion_banco && info->otra==otra);
    assert(nxk_volumen_estado()==3);
    assert(!strcmp(nxk_volumen_nombre(0),lba==1 ? "previo" : "grande"));
    assert(sectores_leidos==antes);
}

static void comprobar_rechazo(int esperado) {
    assert(nxk_volumen_montar()==esperado);
    assert(nxk_volumen_estado()==-1 && !nxk_volumen_catalogo_actual() && !nxk_volumen_nombre(0));
}

static void probar_catalogos(const char *ruta) {
    cargar_imagen(ruta);
    memcpy(disco[1]+16,"previo",6);
    sellar_sector(1);
    comprobar_banco(2,2,NXK_COPIA_VALIDA);
    probar_lectura_diferida(TAMANO_ARCHIVO);

    for (unsigned lba=1;lba<=2;++lba) {
        unsigned otro=3-lba;
        unsigned char guardado[512],salida[96];
        memcpy(guardado,disco[lba],512);
        fallar_lba=lba;
        comprobar_banco(otro,otro,NXK_COPIA_ILEGIBLE);
        assert(nxk_volumen_leer_parte(nxk_volumen_nombre(0),salida,sizeof(salida),510)==sizeof(salida));
        comprobar_bytes(salida,510,sizeof(salida));
        fallar_lba=UINT32_MAX;
        disco[lba][508]^=1;
        comprobar_banco(otro,otro,NXK_COPIA_INVALIDA);
        fallar_lba=otro;
        comprobar_rechazo(-1);
        fallar_lba=UINT32_MAX;
        memcpy(disco[lba],guardado,512);
        for (unsigned reservado=0;reservado<3;++reservado) {
            escribir32(disco[lba]+16+28,reservado);
            sellar_sector(lba);
            comprobar_banco(otro,otro,NXK_COPIA_INVALIDA);
        }
        memcpy(disco[lba],guardado,512);
    }
    escribir32(disco[1]+12,UINT32_MAX);
    sellar_sector(1);
    comprobar_banco(1,UINT32_MAX,NXK_COPIA_VALIDA);
    assert(!nxk_volumen_montar_anterior());
    assert(nxk_volumen_catalogo_actual()->banco==1 && !strcmp(nxk_volumen_nombre(0),"grande"));
    escribir32(disco[2]+12,UINT32_MAX);
    sellar_sector(2);
    comprobar_rechazo(-2);
    escribir32(disco[2]+12,0);
    sellar_sector(2);
    comprobar_banco(1,UINT32_MAX,NXK_COPIA_INVALIDA);
    disco[1][508]^=1;
    comprobar_rechazo(-2);
    disco[1][508]^=1;

    for (unsigned campo=4;campo<=12;campo+=4) {
        uint32_t original=leer32(disco[0]+campo);
        escribir32(disco[0]+campo,original+1);
        sellar_sector(0);
        unsigned antes=sectores_leidos;
        comprobar_rechazo(-2);
        assert(sectores_leidos==antes+1);
        escribir32(disco[0]+campo,original);
    }
    sellar_sector(0);
    comprobar_banco(1,UINT32_MAX,NXK_COPIA_INVALIDA);
    ++generacion;
    assert(!nxk_volumen_catalogo_actual() && nxk_volumen_estado()==-1);
    puts("NXFC1 HOST OK: seleccion, recuperacion por banco, metadatos reservados, empate, generacion maxima y lectura diferida.");
}

int main(int argc,char **argv) {
    assert(argc==3);
    cargar_imagen(argv[1]);
    assert(leer32(disco[0]+4)==2 && leer32(disco[0]+8)==3);

    /* Un archivo ajeno no puede ocupar la tabla de sumas del archivo grande. */
    unsigned char *segunda=disco[0]+16+40;
    uint32_t grande_lba=leer32(disco[0]+16+28);
    uint32_t grande_longitud=leer32(disco[0]+16+24);
    uint32_t tabla_lba=grande_lba+(grande_longitud+511u)/512u;
    uint32_t segunda_lba=leer32(segunda+28);

    /* Cabecera alterada y disco truncado se rechazan durante el montaje. */
    disco[0][100]^=1;
    assert(nxk_volumen_montar()==-2);
    disco[0][100]^=1;

    escribir32(segunda+28,tabla_lba);
    sellar_cabecera();
    assert(nxk_volumen_montar()==-5);
    escribir32(segunda+28,segunda_lba);
    sellar_cabecera();
    uint32_t sectores_completos=sectores;
    sectores=tabla_lba+1u;
    assert(nxk_volumen_montar()==-4);
    sectores=sectores_completos;

    assert(!nxk_volumen_montar() && nxk_volumen_estado()==3);
    uint32_t longitud=0;
    assert(!nxk_volumen_tamano("grande",&longitud) && longitud==TAMANO_ARCHIVO);
    assert(!nxk_volumen_verificar(0));
    assert(!nxk_volumen_tarea_iniciar("grande"));
    for (unsigned i=0;i<1024 && nxk_volumen_tarea_consultar().estado==NXK_VOLUMEN_TAREA_PENDIENTE;++i)
        nxk_volumen_tarea_paso();
    struct nxk_volumen_tarea progreso=nxk_volumen_tarea_consultar();
    assert(progreso.estado==NXK_VOLUMEN_TAREA_VERIFICADA && progreso.leidos==longitud && progreso.total==longitud);

    /* La lectura completa se hace en ventanas acotadas y contiguas. */
    unsigned char salida[4096];
    for (uint32_t pos=0;pos<longitud;) {
        uint32_t n=longitud-pos;
        if (n>sizeof(salida)) n=sizeof(salida);
        int r=nxk_volumen_leer_parte("grande",salida,n,pos);
        assert(r==(int)n);
        comprobar_bytes(salida,pos,n);
        pos+=n;
    }
    assert(nxk_volumen_leer_parte("grande",salida,sizeof(salida),longitud)==0);

    /* El visitante recibe todos los bytes verificados en tramos de 4 KiB. */
    bytes_visitados=0; visitas=0; hash_visitado=2166136261u;
    assert(!nxk_volumen_visitar("grande",visitar));
    assert(bytes_visitados==longitud && visitas>1 && sectores_leidos>0);
    uint32_t hash_esperado=2166136261u;
    for (uint32_t i=0;i<longitud;++i) {
        unsigned char b=dato_esperado(i);
        hash_esperado=fnv(hash_esperado,&b,1);
    }
    assert(hash_visitado==hash_esperado);

    probar_lectura_diferida(longitud);
    probar_serie_completa(grande_lba);
    probar_vigencia_sector(grande_lba);
    probar_precarga_y_visita(grande_lba,leer32(segunda+40+28));

    /* Archivo vacio: tamaño cero, sin lectura de datos ni escritura de salida. */
    assert(!nxk_volumen_tamano("vacio",&longitud) && !longitud);
    memset(salida,0xa5,sizeof(salida));
    assert(nxk_volumen_leer_parte("vacio",salida,sizeof(salida),0)==0);
    for (unsigned i=0;i<sizeof(salida);++i) assert(salida[i]==0xa5);
    assert(!nxk_volumen_verificar(1));

    /* El relleno no usado de la ultima tabla tambien debe ser cero. */
    assert(!nxk_volumen_montar());
    fallar_lba=tabla_lba;
    assert(nxk_volumen_verificar(0)==NXK_VOLUMEN_ERROR_ATA);
    fallar_lba=UINT32_MAX;
    assert(!nxk_volumen_montar());
    disco[tabla_lba+1][36]^=1;
    memset(salida,0xa5,sizeof(salida));
    assert(nxk_volumen_leer_parte("grande",salida,sizeof(salida),0)==NXK_VOLUMEN_HUELLA_INVALIDA);
    for (unsigned i=0;i<sizeof(salida);++i) assert(salida[i]==0xa5);
    disco[tabla_lba+1][36]^=1;
    assert(!nxk_volumen_verificar(0));
    disco[tabla_lba+1][36]^=1;
    assert(nxk_volumen_verificar(0)==NXK_VOLUMEN_HUELLA_INVALIDA);
    disco[tabla_lba+1][36]^=1;

    /* Tabla alterada: el lector falla antes de publicar bytes al llamador. */
    assert(!nxk_volumen_montar());
    fallar_lba=grande_lba;
    memset(salida,0xa5,sizeof(salida));
    assert(nxk_volumen_leer_parte("grande",salida,sizeof(salida),0)==NXK_VOLUMEN_ERROR_ATA);
    for (unsigned i=0;i<sizeof(salida);++i) assert(salida[i]==0xa5);
    fallar_lba=UINT32_MAX;
    assert(!nxk_volumen_montar());
    disco[tabla_lba][0]^=1;
    memset(salida,0xa5,sizeof(salida));
    assert(nxk_volumen_leer_parte("grande",salida,sizeof(salida),0)==NXK_VOLUMEN_HUELLA_INVALIDA);
    for (unsigned i=0;i<sizeof(salida);++i) assert(salida[i]==0xa5);
    disco[tabla_lba][0]^=1;

    /* Datos alterados con tabla correcta tampoco llegan al destino. */
    assert(!nxk_volumen_montar());
    disco[grande_lba][0]^=1;
    memset(salida,0xa5,sizeof(salida));
    assert(nxk_volumen_leer_parte("grande",salida,sizeof(salida),0)==NXK_VOLUMEN_HUELLA_INVALIDA);
    for (unsigned i=0;i<sizeof(salida);++i) assert(salida[i]==0xa5);
    struct nxk_volumen_lectura archivo;
    unsigned char diferido[258];
    assert(!nxk_volumen_lectura_preparar("grande",&archivo));
    memset(diferido,0xa5,sizeof(diferido));
    int r=nxk_volumen_lectura_paso(777,&archivo,0,256,diferido+1);
    for (unsigned i=0;i<16 && r==NXK_VOLUMEN_LECTURA_PENDIENTE;++i) {
        for (unsigned j=0;j<sizeof(diferido);++j) assert(diferido[j]==0xa5);
        r=nxk_volumen_lectura_paso(777,&archivo,0,256,diferido+1);
    }
    assert(r==-1);
    for (unsigned i=0;i<sizeof(diferido);++i) assert(diferido[i]==0xa5);
    nxk_volumen_lectura_olvidar(777);
    disco[grande_lba][0]^=1;

    probar_mutaciones_cabecera();
    assert(!nxk_volumen_catalogo_actual());
    probar_catalogos(argv[2]);

    puts("NXFS2 HOST OK: 70 KB, tabla de varios sectores, lectura secuencial y diferida, archivo vacio, solapamiento y corrupcion sin copia.");
    return 0;
}
