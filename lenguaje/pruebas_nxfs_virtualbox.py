"""Lee NXFS2 o las dos generaciones NXFC1 en una VM BIOS desechable de VirtualBox."""
import argparse
import os
from pathlib import Path
import shutil
import socket
import subprocess
import sys
import tempfile
import time
import uuid

sys.path.insert(0, str(Path(__file__).resolve().parent))
from crear_volumen import crear

raiz = Path(__file__).resolve().parents[1]
vbox = shutil.which('VBoxManage') or str(Path(os.environ['ProgramFiles']) /
                                        'Oracle/VirtualBox/VBoxManage.exe')


def comando(*argumentos):
    return subprocess.run([vbox, *map(str, argumentos)], check=True,
                          capture_output=True, text=True, timeout=60)


def leer_consola(canal, log):
    datos = bytearray()
    plazo = time.monotonic() + 60
    while not datos.endswith(b'nxk> '):
        canal.settimeout(max(0.1, plazo - time.monotonic()))
        bloque = canal.recv(8192)
        if not bloque or time.monotonic() >= plazo:
            raise RuntimeError('Consola incompleta. Consulta el registro serie.')
        datos.extend(bloque)
        log.write(bloque)
    return bytes(datos).replace(b'\r\n', b'\n')


def enviar(canal, log, orden):
    for byte in orden + b'\n':
        canal.sendall(bytes([byte]))
        time.sleep(0.004)
    return leer_consola(canal, log)


def probar(catalogo_doble=False):
    arranque = raiz / 'build/x86/nxk.img'
    if not arranque.is_file():
        raise SystemExit('Primero construye la imagen x86 con build.ps1.')
    # Cada ejecución dispone exclusivamente de estas dos copias y su UUID.
    carpeta = Path(tempfile.mkdtemp(prefix='nxfs-vbox-', dir=raiz / 'build'))
    ident = str(uuid.uuid4())
    patron = bytes(65 + (i * 11 + i // 509) % 26 for i in range(70000))
    volumen = carpeta / 'nxfs.img'
    anteriores = {'prueba.txt': b'ARCHIVO_ANTERIOR'} if catalogo_doble else None
    volumen.write_bytes(crear({'prueba.txt': patron}, catalogo_doble=catalogo_doble,
                              anteriores=anteriores))
    activo = False
    medios = []
    comando('createvm', '--name', 'NXK-' + ident, '--uuid', ident, '--ostype',
            'Other', '--basefolder', carpeta, '--register')
    try:
        with socket.socket() as servidor:
            servidor.bind(('127.0.0.1', 0))
            servidor.listen(1)
            servidor.settimeout(45)
            puerto = servidor.getsockname()[1]
            comando('modifyvm', ident, '--memory', '64', '--cpus', '1', '--firmware', 'bios',
                    '--boot1', 'disk', '--nic1', 'none', '--uart1', '0x3f8', '4',
                    '--uart-mode1', 'tcpclient', f'127.0.0.1:{puerto}')
            comando('storagectl', ident, '--name', 'IDE', '--add', 'ide', '--controller', 'PIIX4')
            for unidad, imagen in enumerate((arranque, volumen)):
                vdi = carpeta / f'unidad{unidad}.vdi'
                comando('convertfromraw', imagen, vdi, '--format', 'VDI')
                medios.append(vdi)
                comando('storageattach', ident, '--storagectl', 'IDE', '--port', '0',
                        '--device', unidad, '--type', 'hdd', '--medium', vdi)
            comando('startvm', ident, '--type', 'headless')
            activo = True
            canal, _ = servidor.accept()
            with canal, (carpeta / 'serial.log').open('wb') as log:
                leer_consola(canal, log)
                assert b'Volumen NXFS montado' in enviar(canal, log, b'volumen montar')
                assert b'prueba.txt: OK' in enviar(canal, log, b'volumen verificar')
                orden = b'volumen leer prueba.txt'
                assert enviar(canal, log, orden) == orden + b'\n' + patron + b'\nnxk> '
                if catalogo_doble:
                    assert b'NXFC1 banco 1, generacion 1' in enviar(canal, log, b'volumen montar anterior')
                    assert enviar(canal, log, orden) == orden + b'\nARCHIVO_ANTERIOR\nnxk> '
                print(f'VirtualBox BIOS/PIIX4 64 MiB: 70000 bytes exactos. {carpeta}')
    finally:
        if activo:
            comando('controlvm', ident, 'poweroff')
        comando('unregistervm', ident)
        for medio in medios:
            comando('closemedium', 'disk', medio)


if __name__ == '__main__':
    opciones = argparse.ArgumentParser()
    opciones.add_argument('--catalogo-doble', action='store_true')
    try:
        probar(opciones.parse_args().catalogo_doble)
    except subprocess.CalledProcessError as error:
        raise SystemExit(error.stderr or error.stdout) from error
