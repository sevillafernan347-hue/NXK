"""Dos procesos cruzan un límite de tablas y devuelven los 128 marcos en QEMU."""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from pruebas_cuotas_procesos import compilar, estado
from pruebas_dependencias import Maquina

RAIZ = Path(__file__).resolve().parents[1]

def libres(m):
    datos = m.comando("mem")
    return int(re.search(rb"Paginas fisicas libres/total .*?: (\d+)", datos)[1])

def cargar(m, perfil, archivo="ventana.nxe"):
    respuesta = m.comando(f"proceso {perfil} {archivo}", b"Proceso ID ")
    return int(re.search(rb"Proceso ID (\d+)", respuesta)[1])

def main():
    carpeta = RAIZ / "build/x86/ventana-extendida"
    carpeta.mkdir(parents=True, exist_ok=True)
    fuente = RAIZ / "lenguaje/ejemplos/ventana_extendida.nxf"
    carga = compilar(carpeta, "ventana", fuente)
    demanda = compilar(carpeta, "demanda", fuente.with_name("tablas_demanda.nxf"))
    m = Maquina(carpeta, "ventana", {"ventana.nxe": carga, "demanda.nxe": demanda})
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

        inicial = libres(m)
        pid = cargar(m, "cargar-extendido", "demanda.nxe")
        vacio = libres(m)
        base = inicial - vacio
        pae = b"Paginacion x86: PAE con NX." in memoria
        assert pae or b"Paginacion x86: clasica." in memoria, memoria
        assert base == (5 if pae else 4), base
        # Una hoja, más un directorio en PAE. Sobrevive solo la segunda
        # hoja en la segunda pausa y luego se devuelve toda la estructura.
        for paginas in (32, 2, 0):
            m.paso(pid, 1)
            assert estado(m, pid) == (paginas, 128)
            coste = paginas + (base - 3 if paginas else 0)
            assert vacio - libres(m) == coste, (base, paginas, coste)
        m.paso(pid, 3, 59)
        assert libres(m) == vacio
        m.liberar(pid)
        assert m.comando("mem") == memoria
        print(f"DEMANDA OK: base {base}, una hoja, retiro, recreación y devolución.")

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
