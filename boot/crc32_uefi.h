/* CRC-32 reflejado. Cada entrada resulta de aplicar cuatro veces el paso
 * (x >> 1) xor (0xedb88320 si x es impar) al índice 0..15. */
#ifndef NXK_CRC32_UEFI_H
#define NXK_CRC32_UEFI_H
#include <stddef.h>
#include <stdint.h>

static inline uint32_t nxk_crc32_uefi(const unsigned char *datos,size_t longitud) {
    static const uint32_t tabla[16]={
        0x00000000u,0x1db71064u,0x3b6e20c8u,0x26d930acu,
        0x76dc4190u,0x6b6b51f4u,0x4db26158u,0x5005713cu,
        0xedb88320u,0xf00f9344u,0xd6d6a3e8u,0xcb61b38cu,
        0x9b64c2b0u,0x86d3d2d4u,0xa00ae278u,0xbdbdf21cu
    };
    uint32_t crc=UINT32_MAX;
    while (longitud--) {
        crc^=*datos++;
        crc=(crc>>4)^tabla[crc&15u];
        crc=(crc>>4)^tabla[crc&15u];
    }
    return ~crc;
}
#endif
