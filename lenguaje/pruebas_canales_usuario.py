"""Regresión con dos procesos NEXTRY y una aplicación NXE2 no gestionada."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from pruebas_cuotas_procesos import compilar
from pruebas_dependencias import Codigo, Maquina, RAIZ


def ruta_antigua():
    codigo = Codigo()
    codigo.servicio(28)
    codigo.comprobar("3d", 0xfffffffe)
    codigo.salir(0)
    return codigo.terminar()


def ejecutar(m):
    receptor = m.cargar("receptor.nxe")
    emisor = m.cargar("emisor.nxe")
    m.enviar(receptor, emisor)
    m.paso(receptor, 1)
    m.paso(emisor, 1)
    m.paso(receptor, 1)
    m.paso(emisor, 1)
    m.paso(receptor, 3, 42)
    m.paso(emisor, 3, 42)
    m.liberar(receptor)
    m.liberar(emisor)


def main():
    carpeta = RAIZ / "build/x86/canales-usuario"
    carpeta.mkdir(parents=True, exist_ok=True)
    fuentes = RAIZ / "lenguaje/ejemplos"
    archivos = {nombre + ".nxe": compilar(carpeta, nombre, fuentes / ("canal_" + nombre + ".nxf"))
                for nombre in ("receptor", "emisor")}
    archivos["antigua.nxe"] = ruta_antigua()
    m = Maquina(carpeta, "canales-usuario", archivos)
    try:
        m.esperar(0)
        m.comando("volumen montar", b"Volumen NXFS montado")
        m.comando("ejecutar usuario antigua.nxe", b"Aplicacion NXE2 termino; consola recuperada.")
        m.comando("usuario estado", b"normal, salida 0")
        ejecutar(m)
        memoria = m.comando("mem")
        ejecutar(m)
        assert m.comando("mem") == memoria
    finally:
        m.cerrar()
    print("CANALES CPL3 OK: identidad, permisos, FIFO, buffers, revocación y reutilización.")


if __name__ == "__main__":
    main()
