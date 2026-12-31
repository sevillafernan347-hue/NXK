/* Hasta ocho CPU. Tablas de paginación fijas tras NXE1 y bloques de
 * 27 páginas por AP reservados al iniciar, fuera del heap. */
#ifndef NXK_SMP64_H
#define NXK_SMP64_H
#include "excepciones64.h"
#define NXK_PD_APIC 0x1a0000u
#define NXK_PT_APIC 0x1a1000u
#define NXK_PT_PILAS 0x1a2000u
#define NXK_CPU_MAX 8u
#define PASO_AP (27u*4096)
extern uintptr_t nxk_base_ap;
#define NXK_TABLAS_AP(c) (nxk_base_ap+((c)-1)*PASO_AP)
#define NXK_IST_AP(c) (NXK_TABLAS_AP(c)+4096)
#define NXK_GUARDA_AP(c) (NXK_IST_AP(c)+NXK_IST_CANTIDAD*NXK_IST_BYTES)
#define NXK_CIMA_AP(c) (NXK_GUARDA_AP(c)+0x5000u)
_Static_assert(NXK_IST_CANTIDAD*NXK_IST_BYTES+0x6000u==PASO_AP,"Tamaño de bloque AP");
#define NXK_VIRTUAL_APIC UINT64_C(0x100000000)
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
unsigned nxk_smp64_retiros(void);
unsigned nxk_smp64_rescates(void);
unsigned nxk_smp64_reasignados(void);
#ifdef NXK_TEST
int nxk_smp64_probar(void);
#endif
uint32_t nxk_smp64_id(unsigned cpu);
uint64_t nxk_smp64_turnos(unsigned cpu);
int nxk_smp64_publicar(unsigned cpu,void *proceso);
/* 1 cancelado antes de tomar el PCB, 0 confirmado, negativo error. */
int nxk_smp64_esperar(unsigned cpu);
int nxk_despachar64(void *proceso,unsigned cpu);
#endif
