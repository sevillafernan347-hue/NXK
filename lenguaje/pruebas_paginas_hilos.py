"""Concurrencia del asignador físico con hilos nativos en Windows x86."""
from pathlib import Path
import subprocess

raiz = Path(__file__).resolve().parents[1]
salida = raiz / "build/paginas-hilos"
salida.mkdir(parents=True, exist_ok=True)
exe = salida / "paginas_hilos.exe"
subprocess.run([raiz/"tools/zig/zig.exe", "cc", "-target", "x86-windows-gnu",
                "-O2", "-Wall", "-Wextra", "-Werror", "-Ilib", "kernel/paginas.c",
                "pruebas/paginas_hilos.c", "-o", exe], cwd=raiz, check=True)
subprocess.run([exe], cwd=raiz, check=True, timeout=45)
