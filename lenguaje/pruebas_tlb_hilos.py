"""Ejercita el protocolo de cambios de raíz con hilos de Windows."""
from pathlib import Path
import subprocess

raiz = Path(__file__).resolve().parents[1]
salida = raiz / "build/tlb-hilos"
salida.mkdir(parents=True, exist_ok=True)
exe = salida / "tlb_hilos.exe"
subprocess.run([raiz/"tools/zig/zig.exe", "cc", "-target", "x86-windows-gnu",
                "-O2", "-Wall", "-Wextra", "-Werror", "-Ilib", "kernel/tlb.c",
                "pruebas/tlb_hilos.c", "-o", exe], cwd=raiz, check=True)
subprocess.run([exe], cwd=raiz, check=True, timeout=30)
