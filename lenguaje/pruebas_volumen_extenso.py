"""Compila el lector NXFS real y prueba un volumen NXFS2 con datos extensos."""
from pathlib import Path
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from crear_volumen import crear

raiz = Path(__file__).resolve().parents[1]
salida = raiz / 'build/nxfs-host'
salida.mkdir(parents=True, exist_ok=True)
fixture = salida / 'prueba-extensa.img'
contenido = bytes(i % 251 for i in range(70000))
imagen = crear({'grande': contenido, 'vacio': b'', 'corto': b'NXFS2'})
assert int.from_bytes(imagen[4:8], 'little') == 2
fixture.write_bytes(imagen)
doble = salida / 'catalogos.img'
doble.write_bytes(crear({'grande': contenido, 'vacio': b'', 'corto': b'NXFS2'}, catalogo_doble=True))
fuentes = [
    str(raiz / 'pruebas/volumen_extenso.c'),
    str(raiz / 'kernel/volumen.c'),
]
comun = [
    str(raiz / 'tools/zig/zig.exe'), 'cc', '-O2', '-UNDEBUG', '-Wall', '-Wextra', '-Werror',
    '-DNXK_VOLUMEN_PRUEBA_HOST',
    '-I', str(raiz / 'lib'),
]
# UBSan con trampas termina el proceso ante el primer error, sin DLL adicional.
exe = salida / 'volumen_extenso_ubsan.exe'
subprocess.run(comun + ['-fsanitize=undefined', '-fsanitize-trap=undefined']
               + fuentes + ['-o', str(exe)], cwd=raiz, check=True)
subprocess.run([str(exe), str(fixture), str(doble)], cwd=raiz, check=True, timeout=45)
