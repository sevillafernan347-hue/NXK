/* Planificacion CPL3 por rondas. La continuacion usa NEXTRY ASM; PCB en C.
 * Un ID de espacio obsoleto nunca hereda registros de la generacion anterior.
 * El PIT suspende procesos; el kernel y sus tareas conservan cooperacion. */
#include "procesos.h"
#include "canales.h"
#include "canal_abi.h"
#include "paginas.h"
#include "paginacion.h"
#include "tareas.h"
#include "volumen.h"
#if defined(__i386__)
struct proceso {
    struct nxk_proceso_info info;
    uint32_t contexto[17];
    struct nxk_proceso_mensaje buzon[NXK_PROCESO_BUZON_MAX];
    uint32_t primero,buffer_mensaje,recepcion_pendiente;
    uint32_t envio_pendiente,fin_pendiente,valor_pendiente,buffer_fin;
    char archivos[NXK_PROCESO_ARCHIVOS_MAX][24];
    uint32_t destinos[NXK_PROCESO_DESTINOS_MAX];
    struct nxk_volumen_lectura lectura;
    uint32_t buffer_lectura,cantidad_lectura,posicion_lectura;
    char nombre_lectura[24];
};
static struct proceso procesos[NXK_ESPACIOS_MAX];
static unsigned cursor;
static uint32_t lectura_activa;
static unsigned cursor_disco;
extern uint32_t nxk_reloj_ticks(void);
/* Plazos inferiores a media vuelta, sin comparar el valor absoluto con cero. */
static int vencido(uint32_t ahora,uint32_t plazo) { return ahora-plazo<0x80000000u; }
static int ocupado;
static int terminal(const struct proceso *p);
static int forma_ciclo(struct proceso *actual,struct proceso *destino);
static int permiso_envio(const struct proceso *p,uint32_t destino);
static void incrementar(uint32_t *n) { if (*n!=UINT32_MAX) ++*n; }
static int contexto_kernel(void) {
    uint32_t flags,cr0,cr3;
    __asm__ volatile("pushfl; popl %0":"=r"(flags));
    __asm__ volatile("mov %%cr0,%0":"=r"(cr0));
    __asm__ volatile("mov %%cr3,%0":"=r"(cr3));
    return (flags&0x200u) && (cr0&0x80000000u) && cr3==0x200000u && !nxk_tarea_actual();
}
/* Las otras API kernel pueden liberar un espacio inactivo; retirar entonces
 * el PCB antes de consultar, usarlo o asociar una generacion nueva. */
static void validar_slot(unsigned slot) {
    struct proceso *p=&procesos[slot]; struct nxk_espacio_info espacio;
    if (p->info.estado && nxk_espacio_consultar(p->info.id,&espacio)) {
        nxk_volumen_lectura_olvidar(p->info.id);
        memset(p,0,sizeof(*p));
    }
}
/* No resolver esperas al seguir una dependencia: evita recursion entre dos
 * PCB que apuntan entre si y conserva comprobacion del ID de generacion. */
static struct proceso *referencia(uint32_t id) {
    unsigned slot=(id&255u)-1u;
    if (slot>=NXK_ESPACIOS_MAX) return 0;
    validar_slot(slot); struct proceso *p=&procesos[slot];
    return p->info.estado && p->info.id==id ? p : 0;
}
static void depurar(unsigned slot) {
    validar_slot(slot); struct proceso *p=&procesos[slot];
    if (p->info.estado==NXK_PROCESO_DORMIDO && vencido(nxk_reloj_ticks(),p->info.despertar)) {
        p->info.estado=NXK_PROCESO_LISTO; p->info.despertar=0;
    }
    /* Una espera despertada conserva su buffer hasta ser despachada. Si el
     * mensaje llega despues del plazo y antes del turno, tiene prioridad. */
    if (p->info.estado==NXK_PROCESO_ESPERANDO_MENSAJE &&
        (p->info.mensajes || vencido(nxk_reloj_ticks(),p->info.despertar)))
        p->info.estado=NXK_PROCESO_LISTO;
    if (p->info.estado==NXK_PROCESO_ESPERANDO_ENVIO || p->info.estado==NXK_PROCESO_ESPERANDO_FIN ||
        (p->info.estado==NXK_PROCESO_LISTO && (p->envio_pendiente || p->fin_pendiente))) {
        /* Una revocacion termina la dependencia antes de consultar al destino,
         * incluso si el plazo ya hizo LISTO al emisor. */
        if (p->envio_pendiente && permiso_envio(p,p->info.esperando)) {
            p->info.estado=NXK_PROCESO_LISTO; return;
        }
        struct proceso *destino=referencia(p->info.esperando);
        if (!destino || terminal(destino) || vencido(nxk_reloj_ticks(),p->info.despertar) ||
            (p->envio_pendiente && destino->info.mensajes<NXK_PROCESO_BUZON_MAX) ||
            forma_ciclo(p,destino))
            p->info.estado=NXK_PROCESO_LISTO;
    }
}
static struct proceso *buscar(uint32_t id) {
    unsigned slot=(id&255u)-1u;
    if (slot>=NXK_ESPACIOS_MAX) return 0;
    depurar(slot); struct proceso *p=&procesos[slot];
    return p->info.estado && p->info.id==id ? p : 0;
}
static int asociar(uint32_t id) {
    unsigned slot=(id&255u)-1u;
    if (slot>=NXK_ESPACIOS_MAX) return -1;
    depurar(slot); struct proceso *p=&procesos[slot];
    if (p->info.estado) return -2;
    struct nxk_espacio_info mapa;
    if (nxk_espacio_consultar(id,&mapa)) return -1;
    memset(p,0,sizeof(*p)); p->info.id=id; p->info.estado=NXK_PROCESO_LISTO;
    p->info.permisos=NXK_PERMISOS_TODOS;
    for (unsigned i=0;i<4;++i) p->contexto[i]=51;
    p->contexto[12]=NXK_ESPACIO_CODIGO; p->contexto[13]=43;
    p->contexto[14]=0x202; p->contexto[15]=mapa.fin_pila; p->contexto[16]=51;
    return 0;
}
int nxk_proceso_crear(const void *codigo,size_t n,uint32_t *id) {
    if (!id || !codigo || !n || n>4096) return -1;
    if (ocupado || !contexto_kernel()) return -3;
    uint32_t nuevo; int r=nxk_espacio_crear(codigo,n,&nuevo); if (r) return r;
    r=asociar(nuevo);
    if (r) { nxk_espacio_destruir(nuevo); return r; }
    *id=nuevo; return 0;
}
int nxk_proceso_cargar_archivo(const char *nombre,uint32_t *id) {
    return nxk_proceso_cargar_archivo_con_capacidad(nombre,NXK_ESPACIO_DATOS_MAX,id);
}
int nxk_proceso_cargar_archivo_con_capacidad(const char *nombre,unsigned capacidad,uint32_t *id) {
    if (!nombre || !id) return -1;
    if (ocupado || !contexto_kernel()) return -3;
    uint32_t nuevo; int r=nxk_usuario_preparar_archivo_con_capacidad(nombre,capacidad,&nuevo); if (r) return r;
    r=asociar(nuevo);
    if (r) { nxk_espacio_destruir(nuevo); return r; }
    *id=nuevo; return 0;
}
int nxk_proceso_consultar(uint32_t id,struct nxk_proceso_info *salida) {
    struct proceso *p=buscar(id); if (!p || !salida) return -1;
    *salida=p->info; return 0;
}
int nxk_proceso_enumerar(unsigned slot,struct nxk_proceso_info *salida) {
    if (slot>=NXK_ESPACIOS_MAX || !salida) return -1;
    depurar(slot); if (!procesos[slot].info.estado) return -2;
    *salida=procesos[slot].info; return 0;
}
int nxk_proceso_gestionado(uint32_t id) { return buscar(id)!=0; }
static int terminal(const struct proceso *p) {
    return p->info.estado==NXK_PROCESO_TERMINADO || p->info.estado==NXK_PROCESO_FALLIDO ||
        p->info.estado==NXK_PROCESO_CANCELADO;
}
int nxk_proceso_permisos(uint32_t id,uint32_t *salida) {
    if (!salida) return -1;
    struct proceso *p=referencia(id);
    if (!p || (p->info.permisos&~NXK_PERMISOS_TODOS)) return -1;
    *salida=p->info.permisos; return 0;
}
static int reducir(struct proceso *p,uint32_t mascara) {
    if (p->info.permisos&~NXK_PERMISOS_TODOS) return -1;
    if (mascara&~p->info.permisos) return -5;
    p->info.permisos=mascara; return 0;
}
int nxk_proceso_restringir(uint32_t id,uint32_t mascara) {
    if (!id || (mascara&~NXK_PERMISOS_TODOS)) return -1;
    if (ocupado || !contexto_kernel()) return -3;
    struct proceso *p=referencia(id); if (!p) return -1;
    if (terminal(p) || p->info.estado==NXK_PROCESO_EJECUTANDO) return -2;
    return reducir(p,mascara);
}
int nxk_proceso_restringir_actual(uint32_t id,uint32_t mascara) {
    if (mascara&~NXK_PERMISOS_TODOS) return -1;
    struct proceso *p=referencia(id);
    if (!ocupado || !p || p->info.estado!=NXK_PROCESO_EJECUTANDO) return -1;
    return reducir(p,mascara);
}
/* Los IDs conservan todos los bits de generacion. Solo se verifica su forma:
 * una lista puede recordar un destino ya terminado, nunca su reemplazo. */
static int destino_valido(uint32_t id) {
    return (id>>8) && (id&255u)>=1 && (id&255u)<=NXK_ESPACIOS_MAX;
}
__attribute__((minsize)) static int politica_destinos_valida(const struct proceso *p) {
    if (p->info.destinos_restringidos>1 || p->info.destinos_permitidos>NXK_PROCESO_DESTINOS_MAX ||
        (!p->info.destinos_restringidos && p->info.destinos_permitidos)) return 0;
    for (unsigned i=0;i<p->info.destinos_permitidos;++i) {
        if (!destino_valido(p->destinos[i])) return 0;
        for (unsigned j=0;j<i;++j) if (p->destinos[i]==p->destinos[j]) return 0;
    }
    return 1;
}
static int destino_incluido(const struct proceso *p,uint32_t destino) {
    for (unsigned i=0;i<p->info.destinos_permitidos;++i)
        if (p->destinos[i]==destino) return 1;
    return 0;
}
int nxk_proceso_destino_permitido(uint32_t id,uint32_t destino) {
    struct proceso *p=referencia(id);
    if (!p || !destino_valido(destino) || !politica_destinos_valida(p)) return -1;
    return !p->info.destinos_restringidos || destino_incluido(p,destino);
}
/* Un unico control para envio, despertar, dependencias y despacho evita que
 * un envio bloqueado sobreviva a una restriccion posterior del operador. */
static int permiso_envio(const struct proceso *p,uint32_t destino) {
    if (!(p->info.permisos&NXK_PERM_ENVIAR_MENSAJES)) return -5;
    if (!politica_destinos_valida(p)) return -1;
    return p->info.destinos_restringidos && !destino_incluido(p,destino) ? -5 : 0;
}
/* Los objetos usan almacenamiento fijo. Solo la tabla kernel decide
 * quién puede enviar y conserva la generación completa de cada actor. */
struct canal {
    uint32_t generacion,dueno,emisores[NXK_ESPACIOS_MAX];
    struct nxk_proceso_mensaje cola[NXK_CANAL_COLA_MAX];
    unsigned primero,cantidad;
};
static struct canal canales[NXK_CANALES_MAX];

static void limpiar_canal(struct canal *c) {
    uint32_t generacion=c->generacion;
    memset(c,0,sizeof(*c));
    c->generacion=generacion;
}
static int canal_vivo(struct canal *c) {
    if (!c->dueno) return 0;
    struct proceso *p=referencia(c->dueno);
    if (p && !terminal(p)) return 1;
    limpiar_canal(c);
    return 0;
}
static struct canal *canal_buscar(uint32_t id) {
    unsigned slot=(id&255u)-1u;
    if (slot>=NXK_CANALES_MAX) return 0;
    struct canal *c=&canales[slot];
    return c->generacion==(id>>8) && canal_vivo(c) ? c : 0;
}
static int canal_crear(uint32_t dueno,uint32_t *id) {
    if (!id) return -1;
    struct proceso *p=referencia(dueno);
    if (!p) return -1;
    if (terminal(p)) return -2;
    for (unsigned i=0;i<NXK_CANALES_MAX;++i) {
        struct canal *c=&canales[i];
        if (canal_vivo(c) || c->generacion==0xffffffu) continue;
        ++c->generacion;
        c->dueno=dueno;
        *id=(c->generacion<<8)|(i+1u);
        return 0;
    }
    return -2;
}
static int canal_autorizar(uint32_t dueno,uint32_t id,uint32_t emisor,int permitir) {
    if ((permitir!=0 && permitir!=1) || !destino_valido(emisor)) return -1;
    struct canal *c=canal_buscar(id);
    if (!c) return -1;
    if (c->dueno!=dueno) return -5;
    uint32_t *permiso=&c->emisores[(emisor&255u)-1u];
    if (permitir) {
        struct proceso *p=referencia(emisor);
        if (!p) return -1;
        if (terminal(p)) return -2;
        *permiso=emisor;
    } else if (*permiso==emisor) {
        *permiso=0;
    }
    return 0;
}
static int canal_enviar(uint32_t emisor,uint32_t id,uint32_t valor) {
    struct canal *c=canal_buscar(id);
    struct proceso *p=referencia(emisor);
    if (!c || !p) return -1;
    if (terminal(p)) return -2;
    if (c->emisores[(emisor&255u)-1u]!=emisor) return -5;
    int permiso=permiso_envio(p,c->dueno);
    if (permiso) return permiso;
    if (c->cantidad==NXK_CANAL_COLA_MAX) return -2;
    unsigned fin=(c->primero+c->cantidad)%NXK_CANAL_COLA_MAX;
    c->cola[fin]=(struct nxk_proceso_mensaje){emisor,valor};
    ++c->cantidad;
    return 0;
}
static int canal_recibir(uint32_t dueno,uint32_t id,struct nxk_proceso_mensaje *mensaje) {
    if (!mensaje) return -1;
    struct canal *c=canal_buscar(id);
    if (!c) return -1;
    if (c->dueno!=dueno) return -5;
    if (!c->cantidad) return -2;
    *mensaje=c->cola[c->primero];
    c->cola[c->primero]=(struct nxk_proceso_mensaje){0};
    c->primero=(c->primero+1)%NXK_CANAL_COLA_MAX;
    --c->cantidad;
    return 0;
}
static int canal_cerrar(uint32_t dueno,uint32_t id) {
    struct canal *c=canal_buscar(id);
    if (!c) return -1;
    if (c->dueno!=dueno) return -5;
    limpiar_canal(c);
    return 0;
}
int nxk_canal_crear(uint32_t dueno,uint32_t *id) {
    if (!id) return -1;
    if (ocupado || !contexto_kernel()) return -3;
    return canal_crear(dueno,id);
}
int nxk_canal_autorizar(uint32_t dueno,uint32_t id,uint32_t emisor,int permitir) {
    if ((permitir!=0 && permitir!=1) || !destino_valido(emisor)) return -1;
    if (ocupado || !contexto_kernel()) return -3;
    return canal_autorizar(dueno,id,emisor,permitir);
}
int nxk_canal_enviar(uint32_t emisor,uint32_t id,uint32_t valor) {
    if (ocupado || !contexto_kernel()) return -3;
    return canal_enviar(emisor,id,valor);
}
int nxk_canal_recibir(uint32_t dueno,uint32_t id,struct nxk_proceso_mensaje *mensaje) {
    if (!mensaje) return -1;
    if (ocupado || !contexto_kernel()) return -3;
    return canal_recibir(dueno,id,mensaje);
}
int nxk_canal_cerrar(uint32_t dueno,uint32_t id) {
    if (ocupado || !contexto_kernel()) return -3;
    return canal_cerrar(dueno,id);
}
uint32_t nxk_canal_operar_actual(uint32_t actor,uint32_t op,uint32_t canal,
                                 uint32_t argumento,uint32_t permiso,struct nxk_proceso_mensaje *salida) {
    struct proceso *p=referencia(actor);
    if (!ocupado || !p || p->info.estado!=NXK_PROCESO_EJECUTANDO) return UINT32_MAX;
    int r;
    switch (op) {
        case NXK_CANAL_CREAR: {
            /* La cuota por propietario evita que una aplicación agote la tabla. */
            for (unsigned i=0;i<NXK_CANALES_MAX;++i)
                if (canales[i].dueno==actor) return 0;
            uint32_t id;
            return canal_crear(actor,&id) ? 0 : id;
        }
        case NXK_CANAL_AUTORIZAR:
            if (permiso>1) return UINT32_MAX;
            r=canal_autorizar(actor,canal,argumento,(int)permiso); break;
        case NXK_CANAL_ENVIAR:
            r=canal_enviar(actor,canal,argumento); break;
        case NXK_CANAL_RECIBIR:
            r=canal_recibir(actor,canal,salida); break;
        case NXK_CANAL_CERRAR:
            r=canal_cerrar(actor,canal); break;
        default: return UINT32_MAX;
    }
    /* -2 se reserva en el ABI para las rutas que no ofrecen el servicio. */
    return r==-2 ? 1u : (uint32_t)r;
}
__attribute__((minsize)) static int limitar_destinos(struct proceso *p,const uint32_t *destinos,uint32_t cantidad) {
    if (cantidad>NXK_PROCESO_DESTINOS_MAX || (!destinos && cantidad) || !politica_destinos_valida(p)) return -1;
    uint32_t nuevos[NXK_PROCESO_DESTINOS_MAX]={0};
    for (unsigned i=0;i<cantidad;++i) {
        nuevos[i]=destinos[i];
        if (!destino_valido(nuevos[i])) return -1;
        for (unsigned j=0;j<i;++j) if (nuevos[i]==nuevos[j]) return -1;
    }
    if (p->info.destinos_restringidos)
        for (unsigned i=0;i<cantidad;++i) if (!destino_incluido(p,nuevos[i])) return -5;
    memcpy(p->destinos,nuevos,sizeof(nuevos));
    p->info.destinos_restringidos=1; p->info.destinos_permitidos=cantidad;
    return 0;
}
int nxk_proceso_limitar_destinos(uint32_t id,const uint32_t *destinos,uint32_t cantidad) {
    if (!id || cantidad>NXK_PROCESO_DESTINOS_MAX || (!destinos && cantidad)) return -1;
    if (ocupado || !contexto_kernel()) return -3;
    struct proceso *p=referencia(id); if (!p) return -1;
    if (terminal(p) || p->info.estado==NXK_PROCESO_EJECUTANDO) return -2;
    return limitar_destinos(p,destinos,cantidad);
}
int nxk_proceso_limitar_destinos_actual(uint32_t id,const uint32_t *destinos,uint32_t cantidad) {
    struct proceso *p=referencia(id);
    if (!ocupado || !p || p->info.estado!=NXK_PROCESO_EJECUTANDO) return -1;
    return limitar_destinos(p,destinos,cantidad);
}
/* Igual al contrato de nombres del RAMFS: comparaciones exactas, no rutas,
 * comodines ni equivalencias dependientes del volumen montado. */
__attribute__((minsize)) static int nombre_archivo_valido(const char *nombre) {
    if (!nombre || !*nombre) return 0;
    for (unsigned i=0;i<24;++i) {
        unsigned char c=nombre[i];
        if (!c) return 1;
        if (!((c>='a' && c<='z') || (c>='0' && c<='9') || c=='_' || c=='-' || c=='.')) return 0;
    }
    return 0;
}
__attribute__((minsize)) static int politica_archivos_valida(const struct proceso *p) {
    if (p->info.archivos_restringidos>1 || p->info.archivos_permitidos>NXK_PROCESO_ARCHIVOS_MAX ||
        (!p->info.archivos_restringidos && p->info.archivos_permitidos)) return 0;
    for (unsigned i=0;i<p->info.archivos_permitidos;++i) {
        if (!nombre_archivo_valido(p->archivos[i])) return 0;
        for (unsigned j=0;j<i;++j) if (nxk_equal(p->archivos[i],p->archivos[j])) return 0;
    }
    return 1;
}
__attribute__((minsize)) static int archivo_incluido(const struct proceso *p,const char *nombre) {
    for (unsigned i=0;i<p->info.archivos_permitidos;++i)
        if (nxk_equal(p->archivos[i],nombre)) return 1;
    return 0;
}
int nxk_proceso_archivo_permitido(uint32_t id,const char *nombre) {
    struct proceso *p=referencia(id);
    if (!p || !nombre_archivo_valido(nombre) || !politica_archivos_valida(p)) return -1;
    return !p->info.archivos_restringidos || archivo_incluido(p,nombre);
}
__attribute__((minsize)) static int limitar_archivos(struct proceso *p,const char nombres[][24],uint32_t cantidad) {
    if (cantidad>NXK_PROCESO_ARCHIVOS_MAX || (!nombres && cantidad) || !politica_archivos_valida(p)) return -1;
    /* Validar todas las entradas antes de comprobar la reduccion; ningun
     * error modifica ni siquiera una parte del filtro anterior. */
    for (unsigned i=0;i<cantidad;++i) {
        if (!nombre_archivo_valido(nombres[i])) return -1;
        for (unsigned j=0;j<i;++j) if (nxk_equal(nombres[i],nombres[j])) return -1;
    }
    if (p->info.archivos_restringidos)
        for (unsigned i=0;i<cantidad;++i) if (!archivo_incluido(p,nombres[i])) return -5;
    char nuevos[NXK_PROCESO_ARCHIVOS_MAX][24]={{0}};
    for (unsigned i=0;i<cantidad;++i)
        for (unsigned j=0;nombres[i][j];++j) nuevos[i][j]=nombres[i][j];
    memcpy(p->archivos,nuevos,sizeof(nuevos));
    p->info.archivos_restringidos=1; p->info.archivos_permitidos=cantidad;
    return 0;
}
int nxk_proceso_limitar_archivos(uint32_t id,const char nombres[][24],uint32_t cantidad) {
    if (!id || cantidad>NXK_PROCESO_ARCHIVOS_MAX || (!nombres && cantidad)) return -1;
    if (ocupado || !contexto_kernel()) return -3;
    struct proceso *p=referencia(id); if (!p) return -1;
    if (terminal(p) || p->info.estado==NXK_PROCESO_EJECUTANDO) return -2;
    return limitar_archivos(p,nombres,cantidad);
}
int nxk_proceso_limitar_archivos_actual(uint32_t id,const char nombres[][24],uint32_t cantidad) {
    struct proceso *p=referencia(id);
    if (!ocupado || !p || p->info.estado!=NXK_PROCESO_EJECUTANDO) return -1;
    return limitar_archivos(p,nombres,cantidad);
}
int nxk_procesos_resumen(struct nxk_procesos_resumen *salida) {
    if (!salida) return -1;
    if (ocupado || !contexto_kernel()) return -3;
    struct nxk_procesos_resumen r={0};
    for (unsigned i=0;i<NXK_ESPACIOS_MAX;++i) {
        const struct proceso *p=&procesos[i]; struct nxk_espacio_info espacio;
        /* Consultar el respaldo sin las funciones que retiran PCB o resuelven
         * plazos. La lectura no cambia el comportamiento del planificador. */
        if (!p->info.estado || nxk_espacio_consultar(p->info.id,&espacio)) {
            ++r.estados[NXK_PROCESO_LIBRE]; continue;
        }
        if (p->info.estado>=NXK_PROCESO_ESTADOS || (p->info.id&255u)!=i+1u ||
            p->info.mensajes>NXK_PROCESO_BUZON_MAX || p->fin_pendiente>1u ||
            (p->info.permisos&~NXK_PERMISOS_TODOS) || !politica_archivos_valida(p) ||
            !politica_destinos_valida(p)) return -2;
        ++r.registrados; ++r.estados[p->info.estado];
        if (terminal(p)) ++r.finalizados; else ++r.pendientes;
        r.mensajes+=p->info.mensajes; r.referencias_fin+=p->fin_pendiente;
    }
    *salida=r; return 0;
}
static void limpiar_espera(struct proceso *p) {
    p->buffer_mensaje=0; p->recepcion_pendiente=0; p->info.despertar=0;
    p->envio_pendiente=p->fin_pendiente=p->valor_pendiente=p->buffer_fin=0;
    p->info.esperando=0;
    p->cantidad_lectura=0;
    nxk_volumen_lectura_olvidar(p->info.id);
}
static void retirar_mensaje(struct proceso *p) {
    memset(&p->buzon[p->primero],0,sizeof(p->buzon[0]));
    p->primero=(p->primero+1)%NXK_PROCESO_BUZON_MAX;
    --p->info.mensajes; incrementar(&p->info.recibidos);
}
static int enviar(struct proceso *destino,uint32_t origen,uint32_t valor) {
    if (!destino) return -1;
    if (terminal(destino)) return -3;
    if (destino->info.mensajes==NXK_PROCESO_BUZON_MAX) return -2;
    unsigned i=(destino->primero+destino->info.mensajes)%NXK_PROCESO_BUZON_MAX;
    destino->buzon[i]=(struct nxk_proceso_mensaje){origen,valor};
    ++destino->info.mensajes;
    if (destino->info.estado==NXK_PROCESO_ESPERANDO_MENSAJE)
        destino->info.estado=NXK_PROCESO_LISTO;
    return 0;
}
int nxk_proceso_enviar(uint32_t destino,uint32_t valor) {
    if (ocupado || !contexto_kernel()) return -3;
    return enviar(buscar(destino),0,valor);
}
int nxk_proceso_enviar_desde(uint32_t origen,uint32_t destino,uint32_t valor) {
    struct proceso *p=buscar(origen);
    if (!ocupado || !p || p->info.estado!=NXK_PROCESO_EJECUTANDO) return -1;
    int permiso=permiso_envio(p,destino); if (permiso) return permiso;
    int r=enviar(buscar(destino),origen,valor);
    if (!r) incrementar(&p->info.enviados);
    return r;
}
int nxk_proceso_recibir_actual(uint32_t id,struct nxk_proceso_mensaje *salida) {
    struct proceso *p=buscar(id);
    if (!ocupado || !p || !salida || p->info.estado!=NXK_PROCESO_EJECUTANDO) return -1;
    if (!p->info.mensajes) return -2;
    *salida=p->buzon[p->primero]; retirar_mensaje(p); return 0;
}
int nxk_proceso_preparar_espera(uint32_t id,uint32_t buffer_virtual) {
    struct proceso *p=buscar(id);
    if (!ocupado || !p || p->info.estado!=NXK_PROCESO_EJECUTANDO ||
        p->recepcion_pendiente || p->envio_pendiente || p->fin_pendiente ||
        nxk_espacio_validar_rango(id,buffer_virtual,sizeof(struct nxk_proceso_mensaje),1))
        return -1;
    p->buffer_mensaje=buffer_virtual; p->recepcion_pendiente=1; return 0;
}
/* Solo las esperas todavia bloqueantes forman aristas. Una fecha vencida,
 * destino terminal o cola con espacio ya permite avanzar y no forma un ciclo.
 * Los receptores de cualquier remitente no tienen dependencia de un ID. */
static struct proceso *dependencia(struct proceso *p,uint32_t ahora) {
    if ((!p->envio_pendiente && !p->fin_pendiente) || terminal(p) ||
        vencido(ahora,p->info.despertar) ||
        (p->envio_pendiente && permiso_envio(p,p->info.esperando))) return 0;
    struct proceso *d=referencia(p->info.esperando);
    if (!d || terminal(d) || (p->envio_pendiente && d->info.mensajes<NXK_PROCESO_BUZON_MAX)) return 0;
    return d;
}
static int forma_ciclo(struct proceso *actual,struct proceso *destino) {
    uint32_t ahora=nxk_reloj_ticks();
    for (unsigned i=0;i<NXK_ESPACIOS_MAX;++i) {
        if (destino==actual) return 1;
        destino=dependencia(destino,ahora);
        if (!destino) return 0;
    }
    /* Cualquier camino restante contiene un ciclo ya existente: no agregar
     * otra dependencia a un conjunto que no puede avanzar por sus miembros. */
    return 1;
}
static int pendiente(const struct proceso *p) {
    return p->recepcion_pendiente || p->envio_pendiente || p->fin_pendiente || p->cantidad_lectura;
}

int nxk_proceso_pedir_lectura(uint32_t id,const char *nombre,uint32_t destino,
                              uint32_t cantidad,uint32_t posicion) {
    struct proceso *p=referencia(id);
    struct nxk_volumen_lectura lectura;
    if (!ocupado || !p || p->info.estado!=NXK_PROCESO_EJECUTANDO || pendiente(p) ||
        !cantidad || cantidad>256 || nxk_volumen_lectura_preparar(nombre,&lectura) ||
        posicion>=lectura.longitud) return -1;
    p->lectura=lectura;
    p->buffer_lectura=destino;
    p->posicion_lectura=posicion;
    unsigned i=0;
    do { p->nombre_lectura[i]=nombre[i]; } while (nombre[i++]);
    p->cantidad_lectura=cantidad;
    return 0;
}

/* Un solo trabajo activo. Tras completarlo, la siguiente eleccion empieza
 * despues de su slot, para que un lector no desplace a otro ya en espera. */
static int avanzar_disco(void) {
    struct proceso *p=referencia(lectura_activa);
    if (!p || p->info.estado!=NXK_PROCESO_ESPERANDO_DISCO) {
        p=0;
        for (unsigned n=0;n<NXK_ESPACIOS_MAX;++n) {
            unsigned i=(cursor_disco+n)%NXK_ESPACIOS_MAX;
            validar_slot(i);
            if (procesos[i].info.estado==NXK_PROCESO_ESPERANDO_DISCO) {
                p=&procesos[i];
                lectura_activa=p->info.id;
                cursor_disco=(i+1)%NXK_ESPACIOS_MAX;
                break;
            }
        }
        if (!p) { lectura_activa=0; return 0; }
    }
    unsigned char datos[256];
    uint32_t id=p->info.id;
    int r=-5;
    if ((p->info.permisos&NXK_PERM_LEER_ARCHIVOS) &&
        nxk_proceso_archivo_permitido(id,p->nombre_lectura)==1) {
        r=nxk_volumen_lectura_paso(id,&p->lectura,p->posicion_lectura,p->cantidad_lectura,datos);
        if (r==NXK_VOLUMEN_LECTURA_PENDIENTE) return 1;
        if (r>0 && nxk_espacio_escribir(id,p->buffer_lectura,datos,(unsigned)r)) r=-1;
    }
    if (r<0) nxk_volumen_lectura_olvidar(id);
    p->contexto[11]=(uint32_t)r;
    p->cantidad_lectura=0;
    p->info.estado=NXK_PROCESO_LISTO;
    lectura_activa=0;
    return 1;
}
static struct nxk_proceso_resultado resultado_de(const struct proceso *p) {
    return (struct nxk_proceso_resultado){p->info.estado,
        p->info.estado==NXK_PROCESO_CANCELADO || p->info.error_motor ? UINT32_MAX : p->info.ultimo.salida};
}
int nxk_proceso_enviar_esperando_actual(uint32_t id,uint32_t destino,uint32_t valor,uint32_t intervalo) {
    struct proceso *p=referencia(id);
    if (!ocupado || !p || p->info.estado!=NXK_PROCESO_EJECUTANDO || pendiente(p) || intervalo>0x7fffffffu) return -1;
    int permiso=permiso_envio(p,destino); if (permiso) return permiso;
    struct proceso *d=referencia(destino);
    int r=enviar(d,id,valor);
    if (!r) { incrementar(&p->info.enviados); return 0; }
    if (r!=-2) return r;
    if (!intervalo) return 1;
    if (forma_ciclo(p,d)) { incrementar(&p->info.ciclos); return -4; }
    p->envio_pendiente=1; p->info.esperando=destino; p->valor_pendiente=valor;
    return 2;
}
int nxk_proceso_esperar_fin_actual(uint32_t id,uint32_t destino,uint32_t buffer_virtual,uint32_t intervalo,struct nxk_proceso_resultado *salida) {
    struct proceso *p=referencia(id),*d=referencia(destino);
    if (!ocupado || !p || !d || !salida || p->info.estado!=NXK_PROCESO_EJECUTANDO || pendiente(p) ||
        intervalo>0x7fffffffu || nxk_espacio_validar_rango(id,buffer_virtual,sizeof(*salida),1)) return -1;
    if (terminal(d)) { *salida=resultado_de(d); return 0; }
    if (!intervalo) return 1;
    if (forma_ciclo(p,d)) { incrementar(&p->info.ciclos); return -4; }
    p->fin_pendiente=1; p->info.esperando=destino; p->buffer_fin=buffer_virtual;
    return 2;
}
int nxk_proceso_retenido(uint32_t id) {
    if (!id) return 0;
    for (unsigned i=0;i<NXK_ESPACIOS_MAX;++i) {
        validar_slot(i); struct proceso *p=&procesos[i];
        /* Conservar tambien la referencia lista tras plazo hasta publicar su
         * retorno. Cancelar o liberar al observador la retira inmediatamente. */
        if (p->info.estado && !terminal(p) && p->fin_pendiente && p->info.esperando==id) return 1;
    }
    return 0;
}
/* El directorio de espacios ya comprobó la generación. No llamar a
 * validar_slot aquí porque vuelve a entrar en nxk_espacio_consultar. */
static struct proceso *pcb_vivo(uint32_t id) {
    unsigned i=(id&255u)-1u;
    if (i>=NXK_ESPACIOS_MAX) return 0;
    struct proceso *p=&procesos[i];
    return p->info.estado && p->info.id==id && !terminal(p) ? p : 0;
}
int nxk_proceso_observa(uint32_t observador,uint32_t destino) {
    struct proceso *p=pcb_vivo(observador);
    return p && p->fin_pendiente && p->info.esperando==destino;
}
int nxk_proceso_pagina_retenida(uint32_t id,uint32_t pagina) {
    return !(pagina&4095u) && referencia(id) && nxk_proceso_pagina_viva_retenida(id,pagina);
}
int nxk_proceso_pagina_viva_retenida(uint32_t id,uint32_t pagina) {
    struct proceso *p=pcb_vivo(id);
    if (!p || (pagina&4095u)) return 0;
    if (p->cantidad_lectura) {
        uint32_t inicio=p->buffer_lectura;
        return pagina==(inicio&~4095u) || pagina==((inicio+p->cantidad_lectura-1)&~4095u);
    }
    uint32_t buffer=p->recepcion_pendiente ? p->buffer_mensaje : p->fin_pendiente ? p->buffer_fin : 0;
    /* Ambos registros tienen ocho bytes. Validacion previa impide overflow;
     * comprobarlo tambien aqui mantiene acotada una consulta de metadatos. */
    return buffer && buffer<=UINT32_MAX-7 &&
        (pagina==(buffer&~4095u) || pagina==((buffer+7)&~4095u));
}
int nxk_proceso_cancelar(uint32_t id) {
    if (ocupado || !contexto_kernel()) return -3;
    struct proceso *p=buscar(id); if (!p) return -1;
    if (p->info.estado!=NXK_PROCESO_LISTO && p->info.estado!=NXK_PROCESO_DORMIDO &&
        p->info.estado!=NXK_PROCESO_ESPERANDO_MENSAJE && p->info.estado!=NXK_PROCESO_ESPERANDO_ENVIO &&
        p->info.estado!=NXK_PROCESO_ESPERANDO_FIN && p->info.estado!=NXK_PROCESO_ESPERANDO_DISCO) return -2;
    limpiar_espera(p); memset(p->buzon,0,sizeof(p->buzon)); p->primero=0; p->info.mensajes=0;
    p->info.estado=NXK_PROCESO_CANCELADO;
    memset(&p->info.ultimo,0,sizeof(p->info.ultimo)); p->info.ultimo.salida=UINT32_MAX;
    return 0;
}
static int ejecutar_uno(struct proceso *p) {
    if (p->info.estado!=NXK_PROCESO_LISTO) return -2;
    if (p->envio_pendiente || p->fin_pendiente) {
        int permiso=p->envio_pendiente ? permiso_envio(p,p->info.esperando) : 0;
        struct proceso *d=permiso ? 0 : referencia(p->info.esperando); int r;
        /* Una revocacion posterior al bloqueo anula el envio antes de mirar
         * hueco/plazo/destino. No encolar ni contar un mensaje ya prohibido. */
        if (permiso) r=permiso;
        else if (!d) r=-1;
        else if (p->envio_pendiente) {
            r=enviar(d,p->info.id,p->valor_pendiente);
            if (!r) incrementar(&p->info.enviados);
        } else if (terminal(d)) {
            struct nxk_proceso_resultado resultado=resultado_de(d);
            r=nxk_espacio_escribir(p->info.id,p->buffer_fin,&resultado,sizeof(resultado));
            if (r) {
                limpiar_espera(p); p->info.error_motor=(uint32_t)(-r);
                p->info.estado=NXK_PROCESO_FALLIDO; return r;
            }
        } else r=-2;
        if (r==-2) {
            if (!vencido(nxk_reloj_ticks(),p->info.despertar)) {
                /* Otro emisor puede ocupar el hueco entre despertar y turno.
                 * Revalidar el grafo antes de dormir otra vez: ese relleno
                 * tambien puede cerrar un ciclo que antes tenia un hueco. */
                if (forma_ciclo(p,d)) { r=-4; incrementar(&p->info.ciclos); }
                else {
                    p->info.estado=p->envio_pendiente ? NXK_PROCESO_ESPERANDO_ENVIO : NXK_PROCESO_ESPERANDO_FIN;
                    return 0;
                }
            } else { r=1; incrementar(&p->info.plazos); }
        }
        p->contexto[11]=(uint32_t)r; limpiar_espera(p);
    }
    if (p->recepcion_pendiente) {
        if (p->info.mensajes) {
            /* CR3 kernel: validar y copiar antes de consumir. El motor nunca
             * recibe un buffer kernel ni una traduccion virtual prestada. */
            int r=nxk_espacio_escribir(p->info.id,p->buffer_mensaje,&p->buzon[p->primero],sizeof(p->buzon[0]));
            if (r) {
                limpiar_espera(p); p->info.error_motor=(uint32_t)(-r);
                p->info.estado=NXK_PROCESO_FALLIDO; return r;
            }
            retirar_mensaje(p); p->contexto[11]=0;
        } else { p->contexto[11]=1; incrementar(&p->info.plazos); }
        limpiar_espera(p);
    }
    p->info.estado=NXK_PROCESO_EJECUTANDO; p->info.despertar=0; incrementar(&p->info.turnos);
    uint32_t cedido=0,despertar=0; struct nxk_usuario_resultado resultado;
    int r=nxk_usuario_reanudar_espacio(p->info.id,p->contexto,&resultado,&cedido,&despertar);
    if (r) {
        limpiar_espera(p); p->info.error_motor=(uint32_t)(-r);
        p->info.estado=NXK_PROCESO_FALLIDO; return r;
    }
    p->info.ultimo=resultado;
    if (resultado.fallo) { limpiar_espera(p); p->info.estado=NXK_PROCESO_FALLIDO; }
    else if (cedido==NXK_USUARIO_MENSAJE) {
        p->info.estado=NXK_PROCESO_ESPERANDO_MENSAJE; p->info.despertar=despertar;
        incrementar(&p->info.esperas_mensaje);
    }
    else if (cedido==NXK_USUARIO_DORMIR) {
        p->info.estado=NXK_PROCESO_DORMIDO; p->info.despertar=despertar;
        incrementar(&p->info.dormidas);
    }
    else if (cedido==NXK_USUARIO_ENVIO) {
        p->info.estado=NXK_PROCESO_ESPERANDO_ENVIO; p->info.despertar=despertar;
        incrementar(&p->info.esperas_envio);
    }
    else if (cedido==NXK_USUARIO_FIN) {
        p->info.estado=NXK_PROCESO_ESPERANDO_FIN; p->info.despertar=despertar;
        incrementar(&p->info.esperas_fin);
    }
    else if (cedido==NXK_USUARIO_DISCO) p->info.estado=NXK_PROCESO_ESPERANDO_DISCO;
    else if (cedido) {
        p->info.estado=NXK_PROCESO_LISTO;
        if (cedido==NXK_USUARIO_QUANTUM) incrementar(&p->info.preempciones);
        else incrementar(&p->info.cesiones);
    }
    else { limpiar_espera(p); p->info.estado=NXK_PROCESO_TERMINADO; }
    /* El contexto kernel ya esta restaurado. Intercalar un paso de NXFS
     * antes de elegir el siguiente proceso. */
    if (!avanzar_disco()) nxk_volumen_tarea_paso();
    return 0;
}
int nxk_proceso_paso(uint32_t id) {
    if (ocupado || !contexto_kernel()) return -3;
    struct proceso *p=buscar(id); if (!p) return -1;
    if (p->info.estado!=NXK_PROCESO_LISTO) return -2;
    ocupado=1; int r=ejecutar_uno(p); ocupado=0; return r;
}
int nxk_procesos_ejecutar(uint32_t presupuesto) {
    if (!presupuesto || presupuesto>1024) return -1;
    if (ocupado || !contexto_kernel()) return -3;
    ocupado=1; uint32_t usados=0; int r=0;
    for (;;) {
        unsigned elegida=NXK_ESPACIOS_MAX,esperando=0,disco=0;
        for (unsigned n=0;n<NXK_ESPACIOS_MAX;++n) {
            unsigned i=(cursor+n)%NXK_ESPACIOS_MAX; depurar(i);
            if (procesos[i].info.estado==NXK_PROCESO_DORMIDO ||
                procesos[i].info.estado==NXK_PROCESO_ESPERANDO_MENSAJE ||
                procesos[i].info.estado==NXK_PROCESO_ESPERANDO_ENVIO ||
                procesos[i].info.estado==NXK_PROCESO_ESPERANDO_FIN) ++esperando;
            if (procesos[i].info.estado==NXK_PROCESO_LISTO) { elegida=i; break; }
            if (procesos[i].info.estado==NXK_PROCESO_ESPERANDO_DISCO) disco=1;
        }
        if (elegida==NXK_ESPACIOS_MAX) {
            if (!disco) { r=esperando ? 2 : 0; break; }
            if (usados==presupuesto) { r=1; break; }
            if (!avanzar_disco()) break;
            ++usados;
            continue;
        }
        if (usados==presupuesto) { r=1; break; }
        cursor=(elegida+1)%NXK_ESPACIOS_MAX; ++usados;
        r=ejecutar_uno(&procesos[elegida]); if (r) break;
    }
    ocupado=0; return r;
}
int nxk_proceso_liberar(uint32_t id) {
    if (ocupado || !contexto_kernel()) return -3;
    struct proceso *p=buscar(id); if (!p) return -1;
    if (p->info.estado==NXK_PROCESO_EJECUTANDO) return -2;
    if (nxk_proceso_retenido(id)) return -5;
    int r=nxk_espacio_destruir(id); if (r) return r;
    nxk_volumen_lectura_olvidar(id);
    memset(p,0,sizeof(*p)); return 0;
}
/* Dos programas conservan EBX y ESP durante dos cesiones. Tras la primera
 * cesion verifican EAX=0; la segunda conserva un valor apilado por cada uno. */
int nxk_procesos_demo(void) {
    if (ocupado || !contexto_kernel()) return -3;
    /* La demo no puede avanzar procesos ajenos mediante el ejecutor global. */
    for (unsigned i=0;i<NXK_ESPACIOS_MAX;++i) {
        depurar(i); if (procesos[i].info.estado) return -2;
    }
    unsigned char codigo[]={0xbb,0x10,0x11,0x11,0x11,0xb8,9,0,0,0,0xcd,0x81,
        0x85,0xc0,0x74,2,0x0f,0x0b,0x43,0x53,0xb8,9,0,0,0,0xcd,0x81,
        0x5b,0x43,0x89,0xd8,0xcd,0x80};
    uint32_t ids[2]={0}, libres=nxk_paginas_libres(), guardas=nxk_paginacion_guardas();
    int fallo=0;
    if (nxk_proceso_crear(codigo,sizeof(codigo),&ids[0])) fallo=1;
    codigo[1]=0x20; codigo[2]=codigo[3]=codigo[4]=0x22;
    if (!fallo && nxk_proceso_crear(codigo,sizeof(codigo),&ids[1])) fallo=2;
    for (unsigned etapa=0;!fallo && etapa<3;++etapa) {
        int esperado=etapa<2 ? 1 : 0;
        if (nxk_procesos_ejecutar(2)!=esperado) { fallo=3; break; }
        for (unsigned i=0;i<2;++i) {
            struct nxk_proceso_info info;
            if (nxk_proceso_consultar(ids[i],&info) || info.turnos!=etapa+1 ||
                info.cesiones!=(etapa<2 ? etapa+1 : 2) ||
                info.estado!=(etapa<2 ? NXK_PROCESO_LISTO : NXK_PROCESO_TERMINADO) ||
                (etapa==2 && (info.ultimo.fallo || info.ultimo.salida!=(i ? 0x22222222u : 0x11111112u)))) { fallo=4; break; }
        }
    }
    for (unsigned i=0;i<2;++i) if (ids[i] && nxk_proceso_liberar(ids[i])) fallo=5;
    if (nxk_paginas_libres()!=libres || nxk_paginacion_guardas()!=guardas) fallo=6;
    return fallo ? -fallo : 0;
}
int nxk_canales_probar(void) {
    if (ocupado || !contexto_kernel()) return -3;
    for (unsigned i=0;i<NXK_ESPACIOS_MAX;++i) {
        validar_slot(i);
        if (procesos[i].info.estado) return -2;
    }
    static const unsigned char codigo[]={0x31,0xc0,0xcd,0x80};
    uint32_t dueno,emisor,otro,canal,canal_nuevo,viejo;
    uint32_t libres=nxk_paginas_libres();
    struct nxk_proceso_mensaje m={123,456};
    if (nxk_proceso_crear(codigo,sizeof(codigo),&dueno) ||
        nxk_proceso_crear(codigo,sizeof(codigo),&emisor) ||
        nxk_proceso_crear(codigo,sizeof(codigo),&otro) ||
        nxk_canal_crear(dueno,&canal)) return 1;
    if (nxk_canal_recibir(dueno,canal,&m)!=-2 || m.origen!=123 || m.valor!=456 ||
        nxk_canal_autorizar(otro,canal,emisor,1)!=-5 ||
        nxk_canal_cerrar(otro,canal)!=-5 || nxk_canal_enviar(emisor,canal,7)!=-5 ||
        nxk_canal_autorizar(dueno,canal,emisor,1)) return 2;
    for (unsigned i=0;i<NXK_CANAL_COLA_MAX;++i)
        if (nxk_canal_enviar(emisor,canal,i)) return 3;
    if (nxk_canal_enviar(emisor,canal,99)!=-2 ||
        nxk_canal_recibir(otro,canal,&m)!=-5 || m.origen!=123 || m.valor!=456 ||
        nxk_canal_recibir(dueno,canal,&m) || m.valor || m.origen!=emisor ||
        nxk_canal_enviar(emisor,canal,NXK_CANAL_COLA_MAX) ||
        nxk_canal_autorizar(dueno,canal,emisor,0) ||
        nxk_canal_enviar(emisor,canal,99)!=-5) return 4;
    for (unsigned i=1;i<=NXK_CANAL_COLA_MAX;++i)
        if (nxk_canal_recibir(dueno,canal,&m) || m.origen!=emisor || m.valor!=i) return 5;
    if (nxk_canal_autorizar(dueno,canal,emisor,1) ||
        nxk_proceso_limitar_destinos(emisor,&otro,1) ||
        nxk_canal_enviar(emisor,canal,99)!=-5 ||
        nxk_canal_autorizar(dueno,canal,otro,1) ||
        nxk_proceso_restringir(otro,0) || nxk_canal_enviar(otro,canal,99)!=-5) return 6;
    viejo=emisor;
    if (nxk_proceso_liberar(emisor) ||
        nxk_proceso_crear(codigo,sizeof(codigo),&emisor) ||
        emisor==viejo || (emisor&255u)!=(viejo&255u) ||
        nxk_canal_enviar(emisor,canal,99)!=-5 ||
        nxk_canal_autorizar(dueno,canal,emisor,1) ||
        nxk_canal_autorizar(dueno,canal,viejo,0) ||
        nxk_canal_enviar(emisor,canal,99)) return 7;
    if (nxk_proceso_cancelar(dueno) || nxk_canal_recibir(dueno,canal,&m)!=-1 ||
        nxk_canal_crear(emisor,&canal_nuevo) || canal_nuevo==canal ||
        nxk_canal_cerrar(emisor,canal)!=-1 ||
        nxk_canal_recibir(emisor,canal_nuevo,&m)!=-2 ||
        nxk_canal_cerrar(emisor,canal_nuevo)) return 8;
    uint32_t ids[NXK_CANALES_MAX],salida=123;
    for (unsigned i=0;i<NXK_CANALES_MAX;++i)
        if (nxk_canal_crear(emisor,&ids[i])) return 9;
    if (nxk_canal_crear(emisor,&salida)!=-2 || salida!=123 ||
        nxk_proceso_liberar(emisor) || nxk_proceso_liberar(dueno) ||
        nxk_canal_crear(otro,&canal_nuevo) ||
        nxk_canal_cerrar(otro,canal_nuevo) || nxk_proceso_liberar(otro) ||
        nxk_paginas_libres()!=libres) return 10;
    return 0;
}
#ifdef NXK_TEST
__attribute__((minsize)) static int intacto(const struct nxk_proceso_info *p) {
    for (unsigned i=0;i<sizeof(*p);++i) if (((const unsigned char *)p)[i]!=0xa5) return 0;
    return 1;
}
/* Metadatos sinteticos acotados: verificar ambas paginas de un buffer8 sin
 * agrandar la app embebida. Restaurar el PCB antes de las pruebas anteriores. */
__attribute__((minsize)) static int probar_buffers(uint32_t id) {
    struct proceso *p=referencia(id);
    uint32_t a=0,b=0; int fallo=0;
    if (nxk_espacio_reservar_pagina(id,&a) || nxk_espacio_reservar_pagina(id,&b)) return 1;
    for (unsigned fin=0;fin<2;++fin) {
        p->recepcion_pendiente=!fin; p->fin_pendiente=fin;
        p->buffer_mensaje=p->buffer_fin=a+4093;
        if (nxk_espacio_liberar_pagina(id,a)!=-5 || nxk_espacio_liberar_pagina(id,b)!=-5) fallo=1;
        p->buffer_mensaje=p->buffer_fin=b+8;
        if (nxk_espacio_liberar_paginas(id,a,2)!=-5 ||
            nxk_espacio_validar_rango(id,a,8192,1)) fallo=1;
    }
    if (nxk_proceso_cancelar(id) || nxk_espacio_liberar_pagina(id,a) ||
        nxk_espacio_liberar_pagina(id,b)) fallo=1;
    p->info.estado=NXK_PROCESO_LISTO; p->info.ultimo.salida=0;
    if (nxk_espacio_reservar_region(id,8192,&a)) return 1;
    p->recepcion_pendiente=1;
    p->buffer_mensaje=a+4090;
    uint32_t longitud=0;
    if (nxk_espacio_redimensionar_region(id,a,4096)!=-5 ||
        nxk_espacio_redimensionar_region(id,a,4090)!=-5 ||
        nxk_espacio_tamano_region(id,a,&longitud) || longitud!=8192) fallo=1;
    p->recepcion_pendiente=0;
    if (nxk_espacio_redimensionar_region(id,a,4090) ||
        nxk_espacio_validar_rango(id,a+4089,2,0)!=-2 ||
        nxk_espacio_validar_rango(id,a+4089,1,0) ||
        nxk_espacio_redimensionar_region(id,a,0)) fallo=1;
    return fallo;
}
/* La lista es metadato de esta generacion: rechazos conservan el filtro y
 * cancelar no puede recuperar nombres ya retirados. No toca archivos reales. */
__attribute__((minsize)) static int probar_archivos(uint32_t id) {
    static const char nombres[4][24]={"a","b","c","d"};
    char peticion[4][24]; struct nxk_proceso_info info;
    if (nxk_proceso_archivo_permitido(id,"x")!=1 || nxk_proceso_archivo_permitido(id,0)!=-1 ||
        nxk_proceso_archivo_permitido(0,"a")!=-1 ||
        nxk_proceso_limitar_archivos(id,nombres,5)!=-1 || nxk_proceso_limitar_archivos(id,0,1)!=-1 ||
        nxk_proceso_limitar_archivos_actual(id,nombres,1)!=-1) return 1;
    memcpy(peticion,nombres,sizeof(peticion)); peticion[0][0]='A';
    if (nxk_proceso_limitar_archivos(id,peticion,4)!=-1 || nxk_proceso_archivo_permitido(id,"x")!=1 ||
        nxk_proceso_limitar_archivos(id,nombres,4) || nxk_proceso_archivo_permitido(id,"x") ||
        nxk_proceso_consultar(id,&info) || info.archivos_restringidos!=1 || info.archivos_permitidos!=4) return 2;
    for (unsigned i=0;i<4;++i) memcpy(peticion[i],nombres[3-i],24);
    if (nxk_proceso_limitar_archivos(id,peticion,4)) return 3;
    memcpy(peticion[1],peticion[0],24);
    if (nxk_proceso_limitar_archivos(id,peticion,4)!=-1 || nxk_proceso_archivo_permitido(id,"b")!=1) return 4;
    memset(peticion[0],'a',24);
    if (nxk_proceso_limitar_archivos(id,peticion,1)!=-1 ||
        nxk_proceso_limitar_archivos(id,nombres+2,2) || nxk_proceso_archivo_permitido(id,"a") ||
        nxk_proceso_archivo_permitido(id,"c")!=1 || nxk_proceso_limitar_archivos(id,nombres,4)!=-5 ||
        nxk_proceso_consultar(id,&info) || info.archivos_permitidos!=2 ||
        nxk_proceso_limitar_archivos(id,0,0) || nxk_proceso_archivo_permitido(id,"c") ||
        nxk_proceso_limitar_archivos(id,nombres,1)!=-5 || nxk_proceso_cancelar(id) ||
        nxk_proceso_archivo_permitido(id,"a") || nxk_proceso_limitar_archivos(id,0,0)!=-2) return 5;
    struct proceso *p=referencia(id); p->info.estado=NXK_PROCESO_LISTO; p->info.ultimo.salida=0;
    return 0;
}
/* Politica saliente atomica: IDs completos, consultas sin plazos y revocacion
 * de una arista SEND llena. Los PCB sinteticos se restauran antes de continuar. */
__attribute__((minsize)) static int probar_destinos(uint32_t id,uint32_t otro) {
    uint32_t lista[4]={id,otro,0xffffff03u,0xfffffe04u},peticion[4];
    struct nxk_proceso_info info;
    if (nxk_proceso_destino_permitido(id,otro)!=1 ||
        nxk_proceso_destino_permitido(id,0)!=-1 || nxk_proceso_destino_permitido(0,otro)!=-1 ||
        nxk_proceso_limitar_destinos(id,lista,5)!=-1 || nxk_proceso_limitar_destinos(id,0,1)!=-1 ||
        nxk_proceso_limitar_destinos_actual(id,lista,1)!=-1) return 1;
    const uint32_t invalidos[]={0,1,0x100,0x105,UINT32_MAX};
    for (unsigned i=0;i<sizeof(invalidos)/sizeof(invalidos[0]);++i)
        if (nxk_proceso_limitar_destinos(id,&invalidos[i],1)!=-1 ||
            nxk_proceso_destino_permitido(id,otro)!=1) return 2;
    if (nxk_proceso_limitar_destinos(id,lista,4) ||
        nxk_proceso_consultar(id,&info) || info.destinos_restringidos!=1 || info.destinos_permitidos!=4 ||
        nxk_proceso_destino_permitido(id,lista[2])!=1 ||
        nxk_proceso_destino_permitido(id,lista[2]-0x100)!=0) return 3;
    for (unsigned i=0;i<4;++i) peticion[i]=lista[3-i];
    if (nxk_proceso_limitar_destinos(id,peticion,4)) return 4;
    peticion[1]=peticion[0];
    if (nxk_proceso_limitar_destinos(id,peticion,4)!=-1 ||
        nxk_proceso_limitar_destinos(id,lista,2) ||
        nxk_proceso_limitar_destinos(id,lista,4)!=-5 ||
        nxk_proceso_destino_permitido(id,lista[2])!=0 ||
        nxk_proceso_destino_permitido(id,otro)!=1) return 5;
    struct proceso *p=referencia(id),*d=referencia(otro);
    p->envio_pendiente=1; p->info.esperando=otro;
    p->info.estado=NXK_PROCESO_ESPERANDO_ENVIO;
    p->info.despertar=nxk_reloj_ticks()+0x7fffffffu;
    d->info.mensajes=NXK_PROCESO_BUZON_MAX;
    int fallo=dependencia(p,nxk_reloj_ticks())!=d ||
        nxk_proceso_limitar_destinos(id,0,0) || dependencia(p,nxk_reloj_ticks())!=0;
    depurar((id&255u)-1u);
    fallo|=p->info.estado!=NXK_PROCESO_LISTO || permiso_envio(p,otro)!=-5;
    limpiar_espera(p); p->info.estado=NXK_PROCESO_LISTO; d->info.mensajes=0;
    if (fallo || nxk_proceso_limitar_destinos(id,lista,1)!=-5 ||
        nxk_proceso_cancelar(id) || nxk_proceso_destino_permitido(id,otro)!=0 ||
        nxk_proceso_limitar_destinos(id,0,0)!=-2) return 6;
    p->info.estado=NXK_PROCESO_LISTO; p->info.ultimo.salida=0;
    return 0;
}
/* Preferir tamano en pruebas de arranque; no modifica la politica del motor. */
__attribute__((minsize)) int nxk_procesos_probar(void) {
    if (!contexto_kernel()) return 1;
    if (!vencido(3,0xfffffffeu) || vencido(0xfffffffdu,3) || !vencido(0,0) ||
        vencido(0xffffffffu,0) || !vencido(7,7)) return 13;
    uint32_t libres=nxk_paginas_libres(), ids[4]={0}, salida=0xdeadbeef;
    struct nxk_proceso_info info; memset(&info,0xa5,sizeof(info));
    if (nxk_proceso_crear(0,1,&salida)!=-1 || nxk_proceso_crear("x",0,&salida)!=-1 ||
        nxk_proceso_crear("x",4097,&salida)!=-1 || nxk_proceso_crear("x",1,0)!=-1 ||
        nxk_proceso_consultar(0,&info)!=-1 || !intacto(&info) || salida!=0xdeadbeef ||
        nxk_proceso_enumerar(4,&info)!=-1 || nxk_procesos_ejecutar(0)!=-1 ||
        nxk_procesos_ejecutar(1025)!=-1) return 2;
    static const unsigned char salir[]={0xb8,42,0,0,0,0xcd,0x80};
    for (unsigned i=0;i<4;++i) if (nxk_proceso_crear(salir,sizeof(salir),&ids[i])) return 3;
    if (nxk_paginas_libres()!=libres-4*nxk_espacio_paginas_base() || nxk_proceso_crear(salir,sizeof(salir),&salida)!=-2 || salida!=0xdeadbeef) return 4;
    for (unsigned i=0;i<4;++i) if (!nxk_proceso_gestionado(ids[i]) ||
        nxk_proceso_enumerar(i,&info) || info.id!=ids[i] || info.estado!=NXK_PROCESO_LISTO ||
        info.permisos!=NXK_PERMISOS_TODOS) return 5;
    if (probar_buffers(ids[0])) return 24;
    if (probar_archivos(ids[0])) return 25;
    if (probar_destinos(ids[0],ids[1])) return 26;
    /* Quitar permisos no permite recuperarlos, ni siquiera desde la consola.
     * Cero es una mascara valida; no impide terminar por INT80. */
    uint32_t permisos=0xdeadbeefu;
    if (nxk_proceso_permisos(0,&permisos)!=-1 || permisos!=0xdeadbeefu ||
        nxk_proceso_permisos(ids[0],0)!=-1 ||
        nxk_proceso_restringir_actual(ids[0],3)!=-1 ||
        nxk_proceso_restringir(ids[0],16)!=-1 ||
        nxk_proceso_permisos(ids[0],&permisos) || permisos!=NXK_PERMISOS_TODOS ||
        nxk_proceso_restringir(ids[0],3) || nxk_proceso_restringir(ids[0],3) ||
        nxk_proceso_restringir(ids[0],15)!=-5 ||
        nxk_proceso_permisos(ids[0],&permisos) || permisos!=3 ||
        nxk_proceso_restringir(ids[0],0) ||
        nxk_proceso_permisos(ids[0],&permisos) || permisos) return 22;
    struct nxk_procesos_resumen resumen;
    if (nxk_procesos_resumen(0)!=-1 || nxk_procesos_resumen(&resumen) ||
        resumen.registrados!=4 || resumen.pendientes!=4 || resumen.finalizados ||
        resumen.estados[NXK_PROCESO_LISTO]!=4 || resumen.estados[NXK_PROCESO_LIBRE] ||
        resumen.mensajes || resumen.referencias_fin) return 19;
    /* La consulta rechazada no debe publicar un acumulado parcial. Restaurar
     * siempre el metadato sintetico antes de salir de la prueba. */
    memset(&resumen,0xa5,sizeof(resumen)); procesos[0].info.mensajes=5;
    int rechazo=nxk_procesos_resumen(&resumen); procesos[0].info.mensajes=0;
    if (rechazo!=-2) return 20;
    for (unsigned i=0;i<sizeof(resumen);++i)
        if (((const unsigned char *)&resumen)[i]!=0xa5) return 21;
    if (nxk_procesos_ejecutar(8)) return 6;
    for (unsigned i=0;i<4;++i) {
        if (nxk_proceso_consultar(ids[i],&info) || info.estado!=NXK_PROCESO_TERMINADO ||
            info.turnos!=1 || info.cesiones || info.ultimo.fallo || info.ultimo.salida!=42 || nxk_proceso_paso(ids[i])!=-2 ||
            nxk_proceso_liberar(ids[i])) return 7;
    }
    memset(&info,0xa5,sizeof(info));
    if (nxk_proceso_consultar(ids[0],&info)!=-1 || nxk_proceso_gestionado(ids[0]) ||
        nxk_proceso_enumerar(0,&info)!=-2 || !intacto(&info)) return 8;
    /* Liberacion por API de espacio: no conservar PCB ni usar su ID viejo. */
    uint32_t viejo=ids[0];
    if (nxk_proceso_archivo_permitido(viejo,"a")!=-1 ||
        nxk_proceso_destino_permitido(viejo,0x101)!=-1 ||
        nxk_proceso_crear(salir,sizeof(salir),&ids[0]) || ids[0]==viejo ||
        nxk_proceso_archivo_permitido(ids[0],"a")!=1 ||
        nxk_proceso_destino_permitido(ids[0],viejo)!=1 ||
        nxk_espacio_destruir(ids[0]) || nxk_proceso_gestionado(ids[0]) ||
        nxk_proceso_enumerar(0,&info)!=-2 || nxk_proceso_liberar(ids[0])!=-1) return 9;
    static const unsigned char malo[]={0x0f,0x0b};
    if (nxk_proceso_crear(malo,sizeof(malo),&ids[0]) || nxk_proceso_crear(salir,sizeof(salir),&ids[1]) ||
        nxk_procesos_ejecutar(8) || nxk_proceso_consultar(ids[0],&info) ||
        info.estado!=NXK_PROCESO_FALLIDO || !info.ultimo.fallo || info.ultimo.vector!=6 ||
        nxk_proceso_consultar(ids[1],&info) || info.estado!=NXK_PROCESO_TERMINADO ||
        info.ultimo.salida!=42 || nxk_proceso_enviar(ids[0],1)!=-3 ||
        nxk_proceso_enviar(ids[1],1)!=-3 || nxk_proceso_cancelar(ids[0])!=-2 ||
        nxk_proceso_cancelar(ids[1])!=-2 ||
        nxk_proceso_liberar(ids[0]) || nxk_proceso_liberar(ids[1])) return 10;
    /* El envio kernel no inventa identidad de usuario. Cola llena y API
     * interna fuera de un turno conservan el contenido y la salida. */
    if (nxk_proceso_crear(salir,sizeof(salir),&ids[0])) return 14;
    struct nxk_proceso_mensaje mensaje={0xdeadbeefu,0xcafebabeu};
    struct nxk_proceso_resultado resultado={0x12345678u,0x87654321u};
    if (nxk_proceso_enviar(0,1)!=-1 || nxk_proceso_enviar_desde(ids[0],ids[0],1)!=-1 ||
        nxk_proceso_recibir_actual(ids[0],&mensaje)!=-1 ||
        mensaje.origen!=0xdeadbeefu || mensaje.valor!=0xcafebabeu ||
        nxk_proceso_preparar_espera(ids[0],NXK_ESPACIO_PILA)!=-1 ||
        nxk_proceso_enviar_esperando_actual(ids[0],ids[0],1,1)!=-1 ||
        nxk_proceso_esperar_fin_actual(ids[0],ids[0],NXK_ESPACIO_PILA,1,&resultado)!=-1 ||
        resultado.estado!=0x12345678u || resultado.codigo!=0x87654321u || nxk_proceso_retenido(ids[0])) return 15;
    if (nxk_proceso_permisos(ids[0],&permisos) || permisos!=NXK_PERMISOS_TODOS ||
        nxk_proceso_restringir(ids[0],7)) return 23;
    for (unsigned i=0;i<NXK_PROCESO_BUZON_MAX;++i)
        if (nxk_proceso_enviar(ids[0],i)) return 16;
    if (nxk_proceso_enviar(ids[0],4)!=-2 || nxk_proceso_consultar(ids[0],&info) ||
        info.mensajes!=4 || info.enviados || info.recibidos || info.esperas_mensaje || info.plazos ||
        nxk_proceso_cancelar(ids[0]) || !nxk_proceso_gestionado(ids[0]) ||
        nxk_proceso_consultar(ids[0],&info) || info.estado!=NXK_PROCESO_CANCELADO ||
        info.mensajes || info.despertar || info.ultimo.fallo || info.ultimo.salida!=UINT32_MAX ||
        info.turnos || info.permisos!=7 || nxk_proceso_restringir(ids[0],0)!=-2 ||
        nxk_proceso_paso(ids[0])!=-2 || nxk_proceso_cancelar(ids[0])!=-2 ||
        nxk_proceso_enviar(ids[0],1)!=-3 || nxk_procesos_ejecutar(1) ||
        nxk_proceso_liberar(ids[0]) || nxk_proceso_enviar(ids[0],1)!=-1 ||
        nxk_proceso_cancelar(ids[0])!=-1 || nxk_paginas_libres()!=libres) return 17;
    /* Cancelar tambien retira un plazo de dormir sin liberar sus paginas ni
     * convertir el dormido en listo. No puede reanudar por una ronda posterior. */
    static const unsigned char dormir[]={0xbb,0xff,0xff,0xff,0x7f,0xb8,10,0,0,0,0xcd,0x81,0xcd,0x80};
    if (nxk_proceso_crear(dormir,sizeof(dormir),&ids[0]) || nxk_proceso_paso(ids[0]) ||
        nxk_proceso_consultar(ids[0],&info) || info.estado!=NXK_PROCESO_DORMIDO || info.dormidas!=1 ||
        nxk_proceso_cancelar(ids[0]) || nxk_proceso_consultar(ids[0],&info) ||
        info.estado!=NXK_PROCESO_CANCELADO || info.despertar || info.turnos!=1 ||
        nxk_paginas_libres()!=libres-nxk_espacio_paginas_base() || nxk_procesos_ejecutar(4) ||
        nxk_proceso_liberar(ids[0]) || nxk_paginas_libres()!=libres) return 18;
    if (nxk_procesos_demo()) return 11;
    size_t heap=nxk_heap_used();
    if (nxk_procesos_demo() || nxk_procesos_demo() || nxk_heap_used()!=heap || nxk_paginas_libres()!=libres) return 12;
    return 0;
}
#endif
#else
int nxk_canal_crear(uint32_t d,uint32_t *id) { (void)d;(void)id;return -64; }
int nxk_canal_autorizar(uint32_t d,uint32_t id,uint32_t e,int p) { (void)d;(void)id;(void)e;(void)p;return -64; }
int nxk_canal_enviar(uint32_t e,uint32_t id,uint32_t v) { (void)e;(void)id;(void)v;return -64; }
int nxk_canal_recibir(uint32_t d,uint32_t id,struct nxk_proceso_mensaje *m) { (void)d;(void)id;(void)m;return -64; }
int nxk_canal_cerrar(uint32_t d,uint32_t id) { (void)d;(void)id;return -64; }
int nxk_proceso_limitar_destinos(uint32_t id,const uint32_t *d,uint32_t c) { (void)id;(void)d;(void)c;return -64; }
int nxk_proceso_limitar_destinos_actual(uint32_t id,const uint32_t *d,uint32_t c) { (void)id;(void)d;(void)c;return -64; }
int nxk_proceso_destino_permitido(uint32_t id,uint32_t d) { (void)id;(void)d;return -64; }
int nxk_proceso_limitar_archivos(uint32_t id,const char n[][24],uint32_t c) { (void)id;(void)n;(void)c;return -64; }
int nxk_proceso_limitar_archivos_actual(uint32_t id,const char n[][24],uint32_t c) { (void)id;(void)n;(void)c;return -64; }
int nxk_proceso_archivo_permitido(uint32_t id,const char *n) { (void)id;(void)n;return -64; }
int nxk_proceso_permisos(uint32_t id,uint32_t *s) { (void)id;(void)s;return -64; }
int nxk_proceso_restringir(uint32_t id,uint32_t m) { (void)id;(void)m;return -64; }
int nxk_proceso_restringir_actual(uint32_t id,uint32_t m) { (void)id;(void)m;return -64; }
int nxk_procesos_resumen(struct nxk_procesos_resumen *s) { (void)s;return -64; }
int nxk_proceso_crear(const void *c,size_t n,uint32_t *id) { (void)c;(void)n;(void)id;return -64; }
int nxk_proceso_cargar_archivo_con_capacidad(const char *nombre,unsigned capacidad,uint32_t *id) {
    (void)nombre;(void)capacidad;(void)id;return -64;
}
int nxk_proceso_cargar_archivo(const char *n,uint32_t *id) { (void)n;(void)id;return -64; }
int nxk_proceso_consultar(uint32_t id,struct nxk_proceso_info *s) { (void)id;(void)s;return -64; }
int nxk_proceso_enumerar(unsigned i,struct nxk_proceso_info *s) { (void)i;(void)s;return -64; }
int nxk_proceso_paso(uint32_t id) { (void)id;return -64; }
int nxk_proceso_enviar(uint32_t id,uint32_t valor) { (void)id;(void)valor;return -64; }
int nxk_proceso_enviar_desde(uint32_t o,uint32_t d,uint32_t v) { (void)o;(void)d;(void)v;return -64; }
int nxk_proceso_recibir_actual(uint32_t id,struct nxk_proceso_mensaje *s) { (void)id;(void)s;return -64; }
int nxk_proceso_preparar_espera(uint32_t id,uint32_t b) { (void)id;(void)b;return -64; }
int nxk_proceso_enviar_esperando_actual(uint32_t id,uint32_t d,uint32_t v,uint32_t t) { (void)id;(void)d;(void)v;(void)t;return -64; }
int nxk_proceso_esperar_fin_actual(uint32_t id,uint32_t d,uint32_t b,uint32_t t,struct nxk_proceso_resultado *s) { (void)id;(void)d;(void)b;(void)t;(void)s;return -64; }
int nxk_proceso_retenido(uint32_t id) { (void)id;return 0; }
int nxk_proceso_pagina_retenida(uint32_t id,uint32_t p) { (void)id;(void)p;return 0; }
int nxk_proceso_cancelar(uint32_t id) { (void)id;return -64; }
int nxk_procesos_ejecutar(uint32_t n) { (void)n;return -64; }
int nxk_proceso_liberar(uint32_t id) { (void)id;return -64; }
int nxk_proceso_gestionado(uint32_t id) { (void)id;return 0; }
int nxk_procesos_demo(void) { return -64; }
#endif
