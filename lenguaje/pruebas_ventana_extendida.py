"""Dos procesos cruzan un límite de tablas y devuelven los 128 marcos en QEMU."""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from pruebas_cuotas_procesos import compilar, estado
from pruebas_dependencias import Maquina

RAIZ = Path(__file__).resolve().parents[1]

def cargar(m, perfil):
    respuesta = m.comando(f"proceso {perfil} ventana.nxe", b"Proceso ID ")
    return int(re.search(rb"Proceso ID (\d+)", respuesta)[1])

def main():
    carpeta = RAIZ / "build/x86/ventana-extendida"
    carpeta.mkdir(parents=True, exist_ok=True)
    fuente = RAIZ / "lenguaje/ejemplos/ventana_extendida.nxf"
    carga = compilar(carpeta, "ventana", fuente)
    m = Maquina(carpeta, "ventana", {"ventana.nxe": carga})
    try:
        m.esperar(0)
        m.comando("volumen montar", b"Volumen NXFS montado")
        primero = cargar(m, "cargar-extendido")
        m.paso(primero, 1)
        m.paso(primero, 3, 58)
        m.liberar(primero)
        memoria = m.comando("mem")
        clasico = cargar(m, "cargar")
        amplio = cargar(m, "cargar-amplio")
        assert estado(m, clasico) == (0, 4) and estado(m, amplio) == (0, 24)
        m.liberar(clasico)
        m.liberar(amplio)

        ids = [cargar(m, "cargar-extendido") for _ in range(2)]
        for pid in ids:
            assert estado(m, pid) == (0, 128)
            m.paso(pid, 1)
            assert estado(m, pid) == (128, 128)
        for pid in ids:
            m.paso(pid, 3, 58)
            assert estado(m, pid) == (128, 128)
            m.liberar(pid)
        assert m.comando("mem") == memoria
    finally:
        m.cerrar()
    print("VENTANA EXTENDIDA OK: 512 KiB, cruce de dos tablas, RO, aislamiento, borrado y devolución.")

if __name__ == "__main__":
    main()
