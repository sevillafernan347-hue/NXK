"""Arranca la imagen de pruebas con reservas E820 en los bordes de las tablas."""
import argparse
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

# El Python embebido de la distribución usa un archivo ._pth aislado.
sys.path.insert(0, str(Path(__file__).resolve().parent))
from ensamblador import ensamblar


RAIZ = Path(__file__).resolve().parents[1]
QEMU = RAIZ / "tools/qemu/qemu-system-i386.exe"


def sector_prueba(fuente, reserva):
    # Sustituir la consulta al BIOS por el mapa de una máquina de 32 MiB.
    # El resto del cargador, el kernel en disco y la ruta de inicio son reales.
    inicio = fuente.index("# Mapa BIOS E820:")
    fin = fuente.index("ram_invalida:\n", inicio)
    fuente = fuente[:inicio] + fuente[fin:]
    regiones = [(0, 0x9f000, 1), (0x100000, 0x1ee0000, 1), (reserva, 1, 2)]
    cabecera = struct.pack("<HH12x", len(regiones), 1)
    mapa = cabecera + b"".join(struct.pack("<QQI", *r) for r in regiones)
    salto = "cargar32 eax, 0x10000\nsaltar_registro eax"
    copia = (f"cargar32 esi, mapa_prueba\ncargar32 edi, 0x5000\n"
             f"cargar32 ecx, {len(mapa)}\ndireccion_adelante\ncopiar_bytes\n")
    if fuente.count(salto) != 1:
        raise ValueError("Cambió el punto de entrada del cargador de pruebas")
    datos = ", ".join(str(b) for b in mapa)
    return ensamblar(fuente.replace(salto, copia + salto + "\nmapa_prueba:\nbytes " + datos))


def main():
    argumentos = argparse.ArgumentParser(description=__doc__)
    argumentos.add_argument("--modo", choices=["Both", "Legacy", "Pae"], default="Both")
    modo = argumentos.parse_args().modo
    build = RAIZ / "build/x86"
    imagen = (build / "nxk-test.img").read_bytes()
    fuente = (RAIZ / "boot/arranque32.nxa").read_text(encoding="utf-8")
    if ensamblar(fuente) != imagen[:512]:
        raise RuntimeError("La imagen de pruebas no corresponde al cargador actual")

    with tempfile.TemporaryDirectory(dir=build) as carpeta:
        disco = Path(carpeta) / "prueba.img"
        for direccion in (0x204fff, 0x205000, 0x300fff, 0x301000):
            disco.write_bytes(sector_prueba(fuente, direccion) + imagen[512:])
            for nombre, cpu, fin in (("Legacy", "qemu32,-pae,-nx", 0x301000),
                                     ("Pae", "qemu32,+pae,+nx", 0x205000)):
                if modo not in ("Both", nombre):
                    continue
                p = subprocess.run(
                    [str(QEMU), "-machine", "pc", "-accel", "tcg", "-cpu", cpu, "-m", "32M",
                     "-drive", "file=prueba.img,format=raw,if=ide,snapshot=on", "-boot", "c",
                     "-display", "none", "-serial", "stdio", "-monitor", "none", "-no-reboot",
                     "-device", "isa-debug-exit,iobase=0xf4,iosize=0x04"],
                    cwd=carpeta, capture_output=True, timeout=35)
                arranca = direccion >= fin
                marca = b"NXK: BOOT PASS" if arranca else b"NXK: PAGINACION FAIL"
                if p.returncode != (33 if arranca else 35) or marca not in p.stdout:
                    raise RuntimeError(f"{nombre}, reserva {direccion:#x}, salida {p.returncode}: "
                                       f"{p.stdout[-600:]!r} {p.stderr[-300:]!r}")
                print(f"E820 {nombre} {direccion:#x}: {marca.decode()}")


if __name__ == "__main__":
    main()
