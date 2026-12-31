/* Dos CPU como máximo. Áreas en la reserva fija del núcleo de 1 a 2 MiB,
 * después de la ventana de NXE1. El AP no usa el heap compartido. */
#ifndef NXK_SMP64_H
#define NXK_SMP64_H
#include "excepciones64.h"
#define NXK_PD_APIC 0x1a0000u
#define NXK_PT_APIC 0x1a1000u
#define NXK_TABLAS_AP 0x1a2000u
#define NXK_IST_AP 0x1a3000u
#define NXK_GUARDA_AP (NXK_IST_AP+NXK_IST_CANTIDAD*NXK_IST_BYTES)
#define NXK_CIMA_AP (NXK_GUARDA_AP+0x5000u)
#define NXK_VIRTUAL_APIC UINT64_C(0x100000000)
static inline unsigned nxk_marco_ap(const struct nxk_marco64 *m) {
    return (uintptr_t)m>=NXK_IST_AP && (uintptr_t)m<NXK_GUARDA_AP;
}
int nxk_mapear_apic64(uint32_t base);
void nxk_sellar_ap64(void);
void nxk_excepciones_ap64(void);
int nxk_irq_ap64(const struct nxk_marco64 *m);
int nxk_smp64_iniciar(void);
unsigned nxk_smp64_activo(void);
uint32_t nxk_smp64_id(void);
uint64_t nxk_smp64_turnos(void);
int nxk_smp64_publicar(void *proceso);
int nxk_smp64_esperar(void);
int nxk_despachar64(void *proceso,unsigned cpu);
#endif
