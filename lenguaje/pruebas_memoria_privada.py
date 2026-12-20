"""Regresión de la imagen x86 normal en QEMU sin recompilar el kernel."""
import os
from pathlib import Path
import subprocess
import sys

RAIZ = Path(__file__).resolve().parents[1]
PRUEBAS = ("ventana_extendida", "regiones_privadas", "datos_amplios", "pila_protegida", "pila_dinamica")

def main():
    imagen = RAIZ / "build/x86/nxk.img"
    if not imagen.is_file():
        raise SystemExit("Falta la imagen normal. Ejecuta build.ps1 -Architecture x86.")
    for cpu, marca in (("qemu32,-pae,-nx", b"clasica."), ("qemu32,+pae,+nx", b"PAE con NX.")):
        print(f"Memoria privada con {cpu}", flush=True)
        entorno = dict(os.environ, NXK_PRUEBA_CPU=cpu)
        # Cada ejemplo usa discos desechables. Completar un modo antes de
        # reutilizar sus directorios con la segunda configuración.
        for nombre in PRUEBAS:
            ruta = RAIZ / "lenguaje" / f"pruebas_{nombre}.py"
            subprocess.run([sys.executable, "-X", "utf8", str(ruta)],
                           cwd=RAIZ, check=True, env=entorno)
            if nombre == "ventana_extendida":
                registro = imagen.parent / "ventana-extendida/ventana.log"
                if b"Paginacion x86: " + marca not in registro.read_bytes():
                    raise SystemExit(f"El kernel no activó el modo solicitado para {cpu}")

if __name__ == "__main__":
    main()
