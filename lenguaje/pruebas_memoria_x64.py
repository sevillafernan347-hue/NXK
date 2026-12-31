"""Probar la consola BIOS x64 con y sin NX y con más RAM que la ventana."""
from pathlib import Path
import re
import subprocess
import tempfile
import time

raiz = Path(__file__).resolve().parents[1]
qemu = raiz/"tools/qemu/qemu-system-x86_64.exe"


def probar(mib, nx, pit=True):
    cpu = "qemu64," + ("+nx" if nx else "-nx")
    args = [qemu, "-machine", "pc" if pit else "pc,pit=off", "-accel", "tcg", "-cpu", cpu, "-m", f"{mib}M",
            "-drive", "file=build/nxk.img,format=raw,if=ide,snapshot=on",
            "-display", "none", "-serial", "stdio", "-monitor", "none", "-no-reboot"]
    with tempfile.TemporaryDirectory(dir=raiz/"build") as tmp:
        serie = Path(tmp)/"serie"
        with serie.open("wb") as log, subprocess.Popen(
                args, cwd=raiz, stdin=subprocess.PIPE, stdout=log) as vm:
            def leer(inicio):
                limite = time.monotonic()+(15 if pit else 35)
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
                if not pit:
                    assert b"PIT no disponible, consola por sondeo" in arranque
                    assert b"PIT no disponible." in comando(b"tiempo")
                    assert b"SALUD ERROR reloj" in comando(b"salud")
                    assert b"Planificador no disponible" in comando(b"tareas ocho")
                    assert b"Pilas reservadas 0; bytes 0" in comando(b"tareas resumen")
                    assert b"Paginas fisicas libres/total" in comando(b"mem")
                    print("BIOS x64 sin PIT: consola operativa y tareas rechazadas sin reservar",flush=True)
                    return
                libres = int(re.search(rb"PAGINAS LIBRES: (\d+)", arranque)[1])
                assert (min(1024,mib)-10)*256 <= libres <= (min(1024,mib)-8)*256
                if mib>1024:
                    assert int(re.search(rb"RAM BIOS KiB: (\d+)", arranque)[1])>1024*1024
                salud = comando(b"salud")
                assert f"SALUD OK libres={libres} prestadas=0 ".encode() in salud
                assert b"guardas=7" in salud and b"IDT TSS IST X64 OK" in arranque
                mem = comando(b"mem")
                assert (b"WP y NX." if nx else b"x64: WP.") in mem
                assert f"(4 KiB): {libres} / {libres}".encode() in mem
                assert comando(b"salud")==salud
                def ticks():
                    return int(re.search(rb"Ticks PIT x64 \(~100 Hz\): (\d+)",comando(b"tiempo"))[1])
                inicio=ticks()
                assert b"Ocho tareas:" in comando(b"tareas ocho")
                assert b"guardas=15" in comando(b"salud")
                base=comando(b"salud")
                for orden,marca in (
                        (b"tareas preparar",b"Ocho tareas preparadas"),
                        (b"tareas turno",b"Quedan tareas pendientes"),
                        (b"tareas ejecutar",b"Tareas pendientes completadas"),
                        (b"tareas limpiar",b"Lote de tareas liberado"),
                        (b"tareas flujo",b"16 mensajes"),
                        (b"tareas resultados",b"Resultado 42"),
                        (b"tareas bloqueos",b"Ciclos de envio"),
                        (b"mutex",b"32 operaciones protegidas"),
                        (b"mutex recuperar",b"Abandono detectado"),
                        (b"mutex cola",b"Mutex FIFO: relevo"),
                        (b"semaforos",b"32 operaciones verificadas"),
                        (b"tareas cancelar 4294967296",b"No se pudo cancelar"),
                        (b"tareas ocho",b"Ocho tareas:")):
                    respuesta=comando(orden)
                    assert marca in respuesta, (orden,respuesta)
                resumen=comando(b"tareas resumen")
                assert b"registradas 0; pendientes 0" in resumen, resumen
                assert b"Pilas reservadas 8; bytes 131072; mensajes en buzones 0" in resumen, resumen
                assert comando(b"salud")==base and ticks()>inicio
                print(f"BIOS x64 {cpu}: reloj, tareas, IPC, mutex, semaforos y reutilizacion OK", flush=True)
                print(f"BIOS x64 {cpu} {mib} MiB: mem y salud OK, {libres} libres",flush=True)
            finally:
                if vm.poll() is None:
                    vm.kill()


if __name__=="__main__":
    probar(32, False)
    probar(1152, True)
    probar(64, True, pit=False)
