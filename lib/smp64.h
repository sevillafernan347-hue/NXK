/* Hasta ocho CPU. Tablas de paginación fijas tras NXE1 y bloques de
 * 27 páginas por AP reservados al iniciar, fuera del heap. */
#ifndef NXK_SMP64_H
#define NXK_SMP64_H
#include "excepciones64.h"
#define NXK_PD_APIC 0x1a0000u
#define NXK_PT_APIC 0x1a1000u
#define NXK_PT_PILAS 0x1a2000u
#define NXK_PD_BANCOS 0x1a3000u
#define NXK_DESPACHOS_AP 0x1c1000u
#define NXK_CPU_MAX 8u
#define PASO_AP (27u*4096)
extern uintptr_t nxk_base_ap;
#define NXK_TABLAS_AP(c) (nxk_base_ap+((c)-1)*PASO_AP)
#define NXK_IST_AP(c) (NXK_TABLAS_AP(c)+4096)
#define NXK_GUARDA_AP(c) (NXK_IST_AP(c)+NXK_IST_CANTIDAD*NXK_IST_BYTES)
#define NXK_CIMA_AP(c) (NXK_GUARDA_AP(c)+0x5000u)
_Static_assert(NXK_IST_CANTIDAD*NXK_IST_BYTES+0x6000u==PASO_AP,"Tamaño de bloque AP");
#include "limite_ram.h"
#define NXK_VIRTUAL_APIC NXK_LIMITE_RAM
#define NXK_BANCO_APIC (NXK_VIRTUAL_APIC>>30)
static inline unsigned nxk_marco_ap(const struct nxk_marco64 *m) {
    uintptr_t d=(uintptr_t)m-nxk_base_ap;
    return nxk_base_ap && d<(NXK_CPU_MAX-1)*PASO_AP ? 1+d/PASO_AP : 0;
}
int nxk_mapear_apic64(uint32_t base,unsigned numero);
void nxk_sellar_ap64(unsigned cpu);
void nxk_excepciones_ap64(unsigned cpu);
int nxk_irq_ap64(const struct nxk_marco64 *m);
int nxk_smp64_iniciar(void);
unsigned nxk_smp64_activo(void);
unsigned nxk_smp64_mascara(void);
/* La máscara incluye al titular. El recuento activo es de trabajadores
 * adicionales. La cesión solo se publica con IF=0 en un punto seguro. */
void nxk_smp64_ceder(void);
unsigned nxk_smp64_relevo(void);
void nxk_smp64_reposo(unsigned prueba);
void nxk_smp64_reclamar(void);
int nxk_smp64_reloj_local(void);
void nxk_reloj64_pulso_local(void);
_Noreturn void nxk_monitor64(unsigned relevo);
unsigned nxk_smp64_cercado(void);
#ifdef NXK_PRUEBA_RELEVO
unsigned nxk_smp64_omitir_prueba(void);
#endif
unsigned nxk_smp64_retiros(void);
unsigned nxk_smp64_rescates(void);
unsigned nxk_smp64_reasignados(void);
/* La IPI del BSP comparte número con IRQ13, enmascarada en el PIC.
 * Distinguir ambas rutas por el ISR del xAPIC antes de emitir un EOI. */
enum { NXK_IPI_BSP=45 };
int nxk_smp64_aviso_bsp(void);
unsigned nxk_smp64_demoras_bsp(void);
unsigned nxk_reloj64_rescates(void);
#ifdef NXK_TEST
int nxk_smp64_probar(void);
void nxk_smp64_bloqueo_prueba(unsigned cpu);
void nxk_smp64_prueba_bsp(void);
#endif
uint32_t nxk_smp64_id(unsigned cpu);
uint64_t nxk_smp64_turnos(unsigned cpu);
int nxk_smp64_publicar(unsigned cpu,void *proceso);
/* El titular es el único consumidor. Una devolución tardía no autoriza
 * publicar el resultado ni dar trabajo nuevo al AP retirado. */
int nxk_smp64_devuelto(unsigned cpu);
enum { NXK_AP_OK=0, NXK_AP_REPETIR=1, NXK_AP_AISLAR=2 };
/* También recoge el último resultado del AP que asumió la ronda.
 * La copia sigue reservada hasta cerrar todo el lote. */
int nxk_smp64_esperar(unsigned cpu,const void *copia);
int nxk_despachar64(void *proceso,unsigned cpu);
#endif
