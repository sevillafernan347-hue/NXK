/* Imagen de ensayo para OVMF. Ejecuta el cargador real con una reserva
 * competidora y luego con una clave de mapa caducada en el primer intento. */
#define efi_main iniciar_nxk
#include "../boot/uefi.c"
#undef efi_main

static struct servicios *original;
static unsigned intentos;
static estado salir_con_reintento(void *imagen,size_t clave) {
    if (!intentos++) {
        estado r=original->salir(imagen,clave^1u);
        if (r!=PARAMETRO) for (;;) __asm__ volatile("cli; hlt");
        return r;
    }
    return original->salir(imagen,clave);
}
static void copiar(void *destino,const void *origen,size_t n) {
    unsigned char *d=destino;
    const unsigned char *o=origen;
    while (n--) *d++=*o++;
}
estado efi_main(void *imagen,struct sistema *s) {
    original=s->boot;
    uint64_t obstaculo=0x100000;
    if (original->reservar(2,2,1,&obstaculo)!=EXITO) return INCOMPATIBLE;
    /* Bloquear la pila habitual y obligar a devolver la alternativa
     * cuando falle la reserva siguiente. */
    uint64_t pila=0x80000;
    if (original->reservar(2,2,16,&pila)!=EXITO) {
        original->liberar(obstaculo,1);
        return INCOMPATIBLE;
    }
    estado r=iniciar_nxk(imagen,s);
    if (original->liberar(pila,16)!=EXITO) return INVALIDO;
    uint64_t alternativa=0x70000;
    if (original->reservar(2,2,16,&alternativa)!=EXITO ||
        original->liberar(alternativa,16)!=EXITO) return INVALIDO;
    original->liberar(obstaculo,1);
    if (r==EXITO) return INVALIDO;
    for (unsigned i=0;i<3;++i) {
        uint64_t base=fijas[i].base;
        if (original->reservar(2,2,fijas[i].paginas,&base)!=EXITO) return INVALIDO;
        if (original->liberar(base,fijas[i].paginas)!=EXITO) return INVALIDO;
    }
    aviso(s,u"NXK PRUEBA UEFI: reservas recuperadas.\r\n");
    struct servicios bs;
    struct sistema sistema;
    copiar(&bs,original,sizeof bs);
    copiar(&sistema,s,sizeof sistema);
    bs.salir=salir_con_reintento;
    sistema.boot=&bs;
    return iniciar_nxk(imagen,&sistema);
}
