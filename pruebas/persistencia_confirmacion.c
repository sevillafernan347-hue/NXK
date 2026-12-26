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
    FLUSH_PERSISTE, RELECTURA, DATOS_CAMBIADOS, LECTURA_DATOS, CORTE_DATOS
};
static unsigned char estable[SECTORES][TAMANO], cache[SECTORES][TAMANO];
static unsigned char anterior[SECTORES][TAMANO];
static struct nxk_archivo_imagen ram[8];
static enum fallo fallo;
static unsigned objetivo,cortar_en,bytes_corte,fallar_barrera;
static unsigned barreras, escrituras, lecturas, importaciones, exportaciones, tarea;
static unsigned barrera_lectura=1;
static int error_lectura,error_barrera,error_importacion,error_exportacion;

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
uint32_t nxk_tarea_actual(void) { return tarea; }
int nxk_equal(const char *a,const char *b) { return !strcmp(a,b); }
int nxk_archivos_exportar(struct nxk_archivo_imagen *salida) {
    ++exportaciones;
    if (error_exportacion) return -1;
    memcpy(salida,ram,sizeof(ram));
    return 0;
}
int nxk_archivos_importar(const struct nxk_archivo_imagen *entrada) {
    if (error_importacion) return -3;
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
    if (error_lectura || (fallo==LECTURA_DATOS && barreras==barrera_lectura && lba==objetivo)) return -3;
    memcpy(destino,cache[lba],TAMANO);
    return 0;
}
int nxk_ata_escribir_sector(unsigned unidad,uint32_t lba,const void *origen) {
    assert(unidad==1 && lba && lba<SECTORES);
    ++escrituras;
    if (escrituras==cortar_en) {
        memcpy(cache[lba],origen,bytes_corte);
        memcpy(estable,cache,sizeof(estable));
        return -3;
    }
    if (fallo==ANTES_CABECERA && lba==11) return -3;
    if (fallo==CABECERA_PARCIAL && lba==CABECERA_NUEVA && barreras==2) {
        memcpy(cache[lba],origen,32);
        return -3;
    }
    if (fallo==CORTE_DATOS && lba==objetivo) {
        memcpy(cache[lba],origen,64);
        memcpy(estable,cache,sizeof(estable));
        return -3;
    }
    memcpy(cache[lba],origen,TAMANO);
    if (fallo==DATOS_CAMBIADOS && lba==objetivo) cache[lba][511]^=1;
    return 0;
}
int nxk_ata_sincronizar(unsigned unidad) {
    assert(unidad==1);
    ++barreras;
    if (error_barrera || barreras==fallar_barrera) return -3;
    if (barreras==3) {
        if (fallo==FLUSH_PIERDE) {
            memcpy(cache,estable,sizeof(cache));
            return -3;
        }
        if (fallo==FLUSH_CONSERVA) return -3;
        if (fallo==RELECTURA) error_lectura=1;
    }
    memcpy(estable,cache,sizeof(estable));
    return barreras==3 && fallo==FLUSH_PERSISTE ? -3 : 0;
}

static void preparar(void) {
    memcpy(estable,anterior,sizeof(estable));
    memcpy(cache,anterior,sizeof(cache));
    fallo=NINGUNO;
    barreras=escrituras=lecturas=importaciones=exportaciones=0;
    barrera_lectura=1;
    error_lectura=0;
    archivo("nueva");
}
static void comprobar(enum fallo modo,int esperado,const char *contenido) {
    preparar();
    fallo=modo;
    assert(nxk_persistencia_guardar()==NXK_PERSISTENCIA_INCIERTA);
    unsigned l=lecturas,e=escrituras,b=barreras;
    struct nxk_estado_persistencia estado={42,43,0,0};
    assert(nxk_persistencia_consultar(&estado)==NXK_PERSISTENCIA_INCIERTA);
    assert(nxk_persistencia_cargar_anterior()==NXK_PERSISTENCIA_INCIERTA);
    struct nxk_diferencias d={0};
    assert(nxk_persistencia_comparar(&d)==NXK_PERSISTENCIA_INCIERTA);
    assert(nxk_persistencia_reparar()==NXK_PERSISTENCIA_INCIERTA);
    struct nxk_catalogo_persistencia c={0};
    assert(nxk_persistencia_listar(0,&c)==NXK_PERSISTENCIA_INCIERTA);
    assert(nxk_persistencia_recuperar(0,"nota","otra")==NXK_PERSISTENCIA_INCIERTA);
    assert(estado.actual==42 && estado.anterior==43);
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
/* Fallar en ambos sentidos, perder la caché y comprobar la copia previa.
 * Después de cada fallo se debe poder volver a guardar. */
static void cortes(void) {
    for (unsigned banco=0;banco<2;++banco)
        for (unsigned i=0;i<8;++i)
            for (unsigned modo=DATOS_CAMBIADOS;modo<=CORTE_DATOS;++modo) {
                preparar();
                if (!banco) {
                    archivo("segunda");
                    assert(!nxk_persistencia_guardar());
                }
                unsigned char original[SECTORES][TAMANO];
                memcpy(original,estable,sizeof(original));
                archivo("intento");
                /* Todas las escrituras cambian bytes, incluso el último sector. */
                for (unsigned k=1;k<8;++k) {
                    ram[k]=ram[0];
                    ram[k].nombre[3]=(char)('0'+k);
                    ram[k].datos[0]=(unsigned char)('A'+k);
                }
                barreras=escrituras=0;
                /* B aún vacío requiere anulación previa, A válido no. */
                barrera_lectura=1+banco;
                objetivo=2+9*banco+i;
                fallo=(enum fallo)modo;
                assert(nxk_persistencia_guardar()==-4);
                assert(!importaciones && !strcmp((char *)ram[0].datos,"intento"));
                if (modo==CORTE_DATOS) assert(estable[objetivo][32]==ram[i].datos[0]);
                assert(escrituras==banco+(modo==CORTE_DATOS ? i+1 : 8));
                assert(barreras==banco+(modo==CORTE_DATOS ? 0u : 1u));
                assert(nxk_persistencia_resolver()==NXK_PERSISTENCIA_SIN_PENDIENTE);
                for (unsigned j=0;j<SECTORES;++j)
                    if (j<2+9*banco || j>=10+9*banco)
                        assert(!memcmp(estable[j],original[j],TAMANO));
                fallo=NINGUNO;
                memcpy(cache,estable,sizeof(cache));
                assert(!nxk_persistencia_cargar());
                assert(!strcmp((char *)ram[0].datos,banco ? "anterior" : "segunda"));
                archivo("reintento");
                assert(!nxk_persistencia_guardar());
                memcpy(cache,estable,sizeof(cache));
                archivo("temporal");
                assert(!nxk_persistencia_cargar());
                assert(!strcmp((char *)ram[0].datos,"reintento"));
            }
    puts("NXPD1: 48 fallos de datos, recuperaciones y reintentos OK");
}
static void primer_guardado(void) {
    unsigned char limpio[SECTORES][TAMANO];
    memcpy(limpio,cache,sizeof(limpio));
    unsigned casos=0;
    /* La primera barrera no basta si la lectura falla o devuelve bytes
     * distintos. No debe emitirse ningún sector de datos en ese caso. */
    for (unsigned i=0;i<2;++i) {
        memcpy(cache,limpio,sizeof(cache));
        fallo=i ? LECTURA_DATOS : DATOS_CAMBIADOS;
        objetivo=1;
        escrituras=barreras=0;
        archivo("testigo");
        assert(nxk_persistencia_guardar()==-4);
        assert(escrituras==1 && barreras==1);
        assert(!memcmp(estable[2],limpio[2],TAMANO));
        assert(nxk_persistencia_resolver()==NXK_PERSISTENCIA_SIN_PENDIENTE);
        assert(!strcmp((char *)ram[0].datos,"testigo"));
    }
    fallo=NINGUNO;
    /* 1 marca, 2..9 datos, 10 cabecera, 11..13 cortes en FLUSH. */
    for (unsigned paso=1;paso<=13;++paso) {
        unsigned limite=paso==10 ? 507 : paso>10 ? 0 : 512;
        for (unsigned bytes=0;bytes<=limite;++bytes) {
            memcpy(estable,limpio,sizeof(estable));
            memcpy(cache,limpio,sizeof(cache));
            escrituras=barreras=importaciones=0;
            archivo("inicial");
            for (unsigned i=1;i<8;++i) {
                ram[i]=ram[0];
                ram[i].nombre[3]=(char)('0'+i);
            }
            cortar_en=paso<=10 ? paso : 0;
            fallar_barrera=paso>10 ? paso-10 : 0;
            bytes_corte=bytes;
            int r=nxk_persistencia_guardar();
            assert(r==((paso==10 || paso==13) ? NXK_PERSISTENCIA_INCIERTA : -4));
            cortar_en=fallar_barrera=0;
            memcpy(cache,estable,sizeof(cache));
            if (r==NXK_PERSISTENCIA_INCIERTA)
                assert(nxk_persistencia_resolver()==NXK_PERSISTENCIA_ANTERIOR);
            assert(nxk_persistencia_cargar()==1 && !importaciones);
            assert(!strcmp((char *)ram[0].datos,"inicial"));
            archivo("segundo intento");
            assert(!nxk_persistencia_guardar());
            memcpy(cache,estable,sizeof(cache));
            archivo("temporal");
            assert(!nxk_persistencia_cargar());
            assert(!strcmp((char *)ram[0].datos,"segundo intento"));
            ++casos;
        }
    }
    printf("NXPD1 primer guardado: %u cortes y reintentos OK\n",casos);
    memcpy(cache,limpio,sizeof(cache));
    memcpy(estable,limpio,sizeof(estable));
    barreras=escrituras=importaciones=0;
}
static void comparar(void) {
    preparar();
    struct nxk_diferencias d={41,42,43};
    assert(nxk_persistencia_comparar(0)==-1);
    tarea=1;
    assert(nxk_persistencia_comparar(&d)==-7 && nxk_persistencia_reparar()==-7 && !lecturas);
    tarea=0;
    error_lectura=1;
    assert(nxk_persistencia_comparar(&d)==-4 && nxk_persistencia_reparar()==-4);
    assert(d.nuevos==41 && d.modificados==42 && d.ausentes==43);
    error_lectura=0;
    archivo("anterior");
    ram[7]=ram[0];
    memset(ram,0,sizeof(ram[0]));
    assert(!nxk_persistencia_comparar(&d) && !d.nuevos && !d.modificados && !d.ausentes);
    ram[7].datos[7]='X';
    assert(!nxk_persistencia_comparar(&d) && d.modificados==1);
    ram[7].longitud=0;
    assert(!nxk_persistencia_comparar(&d) && d.modificados==1);
    ram[7].nombre[0]='m';
    assert(!nxk_persistencia_comparar(&d) && d.nuevos==1 && !d.modificados && d.ausentes==1);
    assert(!escrituras && !importaciones && !barreras);
    assert(!memcmp(anterior,cache,sizeof(cache)));
    preparar();
    ram[0].longitud=256;
    ram[0].datos[255]=0x80;
    assert(!nxk_persistencia_guardar());
    assert(!nxk_persistencia_comparar(&d) && !d.modificados);
    ram[0].datos[255]=0x81;
    assert(!nxk_persistencia_comparar(&d) && d.modificados==1);
    preparar();
    ram[0].longitud=257;
    assert(nxk_persistencia_guardar()==-6 && !escrituras);
    puts("NXPD1 comparacion por nombre y rechazo de RAM invalida OK");
}

/* Reintentar sin apagar: la caché ya puede devolver ceros aunque la
 * primera barrera de anulación haya fallado. No emitir datos todavía. */
static void barrera_destino(void) {
    for (unsigned reparar=0;reparar<=1;++reparar) {
        int (*operacion)(void)=reparar ? nxk_persistencia_reparar : nxk_persistencia_guardar;
        for (unsigned modo=0;modo<3;++modo) {
            preparar();
            cache[10][0]=0x44;
            memcpy(estable,cache,sizeof(cache));
            objetivo=10;
            if (!modo) fallar_barrera=1;
            else fallo=modo==1 ? DATOS_CAMBIADOS : LECTURA_DATOS;
            assert(operacion()==-4 && escrituras==1 && barreras==1);
            assert(!memcmp(estable[11],anterior[11],512));
            if (!modo) assert(estable[10][0]==0x44 && !cache[10][0]);
            fallo=NINGUNO;
            fallar_barrera=2;
            assert(operacion()==-4 && escrituras==2 && barreras==2);
            fallar_barrera=0;
            assert(!operacion() && escrituras==12 && barreras==5);
            assert(!memcmp(estable[1],anterior[1],512));
            assert(!nxk_persistencia_cargar());
            assert(!strcmp((char *)ram[0].datos,reparar ? "anterior" : "nueva"));
        }
    }
    puts("NXPD1 anulacion: barrera, corrupcion y lectura fallida sin reiniciar OK");
}

/* El destino tiene una cabecera de generación 99 cuya huella se volvería
 * válida al recuperar los datos. Tras cada corte solo admitir 1 o 2. */
static void reparaciones(void) {
    unsigned casos=0;
    for (unsigned b=0;b<2;++b) {
        unsigned origen=1+9*b,destino=1+9*(1-b);
        for (unsigned paso=1;paso<=13;++paso) {
            unsigned limite=paso>10 ? 0 : 512;
            for (unsigned bytes=0;bytes<=limite;++bytes) {
                preparar();
                memcpy(cache[10],anterior[1],512);
                for (unsigned i=0;i<8;++i)
                    memcpy(cache[11+i],anterior[2+i],512);
                poner32(cache[destino]+8,99);
                poner32(cache[destino]+508,huella(cache[destino],508));
                for (unsigned i=1;i<=8;++i) cache[destino+i][32]^=1;
                memcpy(estable,cache,sizeof(cache));
                cortar_en=paso<=10 ? paso : 0;
                fallar_barrera=paso>10 ? paso-10 : 0;
                bytes_corte=bytes;
                int r=nxk_persistencia_reparar();
                assert(r==((paso==10 || paso==13) ? NXK_PERSISTENCIA_INCIERTA : -4));
                cortar_en=fallar_barrera=0;
                memcpy(cache,estable,sizeof(cache));
                if (r==NXK_PERSISTENCIA_INCIERTA) {
                    assert(nxk_persistencia_reparar()==NXK_PERSISTENCIA_INCIERTA);
                    int res=nxk_persistencia_resolver();
                    assert(res==0 || res==NXK_PERSISTENCIA_ANTERIOR);
                }
                struct nxk_estado_persistencia e;
                assert(!nxk_persistencia_consultar(&e));
                assert(e.actual==1 || (paso==10 && e.actual==2 && e.anterior==1));
                if (e.actual==1) assert(!nxk_persistencia_reparar());
                assert(!nxk_persistencia_consultar(&e) && e.actual==2 && e.anterior==1);
                unsigned esc=escrituras;
                assert(nxk_persistencia_reparar()==2 && escrituras==esc);
                assert(!importaciones && !exportaciones && !strcmp((char *)ram[0].datos,"nueva"));
                assert(!memcmp(estable[0],anterior[0],512));
                for (unsigned i=0;i<=8;++i) {
                    assert(!memcmp(estable[origen+i],anterior[1+i],512));
                    if (i) assert(!memcmp(estable[destino+i],anterior[1+i],512));
                }
                ++casos;
            }
        }
    }
    preparar();
    fallo=FLUSH_PERSISTE;
    assert(nxk_persistencia_reparar()==NXK_PERSISTENCIA_INCIERTA);
    cache[1][0]=0;
    assert(nxk_persistencia_resolver()==-9);
    assert(nxk_persistencia_resolver()==NXK_PERSISTENCIA_SIN_PENDIENTE);
    assert(!nxk_persistencia_cargar() && !strcmp((char *)ram[0].datos,"anterior"));
    printf("NXPD1 reparacion bidireccional: %u cortes y reintentos OK\n",casos);
}
/* La operación selectiva conserva la RAM y el disco si falla cualquier fase. */
static void selectiva(void) {
    preparar();
    struct nxk_catalogo_persistencia c={0};
    c.cantidad=99;
    assert(nxk_persistencia_listar(0,0)==NXK_ARGUMENTO_INVALIDO);
    assert(nxk_persistencia_listar(2,&c)==NXK_ARGUMENTO_INVALIDO);
    assert(nxk_persistencia_recuperar(-1,"nota","otra")==NXK_ARGUMENTO_INVALIDO);
    const char *malos[]={0,"","a b","A","/","123456789012345678901234"};
    for (unsigned i=0;i<sizeof(malos)/sizeof(*malos);++i) {
        assert(nxk_persistencia_recuperar(0,malos[i],"otra")==NXK_ARGUMENTO_INVALIDO);
        assert(nxk_persistencia_recuperar(0,"nota",malos[i])==NXK_ARGUMENTO_INVALIDO);
    }
    tarea=1;
    assert(nxk_persistencia_listar(0,&c)==-7);
    assert(nxk_persistencia_recuperar(0,"nota","otra")==-7 && !lecturas);
    tarea=0;
    assert(nxk_persistencia_listar(1,&c)==NXK_SIN_COPIA);
    assert(nxk_persistencia_recuperar(1,"nota","otra")==NXK_SIN_COPIA);
    /* Lectura fallida del último sector del otro banco. */
    barrera_lectura=0; fallo=LECTURA_DATOS; objetivo=18;
    assert(nxk_persistencia_listar(0,&c)==-4 && c.cantidad==99);
    assert(nxk_persistencia_recuperar(0,"nota","otra")==-4);
    fallo=NINGUNO;
    assert(nxk_persistencia_recuperar(0,"ausente","otra")==NXK_SIN_ARCHIVO);
    assert(!importaciones && !exportaciones && !escrituras);
    assert(!nxk_persistencia_listar(0,&c) && c.generacion==1 && c.cantidad==1);
    assert(!strcmp(c.archivos[0].nombre,"nota") && c.archivos[0].longitud==8);
    ram[7]=ram[0];
    memset(&ram[0],0,sizeof(ram[0]));
    struct nxk_archivo_imagen antes[8];
    memcpy(antes,ram,sizeof(antes));
    assert(nxk_persistencia_recuperar(0,"nota","nota")==NXK_DESTINO_OCUPADO);
    error_exportacion=1;
    assert(nxk_persistencia_recuperar(0,"nota","otra")==-6);
    error_exportacion=0; error_importacion=1;
    assert(nxk_persistencia_recuperar(0,"nota","otra")==-6);
    error_importacion=0;
    assert(!memcmp(ram,antes,sizeof(ram)) && !importaciones && !escrituras && !barreras);
    assert(!nxk_persistencia_recuperar(0,"nota","otra"));
    assert(!strcmp(ram[0].nombre,"otra") && !strcmp((char *)ram[0].datos,"anterior"));
    assert(!memcmp(ram+1,antes+1,7*sizeof(*ram)) && importaciones==1);
    assert(!memcmp(anterior,cache,sizeof(cache)));
    /* Registros dispersos, nombre máximo, archivo vacío y NUL interno. */
    const char *largo="12345678901234567890123";
    memcpy(ram[0].nombre,largo,24);
    ram[0].longitud=256;
    for (unsigned i=0;i<256;++i) ram[0].datos[i]=(unsigned char)i;
    memset(ram[7].datos,0,256);
    ram[7].longitud=0;
    assert(!nxk_persistencia_guardar());
    escrituras=barreras=0;
    memset(ram,0,sizeof(ram));
    assert(!nxk_persistencia_listar(0,&c) && c.generacion==2 && c.cantidad==2);
    assert(c.archivos[0].longitud==256 && !strcmp(c.archivos[0].nombre,largo));
    assert(!c.archivos[1].longitud && !strcmp(c.archivos[1].nombre,"nota"));
    assert(!nxk_persistencia_recuperar(0,largo,largo));
    for (unsigned i=0;i<256;++i) assert(ram[0].datos[i]==i);
    assert(!nxk_persistencia_recuperar(0,"nota","vacia") && !ram[1].longitud);
    for (unsigned i=2;i<8;++i) {
        char s[]="n0";
        s[1]=(char)('0'+i);
        assert(!nxk_persistencia_recuperar(1,"nota",s));
        assert(!strcmp((char *)ram[i].datos,"anterior"));
    }
    memcpy(antes,ram,sizeof(ram));
    assert(nxk_persistencia_recuperar(0,"nota","nueve")==NXK_RAM_LLENA);
    assert(!memcmp(ram,antes,sizeof(ram)) && !escrituras && !barreras);
    puts("NXPD1 catalogo y recuperacion selectiva sin sobrescritura OK");
}
int main(void) {
    memcpy(cache[0],"NXPD0001",8);
    poner32(cache[0]+8,1); poner32(cache[0]+12,SECTORES);
    poner32(cache[0]+16,8); poner32(cache[0]+20,TAMANO);
    poner32(cache[0]+508,huella(cache[0],508));
    assert(nxk_persistencia_resolver()==NXK_PERSISTENCIA_SIN_PENDIENTE && !lecturas);
    primer_guardado();
    archivo("anterior");
    assert(!nxk_persistencia_guardar());
    memcpy(anterior,estable,sizeof(anterior));
    selectiva();
    comparar();
    barrera_destino();
    reparaciones();
    cortes();
    preparar();
    struct nxk_estado_persistencia estado={0};
    assert(nxk_persistencia_consultar(0)==-1);
    assert(!nxk_persistencia_consultar(&estado));
    assert(estado.actual==1 && !estado.anterior && !estado.banco_danado);
    assert(nxk_persistencia_cargar_anterior()==1 && !importaciones);
    assert(!escrituras && !barreras && !strcmp((char *)ram[0].datos,"nueva"));
    assert(!nxk_persistencia_guardar());
    unsigned e=escrituras,b=barreras;
    error_lectura=1;
    assert(nxk_persistencia_consultar(&estado)==-4 && estado.actual==1);
    assert(nxk_persistencia_cargar_anterior()==-4 && !importaciones);
    error_lectura=0;
    assert(!nxk_persistencia_consultar(&estado) && estado.actual==2 && estado.anterior==1);
    assert(!nxk_persistencia_cargar_anterior() && !strcmp((char *)ram[0].datos,"anterior"));
    assert(!nxk_persistencia_cargar() && !strcmp((char *)ram[0].datos,"nueva"));
    cache[11][32]^=1;
    assert(!nxk_persistencia_consultar(&estado) && estado.actual==1 && estado.banco_danado);
    assert(nxk_persistencia_cargar_anterior()==1 && importaciones==2);
    assert(escrituras==e && barreras==b && !strcmp((char *)ram[0].datos,"nueva"));
    puts("NXPD1 estado y recuperacion anterior sin escrituras OK");

    preparar();
    fallo=ANTES_CABECERA;
    assert(nxk_persistencia_guardar()==-4);
    assert(nxk_persistencia_resolver()==NXK_PERSISTENCIA_SIN_PENDIENTE && barreras==1);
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
    assert(nxk_persistencia_resolver()==NXK_PERSISTENCIA_INCIERTA && barreras==3);
    cache[11][32]='n';
    memcpy(cache[CABECERA_NUEVA],cabecera,sizeof(cabecera));
    fallo=NINGUNO;
    assert(!nxk_persistencia_resolver() && barreras==4);
    puts("NXPD1 HOST OK: cabecera parcial, caché volátil, FLUSH incierto y relectura.");
    return 0;
}
