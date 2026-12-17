/* Consola de texto sobre el framebuffer que entrega el cargador UEFI. */
#include "consola_gop.h"
#include "fuente5x7.h"
#include "nxk.h"

enum { CELDA_X=12, CELDA_Y=16, MAX_COLUMNAS=100, MAX_FILAS=48 };
static char texto[MAX_FILAS][MAX_COLUMNAS];
static volatile uint32_t *pixeles;
static unsigned paso, columnas, filas, fila, columna;
static uint32_t fondo, tinta;

static void dibujar(unsigned f,unsigned c) {
    volatile uint32_t *inicio=pixeles+f*CELDA_Y*paso+c*CELDA_X;
    char caracter=texto[f][c];
    for (unsigned y=0;y<CELDA_Y;++y) {
        unsigned puntos=y<14 ? nxk_glifo_fila(caracter,y/2) : 0;
        volatile uint32_t *linea=inicio+y*paso;
        for (unsigned x=0;x<CELDA_X;++x)
            linea[x]=(puntos&(16u>>(x/2))) ? tinta : fondo;
    }
}

int nxk_consola_gop_iniciar(const struct nxk_gop *modo) {
    if (!nxk_gop_bytes_visibles(modo)) return 0;
    pixeles=(volatile uint32_t *)(uintptr_t)modo->base;
    paso=modo->paso;
    columnas=modo->ancho/CELDA_X;
    filas=modo->alto/CELDA_Y;
    if (columnas>MAX_COLUMNAS) columnas=MAX_COLUMNAS;
    if (filas>MAX_FILAS) filas=MAX_FILAS;
    fondo=modo->formato==NXK_GOP_RGB ? 0x20140c : 0x0c1420;
    tinta=modo->formato==NXK_GOP_RGB ? 0xffe6ad : 0xade6ff;
    for (unsigned y=0;y<modo->alto;++y) {
        volatile uint32_t *linea=pixeles+y*paso;
        for (unsigned x=0;x<modo->ancho;++x) linea[x]=fondo;
    }
    memset(texto,' ',sizeof(texto));
    return 1;
}

void nxk_consola_gop_caracter(char caracter) {
    if (!pixeles) return;
    if (caracter=='\b') {
        if (columna) {
            texto[fila][--columna]=' ';
            dibujar(fila,columna);
        }
    } else if (caracter=='\r') columna=0;
    else if (caracter=='\n') { columna=0; ++fila; }
    else {
        texto[fila][columna]=caracter;
        dibujar(fila,columna);
        if (++columna==columnas) { columna=0; ++fila; }
    }
    if (fila==filas) {
        memmove(texto[0],texto[1],(filas-1)*MAX_COLUMNAS);
        memset(texto[filas-1],' ',MAX_COLUMNAS);
        fila=filas-1;
        /* Leer solo el buffer de texto en RAM, nunca los píxeles de E/S. */
        for (unsigned f=0;f<filas;++f)
            for (unsigned c=0;c<columnas;++c) dibujar(f,c);
    }
}
