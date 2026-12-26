"""Contrastar la enumeración x86 de la imagen normal con SeaBIOS."""
from pathlib import Path
import subprocess
import tempfile
import time

raiz = Path(__file__).resolve().parents[1]
qemu = raiz/"tools/qemu/qemu-system-i386.exe"
with tempfile.TemporaryDirectory(dir=raiz/"build") as directorio:
    carpeta = Path(directorio)
    for nombre in ("madt","acpi"):
        exe = carpeta/(nombre+".exe")
        subprocess.run([raiz/"tools/zig/zig.exe", "cc", "-target", "x86-windows-gnu",
                        "-Wall", "-Wextra", "-Werror", "-Ilib", "kernel/madt.c",
                        f"pruebas/{nombre}.c", "-o", exe], cwd=raiz, check=True)
        subprocess.run([exe], check=True, timeout=10)
    for n in (1,2,4,8,9,0):
        maquina = "pc" if n else "pc,acpi=off"
        esperado = (f"NXK: ACPI CPU detectadas {n} APIC " + " ".join(map(str,range(n)))
                    if n else "NXK: ACPI sin topologia, una CPU")
        serie = carpeta/"salida.log"
        with serie.open("wb") as salida:
            vm = subprocess.Popen([qemu, "-machine", maquina, "-accel", "tcg",
                                   "-cpu", "qemu32", "-smp", str(n or 1), "-m", "64M",
                                   "-drive", "file=build/x86/nxk.img,format=raw,if=ide,snapshot=on",
                                   "-display", "none", "-monitor", "none", "-serial", "stdio",
                                   "-no-reboot"], cwd=raiz, stdout=salida, stdin=subprocess.PIPE)
            try:
                fin = time.monotonic()+20
                while vm.poll() is None and time.monotonic()<fin:
                    datos = serie.read_bytes()
                    if b"nxk> " in datos:
                        if esperado.encode() not in datos.splitlines():
                            raise RuntimeError(f"Falta {esperado}, salida {datos[:400]!r}")
                        bsp = "NXK: BSP APIC 0 base 0xFEE00000"
                        if n>1:
                            bsp += f" candidato {n-1}"
                        if n and bsp.encode() not in datos.splitlines():
                            raise RuntimeError(f"Falta {bsp}, salida {datos[:400]!r}")
                        if not n and b"NXK: BSP APIC" in datos:
                            raise RuntimeError("Se seleccionó un destino sin MADT")
                        # Consultar la instantánea después de habilitar paginación.
                        def comando(texto):
                            inicio=serie.stat().st_size
                            for v in (texto+"\n").encode():
                                vm.stdin.write(bytes([v]))
                                vm.stdin.flush()
                                time.sleep(.005)
                            limite=time.monotonic()+8
                            while time.monotonic()<limite:
                                respuesta=serie.read_bytes()[inicio:]
                                if b"nxk> " in respuesta:
                                    return respuesta
                                time.sleep(.02)
                            raise RuntimeError(f"Sin respuesta a {texto}")
                        respuesta=comando("cpu")
                        detalle=(f"CPU detectadas por ACPI: {n} APIC: "+" ".join(map(str,range(n)))
                                 if n else "CPU: topologia ACPI no disponible.")
                        if (detalle.encode() not in respuesta.splitlines() or
                            b"CPU activas del planificador: 1 (arranque)." not in respuesta.splitlines()
                            or b"nxk> " not in respuesta):
                            raise RuntimeError(f"Consulta cpu incorrecta: {respuesta!r}")
                        pilas=("Sin CPU secundarias detectadas." if n<=1 else
                               "Demasiadas CPU para las pilas AP." if n>8 else
                               f"Pilas AP verificadas: {n-1}. Memoria devuelta.")
                        for _ in range(2):
                            respuesta=comando("cpu pilas")
                            if pilas.encode() not in respuesta.splitlines():
                                raise RuntimeError(f"Consulta de pilas incorrecta: {respuesta!r}")
                        print(esperado,pilas,flush=True)
                        break
                    time.sleep(0.05)
                else:
                    raise RuntimeError(f"Sin consola BIOS {serie.read_bytes()[-300:]!r}")
            finally:
                if vm.poll() is None:
                    vm.kill()
                vm.wait()
