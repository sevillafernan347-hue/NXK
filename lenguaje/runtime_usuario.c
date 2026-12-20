/* Runtime propio CPL3. Salida por INT 0x81; finalizacion por INT 0x80.
 * Sin puertos ni informacion del heap kernel. No usa punteros de API ring0. */
#include "nxk_es.h"
#include "espacio_datos.h"
#include "canal_abi.h"
#include "region_abi.h"
static uint32_t escribir(const void *p,uint32_t n) {
    uint32_t r=1;
    __asm__ volatile("int $0x81":"+a"(r):"b"(p),"c"(n):"memory","cc");
    return r;
}
/* Estos intrinsecos permiten inspeccionar errores del servicio sin abortar.
 * Un kernel anterior que no ofrece el servicio si termina explicitamente;
 * no se debe presentar ese caso como un plazo vencido o una lectura vacia. */
static uint32_t resultado_buffer(uint32_t resultado) {
    if (resultado==UINT32_C(0xfffffffe)) nxk_es_fallo(0);
    return resultado;
}
/* El arranque guarda el perfil en la cima de la pila CPL3. Es una ayuda
 * local para detectar errores, nunca una autorización para el núcleo. */
static int direccion_datos(uint32_t p,uint32_t bytes) {
#ifdef NXK_PILA_DINAMICA
    const uint32_t tope=NXK_PILA_DINAMICA_TOPE;
#elif defined(NXK_USUARIO_NXE3)
    const uint32_t tope=NXK_NXE3_TOPE;
#else
    const uint32_t tope=NXK_ESPACIO_DATOS;
#endif
    uint32_t capacidad=*(volatile const uint32_t *)(uintptr_t)(tope-4u);
    uint32_t base=NXK_ESPACIO_DATOS;
    if (capacidad==NXK_ESPACIO_DATOS_EXTENDIDO) base=NXK_ESPACIO_EXTENDIDO_BASE;
    else if (capacidad!=NXK_ESPACIO_DATOS_MAX && capacidad!=NXK_ESPACIO_DATOS_AMPLIO) {
        /* Un kernel anterior desconoce la consulta. Mantener las ventanas
         * admitidas entonces y dejar que la MMU aplique el mapa real. */
        if (capacidad!=UINT32_MAX && capacidad!=UINT32_MAX-1u) return 0;
        return (p>=base && p<NXK_ESPACIO_DATOS_FIN && bytes<=NXK_ESPACIO_DATOS_FIN-p) ||
            (p>=NXK_ESPACIO_EXTENDIDO_BASE && p<NXK_ESPACIO_EXTENDIDO_FIN && bytes<=NXK_ESPACIO_EXTENDIDO_FIN-p);
    }
    uint32_t fin=base+capacidad*4096u;
    return p>=base && p<fin && bytes<=fin-p;
}
static uint32_t operar_region(uint32_t operacion,uint32_t argumento,uint32_t longitud) {
    uint32_t resultado=NXK_SERVICIO_REGION;
    __asm__ volatile("int $0x81":"+a"(resultado):"b"(operacion),"c"(argumento),"d"(longitud):"memory","cc");
    return resultado;
}
uint32_t nxk_es_recortar_pila(void) {
    return operar_region(NXK_REGION_RECORTAR_PILA,0,0);
}
uint32_t nxk_es_reservar_region(uint32_t longitud) {
    uint32_t r=operar_region(NXK_REGION_RESERVAR,longitud,0);
    if (r && ((r&4095u) || !direccion_datos(r,1))) nxk_es_fallo(0);
    return r;
}
uint32_t nxk_es_redimensionar_region(uint32_t base,uint32_t longitud) {
    return operar_region(NXK_REGION_REDIMENSIONAR,base,longitud);
}
uint32_t nxk_es_tamano_region(uint32_t base) {
    uint32_t r=operar_region(NXK_REGION_TAMANO,base,0);
    if (r>NXK_ESPACIO_DATOS_EXTENDIDO*4096u) nxk_es_fallo(0);
    return r;
}

static uint32_t operar_canal(uint32_t op,uint32_t id,uint32_t argumento,uint32_t permiso) {
    uint32_t r=NXK_SERVICIO_CANAL;
    __asm__ volatile("int $0x81":"+a"(r):"b"(op),"c"(id),"d"(argumento),"S"(permiso):"memory","cc");
    return resultado_buffer(r);
}
uint32_t nxk_es_crear_canal(void) {
    return operar_canal(NXK_CANAL_CREAR,0,0,0);
}
uint32_t nxk_es_autorizar_canal(uint32_t canal,uint32_t emisor,uint32_t permitir) {
    return operar_canal(NXK_CANAL_AUTORIZAR,canal,emisor,permitir);
}
uint32_t nxk_es_enviar_canal(uint32_t canal,uint32_t valor) {
    return operar_canal(NXK_CANAL_ENVIAR,canal,valor,0);
}
uint32_t nxk_es_recibir_canal(uint32_t canal,uint32_t direccion) {
    return operar_canal(NXK_CANAL_RECIBIR,canal,direccion,0);
}
uint32_t nxk_es_cerrar_canal(uint32_t canal) {
    return operar_canal(NXK_CANAL_CERRAR,canal,0,0);
}
uint32_t nxk_es_mostrar_memoria(uint32_t direccion,uint32_t cantidad) {
    return resultado_buffer(escribir((const void *)(uintptr_t)direccion,cantidad));
}
uint32_t nxk_es_leer_archivo_en(const char *nombre,uint32_t direccion,uint32_t cantidad,uint32_t desplazamiento) {
    uint32_t r=5;
    __asm__ volatile("int $0x81":"+a"(r):"b"(nombre),"c"(direccion),"d"(cantidad),"S"(desplazamiento):"memory","cc");
    return resultado_buffer(r);
}
uint32_t nxk_es_guardar_archivo_desde(const char *nombre,uint32_t direccion,uint32_t cantidad) {
    uint32_t r=2;
    __asm__ volatile("int $0x81":"+a"(r):"b"(nombre),"c"(direccion),"d"(cantidad):"memory","cc");
    return resultado_buffer(r);
}
uint32_t nxk_es_recibir_en_memoria(uint32_t direccion,uint32_t ticks) {
    uint32_t r=12;
    __asm__ volatile("int $0x81":"+a"(r):"b"(direccion),"d"(ticks):"memory","cc");
    return resultado_buffer(r);
}
uint32_t nxk_es_esperar_en_memoria(uint32_t destino,uint32_t direccion,uint32_t ticks) {
    uint32_t r=15;
    __asm__ volatile("int $0x81":"+a"(r):"b"(destino),"c"(direccion),"d"(ticks):"memory","cc");
    return resultado_buffer(r);
}
static _Noreturn void terminar(uint32_t n) {
    __asm__ volatile("int $0x80" :: "a"(n) : "memory");
    for (;;) __asm__ volatile("ud2");
}
_Noreturn void nxk_es_fallo(uint32_t linea) {
    (void)linea; const char *t="Error de aplicacion NEXTRY\n";
    escribir(t,sizeof("Error de aplicacion NEXTRY\n")-1); terminar(1);
}
/* Solo el motor cooperativo atiende servicio9. Una ruta sin reanudacion
 * devuelve error: no fingir que la cesion ocurrio ni continuar silenciosamente. */
void nxk_es_ceder(void) {
    uint32_t r=9;
    __asm__ volatile("int $0x81":"+a"(r)::"memory","cc");
    if (r) nxk_es_fallo(0);
}
/* Servicio10 conserva el contexto hasta vencer el plazo. Cero cede sin
 * dormir; el kernel rechaza intervalos mayores que 0x7fffffff ticks. */
void nxk_es_dormir(uint32_t ticks) {
    uint32_t r=10;
    __asm__ volatile("int $0x81":"+a"(r):"b"(ticks):"memory","cc");
    if (r) nxk_es_fallo(0);
}
/* Servicios11..13 son exclusivos del gestor de procesos. El kernel registra
 * el emisor real, comprueba el destino y limita cada cola a cuatro mensajes. */
void nxk_es_enviar_mensaje(uint32_t destino,uint32_t valor) {
    uint32_t r=11;
    __asm__ volatile("int $0x81":"+a"(r):"b"(destino),"c"(valor):"memory","cc");
    if (r) nxk_es_fallo(0);
}
uint32_t nxk_es_recibir_mensaje(uint32_t *origen,uint32_t *valor,uint32_t ticks) {
    uint32_t r=12, mensaje[2];
    if (ticks>UINT32_C(0x7fffffff)) nxk_es_fallo(0);
    /* El registro temporal esta en la pila privada. Solo publicamos salidas
     * despues de que el kernel confirme una entrega completa de ocho bytes. */
    __asm__ volatile("int $0x81":"+a"(r):"b"(mensaje),"d"(ticks):"memory","cc");
    if (!r) { *origen=mensaje[0]; *valor=mensaje[1]; }
    else if (r!=1) nxk_es_fallo(0);
    return r;
}
uint32_t nxk_es_proceso_actual(void) {
    uint32_t r=13;
    __asm__ volatile("int $0x81":"+a"(r)::"memory","cc");
    if (!r || r>=UINT32_C(0xfffffffe)) nxk_es_fallo(0);
    return r;
}
/* Servicio16 reduce permisos del proceso actual; incluso la mascara0 es
 * valida. No confundir un permiso denegado con una restriccion aplicada. */
void nxk_es_restringir_permisos(uint32_t mascara) {
    uint32_t r=16;
    __asm__ volatile("int $0x81":"+a"(r):"b"(mascara):"memory","cc");
    if (r) nxk_es_fallo(0);
}
uint32_t nxk_es_permisos_actuales(void) {
    uint32_t r=17;
    __asm__ volatile("int $0x81":"+a"(r)::"memory","cc");
    /* Todos los cuatro bits, y ningun otro. Un servicio no disponible o un
     * error negativo tampoco debe parecer una mascara de permisos valida. */
    if (r&~UINT32_C(15)) nxk_es_fallo(0);
    return r;
}
void nxk_es_limitar_memoria(uint32_t cuota) {
    uint32_t r=21;
    __asm__ volatile("int $0x81":"+a"(r):"b"(cuota):"memory","cc");
    if (r) nxk_es_fallo(0);
}
uint32_t nxk_es_cuota_memoria(void) {
    uint32_t r=22;
    __asm__ volatile("int $0x81":"+a"(r)::"memory","cc");
    if (r>NXK_ESPACIO_DATOS_EXTENDIDO) nxk_es_fallo(0);
    return r;
}
/* La tabla se copia a la pila propia; no prestar cadenas de la app al PCB.
 * El kernel vuelve a validar cada nombre y aplica solo reducciones de lista. */
void nxk_es_limitar_archivos(uint32_t cantidad,const char *a,const char *b,const char *c,const char *d) {
    if (cantidad>4) nxk_es_fallo(0);
    const char *entradas[4]={a,b,c,d};
    char nombres[4][24];
    /* Volatile evita introducir una dependencia externa de memset en CPL3. */
    volatile unsigned char *limpiar=(volatile unsigned char *)nombres;
    for (unsigned i=0;i<sizeof(nombres);++i) limpiar[i]=0;
    for (unsigned i=0;i<cantidad;++i) {
        const char *nombre=entradas[i]; if (!nombre) nxk_es_fallo(0);
        unsigned j;
        for (j=0;j<24;++j) { nombres[i][j]=nombre[j]; if (!nombre[j]) break; }
        if (!j || j==24) nxk_es_fallo(0);
    }
    uint32_t resultado=20;
    const void *tabla=cantidad ? (const void *)nombres : 0;
    __asm__ volatile("int $0x81":"+a"(resultado):"b"(tabla),"c"(cantidad):"memory","cc");
    if (resultado) nxk_es_fallo(0);
}
/* La tabla vive en la pila privada; el kernel copia los IDs y valida toda
 * la reduccion antes de publicar. Un servicio ausente no parece exito. */
void nxk_es_limitar_destinos(uint32_t cantidad,uint32_t a,uint32_t b,uint32_t c,uint32_t d) {
    if (cantidad>4) nxk_es_fallo(0);
    const uint32_t destinos[4]={a,b,c,d}; uint32_t r=27;
    __asm__ volatile("int $0x81":"+a"(r):"b"(cantidad ? destinos : 0),"c"(cantidad):"memory","cc");
    if (r) nxk_es_fallo(0);
}
/* Servicios18/19 administran solo las paginas privadas del proceso actual.
 * Cero de reserva y error de liberacion son resultados manejables por la app;
 * un servicio ausente no debe confundirse con memoria agotada. */
uint32_t nxk_es_reservar_pagina(void) {
    uint32_t r=18;
    __asm__ volatile("int $0x81":"+a"(r)::"memory","cc");
    if (r && ((r&4095u) || !direccion_datos(r,1))) nxk_es_fallo(0);
    return r;
}
uint32_t nxk_es_reservar_paginas(uint32_t cantidad) {
    uint32_t r=23;
    __asm__ volatile("int $0x81":"+a"(r):"b"(cantidad):"memory","cc");
    if (r && (!cantidad || cantidad>NXK_ESPACIO_DATOS_EXTENDIDO || (r&4095u) ||
        !direccion_datos(r,cantidad*4096u))) nxk_es_fallo(0);
    return r;
}
uint32_t nxk_es_liberar_paginas(uint32_t direccion,uint32_t cantidad) {
    uint32_t r=24;
    __asm__ volatile("int $0x81":"+a"(r):"b"(direccion),"c"(cantidad):"memory","cc");
    if (r && r!=UINT32_MAX && r!=(uint32_t)-5) nxk_es_fallo(0);
    return r;
}
uint32_t nxk_es_liberar_pagina(uint32_t direccion) {
    uint32_t r=19;
    __asm__ volatile("int $0x81":"+a"(r):"b"(direccion):"memory","cc");
    if (r && r!=UINT32_MAX) nxk_es_fallo(0);
    return r;
}
/* No aceptar negativos desconocidos como permisos:0 tambien es un resultado
 * correcto (solo lectura). Los servicios ausentes terminan explicitamente. */
uint32_t nxk_es_proteger_paginas(uint32_t direccion,uint32_t cantidad,uint32_t escritura) {
    uint32_t r=25;
    __asm__ volatile("int $0x81":"+a"(r):"b"(direccion),"c"(cantidad),"d"(escritura):"memory","cc");
    if (r && r!=UINT32_MAX && r!=(uint32_t)-5) nxk_es_fallo(0);
    return r;
}
uint32_t nxk_es_escritura_pagina(uint32_t direccion) {
    uint32_t r=26;
    __asm__ volatile("int $0x81":"+a"(r):"b"(direccion):"memory","cc");
    if (r>1 && r!=UINT32_MAX) nxk_es_fallo(0);
    return r;
}
/* El acceso ocurre en CPL3, nunca mediante un puntero confiado al kernel.
 * Se comprueba alineacion e intervalo completo. Si ya fue liberada, la CPU
 * provoca fallo de pagina que termina solo esta aplicacion. */
static void comprobar_entero(uint32_t direccion) {
    if ((direccion&3u) || !direccion_datos(direccion,sizeof(uint32_t))) nxk_es_fallo(0);
}
uint32_t nxk_es_leer_entero(uint32_t direccion) {
    comprobar_entero(direccion);
    return *(volatile const uint32_t *)(uintptr_t)direccion;
}
void nxk_es_escribir_entero(uint32_t direccion,uint32_t valor) {
    comprobar_entero(direccion);
    *(volatile uint32_t *)(uintptr_t)direccion=valor;
}
/* Enviar con plazo conserva el valor en el PCB si la cola esta llena.
 * Retornos negativos (incluido ciclo) no se confunden con vencimiento. */
uint32_t nxk_es_enviar_esperando(uint32_t destino,uint32_t valor,uint32_t ticks) {
    uint32_t r=14;
    if (ticks>UINT32_C(0x7fffffff)) nxk_es_fallo(0);
    __asm__ volatile("int $0x81":"+a"(r):"b"(destino),"c"(valor),"d"(ticks):"memory","cc");
    if (r>1) nxk_es_fallo(0);
    return r;
}
uint32_t nxk_es_esperar_proceso(uint32_t destino,uint32_t *estado,uint32_t *codigo,uint32_t ticks) {
    uint32_t r=15, resultado[2];
    if (ticks>UINT32_C(0x7fffffff)) nxk_es_fallo(0);
    /* El servicio escribe su registro en la pila privada. Una consulta vacia
     * o plazo vencido no publica bytes no inicializados sobre las variables. */
    __asm__ volatile("int $0x81":"+a"(r):"b"(destino),"c"(resultado),"d"(ticks):"memory","cc");
    if (!r) { *estado=resultado[0]; *codigo=resultado[1]; }
    else if (r!=1) nxk_es_fallo(0);
    return r;
}
_Noreturn void nxk_es_finalizar(uint32_t codigo) { terminar(codigo); }
void nxk_es_mostrar(const char *t) {
    uint32_t n=0; while (n<256 && t[n]) ++n;
    if (n==256 || escribir(t,n)!=n || escribir("\n",1)!=1) nxk_es_fallo(0);
}
void nxk_es_numero(uint32_t n) {
    char b[10]; uint32_t i=10;
    do { b[--i]=(char)('0'+n%10); n/=10; } while (n);
    if (escribir(b+i,10-i)!=10-i || escribir("\n",1)!=1) nxk_es_fallo(0);
}
static uint32_t archivo(uint32_t servicio,const char *nombre,void *datos,uint32_t n) {
    __asm__ volatile("int $0x81":"+a"(servicio):"b"(nombre),"c"(datos),"d"(n):"memory","cc");
    return servicio;
}
void nxk_es_guardar_archivo(const char *nombre,const char *texto) {
    uint32_t n=0; while (n<256 && texto[n]) ++n;
    if (n==256 || archivo(2,nombre,(void *)texto,n)) nxk_es_fallo(0);
}
void nxk_es_agregar_archivo(const char *nombre,const char *texto) {
    uint32_t n=0; while (n<256 && texto[n]) ++n;
    if (n==256 || archivo(6,nombre,(void *)texto,n)) nxk_es_fallo(0);
}
void nxk_es_copiar_archivo(const char *origen,const char *destino) {
    if (archivo(8,origen,(void *)destino,0)) nxk_es_fallo(0);
}
void nxk_es_renombrar_archivo(const char *nombre,const char *nuevo) {
    if (archivo(7,nombre,(void *)nuevo,0)) nxk_es_fallo(0);
}
void nxk_es_mostrar_archivo(const char *nombre) {
    char datos[256]; uint32_t posicion=0;
    for (;;) {
        uint32_t n=5;
        __asm__ volatile("int $0x81":"+a"(n):"b"(nombre),"c"(datos),"d"(256u),"S"(posicion):"memory","cc");
        if (n>256) nxk_es_fallo(0);
        if (!n) break;
        if (escribir(datos,n)!=n) nxk_es_fallo(0);
        if (posicion>0xffffffffu-n) nxk_es_fallo(0);
        posicion+=n;
    }
    if (escribir("\n",1)!=1) nxk_es_fallo(0);
}
void nxk_es_borrar_archivo(const char *nombre) {
    if (archivo(4,nombre,0,0)) nxk_es_fallo(0);
}
uint32_t nxk_es_dividir(uint32_t a,uint32_t b) { if (!b) nxk_es_fallo(0); return a/b; }
uint32_t nxk_es_resto(uint32_t a,uint32_t b) { if (!b) nxk_es_fallo(0); return a%b; }
uint32_t nxk_es_memoria_usada(void) { nxk_es_fallo(0); }
uint32_t nxk_es_leer_puerto(uint32_t p) { (void)p; nxk_es_fallo(0); }
void nxk_es_escribir_puerto(uint32_t p,uint32_t v) { (void)p;(void)v; nxk_es_fallo(0); }
_Noreturn void nxk_es_detener(void) { terminar(0); }
__attribute__((naked,section(".text.entry"))) void usuario_entrada(void) {
    /* Conservar la alineación y evitar una llamada al núcleo por entero.
     * ESP inicial coincide con el extremo superior exclusivo de la pila. */
    __asm__ volatile("movl %0,%%eax; movl %1,%%ebx; int $0x81; "
                     "subl $16,%%esp; movl %%eax,12(%%esp); "
                     "call nxk_es_inicio; xor %%eax,%%eax; int $0x80; ud2"
                     :: "i"(NXK_SERVICIO_REGION), "i"(NXK_REGION_CAPACIDAD));
}
