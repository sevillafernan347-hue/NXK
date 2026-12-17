/* Mide ambas rutinas sobre los mismos bytes, en el anfitrión de pruebas. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <windows.h>
#include "../boot/crc32_uefi.h"

static uint32_t por_bits(const unsigned char *datos,size_t longitud) {
    uint32_t crc=UINT32_MAX;
    while (longitud--) {
        crc^=*datos++;
        for (unsigned i=0;i<8;++i) crc=(crc>>1)^((0u-(crc&1u))&0xedb88320u);
    }
    return ~crc;
}

typedef uint32_t (*calcular)(const unsigned char *,size_t);
static const unsigned vueltas=128;
static double medir(calcular rutina,const unsigned char *datos,size_t n,LONGLONG frecuencia) {
    calcular volatile llamada=rutina;
    LARGE_INTEGER inicio,fin;
    QueryPerformanceCounter(&inicio);
    for (unsigned i=0;i<vueltas;++i) llamada(datos,n);
    QueryPerformanceCounter(&fin);
    return (double)(fin.QuadPart-inicio.QuadPart)*1000000.0/(frecuencia*vueltas);
}
static int ordenar(const void *a,const void *b) {
    double x=*(const double *)a,y=*(const double *)b;
    return (x>y)-(x<y);
}

int main(int argc,char **argv) {
    static unsigned char datos[122881];
    assert(argc==2);
    FILE *f=fopen(argv[1],"rb");
    assert(f);
    size_t n=fread(datos,1,sizeof datos,f);
    assert(!ferror(f) && n>0 && n<sizeof datos && feof(f));
    fclose(f);
    assert(nxk_crc32_uefi((const unsigned char *)"123456789",9)==0xcbf43926u);
    for (size_t i=0;i<64;++i)
        assert(nxk_crc32_uefi(datos+1,i)==por_bits(datos+1,i));
    assert(nxk_crc32_uefi(datos,n)==por_bits(datos,n));
    LARGE_INTEGER reloj;
    assert(QueryPerformanceFrequency(&reloj) && reloj.QuadPart>0);
    double referencia[9],actual[9];
    for (unsigned i=0;i<9;++i) {
        if (i%2==0) referencia[i]=medir(por_bits,datos,n,reloj.QuadPart);
        actual[i]=medir(nxk_crc32_uefi,datos,n,reloj.QuadPart);
        if (i%2) referencia[i]=medir(por_bits,datos,n,reloj.QuadPart);
    }
    qsort(referencia,9,sizeof(double),ordenar);
    qsort(actual,9,sizeof(double),ordenar);
    printf("%zu bytes, CRC %08lx. Medianas en microsegundos por verificacion: "
           "bits %.2f, tabla %.2f (9 series de %u).\n",
           n,(unsigned long)nxk_crc32_uefi(datos,n),referencia[4],actual[4],vueltas);
    return 0;
}
