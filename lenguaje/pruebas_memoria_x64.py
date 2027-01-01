"""Probar la consola BIOS x64 con y sin NX y con más RAM que la ventana."""
from pathlib import Path
import argparse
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
                    assert b"requiere NX y reloj" in comando(b"proceso crear 1")
                    assert b"SALUD ERROR reloj" in comando(b"salud")
                    assert b"Planificador no disponible" in comando(b"tareas ocho")
                    assert b"Pilas reservadas 0; bytes 0" in comando(b"tareas resumen")
                    assert b"Paginas fisicas libres/total" in comando(b"mem")
                    print("BIOS x64 sin PIT: consola operativa y tareas rechazadas sin reservar",flush=True)
                    return
                libres = int(re.search(rb"PAGINAS LIBRES: (\d+)", arranque)[1])
                assert (min(31744,mib)-10)*256 <= libres <= (min(31744,mib)-8)*256
                if mib>1024:
                    assert int(re.search(rb"RAM BIOS KiB: (\d+)", arranque)[1])>1024*1024
                salud = comando(b"salud")
                assert f"SALUD OK libres={libres} prestadas=0 ".encode() in salud
                assert b"guardas=8" in salud and b"IDT TSS IST X64 OK" in arranque
                mem = comando(b"mem")
                assert (b"WP y NX." if nx else b"x64: WP.") in mem
                assert f"(4 KiB): {libres} / {libres}".encode() in mem
                assert comando(b"salud")==salud
                if not nx:
                    assert b"requiere NX y reloj" in comando(b"proceso crear 1")
                else:
                    for n in (0,129,4294967296):
                        assert b"No se pudo crear" in comando(f"proceso crear {n}".encode())
                    def crear(pulsos=3):
                        salida=comando(f"proceso crear {pulsos}".encode())
                        return int(re.search(rb"PID x64 (\d+)",salida)[1])
                    ids=[crear() for _ in range(8)]
                    assert len(set(ids))==8
                    assert b"No se pudo crear" in comando(b"proceso crear 1")
                    assert b"Conservados" in comando(b"proceso demo")
                    assert f"SALUD OK libres={libres-56} prestadas=56 ".encode() in comando(b"salud")
                    for n in (0,1025):
                        assert b"No se pudo planificar" in comando(f"proceso ejecutar {n}".encode())
                    assert b"Quedan procesos pendientes" in comando(b"proceso ejecutar 8")
                    lista=comando(b"proceso listar")
                    assert lista.count(b" listo desalojos 1 CPU 0 ")==8, lista
                    assert lista.count(b" banco 16 " if mib>15360 else b" banco 8 " if mib>7168 else b" banco 4 " if mib>3072 else b" banco 1 ")==8,lista
                    assert b"Sin procesos pendientes" in comando(b"proceso ejecutar")
                    lista=comando(b"proceso listar")
                    for pid in ids:
                        patron=rf"PID {pid} terminado desalojos (\d+) resultado 0x{0x1234567800000000|pid:016X}"
                        m=re.search(patron.encode(),lista)
                        assert m and int(m[1])>=3,lista
                    baja=f"proceso liberar {ids[0]}".encode()
                    assert b"Proceso x64 liberado" in comando(baja)
                    nuevo=crear()
                    assert nuevo not in ids and b"PID x64 no valido" in comando(baja)
                    assert b"Proceso x64 liberado" in comando(f"proceso cancelar {nuevo}".encode())
                    assert b"Procesos x64 liberados" in comando(b"proceso limpiar")
                    assert b"Sin procesos x64" in comando(b"proceso listar")
                    assert b"Seis fallos CPL3 contenidos" in comando(b"usuario fallos")
                    assert b"dos procesos aislados" in comando(b"proceso preempcion")
                    # Un presupuesto impar deja el cursor a mitad del grupo.
                    # Al reanudar, cada PID debe recibir su turno sin reiniciar el reparto.
                    largos=[crear(128) for _ in range(4)]
                    for total in (127,254,381,508):
                        assert b"Quedan procesos pendientes" in comando(b"proceso ejecutar 127")
                        lista=comando(b"proceso listar")
                        for i,pid in enumerate(largos):
                            turnos=total//4+(i<total%4)
                            assert f"PID {pid} listo desalojos {turnos} CPU 0 ".encode() in lista,lista
                    assert b"Sin procesos pendientes" in comando(b"proceso ejecutar")
                    lista=comando(b"proceso listar")
                    for pid in largos:
                        patron=rf"PID {pid} terminado desalojos (\d+) resultado 0x{0x1234567800000000|pid:016X}"
                        m=re.search(patron.encode(),lista)
                        assert m and int(m[1])>=128,lista
                    assert b"Procesos x64 liberados" in comando(b"proceso limpiar")
                    print("BIOS x64 CPL3: cuatro procesos, 512 desalojos o mas, PID y fallos OK",flush=True)
                assert comando(b"salud")==salud
                def ticks():
                    return int(re.search(rb"Ticks PIT x64 \(~100 Hz\): (\d+)",comando(b"tiempo"))[1])
                inicio=ticks()
                assert b"Ocho tareas:" in comando(b"tareas ocho")
                assert b"guardas=16" in comando(b"salud")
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
    p=argparse.ArgumentParser()
    p.add_argument("--memoria-alta",action="store_true")
    if p.parse_args().memoria_alta:
        probar(17408, True)
    probar(32, False)
    probar(1152, True)
    probar(5120, True)
    probar(9216, True)
    probar(64, True, pit=False)
