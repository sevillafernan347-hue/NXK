/* GUIA DE LECTURA NXK - kernel/main.c
 * Coordina el kernel: consola VGA/serie, teclado, servicios para NEXTRY, pruebas y comandos.
 * Contexto y orden de estudio: ver LEER-CODIGO.md en la carpeta principal.
 */
#include "nxk.h"
#include "nxk_es.h"
#include "nxe.h"
#include "pe.h"
#include "paginas.h"
#include "acpi.h"
#include "archivos.h"
#include "paginacion.h"
#if defined(__x86_64__)
#include "excepciones64.h"
#include "procesos64.h"
#include "smp64.h"
#endif
#include "usuario.h"
#include "ata.h"
#include "volumen.h"
#include "tareas.h"
#include "semaforos.h"
#include "mutex.h"
#include "version.h"
#include "persistencia.h"
#include "pci.h"
#include "espacios.h"
#include "procesos.h"
#include "canales.h"
#ifdef NXK_INTERFAZ
#include "interfaz.h"
#endif
#if defined(__x86_64__)
#include "consola_gop.h"
#endif
#if defined(__i386__)
#define NXK_ARCH_TEXT "x86 de 32 bits"
#define NXK_MODE_MARKER "NXK: PROTECTED MODE 32 OK\n"
#else
#define NXK_ARCH_TEXT "x86-64"
#define NXK_MODE_MARKER "NXK: LONG MODE OK\n"
#endif
static inline void out8(uint16_t port, uint8_t value) {
    __asm__ volatile("outb %0, %1" :: "a"(value), "Nd"(port));
}
static inline uint8_t in8(uint16_t port) {
    uint8_t value;
    __asm__ volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}
extern int nxk_usuario_demo(void);
extern int nxk_usuario_comprobar_fallos(void);
extern void nxk_usuario_atender_fallo(const uint32_t *contexto);
extern void nxk_reloj_iniciar(void);
extern uint32_t nxk_reloj_ticks(void);
static unsigned row, column;
#if defined(__x86_64__)
static int arranque_uefi,com1_disponible;
#endif
static void serial_init(void) {
#if defined(__x86_64__)
    /* No depender de COM1 si el equipo solo tiene salida por GOP. */
    uint8_t anterior=in8(0x3ff);
    out8(0x3ff,0x5a);
    com1_disponible=in8(0x3ff)==0x5a;
    out8(0x3ff,anterior);
    if (!com1_disponible) return;
#endif
    /* Configura COM1: QEMU guarda lo que imprimimos aqui en el registro serie. */
    out8(0x3f9, 0); out8(0x3fb, 0x80);
    out8(0x3f8, 3); out8(0x3f9, 0);
    out8(0x3fb, 3); out8(0x3fa, 0xc7); out8(0x3fc, 0x0b);
}
static void put(char ch) {
    /* Cada caracter se envia al registro serie y a la pantalla de texto VGA.
       Al llegar abajo, las filas suben y queda libre la ultima fila. */
#if defined(__x86_64__)
    if (com1_disponible) {
        unsigned intentos=20000;
        while (intentos && !(in8(0x3fd)&0x20)) --intentos;
        if (intentos) out8(0x3f8,(uint8_t)ch);
    }
#else
    while (!(in8(0x3fd) & 0x20)) {}
    out8(0x3f8, (uint8_t)ch);
#endif
#ifdef NXK_INTERFAZ
    nxk_interfaz_caracter(ch); return;
#endif
#if defined(__x86_64__)
    if (arranque_uefi) { nxk_consola_gop_caracter(ch); return; }
#endif
    volatile uint16_t *vga = (volatile uint16_t *)0xb8000;
    if (ch == '\b') { if (column) { --column; vga[row*80+column] = 0x0b20; } }
    else if (ch == '\n') { column = 0; ++row; }
    else { vga[row * 80 + column] = 0x0b00 | (uint8_t)ch;
        if (++column == 80) { column = 0; ++row; } }
    if (row >= 25) {
        for (unsigned i=0; i<24*80; ++i) vga[i] = vga[i+80];
        for (unsigned i=24*80; i<25*80; ++i) vga[i] = 0x0b20;
        row = 24;
    }
}
static void print(const char *s) { while (*s) put(*s++); }
static void hexadecimal(uint32_t valor) {
    const char *digitos="0123456789ABCDEF";
    print("0x");
    for (int i=7;i>=0;--i) put(digitos[(valor>>(i*4))&15]);
}
#if defined(__x86_64__)
static void hexadecimal64(uint64_t a) {
    print("0x");
    for (int i=60;i>=0;i-=4) put("0123456789ABCDEF"[(a>>i)&15u]);
}
_Noreturn void nxk_fatal64(const struct nxk_marco64 *m,uint64_t cr2) {
    print("\nNXK: EXCEPCION X64. CPU detenida.\nVECTOR: "); hexadecimal(m->vector);
    print(" ERROR: "); hexadecimal64(m->error);
    print("\nRIP: "); hexadecimal64(m->rip);
    print(" RSP: "); hexadecimal64(m->rsp);
    if (m->vector==14) { print("\nCR2: "); hexadecimal64(cr2); }
    put('\n');
#if defined(NXK_EXCEPTION_TEST) || defined(NXK_TEST)
    out8(0xf4,0x12);
#endif
    nxk_es_detener();
}
#endif
void nxk_excepcion_fatal(const uint32_t *pila) {
    nxk_usuario_atender_fallo(pila);
#if defined(NXK_EXCEPTION_TEST) && defined(__i386__)
    if (pila[8]==32 && (pila[11]&3)==3) {
        uint16_t cs; __asm__ volatile("mov %%cs,%0":"=r"(cs));
        if ((cs&3)==0) print("NXK: USUARIO RING3 A KERNEL RING0 OK\n");
    }
#endif
    print("\nNXK: EXCEPCION CONTROLADA. CPU detenida.\n");
#if defined(__i386__)
    if (pila[8]==14) { uint32_t direccion; __asm__ volatile("mov %%cr2,%0":"=r"(direccion));
        print("CR2: "); hexadecimal(direccion); put('\n'); }
#endif
    /* PUSHAD: ocho registros; despues vector, error, EIP, CS y EFLAGS. */
    print("VECTOR: "); hexadecimal(pila[8]);
    print(" ERROR: "); hexadecimal(pila[9]);
    print(" EIP: "); hexadecimal(pila[10]); put('\n');
    print("CS: "); hexadecimal(pila[11]); put('\n');
    print("EAX: "); hexadecimal(pila[7]); print(" EBX: "); hexadecimal(pila[4]);
    print(" ECX: "); hexadecimal(pila[6]); print(" EDX: "); hexadecimal(pila[5]); put('\n');
#ifdef NXK_EXCEPTION_TEST
    out8(0xf4, 0x12);
#endif
    for (;;) __asm__ volatile("cli; hlt");
}
/* Prefijo acotado por el terminador de la cadena de comando. */
static int prefijo(const char *s,const char *p) {
    while (*p) if (*s++!=*p++) return 0;
    return 1;
}
static char read_char(void) {
    /* Sondeo: consultamos si llego una tecla, sin interrupciones de teclado.
       El mapa PS/2 actual no interpreta Shift ni caracteres acentuados. */
#if defined(__x86_64__)
    if (com1_disponible && (in8(0x3fd)&1)) return (char)in8(0x3f8);
    uint8_t ps2=in8(0x64);
    if (ps2==0xff || !(ps2&1)) return 0;
#else
    if (in8(0x3fd) & 1) return (char)in8(0x3f8);
    if (!(in8(0x64) & 1)) return 0;
#endif
    uint8_t code = in8(0x60);
    /* Traduccion de codigos estilo Set 1 que expone el controlador PC/AT
       a caracteres de la distribucion US. La tabla de posiciones/codigos es
       normativa; no es codigo de controlador importado. */
    static const char keys[] = {
        0,0,'1','2','3','4','5','6','7','8','9','0','-','=', '\b','\t',
        'q','w','e','r','t','y','u','i','o','p','[',']','\n',0,'a','s',
        'd','f','g','h','j','k','l',';',39,96,0,92,'z','x','c','v',
        'b','n','m',',','.','/',0,'*',0,' '
    };
    return code < sizeof(keys) ? keys[code] : 0;
}
static void number(size_t n) {
    char b[24]; unsigned i = 0;
    do { b[i++] = '0' + n % 10; n /= 10; } while (n);
    while (i) put(b[--i]);
}
#if defined(NXK_TEST) && defined(__i386__)
void nxk_prueba_medida_mapas(uint32_t paginas,uint32_t preparaciones) {
    print("NXK: MAPAS 4 ESPACIOS 32 TURNOS: paginas="); number(paginas);
    print(" reconstrucciones="); number(preparaciones); put('\n');
}
#endif
/* Imprimir una copia: la consola no puede modificar el historial interno. */
/* IDs decimales completos, sin signo ni overflow. */
static int leer_valor(const char *s,uint32_t *valor) {
    if (!s || !*s) return 0;
    uint32_t n=0;
    while (*s) { unsigned c=(unsigned char)*s++; if (c<'0' || c>'9' || n>(UINT32_MAX-(c-'0'))/10) return 0; n=n*10+c-'0'; }
    *valor=n; return 1;
}
static int leer_id(const char *s,uint32_t *id) {
    uint32_t n; if (!leer_valor(s,&n) || !n) return 0;
    *id=n; return 1;
}
/* Dos enteros completos: ID no nulo y valor o mascara que admite cero. */
static int leer_par(const char *s,uint32_t *id,uint32_t *valor) {
    char texto[11]; unsigned i=0;
    while (*s && *s!=' ') { if (i==10) return 0; texto[i++]=*s++; }
    texto[i]=0;
    return *s==' ' && leer_id(texto,id) && leer_valor(s+1,valor);
}
#if defined(__i386__)
static int leer_archivos(const char *s,uint32_t *id,char nombres[4][24],uint32_t *cantidad) {
    char numero[11]; unsigned i=0;
    while (*s && *s!=' ') { if (i==10) return 0; numero[i++]=*s++; }
    numero[i]=0; if (!leer_id(numero,id)) return 0;
    *cantidad=0; if (!*s) return 1;
    ++s; unsigned n=0,j=0;
    for (;;) {
        if (n==4) return 0;
        if (!*s || *s==',') {
            if (!j) return 0;
            nombres[n++][j]=0; j=0;
            if (!*s) break;
        } else { if (j==23) return 0; nombres[n][j++]=*s; }
        ++s;
    }
    *cantidad=n; return 1;
}
/* ID y hasta cuatro destinos decimales separados por comas. La lista vacia
 * es valida; ninguna entrada se publica hasta comprobar el comando entero. */
static int leer_destinos(const char *s,uint32_t *id,uint32_t destinos[4],uint32_t *cantidad) {
    char texto[11]; unsigned i=0;
    while (*s && *s!=' ') { if (i==10) return 0; texto[i++]=*s++; }
    texto[i]=0; if (!leer_id(texto,id)) return 0;
    *cantidad=0; if (!*s) return 1;
    ++s;
    for (;;) {
        if (*cantidad==4) return 0;
        i=0;
        while (*s && *s!=',') { if (i==10) return 0; texto[i++]=*s++; }
        texto[i]=0;
        if (!leer_id(texto,&destinos[*cantidad])) return 0;
        ++*cantidad;
        if (!*s) return 1;
        ++s;
    }
}
/* Cuatro valores decimales exactos: primero analizar todos y solo entonces
 * modificar permisos. Rechaza signos, overflow, campos vacios y sobrantes. */
static int leer_proteccion(const char *s,uint32_t valores[4]) {
    for (unsigned n=0;n<4;++n) {
        char texto[11]; unsigned i=0;
        while (*s && *s!=' ') { if (i==10) return 0; texto[i++]=*s++; }
        texto[i]=0;
        if (!leer_valor(texto,&valores[n])) return 0;
        if (n==3) return !*s && valores[0];
        if (*s++!=' ') return 0;
    }
    return 0;
}
static void usuario_resultado(const struct nxk_usuario_resultado *r) {
    print("Ejecucion "); number(r->secuencia);
    if (!r->fallo) { print(": normal, salida "); number(r->salida); put('\n'); return; }
    print(": fallo, vector "); number(r->vector); print(" error "); number(r->error);
    print(" EIP "); hexadecimal(r->eip); print(" direccion "); hexadecimal(r->direccion); print(" pila "); hexadecimal(r->pila); put('\n');
}
#endif
/* Puente pequeno entre NXK Espanol y las operaciones del nucleo. */
void nxk_es_ceder(void) { if (nxk_tarea_ceder()) nxk_es_fallo(0); }
void nxk_es_dormir(uint32_t ticks) { if (nxk_tarea_dormir(ticks)) nxk_es_fallo(0); }
/* Estos servicios pertenecen a CPL3 gestionado, no a las tareas del kernel. */
void nxk_es_enviar_mensaje(uint32_t destino,uint32_t valor) {
    (void)destino; (void)valor; nxk_es_fallo(0);
}
uint32_t nxk_es_recibir_mensaje(uint32_t *origen,uint32_t *valor,uint32_t ticks) {
    (void)origen; (void)valor; (void)ticks; nxk_es_fallo(0);
}
uint32_t nxk_es_proceso_actual(void) { nxk_es_fallo(0); }
void nxk_es_restringir_permisos(uint32_t mascara) { (void)mascara; nxk_es_fallo(0); }
void nxk_es_limitar_archivos(uint32_t cantidad,const char *a,const char *b,const char *c,const char *d) {
    (void)cantidad; (void)a; (void)b; (void)c; (void)d; nxk_es_fallo(0);
}
uint32_t nxk_es_permisos_actuales(void) { nxk_es_fallo(0); }
void nxk_es_limitar_memoria(uint32_t cuota) { (void)cuota; nxk_es_fallo(0); }
uint32_t nxk_es_cuota_memoria(void) { nxk_es_fallo(0); }
uint32_t nxk_es_recortar_pila(void) { nxk_es_fallo(0); }
/* La memoria privada requiere la ruta CPL3 gestionada, no tareas ring0. */
uint32_t nxk_es_reservar_pagina(void) { nxk_es_fallo(0); }
void nxk_es_limitar_destinos(uint32_t n,uint32_t a,uint32_t b,uint32_t c,uint32_t d) {
    (void)n;(void)a;(void)b;(void)c;(void)d;nxk_es_fallo(0);
}
uint32_t nxk_es_reservar_paginas(uint32_t n) { (void)n; nxk_es_fallo(0); }
uint32_t nxk_es_liberar_paginas(uint32_t p,uint32_t n) { (void)p;(void)n; nxk_es_fallo(0); }
uint32_t nxk_es_proteger_paginas(uint32_t p,uint32_t n,uint32_t e) { (void)p;(void)n;(void)e; nxk_es_fallo(0); }
uint32_t nxk_es_reservar_region(uint32_t n) { (void)n; nxk_es_fallo(0); }
uint32_t nxk_es_redimensionar_region(uint32_t p,uint32_t n) { (void)p;(void)n; nxk_es_fallo(0); }
uint32_t nxk_es_tamano_region(uint32_t p) { (void)p; nxk_es_fallo(0); }
uint32_t nxk_es_crear_canal(void) { nxk_es_fallo(0); }
uint32_t nxk_es_autorizar_canal(uint32_t canal,uint32_t emisor,uint32_t permitir) { (void)canal; (void)emisor; (void)permitir; nxk_es_fallo(0); }
uint32_t nxk_es_enviar_canal(uint32_t canal,uint32_t valor) { (void)canal; (void)valor; nxk_es_fallo(0); }
uint32_t nxk_es_recibir_canal(uint32_t canal,uint32_t direccion) { (void)canal; (void)direccion; nxk_es_fallo(0); }
uint32_t nxk_es_cerrar_canal(uint32_t canal) { (void)canal; nxk_es_fallo(0); }
uint32_t nxk_es_escritura_pagina(uint32_t p) { (void)p; nxk_es_fallo(0); }
uint32_t nxk_es_liberar_pagina(uint32_t direccion) { (void)direccion; nxk_es_fallo(0); }
uint32_t nxk_es_leer_entero(uint32_t direccion) { (void)direccion; nxk_es_fallo(0); }
void nxk_es_escribir_entero(uint32_t direccion,uint32_t valor) {
    (void)direccion; (void)valor; nxk_es_fallo(0);
}
/* Los buffers privados pertenecen a procesos CPL3; sin soporte en ring0. */
uint32_t nxk_es_leer_archivo_en(const char *nombre,uint32_t direccion,uint32_t cantidad,uint32_t desplazamiento) {
    (void)nombre; (void)direccion; (void)cantidad; (void)desplazamiento; nxk_es_fallo(0);
}
uint32_t nxk_es_guardar_archivo_desde(const char *nombre,uint32_t direccion,uint32_t cantidad) {
    (void)nombre; (void)direccion; (void)cantidad; nxk_es_fallo(0);
}
uint32_t nxk_es_mostrar_memoria(uint32_t direccion,uint32_t cantidad) {
    (void)direccion; (void)cantidad; nxk_es_fallo(0);
}
uint32_t nxk_es_recibir_en_memoria(uint32_t direccion,uint32_t ticks) {
    (void)direccion; (void)ticks; nxk_es_fallo(0);
}
uint32_t nxk_es_esperar_en_memoria(uint32_t destino,uint32_t direccion,uint32_t ticks) {
    (void)destino; (void)direccion; (void)ticks; nxk_es_fallo(0);
}
uint32_t nxk_es_enviar_esperando(uint32_t destino,uint32_t valor,uint32_t ticks) {
    (void)destino; (void)valor; (void)ticks; nxk_es_fallo(0);
}
uint32_t nxk_es_esperar_proceso(uint32_t destino,uint32_t *estado,uint32_t *codigo,uint32_t ticks) {
    (void)destino; (void)estado; (void)codigo; (void)ticks; nxk_es_fallo(0);
}
_Noreturn void nxk_es_finalizar(uint32_t codigo) {
    nxk_tarea_finalizar(codigo); nxk_es_fallo(0);
}
void nxk_es_guardar_archivo(const char *nombre,const char *texto) {
    size_t n=0; while (n<256 && texto[n]) ++n;
    if (n==256 || nxk_archivo_escribir(nombre,texto,n)) nxk_es_fallo(0);
}
void nxk_es_agregar_archivo(const char *nombre,const char *texto) {
    size_t n=0; while (n<256 && texto[n]) ++n;
    if (n==256 || nxk_archivo_agregar(nombre,texto,n)) nxk_es_fallo(0);
}
void nxk_es_copiar_archivo(const char *origen,const char *destino) {
    if (nxk_archivo_copiar(origen,destino)) nxk_es_fallo(0);
}
void nxk_es_renombrar_archivo(const char *nombre,const char *nuevo) {
    if (nxk_archivo_renombrar(nombre,nuevo)) nxk_es_fallo(0);
}
static void mostrar_bytes(const unsigned char *datos,size_t n) {
    for (size_t i=0;i<n;++i) put((char)datos[i]);
}
static int mostrar_volumen(const char *nombre) {
    int r=nxk_volumen_visitar(nombre,mostrar_bytes);
    if (!r) put('\n'); /* Un solo terminador aunque el archivo use varias ventanas. */
    return r;
}
#if defined(__i386__)
/* El otro banco puede corresponder a una generación más reciente e ilegible. */
static void mostrar_catalogo_nxfc(void) {
    const struct nxk_volumen_catalogo *c=nxk_volumen_catalogo_actual();
    if (!c) return;
    print("NXFC1 banco "); number(c->banco+1);
    print(", generacion "); number(c->generacion);
    if (c->otra==NXK_COPIA_ILEGIBLE) print(". Otro catalogo ilegible (ATA).\n");
    else if (c->otra==NXK_COPIA_INVALIDA) print(". Otro catalogo invalido.\n");
    else print(". Ambos catalogos validos.\n");
}

static void mostrar_progreso_nxfs(void) {
    struct nxk_volumen_tarea tarea=nxk_volumen_tarea_consultar();
    const char *estado;
    switch (tarea.estado) {
        case NXK_VOLUMEN_TAREA_PENDIENTE: estado="pendiente"; break;
        case NXK_VOLUMEN_TAREA_VERIFICADA: estado="verificada"; break;
        case NXK_VOLUMEN_TAREA_CANCELADA: estado="cancelada"; break;
        case NXK_VOLUMEN_TAREA_INVALIDADA: estado="invalidada"; break;
        case NXK_VOLUMEN_ERROR_ATA: estado="error ATA"; break;
        case NXK_VOLUMEN_HUELLA_INVALIDA: estado="huella incorrecta"; break;
        default: print("NXFS tarea sin iniciar.\n"); return;
    }
    print("NXFS tarea "); print(estado); put(' ');
    number(tarea.leidos); put('/'); number(tarea.total); print(" bytes.\n");
}
#endif
void nxk_es_mostrar_archivo(const char *nombre) {
    unsigned char datos[256];
    int n=nxk_archivo_leer(nombre,datos,sizeof(datos));
    if (n==-2) {
        if (mostrar_volumen(nombre)) nxk_es_fallo(0);
        return;
    }
    if (n<0) nxk_es_fallo(0);
    mostrar_bytes(datos,(size_t)n);
    put('\n');
}
void nxk_es_borrar_archivo(const char *nombre) {
    if (nxk_archivo_borrar(nombre)) nxk_es_fallo(0);
}
void nxk_es_mostrar(const char *texto) { print(texto); put('\n'); }
void nxk_pe_salida(const char *datos, uint32_t longitud) {
    while (longitud--) put(*datos++);
}
void nxk_es_numero(uint32_t valor) { number(valor); put('\n'); }
uint32_t nxk_es_memoria_usada(void) { return (uint32_t)nxk_heap_used(); }
_Noreturn void nxk_es_detener(void) {
    for (;;) __asm__ volatile("cli; hlt");
}
_Noreturn void nxk_es_fallo(uint32_t linea) {
    print("NXK Espanol: programa detenido por un error");
    if (linea) { print(" en la linea "); number(linea); }
    put('\n');
    nxk_es_detener();
}
uint32_t nxk_es_dividir(uint32_t a, uint32_t b) {
    if (!b) { print("Division entre cero.\n"); nxk_es_fallo(0); }
    return a / b;
}
uint32_t nxk_es_resto(uint32_t a, uint32_t b) {
    if (!b) { print("Resto con divisor cero.\n"); nxk_es_fallo(0); }
    return a % b;
}
uint32_t nxk_es_leer_puerto(uint32_t puerto) {
    if (puerto > 65535) { print("Puerto fuera de rango.\n"); nxk_es_fallo(0); }
    return in8((uint16_t)puerto);
}
void nxk_es_escribir_puerto(uint32_t puerto, uint32_t valor) {
    if (puerto > 65535 || valor > 255) {
        print("Puerto o byte fuera de rango.\n"); nxk_es_fallo(0);
    }
    out8((uint16_t)puerto, (uint8_t)valor);
}
/* Favorecer tamano en las pruebas y la variante x64 mantiene las imagenes
 * dentro de sus limites BIOS. La ruta x86 normal conserva -Os. */
#if defined(NXK_TEST) || !defined(__i386__)
__attribute__((minsize))
#endif
#if defined(__x86_64__)
void kernel_main(uintptr_t inicio_uefi) {
    arranque_uefi=inicio_uefi==NXK_ARRANQUE_GOP;
#else
void kernel_main(void) {
#endif
    /* Recorrido del arranque: consola -> excepciones -> memoria -> NEXTRY.
       La imagen de pruebas ejecuta comprobaciones; la normal abre la consola. */
    serial_init();
#if defined(__x86_64__)
    if (arranque_uefi)
        print(nxk_consola_gop_iniciar((const void *)inicio_uefi) ? "NXK: GOP OK\n" : "NXK: GOP no disponible\n");
#endif
#ifdef NXK_INTERFAZ
    nxk_interfaz_iniciar();
#endif
    extern void nxk_excepciones_iniciar(void);
    nxk_excepciones_iniciar();
#if defined(__i386__)
    struct nxk_madt cpus;
    int topologia=!nxk_acpi_detectar(&cpus);
    if (topologia) {
        print("NXK: ACPI CPU detectadas "); number(cpus.cantidad); print(" APIC");
        for (unsigned i=0;i<cpus.cantidad;++i) { put(' '); number(cpus.ids[i]); }
        put('\n');
        struct nxk_xapic local;
        if (!nxk_xapic_detectar(&cpus,&local)) {
            print("NXK: BSP APIC "); number(local.arranque);
            print(" base "); hexadecimal(local.base);
            if (local.secundario!=UINT32_MAX) {
                print(" candidato "); number(local.secundario);
            }
            put('\n');
        } else print("NXK: xAPIC sin verificar\n");
    } else print("NXK: ACPI sin topologia, una CPU\n");
    extern int nxk_paginacion_iniciar(void);
#ifdef NXK_TEST
    if (nxk_paginacion_guarda((void *)0x100000)!=-1 ||
        nxk_paginacion_es_guarda((void *)0x100000)) nxk_es_detener();
#endif
    if (nxk_paginacion_iniciar()) {
        print("NXK: PAGINACION FAIL\n");
#ifdef NXK_TEST
        out8(0xf4,0x11);
#endif
        nxk_es_detener();
    }
    print(nxk_paginacion_nx() ? "NXK: PAGINACION PAE NX\n" : "NXK: PAGINACION CLASICA\n");
    print("NXK: PAGINACION Y WP OK\n");
#ifdef NXK_TEST
    if (nxk_paginacion_guarda((void *)0x100000)!=-1 ||
        nxk_paginacion_guarda((void *)0x10000)!=-1 ||
        nxk_paginacion_guarda((void *)0x100001)!=-1) nxk_es_detener();
    print("NXK: GUARDAS LIMITES OK\n");
#endif
#endif
#if defined(__i386__)
    extern int nxk_emergencia_iniciar(void);
    if (nxk_emergencia_iniciar()) { print("NXK: EMERGENCIA FAIL\n"); nxk_es_detener(); }
    print("NXK: TSS EMERGENCIA OK\n");
#endif
#if defined(NXK_EXCEPTION_TEST) && defined(__i386__)
#if NXK_EXCEPTION_VECTOR == 414 || NXK_EXCEPTION_VECTOR == 514 || NXK_EXCEPTION_VECTOR == 614 || NXK_EXCEPTION_VECTOR == 714
    extern _Noreturn void nxk_usuario_probar(void);
    nxk_usuario_probar();
#elif NXK_EXCEPTION_VECTOR == 314
    if (!nxk_alloc(8192) || nxk_paginacion_guarda((void *)0x101000)) nxk_es_detener();
    __asm__ volatile("movl $0x101004,%%esp; pushl %%eax; ud2" ::: "memory");
#elif NXK_EXCEPTION_VECTOR == 214
    if (!nxk_alloc(8192)) nxk_es_detener();
    if (nxk_paginacion_guarda((void *)0x101000)) nxk_es_detener();
    *(volatile unsigned char *)0x101000=1;
#elif NXK_EXCEPTION_VECTOR == 14
    __asm__ volatile("movl $1,0" ::: "memory");
#elif NXK_EXCEPTION_VECTOR == 114
    *(volatile unsigned char *)(uintptr_t)kernel_main=0;
#elif NXK_EXCEPTION_VECTOR == 13
    __asm__ volatile("mov $0xfff8, %%ax; mov %%ax, %%ds" ::: "eax", "memory");
#elif NXK_EXCEPTION_VECTOR == 6
    __asm__ volatile("ud2");
#else
    __asm__ volatile("int3");
#endif
#endif
    volatile uint16_t *vga = (volatile uint16_t *)0xb8000;
#if defined(__x86_64__)
    if (!arranque_uefi)
#endif
        for (unsigned i=0; i<2000; ++i) vga[i] = 0x0b20;
    print("NXK " NXK_VERSION " - kernel original " NXK_ARCH_TEXT "\n");
#if defined(__x86_64__)
    if (!arranque_uefi)
#endif
    {
        print("NXK: RAM BIOS KiB: "); number(nxk_ram_kib()); put('\n');
    }
#if defined(__x86_64__)
    if (nxk_paginacion_iniciar() || nxk_paginacion_diagnostico()) {
        print("NXK: PAGINACION X64 FAIL\n"); nxk_es_detener();
    }
    print(nxk_paginacion_nx() ? "NXK: X64 WP NX OK\n" : "NXK: X64 WP OK\n");
    if (nxk_excepciones64_estado()) { print("NXK: IDT X64 FAIL\n"); nxk_es_detener(); }
    print("NXK: IDT TSS IST X64 OK\n");
#ifdef NXK_EXCEPTION_TEST
#if NXK_EXCEPTION_VECTOR == 314
    __asm__ volatile("mov nxk_tope_guarda64(%%rip),%%rsp; pushq %%rax; ud2":::"memory");
#elif NXK_EXCEPTION_VECTOR == 114
    __asm__ volatile("movb $0,0x10000":::"memory");
#elif NXK_EXCEPTION_VECTOR == 14
    __asm__ volatile("movb $0,0":::"memory");
#elif NXK_EXCEPTION_VECTOR == 13
    __asm__ volatile("mov $0xfff8, %%ax; mov %%ax, %%ds":::"rax","memory");
#elif NXK_EXCEPTION_VECTOR == 6
    __asm__ volatile("ud2");
#elif NXK_EXCEPTION_VECTOR == 3
    __asm__ volatile("int3");
#else
#error Vector de prueba no disponible en x64
#endif
#endif
#ifdef NXK_TEST
    if (nxk_excepciones64_probar()) {
        print("NXK: SONDAS X64 FAIL\n"); out8(0xf4,0x11); nxk_es_detener();
    }
    print("NXK: SONDAS X64 OK\n");
#endif
#endif
#ifdef NXK_TEST
    extern int nxk_ram_probar(void);
    if (nxk_ram_probar()) { print("NXK: RAM MAPA FAIL\n"); out8(0xf4,0x11); nxk_es_detener(); }
    print("NXK: RAM MAPA OK\n");
    extern int nxk_probar_paginas_preinicio(void);
    if (nxk_pagina_reservar() || nxk_pagina_liberar((void *)0x800000)!=-3 ||
        nxk_paginas_reservar_region(0x800000,4096)!=-3 || nxk_probar_paginas_preinicio()) {
        print("NXK: PAGINAS PREINICIO FAIL\n"); out8(0xf4,0x11); nxk_es_detener();
    }
    print("NXK: PAGINAS PREINICIO OK\n");
#endif
    if (nxk_paginas_bios()) print("NXK: gestor de paginas no disponible\n");
#if defined(__x86_64__) && !defined(NXK_TEST)
    /* El mapa de UEFI varía con los dispositivos presentes. Consultar
     * las cifras exactas bajo demanda con mem y salud. */
    if (arranque_uefi)
        print(nxk_paginas_libres() ? "NXK: PAGINAS X64 OK\n" : "NXK: SIN PAGINAS X64\n");
    else
#endif
    {
        print("NXK: PAGINAS LIBRES: "); number(nxk_paginas_libres()); put('\n');
    }
    uint8_t *block = nxk_alloc(64);
    if (!block || block[0] || nxk_alloc(0x80001)) {
        print("NXK: MEMORY FAIL\n");
        for (;;) __asm__ volatile("hlt");
    }
    block[63] = 0xa5;
    print(NXK_MODE_MARKER "NXK: MEMORY OK\n");
    nxk_es_inicio();
    print("NXK: ESPANOL OK\n");
    nxk_reloj_iniciar();
#if defined(__x86_64__)
    print(nxk_reloj64_activo() ? "NXK: PIT X64 OK\n" : "NXK: PIT no disponible, consola por sondeo\n");
#ifdef NXK_TEST
    int fallo_reloj=nxk_reloj64_probar();
    if (fallo_reloj) {
        print("NXK: RELOJ X64 FAIL "); number(fallo_reloj); put('\n');
        out8(0xf4,0x11); nxk_es_detener();
    }
    print("NXK: RELOJ IRQ X64 OK\n");
    int r64=nxk_procesos64_demo(0);
    if (nxk_paginacion_nx()) {
        if (!r64) r64=nxk_procesos64_demo(1);
        if (!r64) print("NXK: CPL3 X64 IRQ AISLAMIENTO OK\n");
    } else if (r64==-1) {
        r64=0;
        print("NXK: CPL3 X64 SIN NX RECHAZADO\n");
    } else r64=99;
    if (r64) {
        print("NXK: CPL3 X64 FAIL "); number(r64); put('\n');
        out8(0xf4,0x11); nxk_es_detener();
    }
#endif
#endif
#if defined(NXK_TEST) && defined(__i386__)
    /* HLT solo regresa si llega una interrupcion: verifica retornos y EOI. */
    while (nxk_reloj_ticks()<5) __asm__ volatile("hlt");
    print("NXK: RELOJ IRQ OK\n");
    if (nxk_usuario_demo()) { print("NXK: USUARIO RETORNO FAIL\n"); out8(0xf4,0x11); nxk_es_detener(); }
    size_t heap_usuario=nxk_heap_used();
    if (nxk_usuario_demo() || nxk_heap_used()!=heap_usuario) {
        print("NXK: USUARIO REUSO FAIL\n"); out8(0xf4,0x11); nxk_es_detener(); }
    print("NXK: USUARIO RETORNO Y REUSO OK\n");
    int recuperacion=nxk_usuario_comprobar_fallos();
    if (recuperacion) { print("NXK: USUARIO RECUPERACION FAIL "); number((unsigned)recuperacion); put('\n'); out8(0xf4,0x11); nxk_es_detener(); }
    print("NXK: USUARIO RECUPERACION OK\n");
    if (nxk_usuario_probar_servicios()) { print("NXK: SERVICIOS USUARIO FAIL\n"); out8(0xf4,0x11); nxk_es_detener(); }
    print("NXK: SERVICIOS USUARIO OK\n");
    if (nxk_usuario_nextry()) { print("NXK: NEXTRY USUARIO FAIL\n"); out8(0xf4,0x11); nxk_es_detener(); }
    print("NXK: NEXTRY USUARIO OK\n");
    int privados=nxk_usuario_espacios_probar();
    if (privados) { print("NXK: EJECUCION PRIVADA FAIL "); number((unsigned)privados); put('\n'); out8(0xf4,0x11); nxk_es_detener(); }
    print("NXK: EJECUCION PRIVADA OK\nNXK: GUARDAS NXE3 OK\nNXK: PILA DINAMICA OK\nNXK: RECORTE PILA OK\n");
    int procesos=nxk_procesos_probar();
    if (procesos) { print("NXK: PROCESOS FAIL "); number((unsigned)procesos); put('\n'); out8(0xf4,0x11); nxk_es_detener(); }
    print("NXK: PROCESOS COOPERATIVOS OK\n");
    int canales=nxk_canales_probar();
    if (canales) { print("NXK: CANALES IPC FAIL "); number((unsigned)canales); put('\n'); out8(0xf4,0x11); nxk_es_detener(); }
    print("NXK: CANALES IPC OK\n");
    if (nxk_preempcion_probar()) { print("NXK: PREEMPCION FAIL\n"); out8(0xf4,0x11); nxk_es_detener(); }
    print("NXK: PREEMPCION CPL3 OK\n");
    if (nxk_proceso_dormir_probar()) { print("NXK: DORMIR PROCESO FAIL\n"); out8(0xf4,0x11); nxk_es_detener(); }
    print("NXK: DORMIR PROCESO OK\n");
    int dependencias=nxk_dependencias_probar();
    if (dependencias) { print("NXK: DEPENDENCIAS PROCESO FAIL "); number((unsigned)dependencias); put('\n'); out8(0xf4,0x11); nxk_es_detener(); }
    print("NXK: DEPENDENCIAS PROCESO OK\n");
#endif
#ifdef NXK_TEST
#if defined(__x86_64__)
    /* El heap solo ha entregado parte de la primera página. */
    if (nxk_paginacion_guarda((void *)0x100000)!=-1 ||
        nxk_paginacion_guarda((void *)0x100001)!=-1 ||
        nxk_paginacion_guarda((void *)0x180000)!=-1 ||
        nxk_paginacion_guardas()!=NXK_IST_CANTIDAD+1) {
        print("NXK: GUARDAS X64 FAIL\n"); out8(0xf4,0x11); nxk_es_detener();
    }
#endif
    if (nxk_tareas_demo()) { print("NXK: TAREAS FAIL\n"); out8(0xf4,0x11); nxk_es_detener(); }
    print("NXK: TAREAS COOPERATIVAS OK\n");
    extern int nxk_tareas_probar_limites(void);
    if (nxk_tareas_probar_limites()) { print("NXK: PILAS FAIL\n"); out8(0xf4,0x11); nxk_es_detener(); }
    int resultado_mutex=nxk_mutex_probar();
    if (resultado_mutex) { print("NXK: MUTEX FAIL "); number((unsigned)resultado_mutex); put('\n'); out8(0xf4,0x11); nxk_es_detener(); }
    print("NXK: MUTEX ROBUSTOS OK\nNXK: MUTEX FIFO OK\n");
    int resultado_semaforos=nxk_semaforos_probar();
    if (resultado_semaforos) { print("NXK: SEMAFOROS FAIL "); number((unsigned)resultado_semaforos); put('\n'); out8(0xf4,0x11); nxk_es_detener(); }
    print("NXK: SEMAFOROS OK\n");
#if defined(__x86_64__)
    if (nxk_paginacion_diagnostico() || nxk_paginacion_guardas()!=NXK_IST_CANTIDAD+1+NXK_TAREAS_MAX ||
        nxk_excepciones64_estado() || nxk_reloj64_estado()) {
        print("NXK: TAREAS X64 FAIL\n"); out8(0xf4,0x11); nxk_es_detener();
    }
    print("NXK: TAREAS X64 OK\n");
#else
    if (nxk_paginacion_probar()) { print("NXK: PAGINACION ESTABLE FAIL\n"); out8(0xf4,0x11); nxk_es_detener(); }
    print("NXK: PAGINACION ESTABLE OK\n");
#endif
    print("NXK: PILAS Y REUTILIZACION OK\nNXK: PLANIFICADOR OCHO TAREAS OK\nNXK: BUZONES FIFO OK\nNXK: ESPERA MENSAJES OK\nNXK: RESULTADOS TAREAS OK\nNXK: ENVIO CON PLAZO OK\nNXK: CICLOS CRUZADOS OK\nNXK: METRICAS TAREAS OK\n");
#endif
#ifdef NXK_TEST
    if (nxk_archivos_probar()) { print("NXK: ARCHIVOS FAIL\n"); out8(0xf4,0x11); nxk_es_detener(); }
    print("NXK: ARCHIVOS RAM OK\n");
#if defined(__i386__)
    if (nxk_ata_probar()) { print("NXK: ATA FAIL\n"); out8(0xf4,0x11); nxk_es_detener(); }
    print("NXK: ATA LECTURA OK\n");
    if (nxk_pci_probar()) { print("NXK: PCI FAIL\n"); out8(0xf4,0x11); nxk_es_detener(); }
    print("NXK: PCI INVENTARIO OK\n");
#else
    if (nxk_ata_probar()) { print("NXK: ATA VALIDACION X64 FAIL\n"); out8(0xf4,0x11); nxk_es_detener(); }
    print("NXK: ATA X64 SOLO LECTURA OK\n");
#endif
    unsigned char prueba_memoria[19];
    memset(prueba_memoria, 0xcc, sizeof(prueba_memoria));
    void *retorno_memoria=memset(prueba_memoria+1, 0x1a5, 17);
    memset(prueba_memoria+1, 0, 0);
    if (retorno_memoria!=prueba_memoria+1 || prueba_memoria[0]!=0xcc || prueba_memoria[18]!=0xcc)
        { print("NXK: LLENADO FAIL\n"); out8(0xf4,0x11); nxk_es_detener(); }
    for (unsigned i=1;i<18;++i) if (prueba_memoria[i]!=0xa5)
        { print("NXK: LLENADO FAIL\n"); out8(0xf4,0x11); nxk_es_detener(); }
    print("NXK: LLENADO OK\n");
    /* Llamada indirecta volatile: obliga a probar la rutina enlazada. */
    void *(*volatile copiar)(void *, const void *, size_t) = memcpy;
    unsigned char origen[260], destino[260];
    for (unsigned i=0; i<260; ++i) origen[i]=(unsigned char)(i*37);
    const unsigned longitudes[] = {0, 1, 3, 16, 17, 256};
    for (unsigned caso=0; caso<sizeof(longitudes)/sizeof(longitudes[0]); ++caso) {
        unsigned n=longitudes[caso];
        memset(destino, 0xcc, sizeof(destino));
        if (copiar(destino+1, origen+2, n)!=destino+1)
            { print("NXK: COPIA FAIL\n"); out8(0xf4,0x11); nxk_es_detener(); }
        for (unsigned i=0; i<260; ++i) {
            unsigned char esperado=(i>=1 && i<=n) ? origen[i+1] : 0xcc;
            if (destino[i]!=esperado || origen[i]!=(unsigned char)(i*37))
                { print("NXK: COPIA FAIL\n"); out8(0xf4,0x11); nxk_es_detener(); }
        }
    }
    print("NXK: COPIA OK\n");
    void *(*volatile mover)(void *, const void *, size_t) = memmove;
    /* Oraculo independiente: origen conserva una instantanea previa. */
    for (unsigned desde=0; desde<8; ++desde) {
        for (unsigned hacia=0; hacia<8; ++hacia) {
            for (unsigned n=0; n<=32; ++n) {
                for (unsigned i=0; i<64; ++i) origen[i]=destino[i]=(unsigned char)(i*37);
                if (mover(destino+hacia, destino+desde, n)!=destino+hacia)
                    { print("NXK: MOVER FAIL\n"); out8(0xf4,0x11); nxk_es_detener(); }
                for (unsigned i=0; i<64; ++i) {
                    unsigned char esperado=(i>=hacia && i<hacia+n) ? origen[desde+i-hacia] : origen[i];
                    if (destino[i]!=esperado)
                        { print("NXK: MOVER FAIL\n"); out8(0xf4,0x11); nxk_es_detener(); }
                }
            }
        }
    }
    print("NXK: MOVER OK\n");
    extern int nxk_probar_formatos(void);
    if (nxk_probar_formatos() != 0) { print("NXK: FORMATOS FAIL\n"); out8(0xf4, 0x11); nxk_es_detener(); }
    print("NXK: FORMATOS OK\n");
    if (nxk_nxe_demo() != 0) { print("NXK: NXE FAIL\n"); out8(0xf4, 0x11); nxk_es_detener(); }
    print("NXK: NXE OK\n");
#if defined(__i386__)
    if (nxk_pe_demo() != 0) { print("NXK: PE32 FAIL\n"); out8(0xf4, 0x11); nxk_es_detener(); }
    print("NXK: PE32 OK\n");
#endif
    /* Al final de la imagen de pruebas agotamos el heap deliberadamente.
       Los rechazos no deben cambiar su cursor ni los datos ya reservados. */
    size_t antes=nxk_heap_used(), disponible=nxk_heap_available();
    if (antes+disponible!=0x80000 || nxk_alloc((size_t)-1) || nxk_alloc(0) ||
        nxk_heap_used()!=antes || nxk_alloc(disponible+1) || nxk_heap_used()!=antes)
        { print("NXK: HEAP FAIL\n"); out8(0xf4,0x11); nxk_es_detener(); }
    unsigned char *ultimo=nxk_alloc(disponible);
    if (!ultimo || ((uintptr_t)ultimo & 15) || nxk_heap_available() ||
        nxk_heap_used()!=0x80000 || nxk_alloc(1) || block[63]!=0xa5)
        { print("NXK: HEAP FAIL\n"); out8(0xf4,0x11); nxk_es_detener(); }
    for (size_t i=0;i<disponible;++i) if (ultimo[i])
        { print("NXK: HEAP FAIL\n"); out8(0xf4,0x11); nxk_es_detener(); }
    print("NXK: HEAP LIMITES OK\n");
    extern int nxk_probar_paginas(void);
    int fallo_paginas=nxk_probar_paginas();
    if (fallo_paginas) {
        print("NXK: PAGINAS FAIL caso "); number((size_t)fallo_paginas); put('\n');
        out8(0xf4,0x11); nxk_es_detener();
    }
    print("NXK: PAGINAS OK\n");
#if defined(__i386__)
    /* El último bloque reservado en esta prueba termina en el límite del heap.
     * Su última página completa se dedica a comprobar la guarda compartida. */
    if (disponible<8192) { print("NXK: FALTA PAGINA DE PRUEBA\n"); nxk_es_detener(); }
    void *pagina_guarda=(void *)(((uintptr_t)(ultimo+disponible)&~(uintptr_t)4095)-4096);
    int fallo_espacios=nxk_espacios_probar(pagina_guarda);
    if (fallo_espacios) { print("NXK: ESPACIOS FAIL "); number((unsigned)fallo_espacios); put('\n'); out8(0xf4,0x11); nxk_es_detener(); }
    if (nxk_paginacion_diagnostico()) {
        print("NXK: SALUD FAIL\n"); out8(0xf4,0x11); nxk_es_detener();
    }
    print("NXK: SALUD OK\n");
    print("NXK: ESPACIOS PRIVADOS OK\nNXK: RAICES TLB OK\n");
#endif
#if defined(__x86_64__)
    int recuperacion=nxk_smp64_probar();
    if (recuperacion>0) {
        print("NXK: RECUPERACION AP FAIL "); number(recuperacion); put('\n');
        out8(0xf4,0x11); nxk_es_detener();
    }
    if (!recuperacion) print("NXK: AP IPI REASIGNACION OK\nNXK: AP CUARENTENA CR3 OK\nNXK: BSP VIGILANCIA OK\n");
#endif
    print("NXK: BOOT PASS\n");
    out8(0xf4, 0x10);
    /* La imagen de pruebas ya agoto el heap y solo espera la salida QEMU.
     * Si no hay dispositivo de salida, detener en vez de abrir la consola. */
    nxk_es_detener();
#endif
#ifdef NXK_INTERFAZ
    nxk_interfaz_limpiar();
    print("Bienvenido a MINI NXK " NXK_VERSION "\n\n");
    print("Sistema original en una maquina virtual.\n");
    print("Escribe comandos y pulsa Enter:\n\n");
    print("  version        Version del nucleo\n");
    print("  mem            Memoria disponible\n");
    print("  archivos       Archivos en RAM\n");
    print("  proceso demo   Ejecutar procesos\n");
    print("  usuario nextry Probar nuestro lenguaje\n\n");
#else
    print("Escribe help y pulsa Enter. Teclado basico sin Shift.\n");
#endif
#if defined(__x86_64__)
    nxk_monitor64(0);
}
/* Entrada del monitor en pila propia. En recuperación se usan solo
 * recursos en RAM y la consola por sondeo. Nunca reiniciar el BSP. */
static int orden_relevo(const char *s) {
    return nxk_equal(s,"version") || nxk_equal(s,"mem") || nxk_equal(s,"salud") ||
           nxk_equal(s,"tiempo") || nxk_equal(s,"cpu") ||
           nxk_equal(s,"proceso listar") || nxk_equal(s,"proceso limpiar") ||
           nxk_equal(s,"proceso ejecutar") || prefijo(s,"proceso ejecutar ") ||
           prefijo(s,"proceso crear ") || prefijo(s,"proceso liberar ") ||
           prefijo(s,"proceso cancelar ") || prefijo(s,"proceso enlazar ");
}
_Noreturn void nxk_monitor64(unsigned relevo) {
    if (relevo) {
        int estado=nxk_procesos64_continuar();
        if (estado<0) {
            print("NXK: fallo de continuidad. CPU detenida.\n");
            for (;;) __asm__ volatile("cli; hlt");
        }
        if (estado) print("Planificador reanudado.\n");
        print("NXK: RELEVO CPU "); number(relevo);
        print(" - BSP excluido. Modo de recuperacion. Usa help.\n");
    }
#endif
    char line[80]; unsigned length = 0;
    int descartando=0, retorno=0;
    /* Bucle de comandos: recoge una linea y ejecuta una accion al pulsar Enter.
       No es un planificador: aqui todavia corre una sola tarea del kernel. */
    print("nxk> ");
    for (;;) {
        char ch = read_char();
        if (!ch) {
#if defined(__i386__)
            nxk_ata_lectura_drenar();
            __asm__ volatile("pause");
#else
            if (nxk_reloj64_activo()) {
                if (!relevo && !length && !descartando && nxk_smp64_activo())
                    nxk_smp64_reposo(0);
                else __asm__ volatile("hlt":::"memory");
            }
            else __asm__ volatile("pause");
#endif
            continue;
        }
        /* CRLF constituye una sola orden. Una línea desbordada nunca
         * debe ejecutar su prefijo, aunque se reciba retroceso después. */
        if (retorno && ch=='\n') { retorno=0; continue; }
        retorno=ch=='\r';
        if (ch == '\r' || ch == '\n') {
            put('\n');
            if (descartando) {
                descartando=0; length=0;
                print("Linea demasiado larga. Orden descartada.\nnxk> ");
                continue;
            }
            line[length] = 0;
#if defined(__x86_64__)
#ifdef NXK_PRUEBA_RELEVO
            if (relevo && nxk_equal(line,"prueba retiro")) {
                print("Omitir AP "); number(nxk_smp64_omitir_prueba()); put('\n');
            } else if (!relevo && nxk_smp64_activo() && (nxk_equal(line,"prueba proceso") ||
                nxk_equal(line,"prueba retorno") || nxk_equal(line,"prueba espera"))) {
                nxk_procesos64_inyectar(nxk_equal(line,"prueba proceso") ? PRUEBA_PROCESO :
                                        nxk_equal(line,"prueba retorno") ? PRUEBA_RETORNO : PRUEBA_ESPERA);
                print("No se alcanzo el punto de prueba.\n");
            } else if (!relevo && nxk_smp64_activo()>=3 && prefijo(line,"prueba ronda")) {
                if (nxk_equal(line,"prueba ronda")) nxk_procesos64_inyectar(PRUEBA_RONDA);
                else if (nxk_equal(line,"prueba ronda tardia")) nxk_procesos64_inyectar(PRUEBA_RONDA_TARDIA);
                else if (nxk_equal(line,"prueba ronda espera")) nxk_procesos64_inyectar(PRUEBA_ESPERA_AP);
                else if (nxk_equal(line,"prueba ronda doble")) nxk_procesos64_inyectar(PRUEBA_DOBLE);
                print("No se alcanzo el punto de prueba.\n");
            } else if (!relevo && nxk_equal(line,"prueba ocupado") && nxk_smp64_activo()) {
                nxk_smp64_reposo(3);
                print("BSP ocupado conservado.\n");
            } else if (!relevo && (nxk_equal(line,"prueba relevo") || nxk_equal(line,"prueba tardia"))) {
                if (nxk_smp64_activo()) nxk_smp64_reposo(nxk_equal(line,"prueba tardia") ? 2 : 1);
                else print("Relevo requiere AP.\n");
            } else
#endif
            if (relevo && nxk_equal(line,"help"))
                print("cpu | version | salud | mem | tiempo | proceso listar | proceso crear N\n"
                      "proceso ejecutar [N] | proceso enlazar PID PID | proceso liberar PID | proceso limpiar\n");
            else if (relevo && !orden_relevo(line)) print("Orden bloqueada en recuperacion.\n");
            else
#endif
            if (nxk_equal(line, "help")) print(
#if defined(__i386__)
                "help | version | mem | salud | tiempo | semaforos | mutex | tareas | usuario | usuario fallos | archivos | discos | discos estado | espacios | pci | pci red | pci almacenamiento | halt\nejecutar hola.nxe | ejecutar hola.exe\nproceso resumen | proceso dependencias | proceso dormir | proceso preempcion | proceso demo | proceso cargar nombre.nxe | proceso cargar-amplio nombre.nxe | proceso listar | proceso paso ID\nproceso ejecutar | proceso liberar ID\nproceso enviar ID VALOR | proceso cancelar ID\nproceso permisos ID MASCARA\nproceso memoria ID LIMITE\nproceso proteger ID BASE CANTIDAD ESCRITURA\nproceso destinos ID [ID1,ID2]\nproceso archivos ID [nombre1,nombre2]\nusuario espacios | usuario listar | usuario cargar archivo.nxe | usuario turno ID | usuario liberar ID\nusuario estado | usuario historial | usuario nulo | usuario bucle | usuario texto | usuario nextry\nejecutar usuario nombre.nxe\nvolumen montar | volumen estado | volumen desmontar | volumen listar | volumen leer nombre\n"
                "proceso cargar-extendido nombre.nxe\nvolumen montar anterior | volumen verificar | discos reiniciar\nproceso canales | tareas turno | mutex cola | cpu | cpu pilas\nvolumen iniciar nombre | volumen paso | volumen progreso | volumen cancelar\nproceso ejecutar N (1..1024)\n"
#else
                "help | version | mem | salud | tiempo | halt | archivos | ejecutar hola.nxe\n"
                "proceso enlazar ORIGEN DESTINO (0 revoca)\n"
                "cpu | cpu iniciar | volumen montar | volumen listar | proceso cargar nombre.nxe\n"
                "usuario | usuario fallos | proceso demo | proceso preempcion\n"
                "proceso crear N (1..128 pulsos) | proceso listar | proceso ejecutar [1..1024]\n"
                "proceso liberar ID | proceso cancelar ID | proceso limpiar\n"
                "tareas | tareas turno | mutex | mutex cola | semaforos\n"
#endif
                "escribir nombre texto | agregar nombre texto\nleer nombre | archivo info nombre | borrar nombre | renombrar nombre nuevo\ncopiar origen destino (a RAM, sin reemplazar)\npersistencia guardar | persistencia cargar (reemplaza RAM)"
#if defined(__i386__)
                " | persistencia resolver\npersistencia estado | persistencia cargar anterior (reemplaza RAM)\npersistencia comparar | persistencia reparar (escribe respaldo)"
                "\npersistencia listar [anterior]\npersistencia recuperar actual|anterior origen destino"
#endif
                "\nmutex recuperar | tareas resumen | tareas estadisticas | tareas bloqueos | tareas resultados | tareas mensajes | tareas flujo | tareas ocho | tareas preparar | tareas listar | tareas paso\ntareas ejecutar | tareas cancelar ID | tareas limpiar\n");
            else if (nxk_equal(line, "ejecutar hola.nxe")) {
                if (nxk_nxe_demo() != 0) print("No se pudo ejecutar el archivo NXE.\n");
            }
            else if (nxk_equal(line, "ejecutar hola.exe")) {
                if (nxk_pe_demo() != 0) print("EXE no compatible. El puente inicial requiere NXK de 32 bits.\n");
            }
            else if (nxk_equal(line, "version")) print("NXK " NXK_VERSION ", nucleo propio " NXK_ARCH_TEXT "\n");
            else if (prefijo(line,"escribir ") || prefijo(line,"agregar ")) {
                char *nombre=line+(line[0]=='a' ? 8 : 9), *texto=nombre;
                while (*texto && *texto!=' ') ++texto;
                if (!*texto) print("Uso: escribir nombre texto\n");
                else {
                    *texto++=0; size_t n=0; while (texto[n]) ++n;
                    print((line[0]=='a' ? nxk_archivo_agregar(nombre,texto,n) : nxk_archivo_escribir(nombre,texto,n)) ? "No se pudo escribir.\n" : "Archivo guardado en RAM.\n");
                }
            }
            else if (prefijo(line,"copiar ")) {
                char *origen=line+7,*destino=origen;
                while (*destino && *destino!=' ') ++destino;
                if (!*destino) print("Uso: copiar origen destino\n");
                else { *destino++=0; print(nxk_archivo_copiar(origen,destino) ? "No se pudo copiar.\n" : "Archivo copiado a RAM.\n"); }
            }
            else if (nxk_equal(line,"archivo info")) print("Uso: archivo info nombre\n");
            else if (prefijo(line,"archivo info ")) {
                struct nxk_archivo_info info;
                int r=nxk_archivo_info(line+13,&info);
                if (r==-1) print("Nombre de archivo invalido.\n");
                else if (r) print("Archivo no encontrado.\n");
                else {
                    print(info.origen==NXK_ARCHIVO_RAM ? "Archivo RAM: " : "Archivo NXFS: ");
                    number(info.longitud);
                    print(" bytes\n");
                }
            }
            else if (prefijo(line,"renombrar ")) {
                char *nombre=line+10,*nuevo=nombre;
                while (*nuevo && *nuevo!=' ') ++nuevo;
                if (!*nuevo) print("Uso: renombrar nombre nuevo\n");
                else { *nuevo++=0; print(nxk_archivo_renombrar(nombre,nuevo) ? "No se pudo renombrar.\n" : "Archivo renombrado.\n"); }
            }
            else if (prefijo(line,"leer ")) {
                char datos[256]; int n=nxk_archivo_leer_visible(line+5,datos,sizeof(datos));
                if (n<0) print("No se pudo leer.\n");
                else { for (int i=0;i<n;++i) put(datos[i]); put('\n'); }
            }
            else if (prefijo(line,"borrar ")) {
                print(nxk_archivo_borrar(line+7) ? "No se pudo borrar.\n" : "Archivo borrado.\n");
            }
            else if (prefijo(line,"ejecutar usuario ")) {
                print(nxk_usuario_ejecutar_archivo(line+17) ? "No se pudo cargar o ejecutar NXE2.\n" : "Aplicacion NXE2 termino; consola recuperada.\n");
            }
#if defined(__i386__)
            else if (nxk_equal(line,"persistencia listar") || nxk_equal(line,"persistencia listar anterior")) {
                struct nxk_catalogo_persistencia c;
                int r=nxk_persistencia_listar(nxk_equal(line,"persistencia listar anterior"),&c);
                if (r==NXK_PERSISTENCIA_INCIERTA) print("Confirmacion pendiente; use persistencia resolver.\n");
                else if (r==NXK_SIN_COPIA) print("Copia no disponible.\n");
                else if (r) { print("Persistencia fallo; codigo "); number((unsigned)(-r)); put('\n'); }
                else {
                    print("NXPD1 generacion="); number(c.generacion);
                    print(" archivos="); number(c.cantidad); put('\n');
                    for (unsigned i=0;i<c.cantidad;++i) {
                        print(c.archivos[i].nombre); print("  ");
                        number(c.archivos[i].longitud); print(" bytes\n");
                    }
                }
            }
            else if (nxk_equal(line,"persistencia recuperar") || prefijo(line,"persistencia recuperar ")) {
                int anterior=prefijo(line,"persistencia recuperar anterior ");
                int r=NXK_ARGUMENTO_INVALIDO;
                if (anterior || prefijo(line,"persistencia recuperar actual ")) {
                    char *origen=line+(anterior ? sizeof("persistencia recuperar anterior ")-1 :
                                                   sizeof("persistencia recuperar actual ")-1);
                    char *destino=origen;
                    while (*destino && *destino!=' ') ++destino;
                    if (*destino) {
                        *destino++=0;
                        r=nxk_persistencia_recuperar(anterior,origen,destino);
                    }
                }
                if (!r) print("Archivo recuperado en RAM. Disco sin cambios.\n");
                else if (r==NXK_ARGUMENTO_INVALIDO) print("Uso: persistencia recuperar actual|anterior origen destino\n");
                else if (r==NXK_PERSISTENCIA_INCIERTA) print("Confirmacion pendiente; use persistencia resolver.\n");
                else if (r==NXK_SIN_COPIA) print("Copia no disponible.\n");
                else if (r==NXK_SIN_ARCHIVO) print("Archivo ausente en esa copia.\n");
                else if (r==NXK_DESTINO_OCUPADO) print("El destino ya existe en RAM.\n");
                else if (r==NXK_RAM_LLENA) print("RAM sin espacio para otro archivo.\n");
                else { print("Persistencia fallo; codigo "); number((unsigned)(-r)); put('\n'); }
            }
            else if (nxk_equal(line,"persistencia estado") || nxk_equal(line,"persistencia cargar anterior")) {
                int consulta=nxk_equal(line,"persistencia estado");
                struct nxk_estado_persistencia estado;
                int r=consulta ? nxk_persistencia_consultar(&estado) : nxk_persistencia_cargar_anterior();
                if (r==NXK_PERSISTENCIA_INCIERTA)
                    print("Confirmacion pendiente; use persistencia resolver.\n");
                else if (r==1) print("Sin copia anterior valida; RAM conservada.\n");
                else if (r) { print("Persistencia fallo; codigo "); number((unsigned)(-r)); put('\n'); }
                else if (!consulta) print("Copia anterior recuperada; RAM reemplazada. Disco sin cambios.\n");
                else if (estado.inicio_interrumpido) print("Primer guardado interrumpido; puede reintentar.\n");
                else if (!estado.actual) print("Disco de datos sin instantanea.\n");
                else {
                    print("NXPD1 actual="); number(estado.actual);
                    print(" anterior="); number(estado.anterior); put('\n');
                    if (estado.banco_danado) print("Aviso: un banco no es valido.\n");
                    if (estado.actual==UINT32_MAX) print("Generacion agotada; solo lectura.\n");
                }
            }
            else if (nxk_equal(line,"persistencia comparar") || nxk_equal(line,"persistencia reparar")) {
                int reparar=nxk_equal(line,"persistencia reparar");
                struct nxk_diferencias d;
                int r=reparar ? nxk_persistencia_reparar() : nxk_persistencia_comparar(&d);
                if (r==NXK_PERSISTENCIA_INCIERTA) print("Confirmacion pendiente; use persistencia resolver.\n");
                else if (r==1) print("Disco de datos sin instantanea.\n");
                else if (r==2) print("Ya hay dos copias validas. Disco sin cambios.\n");
                else if (r) { print("Persistencia fallo; codigo "); number((unsigned)(-r)); put('\n'); }
                else if (reparar) print("Respaldo reparado desde disco. RAM conservada.\n");
                else {
                    print("RAM vs disco: nuevos="); number(d.nuevos);
                    print(" modificados="); number(d.modificados);
                    print(" ausentes="); number(d.ausentes); put('\n');
                }
            }
            else if (nxk_equal(line,"persistencia resolver")) {
                int r=nxk_persistencia_resolver();
                if (!r) print("Guardado confirmado en disco.\n");
                else if (r==NXK_PERSISTENCIA_ANTERIOR)
                    print("El disco conserva el estado anterior al guardado.\n");
                else if (r==NXK_PERSISTENCIA_SIN_PENDIENTE) print("No hay un guardado pendiente.\n");
                else if (r==NXK_PERSISTENCIA_INCIERTA)
                    print("Confirmacion pendiente; revise el disco e intente resolver de nuevo.\n");
                else { print("Persistencia fallo; codigo "); number((unsigned)(-r)); put('\n'); }
            }
#endif
            else if (nxk_equal(line,"persistencia guardar") || nxk_equal(line,"persistencia cargar")) {
                int guardar=nxk_equal(line,"persistencia guardar");
                int r=guardar ? nxk_persistencia_guardar() : nxk_persistencia_cargar();
                if (!r) print(guardar ? "Instantanea guardada en disco.\n" : "Instantanea recuperada; RAM reemplazada.\n");
                else if (r==1) print("Disco de datos sin instantanea.\n");
#if defined(__i386__)
                else if (r==NXK_PERSISTENCIA_INCIERTA)
                    print("Confirmacion pendiente; use persistencia resolver.\n");
#endif
                else { print("Persistencia fallo; codigo "); number((unsigned)(-r)); put('\n'); }
            }
            else if (nxk_equal(line, "volumen montar")) {
                print(nxk_volumen_montar() ? "Volumen no disponible o invalido.\n" : "Volumen NXFS montado en solo lectura.\n");
#if defined(__i386__)
                mostrar_catalogo_nxfc();
#endif
            }
#if defined(__i386__)
            else if (nxk_equal(line, "volumen montar anterior")) {
                if (nxk_volumen_montar_anterior()) print("Catalogo anterior no disponible.\n");
                else mostrar_catalogo_nxfc();
            }
#endif
            else if (nxk_equal(line, "volumen estado")) {
                int estado=nxk_volumen_estado();
                if (estado<0) print("Volumen NXFS desmontado.\n");
                else {
                    print("Volumen NXFS montado en solo lectura. Archivos: ");
                    number((unsigned)estado);
                    put('\n');
#if defined(__i386__)
                    mostrar_catalogo_nxfc();
#endif
                }
            }
            else if (nxk_equal(line, "volumen desmontar")) {
                nxk_volumen_desmontar();
                print("Volumen NXFS desmontado.\n");
            }
            else if (nxk_equal(line, "volumen listar")) {
                for (unsigned i=0;i<8;++i) { const char *s=nxk_volumen_nombre(i); if (s) { print(s); put('\n'); } }
            }
#if defined(__i386__)
            else if (prefijo(line,"volumen iniciar ")) {
                int r=nxk_volumen_tarea_iniciar(line+16);
                if (r==-3) print("NXFS ya tiene una tarea pendiente.\n");
                else if (r) print("No se pudo iniciar la tarea NXFS.\n");
                else mostrar_progreso_nxfs();
            }
            else if (nxk_equal(line,"volumen paso") || nxk_equal(line,"volumen progreso") ||
                     nxk_equal(line,"volumen cancelar")) {
                if (nxk_equal(line,"volumen paso")) nxk_volumen_tarea_paso();
                else if (nxk_equal(line,"volumen cancelar")) nxk_volumen_tarea_cancelar();
                mostrar_progreso_nxfs();
            }
            else if (nxk_equal(line, "volumen verificar")) {
                int total=nxk_volumen_estado();
                if (total<0) print("Volumen NXFS desmontado.\n");
                else {
                    unsigned correctos=0;
                    for (unsigned i=0;i<(unsigned)total;++i) {
                        const char *nombre=nxk_volumen_nombre(i);
                        int resultado=nxk_volumen_verificar(i);
                        print(nombre);
                        switch (resultado) {
                            case 0: ++correctos; print(": OK\n"); break;
                            case NXK_VOLUMEN_HUELLA_INVALIDA: print(": huella incorrecta\n"); break;
                            case NXK_VOLUMEN_ERROR_ATA: print(": error de lectura ATA\n"); break;
                            case NXK_VOLUMEN_SIN_MEMORIA: print(": memoria insuficiente\n"); break;
                            default: print(": entrada no disponible\n"); break;
                        }
                    }
                    print("NXFS: correctos "); number(correctos);
                    print(" de "); number((unsigned)total); print(".\n");
                }
            }
#endif
            else if (prefijo(line,"volumen leer ")) {
                if (mostrar_volumen(line+13))
                    print("No se pudo leer o verificar el archivo.\n");
            }
            else if (nxk_equal(line,"espacios")) {
                print(nxk_espacios_demo() ? "Fallo al comprobar espacios.\n" : "Cuatro espacios privados verificados; paginas devueltas.\n");
            }
            else if (nxk_equal(line,"pci") || nxk_equal(line,"pci red") || nxk_equal(line,"pci almacenamiento")) {
                unsigned filtro=nxk_equal(line,"pci red") ? 2u : nxk_equal(line,"pci almacenamiento") ? 1u : 256u;
                struct nxk_pci_resumen r;
                if (nxk_pci_explorar() || nxk_pci_resumen(&r)) print("PCI no disponible.\n");
                else {
                    print("PCI: detectados "); number(r.detectados); print("; guardados "); number(r.guardados); print("; omitidos "); number(r.omitidos); put('\n');
                    for (unsigned i=0;i<r.guardados;++i) {
                        struct nxk_pci_dispositivo d;
                        if (filtro==256u ? nxk_pci_consultar(i,&d) : nxk_pci_buscar_clase(filtro,i,&d)) break;
                        print("PCI "); number(d.bus); put(':'); number(d.ranura); put('.'); number(d.funcion);
                        print(" ID "); hexadecimal((d.dispositivo<<16)|d.fabricante);
                        print(" clase "); hexadecimal((d.clase<<16)|(d.subclase<<8)|d.interfaz);
                        print(" revision "); number(d.revision); print(" IRQ "); number(d.irq); put('\n');
                    }
                }
            }
#if defined(__i386__)
            else if (nxk_equal(line, "discos reiniciar")) {
                struct nxk_ata_reinicio informe;
                int r=nxk_ata_reiniciar(&informe);
                if (r) {
                    print("Reinicio IDE fallo con codigo -");
                    number((unsigned)-r);
                    put('\n');
                } else print("Canal IDE reiniciado. Usa discos o volumen montar.\n");
                if (informe.emitido) {
                    print("Maestro estado "); hexadecimal(informe.estado);
                    if (informe.firma_valida) {
                        print(" diagnostico "); hexadecimal(informe.diagnostico);
                        print(" firma "); hexadecimal(informe.firma);
                    }
                    put('\n');
                }
            }
#endif
            else if (nxk_equal(line, "discos estado")) {
                for (unsigned u=0;u<2;++u) { struct nxk_ata_diagnostico d;
                    print("IDE "); number(u);
                    if (nxk_ata_consultar(u,&d)) { print(": diagnostico no disponible.\n"); continue; }
                    if (!d.comando) { print(": sin operaciones.\n"); continue; }
                    print(" comando "); hexadecimal(d.comando); print(" emitido "); number(d.emitido);
                    print(" LBA "); number(d.lba); print(" fase ");
                    print(d.fase==1 ? "previa" : d.fase==2 ? "datos" : "cierre");
                    print(" resultado "); if (d.resultado<0) put('-');
                    number(d.resultado<0 ? (uint32_t)-d.resultado : (uint32_t)d.resultado);
                    print(" estado "); hexadecimal(d.estado); print(" sondeos "); number(d.sondeos);
#if defined(__i386__)
                    if (d.resultado==NXK_ATA_LECTURA_PENDIENTE) print(" pendiente");
                    if (d.resultado==-8) print(" descartada");
                    if (d.limite)
                        print(d.limite==NXK_ATA_LIMITE_PIT ? " limite PIT" : " limite sondeos");
#endif
                    if (d.error_valido) {
                        print(" error "); hexadecimal(d.error);
                        if (d.error&4) print(" ABRT");
                        /* Estos bits dependen del comando; no interpretar un error previo. */
                        if (d.emitido && d.comando==0x20) {
                            if (d.error&0x10) print(" IDNF");
                            if (d.error&0x40) print(" UNC");
                        }
                    }
                    put('\n');
                }
            }
            else if (nxk_equal(line, "discos")) {
                for (unsigned u=0;u<2;++u) { struct nxk_ata_info info;
                    print("IDE "); number(u);
                    if (nxk_ata_identificar(u,&info)) print(": no disponible o no compatible.\n");
                    else { print(": "); print(info.modelo); print(" sectores de 512 bytes: "); number(info.sectores); put('\n'); }
                }
            }
            else if (nxk_equal(line, "archivos")) {
                for (unsigned i=0;i<8;++i) { const char *s=nxk_archivo_nombre(i); if (s) { print(s); put('\n'); } }
            }
#if defined(__i386__)
            else if (nxk_equal(line,"proceso resumen")) {
                struct nxk_procesos_resumen r;
                if (nxk_procesos_resumen(&r)) print("No se pudo consultar resumen de procesos.\n");
                else {
                    print("Procesos registrados "); number(r.registrados);
                    print(" pendientes "); number(r.pendientes); print(" finalizados "); number(r.finalizados);
                    print(" mensajes "); number(r.mensajes); print(" referencias_fin "); number(r.referencias_fin); put('\n');
                    static const char *const nombres[]={" libre "," listo "," ejecutando "," terminado "," fallido "," dormido "," recibir "," cancelado "," enviar "," fin "," disco "};
                    print("Estados:");
                    for (unsigned i=0;i<NXK_PROCESO_ESTADOS;++i) { print(nombres[i]); number(r.estados[i]); }
                    put('\n');
                }
            }
            else if (nxk_equal(line,"proceso dependencias")) {
                print(nxk_dependencias_demo() ? "No se pudo verificar dependencias.\n" : "Dependencias: resultado42 recibido y liberacion anticipada protegida.\n");
            }
            else if (nxk_equal(line,"proceso dormir")) {
                print(nxk_proceso_dormir_demo() ? "No se pudo verificar espera.\n" : "Espera de proceso: otro avanzo y el dormido continuo al vencer.\n");
            }
            else if (nxk_equal(line,"proceso preempcion")) {
                print(nxk_preempcion_demo() ? "No se pudo verificar preempcion.\n" : "Preempcion: bucle suspendido, otro proceso completo y registros conservados.\n");
            }
#if defined(__i386__)
            else if (nxk_equal(line,"proceso canales")) {
                int r=nxk_canales_probar();
                if (r==-2) print("Libera los procesos antes de probar canales.\n");
                else if (r) print("No se pudo verificar canales IPC.\n");
                else print("Canales IPC: cola, permisos y ciclo de vida verificados.\n");
            }
#endif
            else if (nxk_equal(line,"proceso demo")) {
                print(nxk_procesos_demo() ? "No se pudo verificar procesos.\n" : "Procesos cooperativos: registros y punto de ejecucion conservados.\n");
            }
            else if (prefijo(line,"proceso cargar ") || prefijo(line,"proceso cargar-amplio ")
#if defined(__i386__)
                     || prefijo(line,"proceso cargar-extendido ")
#endif
            ) {
                uint32_t id;
                unsigned capacidad=NXK_ESPACIO_DATOS_MAX;
                const char *nombre=line+sizeof("proceso cargar ")-1;
                if (prefijo(line,"proceso cargar-amplio ")) {
                    capacidad=NXK_ESPACIO_DATOS_AMPLIO;
                    nombre=line+sizeof("proceso cargar-amplio ")-1;
                }
#if defined(__i386__)
                else if (prefijo(line,"proceso cargar-extendido ")) {
                    capacidad=NXK_ESPACIO_DATOS_EXTENDIDO;
                    nombre=line+sizeof("proceso cargar-extendido ")-1;
                }
#endif
                if (nxk_proceso_cargar_archivo_con_capacidad(nombre,capacidad,&id)) print("No se pudo cargar proceso.\n");
                else { print("Proceso ID "); number(id); put('\n'); }
            }
            else if (nxk_equal(line,"proceso listar")) {
                unsigned n=0;
                for (unsigned i=0;i<NXK_ESPACIOS_MAX;++i) {
                    struct nxk_proceso_info p;
                    if (!nxk_proceso_enumerar(i,&p)) {
                        print("Proceso "); number(p.id); print(" estado "); number(p.estado);
                        print(" turnos "); number(p.turnos); print(" cesiones "); number(p.cesiones); print(" preempciones "); number(p.preempciones); print(" dormidas "); number(p.dormidas); print(" despertar "); number(p.despertar);
                        print(" mensajes "); number(p.mensajes); print(" enviados "); number(p.enviados); print(" recibidos "); number(p.recibidos); print(" esperas "); number(p.esperas_mensaje); print(" plazos "); number(p.plazos);
                        print(" esperando "); number(p.esperando); print(" esperas_envio "); number(p.esperas_envio); print(" esperas_fin "); number(p.esperas_fin); print(" ciclos "); number(p.ciclos); print(" permisos "); number(p.permisos);
                        print(" archivos_restringidos "); number(p.archivos_restringidos);
                        print(" archivos_permitidos "); number(p.archivos_permitidos);
                        print(" destinos_restringidos "); number(p.destinos_restringidos);
                        print(" destinos_permitidos "); number(p.destinos_permitidos); put('\n');
                        if (p.estado==NXK_PROCESO_CANCELADO) print("Cancelado; recursos retenidos hasta liberar.\n");
                        else if (p.error_motor) { print("Error de motor "); number(p.error_motor); put('\n'); }
                        else if (p.turnos) usuario_resultado(&p.ultimo);
                        ++n;
                    }
                }
                if (!n) print("Sin procesos registrados.\n");
            }
            else if (prefijo(line,"proceso paso ")) {
                uint32_t id;
                if (!leer_id(line+13,&id) || nxk_proceso_paso(id)) print("No se pudo ejecutar proceso.\n");
                else { struct nxk_proceso_info p; if (!nxk_proceso_consultar(id,&p)) { print("Proceso "); number(id); print(" estado "); number(p.estado); put('\n'); usuario_resultado(&p.ultimo); } }
            }
            else if (nxk_equal(line,"proceso ejecutar") || prefijo(line,"proceso ejecutar ")) {
                uint32_t presupuesto=32;
                if (line[16] && (!leer_id(line+17,&presupuesto) || presupuesto>1024)) {
                    print("Presupuesto invalido. Usa un valor de 1 a 1024.\n");
                } else {
                    int r=nxk_procesos_ejecutar(presupuesto);
                    if (r==1) {
                        struct nxk_procesos_resumen resumen;
                        if (!nxk_procesos_resumen(&resumen) && resumen.estados[NXK_PROCESO_ESPERANDO_DISCO])
                            print("Presupuesto agotado; quedan lecturas de disco pendientes.\n");
                        else print("Presupuesto agotado; quedan procesos listos.\n");
                    } else print(r<0 ? "Fallo al ejecutar procesos.\n" : r==2 ? "Procesos esperando plazo, mensaje o proceso; vuelve a ejecutar para continuar.\n" : "Procesos sin pendientes.\n");
                }
            }
            else if (prefijo(line,"proceso liberar ")) {
                uint32_t id;
                print(!leer_id(line+16,&id) || nxk_proceso_liberar(id) ? "No se pudo liberar proceso.\n" : "Proceso liberado.\n");
            }
            else if (prefijo(line,"proceso enviar ")) {
                uint32_t id,valor;
                print(!leer_par(line+15,&id,&valor) || nxk_proceso_enviar(id,valor) ? "No se pudo enviar mensaje.\n" : "Mensaje enviado.\n");
            }
            else if (prefijo(line,"proceso permisos ")) {
                uint32_t id,mascara;
                print(!leer_par(line+17,&id,&mascara) || nxk_proceso_restringir(id,mascara) ? "No se pudo restringir permisos.\n" : "Permisos restringidos.\n");
            }
            else if (prefijo(line,"proceso archivos ")) {
                uint32_t id,cantidad; char nombres[4][24];
                print(!leer_archivos(line+17,&id,nombres,&cantidad) ||
                    nxk_proceso_limitar_archivos(id,nombres,cantidad) ?
                    "No se pudo restringir archivos.\n" : "Archivos restringidos.\n");
            }
            else if (prefijo(line,"proceso destinos ")) {
                uint32_t id,cantidad,destinos[4];
                print(!leer_destinos(line+17,&id,destinos,&cantidad) ||
                    nxk_proceso_limitar_destinos(id,destinos,cantidad) ?
                    "No se pudo restringir destinos.\n" : "Destinos restringidos.\n");
            }
            else if (prefijo(line,"proceso memoria ")) {
                uint32_t id,cuota;
                print(!leer_par(line+16,&id,&cuota) || !nxk_proceso_gestionado(id) ||
                    nxk_espacio_limitar_datos(id,cuota) ? "No se pudo reducir cuota.\n" : "Cuota reducida.\n");
            }
            else if (prefijo(line,"proceso proteger ")) {
                uint32_t v[4];
                print(!leer_proteccion(line+17,v) || !nxk_proceso_gestionado(v[0]) ||
                    nxk_espacio_proteger_paginas(v[0],v[1],v[2],v[3]) ?
                    "No se pudo cambiar proteccion.\n" : "Proteccion actualizada.\n");
            }
            else if (prefijo(line,"proceso cancelar ")) {
                uint32_t id;
                print(!leer_id(line+17,&id) || nxk_proceso_cancelar(id) ? "No se pudo cancelar proceso.\n" : "Proceso cancelado.\n");
            }
            else if (nxk_equal(line,"usuario espacios")) {
                print(nxk_usuario_espacios_demo() ? "No se pudo verificar ejecucion privada.\n" : "Programas privados: datos independientes, fallo y bucle contenidos.\n");
            }
            else if (nxk_equal(line,"usuario listar")) {
                unsigned n=0;
                for (unsigned i=0;i<NXK_ESPACIOS_MAX;++i) {
                    struct nxk_espacio_info info;
                    if (!nxk_espacio_enumerar(i,&info)) {
                        print("Programa privado ID "); number(info.id);
                        print(" paginas_datos "); number(info.paginas_datos);
                        print(" cuota_datos "); number(info.cuota_datos);
                        if (info.fin_pila==NXK_NXE3_TOPE || info.fin_pila==NXK_PILA_DINAMICA_TOPE) {
                            print(" NXE3 paginas_codigo "); number((info.fin_codigo-NXK_ESPACIO_CODIGO)/4096);
                            print(" paginas_pila "); number((info.fin_pila-info.inicio_pila)/4096);
                            print(" guardas 2");
                            if (info.fin_pila==NXK_PILA_DINAMICA_TOPE) {
                                print(" dinamica max_paginas "); number(NXK_PILA_MAX_PAGINAS);
                            }
                        }
                        put('\n'); ++n;
                    }
                }
                if (!n) print("Sin programas privados cargados.\n");
            }
            else if (prefijo(line,"usuario cargar ")) {
                uint32_t id;
                if (nxk_usuario_preparar_archivo(line+15,&id)) print("No se pudo preparar NXE2 privado.\n");
                else { print("Programa privado ID "); number(id); put('\n'); }
            }
            else if (prefijo(line,"usuario turno ")) {
                uint32_t id; struct nxk_usuario_resultado r;
                if (!leer_id(line+14,&id) || nxk_usuario_ejecutar_espacio(id,&r)) print("No se pudo ejecutar el turno.\n");
                else usuario_resultado(&r);
            }
            else if (prefijo(line,"usuario liberar ")) {
                uint32_t id;
                print(!leer_id(line+16,&id) || nxk_espacio_destruir(id) ? "No se pudo liberar programa.\n" : "Programa privado liberado.\n");
            }
            else if (nxk_equal(line, "usuario nextry")) {
                print(nxk_usuario_nextry() ? "Aplicacion NEXTRY fallo.\n" : "Aplicacion NEXTRY protegida termino.\n");
            }
            else if (nxk_equal(line, "usuario texto")) {
                print(nxk_usuario_probar_servicios() ? "Fallo de servicios.\n" : "Servicio y rechazos de punteros verificados.\n");
            }
            else if (nxk_equal(line, "usuario bucle")) {
                print(nxk_usuario_caso_bucle() ? "Fallo de limite temporal.\n" : "Bucle interrumpido por PIT; consola recuperada.\n");
            }
            else if (nxk_equal(line, "usuario nulo")) {
                print(nxk_usuario_caso_nulo() ? "Fallo de prueba.\n" : "Acceso nulo contenido; consulta usuario estado.\n");
            }
            else if (nxk_equal(line, "usuario estado") || nxk_equal(line, "usuario historial")) {
                unsigned n=nxk_usuario_historial_cantidad();
                if (!n) print("Sin ejecuciones de usuario.\n");
                if (nxk_equal(line,"usuario estado") && n) n=1;
                for (unsigned i=0;i<n;++i) { struct nxk_usuario_resultado r;
                    if (!nxk_usuario_historial(i,&r)) usuario_resultado(&r); }
            }
            else if (nxk_equal(line, "usuario fallos")) {
                print(nxk_usuario_comprobar_fallos() ? "Recuperacion no disponible o fallo.\n" : "Nueve casos de usuario contenidos; kernel operativo.\n");
            }
            else if (nxk_equal(line, "usuario")) {
                print(nxk_usuario_demo() ? "Modo usuario no disponible o fallo.\n" : "Programa ring3 termino con 42; control devuelto al kernel.\n");
            }
#else
            else if (nxk_equal(line,"cpu") || nxk_equal(line,"cpu iniciar")) {
                if (nxk_equal(line,"cpu iniciar")) {
                    int r=nxk_smp64_iniciar();
                    if (r) { print("AP no disponible, codigo "); number((unsigned)-r); put('\n'); }
                }
                if (relevo) {
                    print("Titular CPU "); number(relevo); put('\n');
                    print("BSP tardio detenido "); number(nxk_smp64_cercado()); put('\n');
                }
                print("CPU x64 activas "); number(1+nxk_smp64_activo()); put('\n');
                print("BSP rearmes PIT "); number(nxk_reloj64_rescates());
                print(" avisos sin respuesta "); number(nxk_smp64_demoras_bsp()); put('\n');
                if (nxk_procesos64_recoger()) print("Fallo al recuperar marcos del AP.\n");
                unsigned retirados=nxk_smp64_retiros();
                if (retirados) {
                    print("Retiradas (mascara) "); hexadecimal(retirados);
                    print(" cuarentena "); hexadecimal(nxk_procesos64_retenidos());
                    print(" rescates IPI "); number(nxk_smp64_rescates());
                    print(" reasignados "); number(nxk_smp64_reasignados()); put('\n');
                }
                for (unsigned j=1;j<NXK_CPU_MAX;++j) {
                    if (!(nxk_smp64_mascara()&(1u<<j))) continue;
                    print("CPU "); number(j); print(" APIC "); number(nxk_smp64_id(j));
                    print(" turnos AP "); hexadecimal64(nxk_smp64_turnos(j)); put('\n');
                }
            }
            else if (nxk_equal(line,"proceso listar") || nxk_equal(line,"proceso resumen") ||
                     nxk_equal(line,"usuario estado")) {
                unsigned total=0;
                for (unsigned i=0;i<NXK_P64_MAX;++i) {
                    struct nxk_info64 p;
                    if (nxk_proceso64_info(i,&p)) continue;
                    print("PID "); number(p.id);
                    print(p.estado==P64_LISTO ? " listo" : p.estado==P64_ESPERA ? " esperando" :
                          p.estado==P64_AISLADO ? " aislado" : p.estado==P64_FIN ? " terminado" : " fallido");
                    print(" desalojos "); number(p.desalojos);
                    if (p.estado==P64_FIN) { print(" resultado "); hexadecimal64(p.resultado); }
                    if (p.estado==P64_LISTO && !p.desalojos && !p.servicios) print(" CPU -");
                    else { print(" CPU "); number(p.cpu); }
                    print(" banco "); number(p.banco);
                    print(" llamadas "); number(p.servicios);
                    if (p.texto[0]) { print(" salida "); print(p.texto); }
                    if (p.destino || p.pendientes || p.remitente || p.estado_ipc || p.estado==P64_ESPERA) {
                        print(" IPC "); number(p.estado_ipc); print(" destino "); number(p.destino);
                        print(" cola "); number(p.pendientes); print(" origen "); number(p.remitente);
                    }
                    if (p.estado==P64_FALLO) { print(" vector "); number(p.vector); }
                    put('\n'); ++total;
                }
                if (!total) print("Sin procesos x64.\n");
            }
            else if (nxk_equal(line,"proceso limpiar")) {
                print(nxk_procesos64_limpiar() || nxk_procesos64_recoger() ? "Error de liberacion.\n" :
                      nxk_procesos64_retenidos() ? "Grupo limpio. Hay marcos en cuarentena.\n" :
                      "Procesos x64 liberados.\n");
            }
            else if (prefijo(line,"proceso enlazar ")) {
                uint32_t a,b;
                print(!leer_par(line+16,&a,&b) || nxk_proceso64_enlazar(a,b) ?
                      "Enlace IPC rechazado.\n" : b ? "Enlace IPC activo.\n" : "Enlace IPC revocado.\n");
            }
            else if (prefijo(line,"proceso liberar ") || prefijo(line,"proceso cancelar ")) {
                uint32_t id;
                const char *n=line+(prefijo(line,"proceso liberar ") ? 16 : 17);
                print(!leer_id(n,&id) || nxk_proceso64_liberar(id) ?
                      "PID x64 no valido.\n" : "Proceso x64 liberado.\n");
            }
            else if (nxk_equal(line,"usuario") || prefijo(line,"usuario ") || prefijo(line,"proceso ")) {
                uint32_t n,id;
                if (!nxk_paginacion_nx() || nxk_reloj64_estado())
                    print("CPL3 x64 requiere NX y reloj activo.\n");
                else if (prefijo(line,"proceso cargar ")) {
                    if (nxk_proceso64_cargar(line+15,&id)) print("Carga NX64 rechazada.\n");
                    else { print("PID x64 "); number(id); put('\n'); }
                } else if (prefijo(line,"proceso crear ")) {
                    if (!leer_id(line+14,&n) || nxk_proceso64_crear(n,&id))
                        print("No se pudo crear el proceso x64.\n");
                    else { print("PID x64 "); number(id); put('\n'); }
                } else if (nxk_equal(line,"proceso ejecutar") || prefijo(line,"proceso ejecutar ")) {
                    int valido=nxk_equal(line,"proceso ejecutar") ? (n=1024,1) : leer_id(line+17,&n);
                    int r=valido ? nxk_procesos64_ejecutar(n) : -1;
                    print(!r ? "Sin procesos pendientes.\n" : r==1 ? "Quedan procesos pendientes.\n" :
                          "No se pudo planificar.\n");
                } else if (nxk_equal(line,"usuario") || nxk_equal(line,"usuario espacios") ||
                           nxk_equal(line,"proceso demo") || nxk_equal(line,"proceso preempcion") ||
                           nxk_equal(line,"usuario fallos")) {
                    int fallos=nxk_equal(line,"usuario fallos");
                    int r=nxk_procesos64_demo(fallos);
                    print(r==-2 ? "Hay procesos x64 registrados. Conservados.\n" :
                          r ? "Fallo de verificacion CPL3 x64.\n" :
                          fallos ? "Seis fallos CPL3 contenidos. Proceso vecino intacto.\n" :
                          "CPL3 x64: dos procesos aislados, desalojos IRQ0 y memoria recuperada.\n");
                } else print("Usa proceso crear N, proceso ejecutar, proceso listar o proceso limpiar.\n");
            }
#endif
#if defined(__i386__)
            else if (nxk_equal(line,"cpu pilas")) {
                if (!topologia || cpus.cantidad<=1) print("Sin CPU secundarias detectadas.\n");
                else if (cpus.cantidad-1>NXK_PILAS_AP_MAX) print("Demasiadas CPU para las pilas AP.\n");
                else {
                    uint32_t libres=nxk_paginas_libres();
                    int error=nxk_pilas_ap_sondear(cpus.cantidad-1);
                    if (libres!=nxk_paginas_libres()) print("Pilas AP: error al devolver memoria.\n");
                    else if (error) print("Pilas AP: reserva no disponible.\n");
                    else {
                        print("Pilas AP verificadas: "); number(cpus.cantidad-1);
                        print(". Memoria devuelta.\n");
                    }
                }
            }
            else if (nxk_equal(line,"cpu")) {
                /* Usar la copia del arranque. Las tablas del firmware ya
                 * pueden quedar fuera del mapa del núcleo. */
                if (topologia) {
                    print("CPU detectadas por ACPI: "); number(cpus.cantidad);
                    print(" APIC:");
                    for (unsigned i=0;i<cpus.cantidad;++i) { put(' '); number(cpus.ids[i]); }
                    put('\n');
                } else print("CPU: topologia ACPI no disponible.\n");
                print("CPU activas del planificador: 1 (arranque).\n");
            }
#endif
            else if (nxk_equal(line,"mutex cola")) {
                int r=nxk_mutex_cola_demo();
                print(!r ? "Mutex FIFO: relevo, cancelacion y error terminal verificados.\n" :
                      r==-1 ? "Hay tareas registradas. Conservadas sin cambios.\n" :
                              "Fallo al comprobar la cola del mutex.\n");
            }
            else if (nxk_equal(line,"mutex recuperar")) {
                print(nxk_mutex_recuperacion_demo() ? "No se pudo recuperar el mutex.\n" : "Abandono detectado; datos reparados y mutex consistente.\n");
            }
            else if (nxk_equal(line,"mutex")) {
                print(nxk_mutex_demo() ? "No se pudo verificar mutex.\n" : "Ocho tareas con propietario: 32 operaciones protegidas por mutex.\n");
            }
            else if (nxk_equal(line,"semaforos")) {
                print(nxk_semaforos_demo() ? "No se pudo verificar sincronizacion.\n" : "Ocho tareas compartieron un recurso; 32 operaciones verificadas.\n");
            }
            else if (nxk_equal(line,"tareas bloqueos")) {
                print(nxk_tareas_bloqueos_demo() ? "No se pudo verificar dependencias.\n" : "Ciclos de envio y finalizacion rechazados; buzones intactos.\n");
            }
            else if (nxk_equal(line,"tareas resultados")) {
                print(nxk_tareas_resultados_demo() ? "No se pudo verificar resultados.\n" : "Resultado 42 recibido por dos tareas; referencias verificadas.\n");
            }
            else if (nxk_equal(line,"tareas mensajes") || nxk_equal(line,"tareas flujo")) {
                int r=nxk_tareas_mensajes_demo();
                print(r ? "No se pudo probar la espera de mensajes.\n" : nxk_equal(line,"tareas flujo") ? "Envio y recepcion con plazo verificados: 16 mensajes.\n" : "Dieciseis mensajes: espera y despertar verificados.\n");
            }
            else if (nxk_equal(line,"tareas preparar")) {
                print(nxk_tareas_preparar_demo() ? "No se pudo preparar; limpia el lote anterior.\n" : "Ocho tareas preparadas; usa tareas listar y tareas ejecutar.\n");
            }
            else if (nxk_equal(line,"tareas resumen")) {
                struct nxk_planificador_resumen r;
                if (nxk_planificador_consultar(&r)) print("Resumen del planificador no disponible.\n");
                else {
                    print("Planificador: registradas "); number(r.registradas); print("; pendientes "); number(r.pendientes); print("; finalizadas "); number(r.finalizadas); put('\n');
                    print("Pilas reservadas "); number(r.pilas_reservadas); print("; bytes "); number(r.pilas_reservadas*NXK_TAREA_RESERVA_BYTES); print("; mensajes en buzones "); number(r.mensajes); put('\n');
                    print("Listas/ejecutando/dormidas "); number(r.estados[NXK_TAREA_LISTA]); put('/'); number(r.estados[NXK_TAREA_EJECUTANDO]); put('/'); number(r.estados[NXK_TAREA_DORMIDA]); put('\n');
                    print("Esperas mensaje/fin/envio "); number(r.estados[NXK_TAREA_ESPERANDO]); put('/'); number(r.estados[NXK_TAREA_ESPERANDO_FIN]); put('/'); number(r.estados[NXK_TAREA_ESPERANDO_ENVIO]); put('\n');
                    print("Esperas semaforo "); number(r.estados[NXK_TAREA_ESPERANDO_SEMAFORO]); put('\n');
                    print("Esperas mutex "); number(r.estados[NXK_TAREA_ESPERANDO_MUTEX]); put('\n');
                    print("Terminadas/canceladas/libres "); number(r.estados[NXK_TAREA_TERMINADA]); put('/'); number(r.estados[NXK_TAREA_CANCELADA]); put('/'); number(r.estados[NXK_TAREA_LIBRE]); put('\n');
                }
            }
            else if (nxk_equal(line,"tareas estadisticas")) {
                unsigned cantidad=0;
                for (unsigned i=0;i<NXK_TAREAS_MAX;++i) {
                    struct nxk_tarea_info info; struct nxk_tarea_metricas m;
                    if (nxk_tarea_enumerar(i,&info) || nxk_tarea_metricas(info.id,&m)) continue;
                    ++cantidad; print("Tarea "); number(info.id); print(": turnos "); number(m.activaciones);
                    print("; cesiones "); number(m.cesiones); print("; dormir "); number(m.dormidas); put('\n');
                    print("  Envio "); number(m.enviados); print("; recepcion "); number(m.recibidos);
                    print("; espera msg/envio/fin "); number(m.esperas_mensaje); put('/'); number(m.esperas_envio); put('/'); number(m.esperas_fin);
                    print("; plazos "); number(m.plazos); print("; ciclos "); number(m.ciclos); print("; semaforo "); number(m.esperas_semaforo); print("; mutex "); number(m.esperas_mutex); put('\n');
                }
                if (!cantidad) print("Sin tareas registradas.\n");
            }
            else if (nxk_equal(line,"tareas listar")) {
                static const char *nombres[]={"libre","lista","ejecutando","dormida","terminada","cancelada","esperando","esperando_fin","esperando_envio","esperando_semaforo","esperando_mutex"};
                unsigned cantidad=0;
                for (unsigned i=0;i<NXK_TAREAS_MAX;++i) {
                    struct nxk_tarea_info info;
                    if (nxk_tarea_enumerar(i,&info)) continue;
                    ++cantidad; print("Tarea "); number(info.id); print(": ");
                    print(info.estado<=NXK_TAREA_ESPERANDO_MUTEX ? nombres[info.estado] : "invalida");
                    print("; activaciones "); number(info.activaciones);
                    if (info.estado==NXK_TAREA_TERMINADA || info.estado==NXK_TAREA_CANCELADA) { print("; resultado "); number(info.resultado); }
                    if (info.esperando) { print("; espera a "); number(info.esperando); }
                    put('\n');
                }
                if (!cantidad) print("Sin tareas registradas.\n");
            }
            else if (nxk_equal(line,"tareas turno")) {
                int r=nxk_tareas_despachar(1);
                print(!r ? "Sin tareas pendientes.\n" : r==1 ? "Quedan tareas pendientes.\n" :
                      "No se pudo ejecutar el planificador.\n");
            }
            else if (nxk_equal(line,"tareas ejecutar") || nxk_equal(line,"tareas paso")) {
                int r=nxk_tareas_ejecutar(nxk_equal(line,"tareas paso") ? 1 : 100);
                print(r==0 ? "Tareas pendientes completadas.\n" : r==1 ? "Presupuesto cumplido; tareas pendientes conservadas.\n" : "No se pudo ejecutar el planificador.\n");
            }
            else if (nxk_equal(line,"tareas limpiar")) {
                print(nxk_tareas_limpiar_demo() ? "No se pudo limpiar el lote.\n" : "Lote de tareas liberado.\n");
            }
            else if (prefijo(line,"tareas cancelar ")) {
                const char *p=line+16; uint32_t id=0; int valido=*p!=0;
                /* Decimal acotado: rechazar vacio, signos y desbordamiento. */
                for (;*p;++p) {
                    if (*p<'0' || *p>'9' || id>(UINT32_MAX-(unsigned)(*p-'0'))/10) { valido=0; break; }
                    id=id*10+(unsigned)(*p-'0');
                }
                print(!valido || nxk_tarea_cancelar(id) ? "No se pudo cancelar la tarea.\n" : "Tarea cancelada.\n");
            }
            else if (nxk_equal(line, "tareas ocho")) {
                print(nxk_tareas_demo_cantidad(8) ? "Planificador no disponible o fallo.\n" : "Ocho tareas: argumentos, pilas, esperas y finalizacion verificadas.\n");
            }
            else if (nxk_equal(line, "tareas")) {
                print(nxk_tareas_demo() ? "Tareas no disponibles o fallo.\n" : "Dos tareas: pilas propias, esperas PIT y finalizacion verificadas.\n");
            }
            else if (nxk_equal(line, "tiempo")) {
#if defined(__x86_64__)
                if (relevo) {
                    print("Pulsos xAPIC locales: "); number(nxk_reloj64_ticks()); put('\n');
                } else if (nxk_reloj64_estado()) print("PIT no disponible.\n");
                else {
                    print("Ticks PIT x64 (~100 Hz): "); number(nxk_reloj64_ticks()); put('\n');
                }
#else
                print("Ticks PIT (~100 Hz; contador de 32 bits): "); number(nxk_reloj_ticks()); put('\n');
#endif
            }
            else if (nxk_equal(line, "salud")) {
                struct nxk_diagnostico_paginas d;
                int r=nxk_paginacion_diagnostico();
                if (r) { print("SALUD ERROR mapas "); number((unsigned)-r); }
#if defined(__x86_64__)
                else if (nxk_reloj64_estado()) print("SALUD ERROR reloj");
                else if ((r=nxk_excepciones64_estado())) {
                    print("SALUD ERROR excepciones "); number((unsigned)-r);
                } else if ((r=nxk_procesos64_diagnostico())) {
                    print("SALUD ERROR procesos "); number((unsigned)-r);
                }
#endif
                else if (nxk_heap_used()>0x80000u) print("SALUD ERROR heap");
                else if ((r=nxk_paginas_diagnostico(&d))) {
                    print("SALUD ERROR paginas "); number((unsigned)-r);
                } else {
                    print("SALUD OK libres="); number(d.libres);
                    print(" prestadas="); number(d.prestadas);
                    print(" excluidas="); number(d.excluidas);
                    print(" bloques="); number(d.bloques_libres);
                    print(" mayor="); number(d.mayor_bloque);
                    print(" heap="); number(nxk_heap_used());
                    print(" guardas="); number(nxk_paginacion_guardas());
                }
                put('\n');
            }
            else if (nxk_equal(line, "mem")) {
                if (sizeof(void*)==4) print(nxk_paginacion_nx() ? "Paginacion x86: PAE con NX.\n" : "Paginacion x86: clasica.\n");
                else print(nxk_paginacion_nx() ? "Paginacion x64: WP y NX.\n" : "Paginacion x64: WP.\n");
                print("Paginas de guarda activas: "); number(nxk_paginacion_guardas()); put('\n');
                print("Heap fijo usado: "); number(nxk_heap_used()); print(" / 524288 bytes\n");
                print("Heap disponible: "); number(nxk_heap_available()); print(" bytes\n");
#if defined(__x86_64__)
                print("Ventana fisica x64: 32768 MiB, excepto PCI de 3 a 4 GiB.\n");
                print(arranque_uefi ? "RAM descrita en mapa NXK UEFI: " : "RAM utilizable descrita por BIOS: ");
#else
                print("RAM utilizable descrita por BIOS: ");
#endif
                number(nxk_ram_kib());
                print(" KiB (0 = mapa no disponible; no es RAM libre)\n");
                print("Paginas fisicas libres/total (4 KiB): "); number(nxk_paginas_libres());
                print(" / "); number(nxk_paginas_total()); put('\n');
            } else if (nxk_equal(line, "halt")) {
                print("NXK detenido. Puedes cerrar QEMU.\n");
                for (;;) __asm__ volatile("cli; hlt");
            } else if (length) print("Comando desconocido. Usa help.\n");
            length = 0; print("nxk> ");
        } else if (descartando) {
            continue;
        } else if ((ch == '\b' || ch == 127) && length) {
            --length; put('\b');
        } else if (ch >= 32 && ch < 127) {
            if (length==sizeof(line)-1) { descartando=1; continue; }
            line[length++] = ch; put(ch);
        }
    }
}
