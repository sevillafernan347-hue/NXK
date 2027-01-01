"""Probar el verificador Blood con las matrices reales y copias alteradas."""
from pathlib import Path
import subprocess
import tempfile


BUILD = Path(__file__).resolve().parents[2] / "build"
VERIFICADOR = BUILD / "validar_rondas.exe"


def sin_linea(texto, prefijo):
    linea = next(l for l in texto.splitlines() if l.startswith(prefijo))
    return texto.replace(linea + "\n", "", 1)


def alteraciones(x64, x86):
    bios = next(l for l in x64.splitlines() if l.startswith("RONDA BIOS ronda cpu="))
    parcial = sin_linea(x64, "RONDA UEFI ronda doble")
    yield parcial, x86
    yield x64 + "\n" + bios + "\n", x86
    yield parcial + "\n" + bios + "\n", x86
    yield x64.replace("mensaje=42 cola=0", "mensaje=42 cola=1", 1), x86
    yield x64.replace("retenidas=14", "retenidas=7", 1), x86
    for prefijo in (
        "UEFI 4 CPU 9216 MiB: IPC NX64 OK",
        "UEFI 4 CPU, pila alternativa",
        "BIOS 8 CPU, NX64 OK",
        "PRUEBA SUPERADA: NXK x64, paginacion Long, 9216 MiB",
        "UEFI x64 5120 MiB: autopruebas",
    ):
        yield sin_linea(x64, prefijo), x86
    for prefijo in (
        "ESTABILIDAD OK UEFI PAE NX 2",
        "PRUEBA SUPERADA: NXK x86, paginacion Pae, 32 MiB",
        "UEFI IA32 64 MiB: autopruebas",
    ):
        yield x64, sin_linea(x86, prefijo)
    yield x64 + "\nTraceback (most recent call last):\n", x86
    yield x64, x86 + "\nAssertionError: caso negativo\n"


def main():
    originales = BUILD / "x64.log", BUILD / "x86.log"
    subprocess.run([VERIFICADOR, *originales], check=True)
    registros = tuple(p.read_text(encoding="utf-8") for p in originales)
    total = 0
    with tempfile.TemporaryDirectory(dir=BUILD) as directorio:
        copias = [Path(directorio) / p.name for p in originales]
        for total, caso in enumerate(alteraciones(*registros), 1):
            if caso == registros:
                raise RuntimeError(f"El caso {total} no alteró el registro")
            for ruta, contenido in zip(copias, caso):
                ruta.write_bytes(contenido.encode("utf-8"))
            resultado = subprocess.run([VERIFICADOR, *copias], capture_output=True)
            # Un fallo al abrir los archivos no cuenta como rechazo del contenido.
            if resultado.returncode != 1 or not resultado.stdout.startswith(
                (b"Fallo en las ocho rondas", b"Regresion incompleta")
            ):
                raise RuntimeError(f"Caso {total} inesperado. {resultado}")
    print(f"Blood rechazó correctamente {total} registros alterados.")


if __name__ == "__main__":
    main()
