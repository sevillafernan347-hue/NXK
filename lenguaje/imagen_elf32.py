"""Empaquetar los segmentos del enlace x86 en sus direcciones físicas."""
from pathlib import Path
import struct
import sys

def imagen(elf):
    if len(elf)<52 or elf[:6]!=b"\x7fELF\x01\x01":
        raise ValueError("Se requiere ELF32 little-endian")
    entrada, tabla=struct.unpack_from("<II",elf,24)
    paso,n=struct.unpack_from("<HH",elf,42)
    if entrada!=0x10000 or paso!=32 or tabla+n*paso>len(elf):
        raise ValueError("Cabecera de carga inválida")
    disco=bytearray()
    for i in range(n):
        tipo,p,virtual,fisica,tam,mem,flags,_=struct.unpack_from("<8I",elf,tabla+i*paso)
        if tipo!=1 or not tam:
            continue
        inicio=fisica-entrada
        if (inicio<len(disco) or inicio+tam>120*1024 or p+tam>len(elf)
                or mem<tam or virtual+mem>0x40000 or virtual<fisica
                or (flags&1 and (virtual!=fisica or flags&2))):
            raise ValueError("Segmento incompatible con el arranque x86")
        if not disco and (inicio or not flags&1):
            raise ValueError("Falta la entrada ejecutable")
        disco.extend(bytes(inicio-len(disco)))
        disco.extend(elf[p:p+tam])
    if not disco:
        raise ValueError("Imagen vacía")
    return disco

if __name__=="__main__":
    carpeta=Path(sys.argv[1])
    (carpeta/"kernel.bin").write_bytes(imagen((carpeta/"kernel.elf").read_bytes()))
