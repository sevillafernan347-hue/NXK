"""Probar la consola BIOS x64 con y sin NX y con más RAM que la ventana."""
from pathlib import Path
import re
import subprocess
import tempfile
import time

raiz = Path(__file__).resolve().parents[1]
qemu = raiz/"tools/qemu/qemu-system-x86_64.exe"


def probar(mib, nx):
    cpu = "qemu64," + ("+nx" if nx else "-nx")
    args = [qemu, "-machine", "pc", "-accel", "tcg", "-cpu", cpu, "-m", f"{mib}M",
            "-drive", "file=build/nxk.img,format=raw,if=ide,snapshot=on",
            "-display", "none", "-serial", "stdio", "-monitor", "none", "-no-reboot"]
    with tempfile.TemporaryDirectory(dir=raiz/"build") as tmp:
        serie = Path(tmp)/"serie"
        with serie.open("wb") as log, subprocess.Popen(
                args, cwd=raiz, stdin=subprocess.PIPE, stdout=log) as vm:
            def leer(inicio):
                limite = time.monotonic()+15
                while vm.poll() is None and time.monotonic()<limite:
                    texto = serie.read_bytes()[inicio:]
                    if b"nxk> " in texto:
                        return texto
                    time.sleep(.025)
                raise RuntimeError(f"Sin consola x64 {cpu}: {serie.read_bytes()[-400:]!r}")

            def comando(orden):
                inicio = serie.stat().st_size
                for b in orden+b"\n":
                    vm.stdin.write(bytes([b]))
                    vm.stdin.flush()
                    time.sleep(.01)
                return leer(inicio)

            try:
                arranque = leer(0)
                libres = int(re.search(rb"PAGINAS LIBRES: (\d+)", arranque)[1])
                assert (min(1024,mib)-10)*256 <= libres <= (min(1024,mib)-8)*256
                if mib>1024:
                    assert int(re.search(rb"RAM BIOS KiB: (\d+)", arranque)[1])>1024*1024
                salud = comando(b"salud")
                assert f"SALUD OK libres={libres} prestadas=0 ".encode() in salud
                assert b"guardas=6" in salud and b"IDT TSS IST X64 OK" in arranque
                mem = comando(b"mem")
                assert (b"WP y NX." if nx else b"x64: WP.") in mem
                assert f"(4 KiB): {libres} / {libres}".encode() in mem
                assert comando(b"salud")==salud
                print(f"BIOS x64 {cpu} {mib} MiB: mem y salud OK, {libres} libres",flush=True)
            finally:
                if vm.poll() is None:
                    vm.kill()


if __name__=="__main__":
    probar(32, False)
    probar(1152, True)
