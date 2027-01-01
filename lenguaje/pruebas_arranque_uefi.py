"""Arranca OVMF IA32 o x64 desde un medio FAT temporal."""
import argparse
import json
import socket
from pathlib import Path
import statistics
import shutil
import subprocess
import sys
import tempfile
import time

RAIZ = Path(__file__).resolve().parents[1]
QEMU = RAIZ / "tools/qemu"

def orden_qmp(canal, nombre, **argumentos):
    canal.write(json.dumps({"execute": nombre, "arguments": argumentos}).encode("ascii") + b"\r\n")
    while True:
        linea = canal.readline()
        if not linea:
            raise RuntimeError("QEMU cerró el monitor antes de responder")
        mensaje = json.loads(linea)
        if "error" in mensaje:
            raise RuntimeError(mensaje["error"])
        if "return" in mensaje:
            return

def comprobar_pantalla(ruta, inicio=False):
    firma, medidas, maximo, pixeles = ruta.read_bytes().split(b"\n",3)
    ancho, alto = map(int, medidas.split())
    assert firma == b"P6" and maximo == b"255" and len(pixeles) == ancho*alto*3
    fondo, tinta = bytes((12,20,32)), bytes((173,230,255))
    assert pixeles[:3] == fondo
    assert sum(pixeles[i:i+3] == tinta for i in range(0,len(pixeles),3)) >= 100
    if inicio:
        # Primera fila del glifo N: 01010, a escala 2x, después del margen superior.
        assert pixeles[(2*ancho+2)*3:(2*ancho+4)*3] == tinta*2
        assert pixeles[(2*ancho+4)*3:(2*ancho+6)*3] == fondo*2
    return pixeles

def probar(efi, kernel, memoria, danado=False, reintento=False, autoprueba=False,
           arquitectura="x86", captura=None, sin_gop=False, referencia_gop=None):
    ia32 = arquitectura == "x86"
    plataforma = "IA32" if ia32 else "x64"
    with tempfile.TemporaryDirectory(dir=RAIZ/"build") as temporal:
        carpeta = Path(temporal)
        boot = carpeta / "esp/EFI/BOOT"
        boot.mkdir(parents=True)
        copia = bytearray(efi.read_bytes())
        carga = kernel.read_bytes()
        pos = copia.find(carga)
        if pos < 0 or copia.find(carga, pos+1) >= 0:
            raise ValueError("El ejecutable EFI debe contener este kernel exacto una vez")
        if danado:
            copia[pos + len(carga)//2] ^= 1
        (boot/efi.name).write_bytes(copia)
        shutil.copyfile(QEMU/"share/edk2-i386-vars.fd", carpeta/"vars.fd")
        serie = carpeta / "serie.log"
        binario = "qemu-system-i386.exe" if ia32 else "qemu-system-x86_64.exe"
        firmware = "edk2-i386-code.fd" if ia32 else "edk2-x86_64-code.fd"
        args = [str(QEMU/binario),"-machine","pc","-accel","tcg",
                "-cpu",("qemu32" if ia32 else "qemu64"),"-m",str(memoria),"-display","none","-monitor","none","-no-reboot",
                "-drive",f"if=pflash,unit=0,format=raw,readonly=on,file={(QEMU/'share'/firmware).as_posix()}",
                "-drive","if=pflash,unit=1,format=raw,file=vars.fd",
                "-drive","if=ide,format=raw,snapshot=on,file=fat:ro:esp","-serial","stdio"]
        if ia32:
            cpus = 2 if autoprueba else (4 if memoria == 1024 else 1)
            args += ["-smp",str(cpus)]
            marca_cpu = f"NXK: ACPI CPU detectadas {cpus} APIC " + " ".join(map(str,range(cpus)))
        if autoprueba and not ia32:
            args += ["-smp","4"]
        if autoprueba and ia32:
            # El test ATA del kernel espera su imagen BIOS en el IDE primario
            # y ningún esclavo. El firmware arranca desde el maestro secundario.
            args[args.index("if=ide,format=raw,snapshot=on,file=fat:ro:esp")] = (
                "if=none,id=esp,format=raw,snapshot=on,file=fat:ro:esp")
            disco_bios = (RAIZ/"build/x86/nxk-test.img").as_posix()
            args += ["-drive", f"if=ide,index=0,format=raw,snapshot=on,file={disco_bios}",
                     "-device", "ide-hd,drive=esp,bus=ide.1,unit=0,bootindex=1"]
        if autoprueba:
            args += ["-device", "isa-debug-exit,iobase=0xf4,iosize=0x04"]
            with serie.open("wb") as registro:
                try:
                    salida = subprocess.run(args, cwd=carpeta, stdout=registro, stderr=registro,
                                            timeout=45).returncode
                except subprocess.TimeoutExpired as error:
                    raise RuntimeError(f"Tiempo agotado, serie {serie.read_bytes()[-700:]!r}") from error
            registro = serie.read_bytes()
            if ia32:
                if marca_cpu.encode() not in registro.splitlines():
                    raise RuntimeError(f"Falta la topología IA32 esperada {marca_cpu}")
                print(marca_cpu)
            marca = b"NXK: PAGINAS OK" if ia32 else b"NXK: LONG MODE OK"
            if (salida != 33 or b"NXK: BOOT PASS" not in registro or marca not in registro
                    or (not ia32 and (b"NXK: BSP VIGILANCIA OK" not in registro
                                       or b"NXK: AP CUARENTENA CR3 OK" not in registro
                                       or b"NXK: AP IPI REASIGNACION OK" not in registro
                                      or b"NXK: CPL3 X64 IRQ AISLAMIENTO OK" not in registro
                                      or b"NXK: RELOJ IRQ X64 OK" not in registro
                                      or b"NXK: TAREAS X64 OK" not in registro
                                      or b"NXK: SONDAS X64 OK" not in registro
                                      or b"NXK: PAGINAS OK" not in registro
                                      or b"NXK: X64 WP NX OK" not in registro))
                    or (ia32 and (b"NXK: GUARDAS NXE3 OK" not in registro
                                  or b"NXK: RAICES TLB OK" not in registro
                                  or b"NXK: RECORTE PILA OK" not in registro
                                  or b"NXK: PILA DINAMICA OK" not in registro))):
                raise RuntimeError(f"Autoprueba UEFI, código {salida}. Serie: {registro[-2400:]!r}")
            if memoria>4096:
                libres=int(registro.split(b"NXK: PAGINAS LIBRES: ")[1].split()[0])
                if libres<(memoria-128)*256 or libres>memoria*256:
                    raise RuntimeError(f"Recuento UEFI x64 fuera de rango: {libres}")
            print(f"UEFI {plataforma} {memoria} MiB: autopruebas del kernel superadas", flush=True)
            return None
        if sin_gop:
            args += ["-vga", "none"]
        if referencia_gop:
            args[args.index("-serial")+1]="none"
        with socket.socket() as servidor, serie.open("wb", buffering=0) as registro:
            if captura or referencia_gop:
                servidor.bind(("127.0.0.1",0))
                servidor.listen(1)
                servidor.settimeout(20)
                args += ["-qmp", f"tcp:127.0.0.1:{servidor.getsockname()[1]},server=off"]
            inicio = time.perf_counter()
            vm = subprocess.Popen(args,cwd=carpeta,stdin=subprocess.PIPE,stdout=registro,stderr=registro)
            try:
                if referencia_gop:
                    esperado = referencia_gop.read_bytes()
                    imagen = carpeta/"pantalla.ppm"
                    conexion, _ = servidor.accept()
                    with conexion, conexion.makefile("rwb", buffering=0) as canal:
                        conexion.settimeout(10)
                        assert "QMP" in json.loads(canal.readline())
                        orden_qmp(canal,"qmp_capabilities")
                        # Esperar a que el cargador llegue al kernel y éste pinte negro azulado.
                        fin=time.monotonic()+30
                        while time.monotonic()<fin:
                            orden_qmp(canal,"screendump",filename=imagen.as_posix())
                            if imagen.read_bytes().split(b"\n",3)[-1][:3] == bytes((12,20,32)):
                                break
                            time.sleep(.25)
                        else:
                            raise RuntimeError("No apareció la pantalla NXK sin COM1")
                        time.sleep(.3)
                        for tecla in (*"version","ret"):
                            orden_qmp(canal,"send-key",keys=[{"type":"qcode","data":tecla}],
                                      **{"hold-time":50})
                            time.sleep(.12)
                        orden_qmp(canal,"screendump",filename=imagen.as_posix())
                        assert imagen.read_bytes() == esperado
                    print("GOP sin COM1: PS/2 y respuesta visual idéntica al comando por serie.", flush=True)
                    return None

                def esperar(marca):
                    fin = time.monotonic()+45
                    while time.monotonic()<fin:
                        texto=serie.read_bytes()
                        if marca in texto: return texto
                        if vm.poll() is not None or b"BdsDxe: failed to start Boot0001" in texto: break
                        time.sleep(.05)
                    raise RuntimeError(f"Falta {marca!r}. Serie: {serie.read_bytes()[-2400:]!r}")
                if danado:
                    salida=esperar(b"NXK UEFI: kernel danado.")
                    assert b"nxk> " not in salida
                else:
                    if reintento:
                        esperar(b"NXK PRUEBA UEFI: reservas recuperadas.")
                    esperar(f"NXK UEFI {plataforma}: kernel verificado.".encode("ascii"))
                    salida=esperar(b"nxk> ")
                    hasta_consola = time.perf_counter() - inicio
                    assert b"NXK: ESPANOL OK" in salida
                    if not ia32:
                        assert b"NXK: IDT TSS IST X64 OK" in salida
                        assert b"NXK: X64 WP NX OK" in salida
                        assert b"NXK: PAGINAS X64 OK" in salida
                    if ia32:
                        if marca_cpu.encode() not in salida.splitlines():
                            raise RuntimeError(f"Falta la topología IA32 esperada {marca_cpu}")
                        print(marca_cpu)
                    for byte in b"version\n":
                        vm.stdin.write(bytes([byte]))
                        vm.stdin.flush()
                        time.sleep(.01)
                    esperar(b", nucleo propio ")
                    fin=time.monotonic()+8
                    while serie.read_bytes().count(b"nxk> ")<2 and time.monotonic()<fin:
                        time.sleep(.05)
                    assert serie.read_bytes().count(b"nxk> ")>=2
                    if not ia32 and not captura:
                        ordenes=(b"salud",b"mem",b"proceso demo",b"usuario fallos",b"tareas ocho",b"salud")
                        for numero,orden in enumerate(ordenes,3):
                            for byte in orden+b"\n":
                                vm.stdin.write(bytes([byte]))
                                vm.stdin.flush()
                                time.sleep(.01)
                            fin=time.monotonic()+8
                            while serie.read_bytes().count(b"nxk> ")<numero and time.monotonic()<fin:
                                time.sleep(.05)
                            assert serie.read_bytes().count(b"nxk> ")>=numero,orden
                        texto=serie.read_bytes()
                        assert b"Paginas fisicas libres/total" in texto
                        assert b"CPL3 x64: dos procesos aislados" in texto
                        assert b"Seis fallos CPL3 contenidos" in texto
                        assert b"NXK: PIT X64 OK" in texto and b"Ocho tareas:" in texto
                        assert texto.count(b"SALUD OK libres=")==2
                        assert b"guardas=8" in texto and b"guardas=16" in texto
                        libres=int(texto.split(b"SALUD OK libres=")[1].split()[0])
                        assert 0<libres<=(memoria-8)*256
                        assert f"(4 KiB): {libres} / {libres}".encode() in texto
                    if sin_gop:
                        assert b"NXK: GOP no disponible" in salida
                    if captura:
                        assert b"NXK: GOP OK" in salida
                        conexion, _ = servidor.accept()
                        with conexion:
                            conexion.settimeout(10)
                            with conexion.makefile("rwb", buffering=0) as canal:
                                assert "QMP" in json.loads(canal.readline())
                                orden_qmp(canal,"qmp_capabilities")
                                orden_qmp(canal,"screendump",filename=captura.as_posix())
                                anterior = comprobar_pantalla(captura,inicio=True)
                                for n in range(3,9):
                                    for byte in b"help\n":
                                        vm.stdin.write(bytes([byte]))
                                        vm.stdin.flush()
                                        time.sleep(.01)
                                    fin=time.monotonic()+8
                                    while serie.read_bytes().count(b"nxk> ")<n and time.monotonic()<fin:
                                        time.sleep(.05)
                                    assert serie.read_bytes().count(b"nxk> ")>=n
                                desplazada=carpeta/"desplazada.ppm"
                                orden_qmp(canal,"screendump",filename=desplazada.as_posix())
                                assert comprobar_pantalla(desplazada)!=anterior
                        print("GOP: glifos y desplazamiento comprobados en capturas QMP.", flush=True)
            finally:
                vm.terminate()
                vm.wait(timeout=5)
                vm.stdin.close()
    if danado:
        print(f"UEFI {plataforma} {memoria} MiB: corrupción rechazada", flush=True)
        return None
    print(f"UEFI {plataforma} {memoria} MiB: consola operativa en {hasta_consola:.3f} s", flush=True)
    return hasta_consola

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--memoria-alta", action="store_true")
    p.add_argument("--carpeta",type=Path)
    p.add_argument("--arquitectura",choices=("x86","x64"),default="x86")
    p.add_argument("--autoprueba", action="store_true",
                   help="Arranca un kernel construido con build.ps1 -Test -Uefi")
    p.add_argument("--comparar", type=Path, help="Carpeta UEFI anterior para medir el mismo kernel")
    args=p.parse_args()
    ia32 = args.arquitectura == "x86"
    nombre = "BOOTIA32.EFI" if ia32 else "BOOTX64.EFI"
    argumentos = {"arquitectura": args.arquitectura}
    if args.carpeta is None:
        args.carpeta = RAIZ/("build/x86/uefi" if ia32 else "build/uefi")
    if args.comparar:
        if (args.comparar/"kernel.bin").read_bytes() != (args.carpeta/"kernel.bin").read_bytes():
            p.error("La comparación requiere exactamente el mismo kernel")
        tiempos = [[], []]
        versiones = [args.comparar, args.carpeta]
        for par in range(6):
            for indice in ((0, 1) if par%2==0 else (1, 0)):
                version = versiones[indice]
                tiempos[indice].append(probar(version/"EFI/BOOT"/nombre, version/"kernel.bin", 64, **argumentos))
        for etiqueta, muestras in zip(("anterior", "actual"), tiempos):
            print(f"{etiqueta}: mediana {statistics.median(muestras):.3f} s, "
                  f"intervalo {min(muestras):.3f}..{max(muestras):.3f} s", flush=True)
        raise SystemExit(0)
    if args.autoprueba:
        memorias=(64,) if ia32 else (64,5120,9216)
        if args.memoria_alta and not ia32:
            memorias+=(17408,)
        for memoria in memorias:
            probar(args.carpeta/"EFI/BOOT"/nombre, args.carpeta/"kernel.bin", memoria, autoprueba=True, **argumentos)
        raise SystemExit(0)
    for memoria,danado in ((64,False),(1024,False),(64,True)):
        probar(args.carpeta/"EFI/BOOT"/nombre,args.carpeta/"kernel.bin",memoria,danado, **argumentos)

    if not ia32:
        efi = args.carpeta/"EFI/BOOT"/nombre
        kernel = args.carpeta/"kernel.bin"
        captura = (args.carpeta/"consola-gop.ppm").resolve()
        probar(efi,kernel,64,captura=captura,**argumentos)
        probar(efi,kernel,64,referencia_gop=captura,**argumentos)
        probar(efi,kernel,64,sin_gop=True,**argumentos)
        print("UEFI x64 sin GOP: consola serie operativa.", flush=True)
        raise SystemExit(0)
    # El envoltorio de pruebas no forma parte del ejecutable de distribución.
    sys.path.insert(0,str(Path(__file__).resolve().parent))
    from empaquetar_uefi import empaquetar
    with tempfile.TemporaryDirectory(dir=RAIZ/"build") as temporal:
        kernel = args.carpeta/"kernel.bin"
        especial = empaquetar(kernel,Path(temporal),RAIZ/"pruebas/uefi_reintento.c")
        probar(especial,kernel,64,reintento=True)
