"""NXE versiones 2 y 3: imagen x86 CPL3 para servicios INT 0x81, cabecera de 64 bytes."""
import argparse,struct
from pathlib import Path
def huella(datos):
    h=2166136261
    for b in datos:h=((h^b)*16777619)&0xffffffff
    return h
def empaquetar(elf,binario,*,nxe3=False,dinamica=False):
    if len(elf)<52 or elf[:7]!=b'\x7fELF\x01\x01\x01' or struct.unpack_from('<H',elf,16)[0]!=2 or struct.unpack_from('<I',elf,20)[0]!=1 or struct.unpack_from('<H',elf,18)[0]!=3:raise ValueError('Se requiere ELF32 x86 little-endian')
    version, limite, memoria = (3, 16320, 32768) if nxe3 else (2, 4032, 8192)
    if dinamica:
        if not nxe3:
            raise ValueError('La pila dinámica requiere NXE3')
        memoria = 81920
    if struct.unpack_from('<I',elf,24)[0]!=0x400000 or not 0<len(binario)<=limite:
        raise ValueError(f'Entrada o tamaño fuera del contrato NXE{version}')
    return struct.pack('<4sHHIIIIIII28s',b'NXE\0',version,1,64,0x400000,0,len(binario),memoria,huella(binario),1,bytes(28))+binario
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('elf',type=Path);p.add_argument('binario',type=Path);p.add_argument('salida',type=Path)
    p.add_argument('--nxe3',action='store_true')
    p.add_argument('--pila-dinamica',action='store_true')
    a=p.parse_args()
    a.salida.write_bytes(empaquetar(a.elf.read_bytes(),a.binario.read_bytes(),nxe3=a.nxe3,dinamica=a.pila_dinamica))
    print(f'NXE{3 if a.nxe3 else 2} creado: {a.salida}')
