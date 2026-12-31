/* Contrato interno del BSP x64. No forma parte de la ABI de aplicaciones. */
#ifndef NXK_EXCEPCIONES64_H
#define NXK_EXCEPCIONES64_H
#include <stdint.h>
enum { NXK_IST_CANTIDAD=7, NXK_IST_BYTES=12288 };
extern uintptr_t nxk_tope_guarda64;
extern unsigned char nxk_ist64[NXK_IST_CANTIDAD][NXK_IST_BYTES];
/* Una página completa que se vuelve de solo lectura después de LTR. */
extern struct nxk_tablas64 nxk_tablas64;
struct nxk_marco64 {
    uint64_t r15,r14,r13,r12,r11,r10,r9,r8,rdi,rsi,rbp,rdx,rcx,rbx,rax;
    uint64_t vector,error,rip,cs,flags,rsp,ss;
};
uint64_t nxk_reloj64_ticks(void);
int nxk_reloj64_activo(void);
int nxk_reloj64_estado(void);
enum { NXK_CS_USUARIO64=0x33, NXK_SS_USUARIO64=0x3b, NXK_SALIDA64=48, NXK_SERVICIO64=49 };
int nxk_irq64(const struct nxk_marco64 *m);
void nxk_excepciones_iniciar(void);
int nxk_excepciones64_estado(void);
_Noreturn void nxk_fatal64(const struct nxk_marco64 *m,uint64_t cr2);
#ifdef NXK_TEST
int nxk_excepciones64_probar(void);
int nxk_reloj64_probar(void);
#endif
#endif
