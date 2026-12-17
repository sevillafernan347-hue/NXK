"""Ejecuta el ejemplo NEXTRY como dos procesos CPL3 en QEMU."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from pruebas_cuotas_procesos import compilar, estado
from pruebas_dependencias import Maquina

RAIZ = Path(__file__).resolve().parents[1]

def main():
    carpeta = RAIZ / "build/x86/regiones-privadas"
    carpeta.mkdir(parents=True, exist_ok=True)
    fuente = RAIZ / "lenguaje/ejemplos/region_privada.nxf"
    carga = compilar(carpeta, "region", fuente)
    m = Maquina(carpeta, "regiones", {"region.nxe": carga})
    try:
        m.esperar(0)
        m.comando("volumen montar", b"Volumen NXFS montado")
        # La primera ejecución activa los búferes reutilizables de NXFS y CPL3.
        inicial = m.cargar("region.nxe")
        m.paso(inicial, 1)
        m.paso(inicial, 3, 57)
        m.liberar(inicial)
        memoria = m.comando("mem")
        primero, segundo = (m.cargar("region.nxe") for _ in range(2))
        for pid in (primero, segundo):
            assert estado(m, pid) == (0, 4)
            m.paso(pid, 1)
            assert estado(m, pid) == (3, 4)
        for pid in (primero, segundo):
            m.paso(pid, 3, 57)
            assert estado(m, pid) == (1, 4)
        m.liberar(segundo)
        m.liberar(primero)
        assert m.comando("mem") == memoria
    finally:
        m.cerrar()
    print("Regiones CPL3: direcciones estables, recorte, RO, aislamiento y devolución verificados.")

if __name__ == "__main__":
    main()
