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


def agregar_archivos(imagen, archivos, version, firma):
    if len(archivos) > 8:
        raise ValueError('Maximo ocho archivos por catalogo')
    catalogo = bytearray(SECTOR)
    catalogo[:4] = firma
    struct.pack_into('<II', catalogo, 4, version, len(archivos))
    for i, (nombre, datos) in enumerate(archivos.items()):
        if not re.fullmatch(r'[a-z0-9_.-]{1,23}', nombre):
            raise ValueError('Nombre invalido')
        longitud = len(datos)
        if version == 1 and longitud > 4096:
            raise ValueError('NXFS1 admite archivos de hasta 4096 bytes')
        lba = len(imagen) // SECTOR
        n_datos = sectores_datos(longitud)
        bytes_indice = 4 * ((longitud + SECTOR - 1) // SECTOR) if version == 2 else 0
        fin = lba + n_datos + (bytes_indice + SECTOR - 1) // SECTOR
        if fin > LBA28_MAX or fin * SECTOR > IMAGEN_MAXIMA:
            raise ValueError('La imagen supera el limite de 128 MiB o LBA28')

        imagen.extend(datos)
        imagen.extend(bytes(n_datos * SECTOR - longitud))
        if version == 2:
            tabla = bytearray(bytes_indice)
            for pos in range(0, longitud, SECTOR):
                struct.pack_into('<I', tabla, 4 * (pos // SECTOR), huella(datos[pos:pos + SECTOR]))
            checksum = huella(tabla)
            imagen.extend(tabla)
            imagen.extend(bytes((-len(tabla)) % SECTOR))
        else:
            checksum = huella(datos)
        pos = 16 + i * 40
        catalogo[pos:pos + len(nombre)] = nombre.encode('ascii')
        struct.pack_into('<III', catalogo, pos + 24, longitud, lba, checksum)
    return catalogo


def sellar(sector):
    struct.pack_into('<I', sector, 508, huella(sector[:508]))
    return sector


def crear(archivos, version=None, *, catalogo_doble=False, anteriores=None):
    if catalogo_doble:
        if version not in (None, 2):
            raise ValueError('NXFC1 requiere entradas NXFS2')
        imagen = bytearray(3 * SECTOR)
        actual = agregar_archivos(imagen, archivos, 2, b'NXCB')
        previo = (bytearray(actual) if anteriores is None
                  else agregar_archivos(imagen, anteriores, 2, b'NXCB'))
        for lba, catalogo in enumerate((previo, actual), start=1):
            struct.pack_into('<I', catalogo, 12, lba)
            imagen[lba * SECTOR:(lba + 1) * SECTOR] = sellar(catalogo)
    else:
        if anteriores is not None:
            raise ValueError('Los archivos anteriores requieren --catalogo-doble')
        if version is None:
            version = 2 if any(len(datos) > 4096 for datos in archivos.values()) else 1
        if version not in (1, 2):
            raise ValueError('Version NXFS invalida')
        imagen = bytearray(SECTOR)
        catalogo = agregar_archivos(imagen, archivos, version, b'NXFS')
        imagen[:SECTOR] = sellar(catalogo)
    if len(imagen) < IMAGEN_MINIMA:
        imagen.extend(bytes(IMAGEN_MINIMA - len(imagen)))
    if catalogo_doble:
        cabecera = bytearray(SECTOR)
        struct.pack_into('<4sII', cabecera, 0, b'NXFC', 1, len(imagen) // SECTOR)
        imagen[:SECTOR] = sellar(cabecera)
    return imagen


def leer_archivos(entradas):
    archivos = {}
    for entrada in entradas:
        nombre, ruta = entrada.split('=', 1)
        if nombre in archivos:
            raise ValueError('Nombre duplicado')
        archivos[nombre] = Path(ruta).read_bytes()
    return archivos


if __name__ == '__main__':
    p = argparse.ArgumentParser()
    p.add_argument('salida', type=Path)
    p.add_argument('--archivo', action='append', default=[])
    p.add_argument('--version', type=int, choices=(1, 2))
    p.add_argument('--catalogo-doble', action='store_true',
                   help='Crea una imagen NXFC1 con dos catálogos NXFS2')
    p.add_argument('--anterior', action='append', metavar='NOMBRE=RUTA',
                   help='Archivo de la generación anterior (repetible, requiere --catalogo-doble)')
    a = p.parse_args()
    anteriores = leer_archivos(a.anterior) if a.anterior is not None else None
    archivos = leer_archivos(a.archivo) or {'leeme.txt': b'NXFS: archivo leido desde disco virtual.\n'}
    imagen = crear(archivos, a.version, catalogo_doble=a.catalogo_doble, anteriores=anteriores)
    with a.salida.open('xb') as f:
        f.write(imagen)
    formato = imagen[:4].decode('ascii')
    print(f'{formato}{struct.unpack_from("<I", imagen, 4)[0]}: {a.salida}')
