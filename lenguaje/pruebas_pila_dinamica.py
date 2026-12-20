"""Pruebas CPL3 de crecimiento, aislamiento y rechazo de saltos de pila."""
import os
from pathlib import Path
import re
import struct
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from pruebas_dependencias import Codigo, Maquina, empaquetar
from pruebas_ventana_extendida import cargar, libres

RAIZ = Path(__file__).resolve().parents[1]
PAGINA = 4096
TOPE = 0x415000
BASE = TOPE - 16 * PAGINA

def crecer():
    c = Codigo()
    c.comprobar("81 fc", TOPE)
    c.servicio(13)
    c.op("89 c6")  # ESI = ID propio
    c.imm("bc", TOPE - PAGINA)
    # PUSH cruza el borde. El reintento debe conservar selectores nulos,
    # registros y banderas DF/CF. Los accesos a la pila usan SS.
    c.op("31 c0 8e d8 8e c0 8e e0 8e e8 fd f9 56 9c 5f fc")
    c.op("81 e7 01 04 00 00")
    c.comprobar("81 ff", 0x401)
    for selector in ("d8", "c0", "e0", "e8"):
        c.op("31 c0 8c " + selector)
        c.comprobar("3d", 0)
    c.imm("b8", 51)
    c.op("8e d8 8e c0 8e e0 8e e8 58 39 f0")
    c.salto("0f 85")
    c.servicio(9)
    for paginas in range(2, 17):
        c.imm("bc", TOPE - paginas * PAGINA)
        if paginas == 3:
            # Forzar una cesión entre ajustar ESP y tocar la página.
            # El núcleo debe aceptar el marco sin adelantar la reserva.
            c.servicio(9)
        c.op("89 34 24")  # MOV [ESP], ESI
        c.comprobar("81 7c 24 04", 0)  # El resto del marco llega limpio.
    c.servicio(9)
    c.servicio(13)
    c.op("39 f0")
    c.salto("0f 85")
    for paginas in range(2, 17):
        c.imm("39 35", TOPE - paginas * PAGINA)
        c.salto("0f 85")
    c.salir(61)
    return c.terminar(nxe3=True, dinamica=True)

def recortar(c, esperado, argumento=0, longitud=0):
    c.imm("bb", 4)
    c.imm("b9", argumento)
    c.imm("ba", longitud)
    c.servicio(29)
    c.comprobar("3d", esperado)

def ciclo_recorte(lectura=False):
    c = Codigo()
    c.servicio(13)
    c.op("89 c6")  # Conservar el ID entre cesiones y en las páginas activas.
    for n in range(1, 17):
        c.imm("bc", TOPE - n*PAGINA)
        c.op("89 34 24")
    if lectura:
        # Tocar la página, retirarla y releer sin cambiar CR3 ni ceder.
        c.imm("bc", TOPE)
        recortar(c, 15)
        c.imm("a1", BASE)
        c.salir(99)
        return c.terminar(nxe3=True, dinamica=True)
    c.servicio(9)
    c.imm("bc", TOPE - 3*PAGINA + 31)
    recortar(c, 0xffffffff, argumento=1)
    recortar(c, 0xffffffff, longitud=1)
    recortar(c, 12)  # Un byte dentro del margen obliga a conservar cuatro.
    recortar(c, 0)
    c.servicio(9)
    c.imm("bc", TOPE - 3*PAGINA + 32)
    recortar(c, 1)
    for n in range(1, 4):
        c.imm("39 35", TOPE - n*PAGINA)
        c.salto("0f 85")
    c.servicio(9)
    c.imm("bc", TOPE)
    recortar(c, 2)
    recortar(c, 0)
    c.servicio(9)
    # Volver a usar cada página. Escribir otro byte fuerza crecimiento
    # antes de comprobar que el marcador del uso anterior se borró.
    for n in range(2, 17):
        c.imm("bc", TOPE - n*PAGINA)
        c.op("89 74 24 04")
        c.comprobar("81 3c 24", 0)
    c.imm("39 35", TOPE - PAGINA)
    c.salto("0f 85")
    c.servicio(9)
    c.salir(62)
    return c.terminar(nxe3=True, dinamica=True)

def perfil_fijo(nxe3):
    c = Codigo()
    recortar(c, 0xffffffff)
    c.salir(62)
    return c.terminar(nxe3=nxe3)

def probar_recorte(m):
    inicial = libres(m)
    for archivo in ("fijo2.nxe", "fijo3.nxe"):
        pid = cargar(m, "cargar-extendido", archivo)
        m.paso(pid, 3, 62)
        m.liberar(pid)
    ids = [cargar(m, "cargar-extendido", "ciclo.nxe") for _ in range(2)]
    base = libres(m)
    for n in (16, 4, 3, 1, 16):
        for pid in ids:
            m.paso(pid, 1)
            assert paginas(m, pid) == n
        assert libres(m) == base - 2*(n-1)
    pid = cargar(m, "cargar-extendido", "ausente.nxe")
    datos = m.paso(pid, 4).lower()
    assert b"vector 14 error 4 " in datos and b"direccion 0x00405000" in datos, datos
    assert paginas(m, pid) == 1
    m.liberar(pid)
    for pid in ids:
        m.paso(pid, 3, 62)
        m.liberar(pid)
    assert libres(m) == inicial

def fallo(esp, direccion, lectura=False):
    c = Codigo()
    c.imm("bc", esp)
    c.imm("a1" if lectura else "a3", direccion)
    c.salir(99)
    return c.terminar(nxe3=True, dinamica=True)

def compilar(carpeta, nombre="ventana_extendida", archivo="ejemplo.nxe"):
    salida = carpeta / archivo
    fuente = RAIZ / "lenguaje/ejemplos" / (nombre + ".nxf")
    subprocess.run(["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File",
                    str(RAIZ / "compilar-usuario.ps1"), "-PilaDinamica", "-Fuente",
                    str(fuente), "-Salida", str(salida)],
                   cwd=RAIZ, check=True, env={k:v for k,v in os.environ.items() if k.lower()!="psmodulepath"})
    imagen = salida.read_bytes()
    assert struct.unpack_from("<I", imagen, 24)[0] == 81920
    return imagen

def paginas(m, pid):
    linea = next(l for l in m.comando("usuario listar").splitlines()
                 if f"Programa privado ID {pid} ".encode() in l)
    return int(re.search(rb"paginas_pila (\d+) guardas 2 dinamica max_paginas 16", linea)[1])

def marco_compilado(carpeta, paginas_marco):
    # El puente C permite crear un marco local fijo de varias páginas.
    # Enlazar con el runtime de la aplicación NEXTRY recién compilada.
    zig = RAIZ / "tools/zig/zig.exe"
    runtime = carpeta / "ejemplo-usuario-intermedios/runtime.o"
    fuente = carpeta / "marco.c"
    fuente.write_text("""
#include "nxk_es.h"
__attribute__((noinline)) static unsigned usar_marco(void) {
    volatile unsigned char bloque[PAGINAS * 4096];
    __asm__ volatile("" :: "r"(bloque) : "memory");
    bloque[0]=61;
    bloque[sizeof(bloque)-1]=62;
    if (nxk_es_recortar_pila()!=0) nxk_es_finalizar(98);
    nxk_es_ceder();
    return bloque[0]+bloque[sizeof(bloque)-1];
}
void nxk_es_inicio(void) {
    unsigned resultado=usar_marco();
    if (nxk_es_recortar_pila()!=PAGINAS) nxk_es_finalizar(97);
    nxk_es_ceder();
    nxk_es_finalizar(resultado);
}
""", encoding="utf-8")
    subprocess.run([zig, "cc", "-target", "x86-freestanding-none", "-ffreestanding",
                    "-fno-stack-protector", "-fno-pic", "-mno-sse", "-mno-sse2",
                    "-Xclang", "-fstack-clash-protection", "-Os", "-Werror",
                    "-I", RAIZ/"lib", f"-DPAGINAS={paginas_marco}", "-c", fuente,
                    "-o", "marco.o"], cwd=carpeta, check=True)
    for extension in ("elf", "bin"):
        formato = ["--oformat=binary"] if extension=="bin" else []
        subprocess.run([zig, "ld.lld", "--gc-sections", "--defsym=nxk_nxe3=1", "-T",
                        RAIZ/"lenguaje/usuario.ld", *formato, runtime, "marco.o",
                        "-o", "marco."+extension], cwd=carpeta, check=True)
    return empaquetar((carpeta/"marco.elf").read_bytes(), (carpeta/"marco.bin").read_bytes(),
                      nxe3=True, dinamica=True)

def probar_marcos(carpeta):
    archivos = {"grande.nxe": marco_compilado(carpeta, 6),
                "exceso.nxe": marco_compilado(carpeta, 18)}
    m = Maquina(carpeta, "marcos", archivos)
    try:
        m.esperar(0)
        m.comando("volumen montar", b"Volumen NXFS montado")
        grande = cargar(m, "cargar-extendido", "grande.nxe")
        m.paso(grande, 1)
        assert paginas(m, grande)==7
        antes = libres(m)
        exceso = cargar(m, "cargar-extendido", "exceso.nxe")
        datos = m.paso(exceso, 4)
        assert b"vector 14 error 6 " in datos and b"direccion 0x00404" in datos, datos
        assert paginas(m, exceso)==16
        m.liberar(exceso)
        assert libres(m)==antes
        m.paso(grande, 1)
        assert paginas(m, grande)==1 and libres(m)==antes+6
        m.paso(grande, 3, 123)
        m.liberar(grande)
    finally:
        m.cerrar()

def main():
    carpeta = RAIZ / "build/x86/pila-dinamica"
    carpeta.mkdir(parents=True, exist_ok=True)
    borde = TOPE - PAGINA
    casos = {
        "salto": (borde-2*PAGINA, borde-2*PAGINA, 6),
        "lejos": (TOPE, borde-4, 6),
        "lectura": (borde, borde-4, 4),
        "arriba": (TOPE, TOPE, 6),
        "guarda": (BASE, BASE-4, 6),
        "sobre": (BASE-2*PAGINA, BASE-2*PAGINA, 7),
    }
    archivos = {"crecer.nxe": crecer(), "ejemplo.nxe": compilar(carpeta)}
    # El catálogo de cada volumen NXFS admite hasta ocho entradas.
    recortes = {"fijo2.nxe": perfil_fijo(False), "fijo3.nxe": perfil_fijo(True),
                "ciclo.nxe": ciclo_recorte(), "ausente.nxe": ciclo_recorte(True),
                "corto.nxe": compilar(carpeta, "recorte_pila", "corto.nxe")}
    m = Maquina(carpeta, "recorte", recortes)
    try:
        m.esperar(0)
        m.comando("volumen montar", b"Volumen NXFS montado")
        pid = cargar(m, "cargar-extendido", "corto.nxe")
        m.paso(pid, 1)
        m.paso(pid, 3, 58)
        m.liberar(pid)
        probar_recorte(m)
    finally:
        m.cerrar()
    archivos.update({nombre+".nxe": fallo(esp, direccion, error==4)
                     for nombre,(esp,direccion,error) in casos.items()})
    m = Maquina(carpeta, "dinamica", archivos)
    try:
        m.esperar(0)
        m.comando("volumen montar", b"Volumen NXFS montado")
        pid = cargar(m, "cargar-extendido", "ejemplo.nxe")
        m.paso(pid, 1)
        m.paso(pid, 3, 58)
        m.liberar(pid)
        memoria = m.comando("mem")
        inicial = libres(m)
        ids = [cargar(m, "cargar-extendido", "crecer.nxe") for _ in range(2)]
        fijo = 5 if b"PAE con NX" in memoria else 4
        assert inicial - libres(m) == 2*fijo
        for n in (1, 2, 2, 16):
            for pid in ids:
                if n > 1:
                    m.paso(pid, 1)
                assert paginas(m, pid) == n
            assert inicial - libres(m) == 2*(fijo+n-1)
        m.paso(ids[1], 3, 61)
        m.liberar(ids[1])
        for nombre, (_,direccion,error) in casos.items():
            pid = cargar(m, "cargar-extendido", nombre+".nxe")
            datos = m.paso(pid, 4).lower()
            assert f"vector 14 error {error} ".encode() in datos, datos
            assert f"direccion 0x{direccion:08x}".encode() in datos, datos
            assert paginas(m, pid) == 1
            m.liberar(pid)
        m.paso(ids[0], 3, 61)
        m.liberar(ids[0])
        assert m.comando("mem") == memoria
    finally:
        m.cerrar()
    probar_marcos(carpeta)
    print("PILA DINÁMICA OK: crecimiento, recorte 16/4/3/1/16, TLB, segmentos, saltos y guardas.")

if __name__ == "__main__":
    main()
