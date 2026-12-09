"""Crea imagenes NXFS nuevas sin abrir discos fisicos ni sobrescribir archivos."""
import argparse
import re
import struct
from pathlib import Path

SECTOR = 512
IMAGEN_MINIMA = 1024 * 1024
IMAGEN_MAXIMA = 128 * 1024 * 1024
LBA28_MAX = 0x10000000


def huella(datos):
    h = 2166136261
    for b in datos:
        h = ((h ^ b) * 16777619) & 0xffffffff
    return h


def sectores_datos(longitud):
    return max(1, (longitud + SECTOR - 1) // SECTOR)


def crear(archivos, version=None):
    if len(archivos) > 8:
        raise ValueError('Maximo ocho archivos')
    if version is None:
        version = 2 if any(len(datos) > 4096 for datos in archivos.values()) else 1
    if version not in (1, 2):
        raise ValueError('Version NXFS invalida')
    if version == 1 and any(len(datos) > 4096 for datos in archivos.values()):
        raise ValueError('NXFS1 admite archivos de hasta 4096 bytes')

    entradas = []
    lba = 1
    for nombre, datos in archivos.items():
        if not re.fullmatch(r'[a-z0-9_.-]{1,23}', nombre):
            raise ValueError('Nombre invalido')
        if len(datos) > 0xffffffff:
            raise ValueError('Archivo fuera del limite uint32')
        n_datos = sectores_datos(len(datos))
        tabla = b''
        if version == 2:
            huellas = [huella(datos[pos:pos + SECTOR])
                       for pos in range(0, len(datos), SECTOR)]
            tabla = b''.join(struct.pack('<I', h) for h in huellas)
        n_tabla = (len(tabla) + SECTOR - 1) // SECTOR
        entradas.append((nombre, datos, lba, tabla, huella(tabla) if version == 2 else huella(datos)))
        lba += n_datos + n_tabla

    if lba > LBA28_MAX or lba * SECTOR > IMAGEN_MAXIMA:
        raise ValueError('La imagen supera el limite de 128 MiB o LBA28')
    imagen = bytearray(max(IMAGEN_MINIMA, lba * SECTOR))
    imagen[:4] = b'NXFS'
    struct.pack_into('<II', imagen, 4, version, len(entradas))
    for i, (nombre, datos, lba_datos, tabla, checksum) in enumerate(entradas):
        pos = 16 + i * 40
        imagen[pos:pos + len(nombre)] = nombre.encode('ascii')
        struct.pack_into('<III', imagen, pos + 24, len(datos), lba_datos, checksum)
        ini_datos = lba_datos * SECTOR
        imagen[ini_datos:ini_datos + len(datos)] = datos
        if tabla:
            ini_tabla = (lba_datos + sectores_datos(len(datos))) * SECTOR
            imagen[ini_tabla:ini_tabla + len(tabla)] = tabla
    struct.pack_into('<I', imagen, 508, huella(imagen[:508]))
    return imagen


if __name__ == '__main__':
    p = argparse.ArgumentParser()
    p.add_argument('salida', type=Path)
    p.add_argument('--archivo', action='append', default=[])
    p.add_argument('--version', type=int, choices=(1, 2))
    a = p.parse_args()
    archivos = {}
    for entrada in a.archivo:
        nombre, ruta = entrada.split('=', 1)
        if nombre in archivos:
            raise ValueError('Nombre duplicado')
        archivos[nombre] = Path(ruta).read_bytes()
    if not a.archivo:
        archivos = {'leeme.txt': b'NXFS: archivo leido desde disco virtual.\n'}
    imagen = crear(archivos, a.version)
    with a.salida.open('xb') as f:
        f.write(imagen)
    print(f'NXFS{struct.unpack_from("<I", imagen, 4)[0]}: {a.salida}')
