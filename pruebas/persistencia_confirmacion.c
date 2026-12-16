/* Prueba NXPD1 con sectores en caché y en medio estable, sin dispositivos reales. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "archivos.h"
#include "ata.h"
#include "persistencia.h"
#include "tareas.h"

#define TAMANO 512u
#define SECTORES 19u
#define CABECERA_NUEVA 10u

enum fallo {
    NINGUNO, ANTES_CABECERA, CABECERA_PARCIAL, FLUSH_PIERDE, FLUSH_CONSERVA,
    FLUSH_PERSISTE, RELECTURA
};
static unsigned char estable[SECTORES][TAMANO], cache[SECTORES][TAMANO];
static unsigned char anterior[SECTORES][TAMANO];
static struct nxk_archivo_imagen ram[8];
static enum fallo fallo;
static unsigned barreras, escrituras, lecturas, importaciones;
static int error_lectura,error_barrera;

static void poner32(unsigned char *p,uint32_t n) {
    for (unsigned i=0;i<4;++i) p[i]=(unsigned char)(n>>(i*8));
}
static uint32_t huella(const unsigned char *p,unsigned n) {
    uint32_t h=2166136261u;
    while (n--) h=(h^*p++)*16777619u;
    return h;
}
static void archivo(const char *valor) {
    memset(ram,0,sizeof(ram));
    memcpy(ram[0].nombre,"nota",5);
    ram[0].longitud=(uint32_t)strlen(valor);
    memcpy(ram[0].datos,valor,ram[0].longitud);
}
uint32_t nxk_tarea_actual(void) { return 0; }
int nxk_equal(const char *a,const char *b) { return !strcmp(a,b); }
int nxk_archivos_exportar(struct nxk_archivo_imagen *salida) {
    memcpy(salida,ram,sizeof(ram));
    return 0;
}
int nxk_archivos_importar(const struct nxk_archivo_imagen *entrada) {
    memcpy(ram,entrada,sizeof(ram));
    ++importaciones;
    return 0;
}
int nxk_ata_identificar(unsigned unidad,struct nxk_ata_info *info) {
    assert(unidad==1);
    info->sectores=SECTORES;
    return 0;
}
int nxk_ata_leer_sector(unsigned unidad,uint32_t lba,void *destino) {
    assert(unidad==1 && lba<SECTORES);
    ++lecturas;
    if (error_lectura) return -3;
    memcpy(destino,cache[lba],TAMANO);
    return 0;
}
int nxk_ata_escribir_sector(unsigned unidad,uint32_t lba,const void *origen) {
    assert(unidad==1 && lba && lba<SECTORES);
    ++escrituras;
    if (fallo==ANTES_CABECERA && lba==11) return -3;
    if (fallo==CABECERA_PARCIAL && lba==CABECERA_NUEVA) {
        memcpy(cache[lba],origen,32);
        return -3;
    }
    memcpy(cache[lba],origen,TAMANO);
    return 0;
}
int nxk_ata_sincronizar(unsigned unidad) {
    assert(unidad==1);
    ++barreras;
    if (error_barrera) return -3;
    if (barreras==2) {
        if (fallo==FLUSH_PIERDE) {
            memcpy(cache,estable,sizeof(cache));
            return -3;
        }
        if (fallo==FLUSH_CONSERVA) return -3;
        if (fallo==RELECTURA) error_lectura=1;
    }
    memcpy(estable,cache,sizeof(estable));
    return barreras==2 && fallo==FLUSH_PERSISTE ? -3 : 0;
}

static void preparar(void) {
    memcpy(estable,anterior,sizeof(estable));
    memcpy(cache,anterior,sizeof(cache));
    fallo=NINGUNO;
    barreras=escrituras=lecturas=importaciones=0;
    error_lectura=0;
    archivo("nueva");
}
static void comprobar(enum fallo modo,int esperado,const char *contenido) {
    preparar();
    fallo=modo;
    assert(nxk_persistencia_guardar()==NXK_PERSISTENCIA_INCIERTA);
    unsigned l=lecturas,e=escrituras,b=barreras;
    assert(nxk_persistencia_cargar()==NXK_PERSISTENCIA_INCIERTA);
    assert(nxk_persistencia_guardar()==NXK_PERSISTENCIA_INCIERTA);
    assert(lecturas==l && escrituras==e && barreras==b && !importaciones);
    error_lectura=1;
    assert(nxk_persistencia_resolver()==NXK_PERSISTENCIA_INCIERTA && barreras==b);
    error_lectura=0;
    fallo=NINGUNO;
    archivo("en RAM");
    error_barrera=1;
    assert(nxk_persistencia_resolver()==NXK_PERSISTENCIA_INCIERTA);
    assert(barreras==b+1 && nxk_persistencia_cargar()==NXK_PERSISTENCIA_INCIERTA);
    error_barrera=0;
    assert(nxk_persistencia_resolver()==esperado);
    assert(escrituras==e && barreras==b+2 && !importaciones);
    assert(!strcmp((const char *)ram[0].datos,"en RAM"));
    assert(nxk_persistencia_resolver()==NXK_PERSISTENCIA_SIN_PENDIENTE);
    assert(!nxk_persistencia_cargar() && importaciones==1);
    assert(!strcmp((const char *)ram[0].datos,contenido));
}
int main(void) {
    memcpy(cache[0],"NXPD0001",8);
    poner32(cache[0]+8,1); poner32(cache[0]+12,SECTORES);
    poner32(cache[0]+16,8); poner32(cache[0]+20,TAMANO);
    poner32(cache[0]+508,huella(cache[0],508));
    assert(nxk_persistencia_resolver()==NXK_PERSISTENCIA_SIN_PENDIENTE && !lecturas);
    archivo("anterior");
    assert(!nxk_persistencia_guardar());
    memcpy(anterior,estable,sizeof(anterior));

    preparar();
    fallo=ANTES_CABECERA;
    assert(nxk_persistencia_guardar()==-4);
    assert(nxk_persistencia_resolver()==NXK_PERSISTENCIA_SIN_PENDIENTE && !barreras);
    assert(!memcmp(estable,anterior,sizeof(anterior)));

    comprobar(CABECERA_PARCIAL,NXK_PERSISTENCIA_ANTERIOR,"anterior");
    comprobar(FLUSH_PIERDE,NXK_PERSISTENCIA_ANTERIOR,"anterior");
    comprobar(FLUSH_CONSERVA,0,"nueva");
    comprobar(FLUSH_PERSISTE,0,"nueva");
    comprobar(RELECTURA,0,"nueva");

    preparar();
    fallo=FLUSH_PERSISTE;
    assert(nxk_persistencia_guardar()==NXK_PERSISTENCIA_INCIERTA);
    /* Un catálogo válido de la misma generación con otro contenido no
     * confirma nuestro intento. La resolución conserva el estado pendiente. */
    unsigned char cabecera[TAMANO];
    memcpy(cabecera,cache[CABECERA_NUEVA],sizeof(cabecera));
    cache[11][32]='X';
    poner32(cache[CABECERA_NUEVA]+16,huella((const unsigned char *)cache+11*TAMANO,4096));
    poner32(cache[CABECERA_NUEVA]+508,huella(cache[CABECERA_NUEVA],508));
    assert(nxk_persistencia_resolver()==NXK_PERSISTENCIA_INCIERTA && barreras==2);
    cache[11][32]='n';
    memcpy(cache[CABECERA_NUEVA],cabecera,sizeof(cabecera));
    fallo=NINGUNO;
    assert(!nxk_persistencia_resolver() && barreras==3);
    puts("NXPD1 HOST OK: cabecera parcial, caché volátil, FLUSH incierto y relectura.");
    return 0;
}
