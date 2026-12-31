"""Concurrencia del asignador físico con hilos nativos en Windows x86 y x64."""
from pathlib import Path
import subprocess
import sys

raiz = Path(__file__).resolve().parents[1]
salida = raiz / "build/paginas-hilos"
salida.mkdir(parents=True, exist_ok=True)
alta = "--x64" in sys.argv
exe = salida / ("paginas_hilos64.exe" if alta else "paginas_hilos.exe")
destino = "x86_64-windows-gnu" if alta else "x86-windows-gnu"
subprocess.run([raiz/"tools/zig/zig.exe", "cc", "-target", destino,
                "-O2", "-Wall", "-Wextra", "-Werror", "-Ilib", "kernel/paginas.c",
                "pruebas/paginas_hilos.c", "-o", exe], cwd=raiz, check=True)
subprocess.run([exe], cwd=raiz, check=True, timeout=45)
