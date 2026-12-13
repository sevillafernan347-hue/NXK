"""Enlaza la persistencia real con un disco simulado en memoria."""
from pathlib import Path
import subprocess

raiz = Path(__file__).resolve().parents[1]
carpeta = raiz / "build/persistencia-host"
carpeta.mkdir(parents=True, exist_ok=True)
ejecutable = carpeta / "confirmacion.exe"
subprocess.run([
    str(raiz / "tools/zig/zig.exe"), "cc", "-O2", "-UNDEBUG", "-Wall", "-Wextra", "-Werror",
    "-DNXK_PERSISTENCIA_PRUEBA_HOST", "-fsanitize=undefined", "-fsanitize-trap=undefined",
    "-Ilib", "pruebas/persistencia_confirmacion.c", "kernel/persistencia.c", "-o", str(ejecutable),
], cwd=raiz, check=True)
subprocess.run([str(ejecutable)], cwd=raiz, check=True, timeout=30)
