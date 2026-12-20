"""NXE3 real en CPL3. Solo discos de QEMU en modo instantánea."""
import os
from pathlib import Path
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from pruebas_dependencias import Codigo, Maquina, elf, empaquetar
from pruebas_ventana_extendida import cargar, libres

RAIZ = Path(__file__).resolve().parents[1]
PILA, TOPE = 0x405000, 0x409000
MAXIMO = 16320

def programa():
    c = Codigo()
    c.comprobar("81 fc", TOPE)                # ESP inicial
    c.imm("b8", 43)
    c.op("0f 03 c0")                          # LSL lee el límite efectivo de CS
    c.comprobar("3d", 0x403fff)
    c.salto("e9", "cuarta")
    c.bytes.extend(bytes(3 * 4096 - len(c.bytes)))
    c.etiquetas["cuarta"] = len(c.bytes)
    c.imm("bc", PILA + 32)                    # Usar el fondo de la pila y ceder allí
    c.servicio(13)
    c.op("89 c6")
    for pagina in range(PILA, TOPE, 4096):
        c.imm("a1", pagina)
        c.comprobar("3d", 0)
        c.imm("89 35", pagina)
    c.servicio(9)
    c.comprobar("81 fc", PILA + 32)
    for pagina in range(PILA, TOPE, 4096):
        c.imm("39 35", pagina)
        c.salto("0f 85")
    # Búfer válido entre páginas, y dos rechazos al cruzar una guarda.
    c.imm("c7 05", PILA + 4094)
    c.op("4e 58 4b 33")
    for direccion, esperado in ((PILA + 4094, 4), (PILA - 2, 0xffffffff),
                                (TOPE - 2, 0xffffffff), (0x403ffe, 0xffffffff)):
        c.imm("bb", direccion)
        c.imm("b9", 4)
        c.servicio(1)
        c.comprobar("3d", esperado)
    c.salir(60)
    c.bytes.extend(bytes(MAXIMO - 3 - len(c.bytes)))  # terminar añade CLD y UD2
    imagen = c.terminar(nxe3=True)
    assert len(imagen) == 16384
    return imagen

def fallo(caso):
    c = Codigo()
    if caso == "inferior":
        c.imm("bc", PILA)
        c.op("50")                            # PUSH cruza la guarda inferior
    elif caso == "superior":
        c.imm("a3", TOPE)
    else:
        c.imm("a3", 0x401000)                 # Segunda página de código RO
    c.salir(99)
    if caso == "codigo":
        c.bytes.extend(bytes(4096))
    return c.terminar(nxe3=True)

def compilar(carpeta):
    fuente = carpeta / "grande.nxf"
    # Varias páginas de instrucciones NEXTRY, sin rellenar el binario.
    fuente.write_text("funcion inicio\n    entero pid = proceso_actual()\n" +
                      "    afirmar proceso_actual() == pid\n" * 450 +
                      "    entero dato = reservar_pagina()\n    escribir_entero dato, pid\n"
                      "    ceder\n    afirmar leer_entero(dato) == pid\n    finalizar 61\nfin\n",
                      encoding="utf-8")
    salida = carpeta / "grande.nxe"
    subprocess.run(["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File",
                    str(RAIZ / "compilar-usuario.ps1"), "-Nxe3", "-Fuente", str(fuente),
                    "-Salida", str(salida)], cwd=RAIZ, check=True,
                   env={k:v for k,v in os.environ.items() if k.lower()!="psmodulepath"})
    imagen = salida.read_bytes()
    assert 4096 < len(imagen) - 64 <= MAXIMO
    return imagen

def main():
    carpeta = RAIZ / "build/x86/pila-protegida"
    carpeta.mkdir(parents=True, exist_ok=True)
    imagen = programa()
    for n in (0, MAXIMO + 1):
        try:
            empaquetar(elf, bytes(n), nxe3=True)
        except ValueError:
            continue
        raise AssertionError(f"El empaquetador aceptó {n} bytes")
    corrupta = bytearray(imagen)
    corrupta[-1] ^= 1
    cabecera = bytearray(imagen)
    cabecera[25] ^= 1
    archivos = {"max.nxe": imagen, "grande.nxe": compilar(carpeta),
                "mal.nxe": bytes(corrupta), "cab.nxe": bytes(cabecera),
                "largo.nxe": imagen + b"x"}
    fallos = {"inferior": (PILA - 4, 6), "superior": (TOPE, 6), "codigo": (0x401000, 7)}
    archivos.update({nombre+".nxe": fallo(nombre) for nombre in fallos})
    m = Maquina(carpeta, "pila", archivos)
    try:
        m.esperar(0)
        m.comando("volumen montar", b"Volumen NXFS montado")
        for modo in ("cargar", "cargar-amplio"):
            m.comando(f"proceso {modo} inferior.nxe", b"No se pudo cargar proceso.")
        pid = cargar(m, "cargar-extendido", "grande.nxe")
        m.paso(pid, 1)
        m.paso(pid, 3, 61)
        m.liberar(pid)
        memoria = m.comando("mem")
        inicial = libres(m)
        for nombre in ("mal", "cab", "largo"):
            m.comando(f"proceso cargar-extendido {nombre}.nxe", b"No se pudo cargar proceso.")
            assert m.comando("mem") == memoria
        procesos = [cargar(m, "cargar-extendido", "max.nxe") for _ in range(4)]
        assert m.comando("usuario listar").count(b"NXE3 paginas_codigo 4 paginas_pila 4 guardas 2") == 4
        coste = 11 if b"PAE con NX" in memoria else 10
        assert inicial - libres(m) == coste * 4
        m.comando("proceso cargar-extendido max.nxe", b"No se pudo cargar proceso.")
        assert inicial - libres(m) == coste * 4
        for pid in procesos:
            m.paso(pid, 1)
        for pid in reversed(procesos[1:]):
            assert b"NXK3" in m.paso(pid, 3, 60)
            m.liberar(pid)
        for nombre, (direccion, error) in fallos.items():
            pid = cargar(m, "cargar-extendido", nombre+".nxe")
            datos = m.paso(pid, 4).lower()
            assert f"vector 14 error {error} ".encode() in datos, datos
            assert f"direccion 0x{direccion:08x}".encode() in datos, datos
            m.liberar(pid)
        assert b"NXK3" in m.paso(procesos[0], 3, 60)
        m.liberar(procesos[0])
        assert m.comando("mem") == memoria
    finally:
        m.cerrar()
    print("NXE3 OK: cuatro mapas, 16320 bytes, pila de 16 KiB, guardas, RO, cesión y devolución.")

if __name__ == "__main__":
    main()
