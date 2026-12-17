/* Bloque de arranque UEFI x64. Los campos se copian del modo GOP activo. */
#ifndef NXK_ARRANQUE_GOP_H
#define NXK_ARRANQUE_GOP_H
#include <stdint.h>
#define NXK_ARRANQUE_GOP 0x5500u
enum { NXK_GOP_RGB, NXK_GOP_BGR };
struct nxk_gop {
    uint64_t base, bytes;
    uint32_t ancho, alto, paso, formato;
};
static inline uint64_t nxk_gop_bytes_visibles(const struct nxk_gop *g) {
    if (g->base<0x200000 || g->base>=0x100000000ull || (g->base&3u) ||
        g->ancho<320 || g->alto<200 || g->alto>8192 ||
        g->paso<g->ancho || g->paso>8192 || g->formato>NXK_GOP_BGR) return 0;
    uint64_t bytes=(uint64_t)g->paso*g->alto*4;
    return bytes<=g->bytes && bytes<=0x100000000ull-g->base ? bytes : 0;
}
#endif
