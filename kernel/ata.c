/* Controlador original ATA PIO de lectura y escritura acotada. Puente C para x86 y lectura en x64.
 * Un comando por vez, canal primario, unidades 0/1, sectores de 512 bytes.
 * Escritura solo en esclavo; los sondeos tienen limite, sin IRQ ATA ni DMA. */
#include "ata.h"
#if defined(__i386__) || defined(__x86_64__) || defined(NXK_ATA_PRUEBA_HOST)
static uint32_t capacidad[2];
static uint32_t revision_esclavo;
static uint32_t generacion_canal;
static int reinicio_pendiente;
static struct nxk_ata_diagnostico diagnosticos[2];
struct espera_ata { uint32_t inicio,sondeos; };
/* Guarda el sector en el controlador. Nunca conserva el puntero del llamador. */
static struct {
    struct espera_ata espera;
    unsigned unidad;
    int activa,descartada;
    uint16_t datos[256];
} lectura;
uint32_t nxk_ata_revision_esclavo(void) { return revision_esclavo; }
uint32_t nxk_ata_generacion_canal(void) { return generacion_canal; }
static void cambiar_revision_esclavo(void) {
    /* Saturar evita que una revision vieja vuelva a coincidir por overflow. */
    if (revision_esclavo!=UINT32_MAX) ++revision_esclavo;
}
int nxk_ata_consultar(unsigned unidad,struct nxk_ata_diagnostico *salida) {
    if (unidad>1 || !salida) return -1;
    *salida=diagnosticos[unidad]; return 0;
}
static struct nxk_ata_diagnostico *iniciar(unsigned unidad,uint32_t comando,uint32_t lba) {
    struct nxk_ata_diagnostico *d=&diagnosticos[unidad];
    memset(d,0,sizeof(*d)); d->comando=comando; d->lba=lba; return d;
}
static int terminar(struct nxk_ata_diagnostico *d,int resultado) {
    d->resultado=resultado; return resultado;
}
#if defined(NXK_ATA_PRUEBA_HOST)
/* Solo el ejecutable de pruebas define este backend; no accede a puertos reales. */
static uint8_t entrada(uint16_t p);
static void salida(uint16_t p,uint8_t v);
static uint16_t entrada_palabra(void);
static void salida_palabra(uint16_t v);
static uint32_t nxk_reloj_ticks(void);
#else
extern uint32_t nxk_reloj_ticks(void);
static uint8_t entrada(uint16_t p) { uint8_t v; __asm__ volatile("inb %1,%0":"=a"(v):"Nd"(p)); return v; }
static void salida(uint16_t p,uint8_t v) { __asm__ volatile("outb %0,%1" :: "a"(v),"Nd"(p)); }
static uint16_t entrada_palabra(void) { uint16_t v; __asm__ volatile("inw %1,%0":"=a"(v):"Nd"((uint16_t)0x1f0)); return v; }
#if defined(__i386__)
static void salida_palabra(uint16_t v) { __asm__ volatile("outw %0,%1" :: "a"(v),"Nd"((uint16_t)0x1f0)); }
#endif
#endif
static void pausa(void) { for (unsigned i=0;i<4;++i) (void)entrada(0x3f6); }
/* Dos avances dejan al menos un periodo entero, aun si el primero llega
 * justo al iniciar la espera. El tope protege si no se reciben IRQ del PIT. */
static int esperar_ticks(uint32_t inicio,uint32_t ticks) {
    for (unsigned i=0;i<8000000u;++i) {
        if (nxk_reloj_ticks()-inicio>=ticks) return 0;
#if !defined(NXK_ATA_PRUEBA_HOST)
        __asm__ volatile("pause");
#endif
    }
    return -6;
}

int nxk_ata_reiniciar(struct nxk_ata_reinicio *resultado) {
    if (!resultado) return -1;
    *resultado=(struct nxk_ata_reinicio){0};
    int r=esperar_ticks(nxk_reloj_ticks(),2);
    if (r) return r;

    /* SRST afecta a ambos dispositivos. Las capacidades no sobreviven al
     * pulso. nIEN queda activo para mantener deshabilitada la IRQ de ATA. */
    capacidad[0]=0;
    capacidad[1]=0;
    cambiar_revision_esclavo();
    if (generacion_canal!=UINT32_MAX) ++generacion_canal;
    reinicio_pendiente=1;
    if (lectura.activa) {
        terminar(&diagnosticos[lectura.unidad],-8);
        lectura.activa=0;
    }
    salida(0x3f6,0x06);
    resultado->emitido=1;
    r=esperar_ticks(nxk_reloj_ticks(),2);
    salida(0x3f6,0x02); /* Liberar SRST incluso si el reloj dejo de avanzar. */
    if (r) return r;
    r=esperar_ticks(nxk_reloj_ticks(),2);
    if (r) return r;

    /* Un controlador puede retener la seleccion previa, incluso de una
     * unidad ausente. Seleccionar el maestro cuando cese la espera y
     * comprobar su estado antes de leer diagnostico y firma. */
    uint32_t inicio=nxk_reloj_ticks();
    int maestro_seleccionado=0;
    for (;;) {
        uint8_t estado=entrada(0x3f6);
        resultado->estado=estado;
        int ausente=!estado || estado==0xff;
        if (ausente || !(estado&0x88)) {
            if (maestro_seleccionado) {
                if (ausente) return -2;
                break;
            }
            salida(0x1f6,0xa0);
            maestro_seleccionado=1;
            pausa();
            continue;
        }
        uint32_t ahora=nxk_reloj_ticks();
        if (ahora-inicio>=3200u) return -4;
        r=esperar_ticks(ahora,1);
        if (r) return r;
    }

    resultado->diagnostico=entrada(0x1f1);
    resultado->firma=entrada(0x1f2);
    resultado->firma|=(uint32_t)entrada(0x1f3)<<8;
    resultado->firma|=(uint32_t)entrada(0x1f4)<<16;
    resultado->firma|=(uint32_t)entrada(0x1f5)<<24;
    resultado->firma_valida=1;
    /* El bit 7 del diagnostico indica fallo del esclavo. El maestro puede
     * seguir operativo; la capacidad del esclavo requiere otro IDENTIFY. */
    if ((resultado->estado&0x20) || (resultado->diagnostico&0x7f)!=1 ||
        resultado->firma!=0x00000101u) return -3;
    reinicio_pendiente=0;
    return 0;
}

static void empezar_espera(struct nxk_ata_diagnostico *d,struct espera_ata *e,unsigned fase) {
    d->fase=fase;
    *e=(struct espera_ata){nxk_reloj_ticks(),0};
}
/* Un sondeo: misma politica para las rutas sincrona y cooperativa. */
static int sondear(struct nxk_ata_diagnostico *d,struct espera_ata *e,int datos) {
    uint8_t s=entrada(0x1f7);
    d->estado=s; ++d->sondeos; ++e->sondeos;
    if (!s || s==0xff) return -2;
    if (!(s&0x80)) {
        /* En fase previa se acepta ERR residual. Error exige BSY=DRQ=0. */
        if ((s&0x20) || (d->fase!=1 && (s&1))) {
            if ((s&9)==1) { d->error=entrada(0x1f1); d->error_valido=1; }
            return -3;
        }
        if (datos ? (s&8)!=0 : (s&8)==0) return 0;
    }
    /* PIT a unos 100 Hz. FLUSH puede tardar mas que una transferencia. */
    unsigned plazo=d->comando==0xe7 && d->fase==3 ? 1000 : 200;
    if (!(e->sondeos&31u) && nxk_reloj_ticks()-e->inicio>=plazo) {
        d->limite=NXK_ATA_LIMITE_PIT;
        return -4;
    }
    if (e->sondeos==1000000) {
        d->limite=NXK_ATA_LIMITE_SONDEOS;
        return -4;
    }
    return NXK_ATA_LECTURA_PENDIENTE;
}
static int esperar(struct nxk_ata_diagnostico *d,unsigned fase,int datos) {
    struct espera_ata espera;
    empezar_espera(d,&espera,fase);
    int r;
    do { r=sondear(d,&espera,datos); } while (r==NXK_ATA_LECTURA_PENDIENTE);
    return r;
}
static void leer_palabras(uint16_t *p) {
    for (unsigned i=0;i<256;++i) p[i]=entrada_palabra();
}
static void emitir_sector(struct nxk_ata_diagnostico *d) {
    salida(0x1f2,1); salida(0x1f3,(uint8_t)d->lba);
    salida(0x1f4,(uint8_t)(d->lba>>8)); salida(0x1f5,(uint8_t)(d->lba>>16));
    salida(0x1f7,(uint8_t)d->comando); d->emitido=1; pausa();
}

static int avanzar_lectura(void *destino) {
    struct nxk_ata_diagnostico *d=&diagnosticos[lectura.unidad];
    for (unsigned i=0;i<32;++i) {
        int r=sondear(d,&lectura.espera,d->fase==2);
        if (r==NXK_ATA_LECTURA_PENDIENTE) continue;
        if (r<0) {
            /* Una orden emitida que aun retiene el bus exige SRST. */
            if (d->emitido && d->estado!=0xff && (d->estado&0x88)) reinicio_pendiente=1;
        } else if (d->fase==1) {
            emitir_sector(d);
            empezar_espera(d,&lectura.espera,2);
            continue;
        } else if (d->fase==2) {
            leer_palabras(lectura.datos);
            pausa();
            empezar_espera(d,&lectura.espera,3);
            continue;
        } else if (lectura.descartada) r=-8;
        else memcpy(destino,lectura.datos,512);
        lectura.activa=0;
        return terminar(d,r);
    }
    return NXK_ATA_LECTURA_PENDIENTE;
}

int nxk_ata_lectura_paso(unsigned unidad,uint32_t lba,void *destino) {
    if (unidad>1 || !destino || !capacidad[unidad] || lba>=capacidad[unidad] || lba>=0x10000000u) return -1;
    if (reinicio_pendiente) return -6;
    if (lectura.activa) {
        if (lectura.descartada) {
            nxk_ata_lectura_drenar();
            return NXK_ATA_LECTURA_PENDIENTE;
        }
        if (unidad!=lectura.unidad || lba!=diagnosticos[unidad].lba) return -7;
    } else {
        struct nxk_ata_diagnostico *d=iniciar(unidad,0x20,lba);
        d->resultado=NXK_ATA_LECTURA_PENDIENTE;
        lectura.activa=1;
        lectura.descartada=0;
        lectura.unidad=unidad;
        salida(0x1f6,(uint8_t)(0xe0|(unidad<<4)|(lba>>24))); pausa();
        empezar_espera(d,&lectura.espera,1);
    }
    return avanzar_lectura(destino);
}

void nxk_ata_lectura_descartar(void) {
    if (!lectura.activa) return;
    struct nxk_ata_diagnostico *d=&diagnosticos[lectura.unidad];
    if (d->emitido) lectura.descartada=1;
    else { lectura.activa=0; terminar(d,-8); }
}

void nxk_ata_lectura_drenar(void) {
    if (lectura.activa && lectura.descartada) avanzar_lectura(0);
}

/* Las rutas de consola y arranque son sincrónicas. Si deben usar el canal,
 * cierran el comando previo sin publicar. NXFS retoma ese sector después. */
static int liberar_canal(void) {
    nxk_ata_lectura_descartar();
    while (lectura.activa) nxk_ata_lectura_drenar();
    return reinicio_pendiente ? -6 : 0;
}

int nxk_ata_identificar(unsigned unidad,struct nxk_ata_info *info) {
    if (unidad>1 || !info) return -1;
    if (liberar_canal()) return -6;
    if (unidad==1) cambiar_revision_esclavo();
    struct nxk_ata_diagnostico *d=iniciar(unidad,0xec,0);
    capacidad[unidad]=0;
    salida(0x3f6,2); salida(0x1f6,(uint8_t)(0xa0|(unidad<<4))); pausa();
    int r=esperar(d,1,0);
    if (r) return terminar(d,r);
    /* IDENTIFY tambien distingue unidades ATAPI, que no soportamos. */
    salida(0x1f2,0); salida(0x1f3,0); salida(0x1f4,0); salida(0x1f5,0);
    salida(0x1f7,0xec); d->emitido=1; pausa();
    r=esperar(d,2,1); if (r) return terminar(d,r);
    if (entrada(0x1f4) || entrada(0x1f5)) return terminar(d,-5);
    uint16_t datos[256]; leer_palabras(datos);
    /* La ultima palabra no basta: esperar el cierre antes de publicar capacidad. */
    pausa(); r=esperar(d,3,0); if (r) return terminar(d,r);
    if (!(datos[49]&0x200)) return terminar(d,-5);
    uint32_t n=datos[60]|(uint32_t)datos[61]<<16;
    if (!n) return terminar(d,-5);
    if (n>0x10000000u) n=0x10000000u;
    struct nxk_ata_info temporal={0}; temporal.sectores=n;
    for (unsigned i=0;i<20;++i) {
        temporal.modelo[i*2]=(char)(datos[27+i]>>8);
        temporal.modelo[i*2+1]=(char)datos[27+i];
    }
    for (unsigned i=0;i<40;++i) if ((unsigned char)temporal.modelo[i]<32 || (unsigned char)temporal.modelo[i]>126) temporal.modelo[i]='?';
    temporal.modelo[40]=0;
    for (int i=39;i>=0 && temporal.modelo[i]==' ';--i) temporal.modelo[i]=0;
    *info=temporal; capacidad[unidad]=n; return terminar(d,0);
}
int nxk_ata_leer_sector(unsigned unidad,uint32_t lba,void *destino) {
    if (unidad>1 || !destino || !capacidad[unidad] || lba>=capacidad[unidad] || lba>=0x10000000u) return -1;
    if (liberar_canal()) return -6;
    struct nxk_ata_diagnostico *d=iniciar(unidad,0x20,lba);
    salida(0x1f6,(uint8_t)(0xe0|(unidad<<4)|(lba>>24))); pausa();
    int r=esperar(d,1,0); if (r) return terminar(d,r);
    emitir_sector(d);
    r=esperar(d,2,1); if (r) return terminar(d,r);
    uint16_t datos[256]; leer_palabras(datos);
    /* Conservar destino intacto hasta completar tambien la fase final del disco. */
    pausa(); r=esperar(d,3,0); if (r) return terminar(d,r);
    memcpy(destino,datos,512); return terminar(d,0);
}
#if defined(__x86_64__) && !defined(NXK_ATA_PRUEBA_HOST)
/* El perfil x64 solo admite lectura del segundo disco. */
int nxk_ata_escribir_sector(unsigned u,uint32_t l,const void *p) { (void)u;(void)l;(void)p;return -64; }
int nxk_ata_sincronizar(unsigned u) { (void)u;return -64; }
int nxk_ata_probar(void) {
    unsigned char sector[512]={0};
    return nxk_ata_escribir_sector(1,0,sector)!=-64 || nxk_ata_sincronizar(1)!=-64 ||
           nxk_ata_leer_sector(2,0,sector)!=-1;
}
#else
/* Solo se permite el esclavo: nunca sobrescribir el disco de arranque maestro.
 * El llamador valida formato y autorizacion del volumen antes de llegar aqui. */
int nxk_ata_escribir_sector(unsigned unidad,uint32_t lba,const void *origen) {
    if (unidad!=1 || !origen || !capacidad[1] || lba>=capacidad[1] || lba>=0x10000000u) return -1;
    if (liberar_canal()) return -6;
    cambiar_revision_esclavo();
    struct nxk_ata_diagnostico *d=iniciar(unidad,0x30,lba);
    uint16_t datos[256]; memcpy(datos,origen,512);
    salida(0x1f6,(uint8_t)(0xf0|(lba>>24))); pausa();
    int r=esperar(d,1,0); if (r) return terminar(d,r);
    emitir_sector(d); /* WRITE SECTORS, exactamente 512 bytes. */
    r=esperar(d,2,1); if (r) return terminar(d,r);
    for (unsigned i=0;i<256;++i)
        salida_palabra(datos[i]);
    pausa(); return terminar(d,esperar(d,3,0));
}
int nxk_ata_sincronizar(unsigned unidad) {
    if (unidad!=1 || !capacidad[1]) return -1;
    if (liberar_canal()) return -6;
    struct nxk_ata_diagnostico *d=iniciar(unidad,0xe7,0);
    salida(0x1f6,0xf0); pausa();
    int r=esperar(d,1,0); if (r) return terminar(d,r);
    salida(0x1f7,0xe7); d->emitido=1; pausa(); /* FLUSH CACHE: persistir escrituras anteriores. */
    return terminar(d,esperar(d,3,0));
}
int nxk_ata_probar(void) {
    struct nxk_ata_info info;
    unsigned char sector[514]; memset(sector,0xa5,sizeof(sector));
    if (nxk_ata_leer_sector(0,0,sector)!=-1) return 1;
    /* Contratos negativos solamente: esta prueba nunca envia escrituras. */
    if (nxk_ata_escribir_sector(0,0,sector)!=-1 || nxk_ata_escribir_sector(2,0,sector)!=-1 ||
        nxk_ata_escribir_sector(1,0,0)!=-1 || nxk_ata_escribir_sector(1,0,sector)!=-1 ||
        nxk_ata_escribir_sector(1,0x10000000u,sector)!=-1 ||
        nxk_ata_sincronizar(0)!=-1 || nxk_ata_sincronizar(2)!=-1 || nxk_ata_sincronizar(1)!=-1) return 12;
    if (nxk_ata_identificar(0,&info) || info.sectores!=2048) return 2;
    if (nxk_ata_leer_sector(0,0,sector+1) || sector[0]!=0xa5 || sector[513]!=0xa5 ||
        sector[511]!=0x55 || sector[512]!=0xaa) return 3;
    if (nxk_ata_leer_sector(0,1,sector+1)) return 8;
    for (unsigned i=0;i<512;++i) if (sector[i+1]!=((const unsigned char *)0x10000)[i]) return 9;
    memset(sector,0xa5,sizeof(sector));
    if (nxk_ata_leer_sector(0,info.sectores,sector)!=-1 ||
        nxk_ata_leer_sector(2,0,sector)!=-1 || nxk_ata_leer_sector(0,0,0)!=-1) return 4;
    for (unsigned i=0;i<514;++i) if (sector[i]!=0xa5) return 5;
    if (nxk_ata_leer_sector(0,info.sectores-1,sector)) return 6;
    for (unsigned i=0;i<512;++i) if (sector[i]) return 7;
    struct nxk_ata_info ausente;
    if (!nxk_ata_identificar(1,&ausente) || nxk_ata_leer_sector(1,0,sector)!=-1) return 10;
    if (nxk_ata_leer_sector(0,0,sector) || sector[510]!=0x55 || sector[511]!=0xaa) return 11;
    struct nxk_ata_diagnostico d;
    if (nxk_ata_consultar(0,&d) || d.comando!=0x20 || d.lba || d.fase!=3 ||
        !d.emitido || d.resultado || d.error_valido || !d.sondeos || d.limite) return 13;
    return 0;
}
#endif
#else
uint32_t nxk_ata_revision_esclavo(void) { return UINT32_MAX; }
uint32_t nxk_ata_generacion_canal(void) { return 0; }
int nxk_ata_reiniciar(struct nxk_ata_reinicio *r) { (void)r;return -64; }
int nxk_ata_consultar(unsigned u,struct nxk_ata_diagnostico *s) { (void)u;(void)s;return -64; }
int nxk_ata_identificar(unsigned u,struct nxk_ata_info *i) { (void)u;(void)i;return -64; }
int nxk_ata_leer_sector(unsigned u,uint32_t l,void *p) { (void)u;(void)l;(void)p;return -64; }
int nxk_ata_escribir_sector(unsigned u,uint32_t l,const void *p) { (void)u;(void)l;(void)p;return -64; }
int nxk_ata_sincronizar(unsigned u) { (void)u;return -64; }
int nxk_ata_probar(void) {
    struct nxk_ata_diagnostico d; memset(&d,0xa5,sizeof(d));
    if (nxk_ata_consultar(0,&d)!=-64) return 1;
    for (unsigned i=0;i<sizeof(d);++i) if (((unsigned char *)&d)[i]!=0xa5) return 2;
    return 0;
}
#endif
