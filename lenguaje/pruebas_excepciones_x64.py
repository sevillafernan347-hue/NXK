"""Contrastar la salida fatal sin recuperación con la autoprueba x64."""
import argparse
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

RAIZ = Path(__file__).resolve().parents[1]
QEMU = RAIZ/"tools/qemu"
FALLO = RAIZ/"build/x64-excepcion-314"


def ejecutar(medio, cpu="qemu64"):
    orden = [QEMU/"qemu-system-x86_64.exe", "-machine", "pc", "-accel", "tcg",
             "-cpu", cpu, "-m", "64M", "-display", "none", "-monitor", "none",
             "-serial", "stdio", "-no-reboot", "-device", "isa-debug-exit,iobase=0xf4,iosize=0x04"]
    return subprocess.run(orden+medio, capture_output=True, timeout=40)


def bios(imagen):
    return ["-drive", f"file={imagen.as_posix()},format=raw,if=ide,snapshot=on", "-boot", "c"]


def comprobar_fallo(medio, firmware, tope=0x81000):
    r = ejecutar(medio)
    texto = r.stdout.replace(b"\r", b"")
    # Vector 14 por escritura supervisora en la guarda, con RSP en su límite.
    if (r.returncode!=37 or texto.count(b"NXK: EXCEPCION X64.")!=1 or
        b"VECTOR: 0x0000000E ERROR: 0x0000000000000002\n" not in texto or
        not re.search(rb"RIP: 0x000000000001[0-9A-F]{4} RSP: "+f"0x{tope:016X}\n".encode(),texto) or
        f"CR2: 0x{tope-8:016X}\n".encode() not in texto or b"nxk> " in texto or b"BOOT PASS" in texto):
        raise RuntimeError(f"{firmware} {r.returncode}: {texto[-600:]!r} {r.stderr[-200:]!r}")
    print(f"{firmware} x64: fallo de pila registrado en IST sin reanudar", flush=True)


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--uefi", action="store_true")
    args = p.parse_args()
    r = ejecutar(bios(RAIZ/"build/nxk-test.img"), "qemu64,-nx")
    if (r.returncode!=33 or b"NXK: CPL3 X64 SIN NX RECHAZADO" not in r.stdout or
        b"NXK: SONDAS X64 OK" not in r.stdout or
        b"NXK: RELOJ IRQ X64 OK" not in r.stdout or b"NXK: TAREAS X64 OK" not in r.stdout or
        b"NXK: X64 WP OK" not in r.stdout or b"NXK: BOOT PASS" not in r.stdout):
        raise RuntimeError(f"Sondas sin NX: {r.returncode} {r.stdout[-500:]!r}")
    print("BIOS x64: sondas sin NX y retorno al arranque OK", flush=True)
    comprobar_fallo(bios(FALLO/"nxk.img"), "BIOS")
    if args.uefi:
        with tempfile.TemporaryDirectory(dir=RAIZ/"build") as temporal:
            variables = Path(temporal)/"vars.fd"
            shutil.copyfile(QEMU/"share/edk2-i386-vars.fd", variables)
            codigo = QEMU/"share/edk2-x86_64-code.fd"
            medio=[
                "-drive", f"if=pflash,unit=0,format=raw,readonly=on,file={codigo.as_posix()}",
                "-drive", f"if=pflash,unit=1,format=raw,file={variables.as_posix()}",
                "-drive", f"if=ide,format=raw,snapshot=on,file=fat:ro:{(FALLO/'uefi').as_posix()}",
            ]
            comprobar_fallo(medio,"UEFI")
            # EDK2 con cuatro CPU ya ocupa la base de pila original.
            shutil.copyfile(QEMU/"share/edk2-i386-vars.fd",variables)
            comprobar_fallo(medio+["-smp","4"],"UEFI 4 CPU, pila alternativa",0x71000)


if __name__=="__main__":
    main()
