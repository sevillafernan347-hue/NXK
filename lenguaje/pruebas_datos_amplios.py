"""Procesos NXE2 con 24 páginas privadas, desde la consola BIOS real."""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from pruebas_cuotas_procesos import compilar, estado, reducir
from pruebas_dependencias import Maquina

RAIZ = Path(__file__).resolve().parents[1]
SONDA = """funcion inicio
    afirmar cuota_memoria() == 24
    afirmar reservar_paginas(25) == 0
    entero base = reservar_paginas(23)
    afirmar base != 0
    entero ultima = reservar_pagina()
    afirmar ultima == base + 23 * 4096
    afirmar leer_entero(ultima + 4092) == 0
    afirmar reservar_pagina() == 0
    escribir_entero ultima + 4092, proceso_actual()
    afirmar proteger_paginas(ultima, 2, 0) == 0xffffffff
    afirmar escritura_pagina(ultima) == 1
    afirmar proteger_paginas(ultima, 1, 0) == 0
    afirmar escritura_pagina(base) == 1
    ceder
    afirmar escritura_pagina(ultima) == 0
    afirmar leer_entero(ultima + 4092) == proceso_actual()
    afirmar liberar_paginas(ultima, 2) == 0xffffffff
    afirmar liberar_pagina(ultima) == 0
    afirmar reservar_pagina() == ultima
    afirmar escritura_pagina(ultima) == 1
    afirmar leer_entero(ultima + 4092) == 0
    finalizar 42
fin
"""


def cargar_amplio(m, nombre):
    salida = m.comando("proceso cargar-amplio " + nombre, b"Proceso ID ")
    return int(re.search(rb"Proceso ID (\d+)", salida)[1])


def main():
    carpeta = RAIZ / "build/x86/datos-amplios"
    carpeta.mkdir(parents=True, exist_ok=True)
    fuente = carpeta / "sonda.nxf"
    fuente.write_text(SONDA, encoding="utf-8")
    datos = bytes((i * 37 + i // 251) % 256 for i in range(70000))
    esperado = 0
    for i in range(0, len(datos), 4):
        esperado = (esperado * 31 + int.from_bytes(datos[i:i + 4], "little")) & 0xffffffff
    archivos = {
        "sonda.nxe": compilar(carpeta, "sonda", fuente),
        "recurso.bin": datos,
        "lector.nxe": compilar(carpeta, "lector", RAIZ / "lenguaje/ejemplos/recurso_extenso.nxf"),
    }
    m = Maquina(carpeta, "datos-amplios", archivos)
    try:
        m.esperar(0)
        m.comando("volumen montar", b"Volumen NXFS montado")
        # Primera ejecución para inicializar los buffers reutilizados por el núcleo.
        clasico = m.cargar("sonda.nxe")
        assert estado(m, clasico) == (0, 4)
        reducir(m, clasico, 24, False)
        m.paso(clasico, 3, 1)
        m.liberar(clasico)
        memoria = m.comando("mem")
        ids = [cargar_amplio(m, "sonda.nxe") for _ in range(2)]
        for pid in ids:
            assert estado(m, pid) == (0, 24)
            m.paso(pid, 1)
            assert estado(m, pid) == (24, 24)
            reducir(m, pid, 23, False)
        for pid in ids:
            m.paso(pid, 3, 42)
            m.liberar(pid)
        assert m.comando("mem") == memoria
        pid = cargar_amplio(m, "sonda.nxe")
        reducir(m, pid, 8)
        reducir(m, pid, 24, False)
        assert estado(m, pid) == (0, 8)
        m.liberar(pid)
        # Reutilizar el slot por el cargador clásico restablece sus límites.
        clasico = m.cargar("sonda.nxe")
        assert estado(m, clasico) == (0, 4)
        m.liberar(clasico)

        lector = cargar_amplio(m, "lector.nxe")
        for _ in range(128):
            if b"Procesos sin pendientes." in m.comando("proceso ejecutar 128"):
                break
        else:
            raise AssertionError("El lector NXFS2 no terminó")
        m.comando("proceso listar", f"normal, salida {esperado}".encode())
        assert estado(m, lector) == (0, 24)
        m.liberar(lector)
        assert m.comando("mem") == memoria
    finally:
        m.cerrar()
    print(f"DATOS AMPLIOS OK: aislamiento, cuotas, devolución y 70000 bytes en CPL3 ({esperado}).")


if __name__ == "__main__":
    main()
