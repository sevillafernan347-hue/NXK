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

int main(int argc,char **argv) {
    assert(argc==2);
    FILE *f=fopen(argv[1],"rb");
    assert(f && !fseek(f,0,SEEK_END));
    long bytes=ftell(f);
    assert(bytes>0 && bytes%(long)TAMANO_SECTOR==0);
    sectores=(uint32_t)(bytes/TAMANO_SECTOR);
    assert(sectores<=MAX_SECTORES && !fseek(f,0,SEEK_SET));
    assert(fread(disco,1,(size_t)bytes,f)==(size_t)bytes);
    assert(!fclose(f));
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

    puts("NXFS2 HOST OK: 70 KB, tabla de varios sectores, lectura secuencial y diferida, archivo vacio, solapamiento y corrupcion sin copia.");
    return 0;
}
