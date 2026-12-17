"""Arranca OVMF IA32 con un medio FAT temporal que solo contiene BOOTIA32.EFI."""
import argparse
from pathlib import Path
import statistics
import shutil
import subprocess
import sys
import tempfile
import time

RAIZ = Path(__file__).resolve().parents[1]
QEMU = RAIZ / "tools/qemu"

def probar(efi, kernel, memoria, danado=False, reintento=False, autoprueba=False):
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
        (boot/"BOOTIA32.EFI").write_bytes(copia)
        shutil.copyfile(QEMU/"share/edk2-i386-vars.fd", carpeta/"vars.fd")
        serie = carpeta / "serie.log"
        args = [str(QEMU/"qemu-system-i386.exe"),"-machine","pc","-accel","tcg",
                "-cpu","qemu32","-m",str(memoria),"-display","none","-monitor","none","-no-reboot",
                "-drive",f"if=pflash,unit=0,format=raw,readonly=on,file={(QEMU/'share/edk2-i386-code.fd').as_posix()}",
                "-drive","if=pflash,unit=1,format=raw,file=vars.fd",
                "-drive","if=ide,format=raw,snapshot=on,file=fat:ro:esp","-serial","stdio"]
        if autoprueba:
            # El test ATA del kernel espera su imagen BIOS en el IDE primario
            # y ningún esclavo. El firmware arranca desde el maestro secundario.
            args[args.index("if=ide,format=raw,snapshot=on,file=fat:ro:esp")] = (
                "if=none,id=esp,format=raw,snapshot=on,file=fat:ro:esp")
            disco_bios = (RAIZ/"build/x86/nxk-test.img").as_posix()
            args += ["-drive", f"if=ide,index=0,format=raw,snapshot=on,file={disco_bios}",
                     "-device", "ide-hd,drive=esp,bus=ide.1,unit=0,bootindex=1",
                     "-device", "isa-debug-exit,iobase=0xf4,iosize=0x04"]
            with serie.open("wb") as registro:
                salida = subprocess.run(args, cwd=carpeta, stdout=registro, stderr=registro,
                                        timeout=45).returncode
            registro = serie.read_bytes()
            if salida != 33 or b"NXK: BOOT PASS" not in registro or b"NXK: PAGINAS OK" not in registro:
                raise RuntimeError(f"Autoprueba UEFI, código {salida}. Serie: {registro[-2400:]!r}")
            print(f"UEFI IA32 {memoria} MiB: autopruebas del kernel superadas", flush=True)
            return None
        with serie.open("wb", buffering=0) as registro:
            inicio = time.perf_counter()
            vm = subprocess.Popen(args,cwd=carpeta,stdin=subprocess.PIPE,stdout=registro,stderr=registro)
            try:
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
                    esperar(b"NXK UEFI IA32: kernel verificado.")
                    salida=esperar(b"nxk> ")
                    hasta_consola = time.perf_counter() - inicio
                    assert b"NXK: ESPANOL OK" in salida
                    for byte in b"version\n":
                        vm.stdin.write(bytes([byte]))
                        vm.stdin.flush()
                        time.sleep(.01)
                    esperar(b", nucleo propio ")
                    fin=time.monotonic()+8
                    while serie.read_bytes().count(b"nxk> ")<2 and time.monotonic()<fin:
                        time.sleep(.05)
                    assert serie.read_bytes().count(b"nxk> ")>=2
            finally:
                vm.terminate()
                vm.wait(timeout=5)
    if danado:
        print(f"UEFI IA32 {memoria} MiB: corrupción rechazada", flush=True)
        return None
    print(f"UEFI IA32 {memoria} MiB: consola operativa en {hasta_consola:.3f} s", flush=True)
    return hasta_consola

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--carpeta",type=Path,default=RAIZ/"build/x86/uefi")
    p.add_argument("--autoprueba", action="store_true",
                   help="Arranca un kernel construido con build.ps1 -Test -Uefi")
    p.add_argument("--comparar", type=Path, help="Carpeta UEFI anterior para medir el mismo kernel")
    args=p.parse_args()
    if args.comparar:
        if (args.comparar/"kernel.bin").read_bytes() != (args.carpeta/"kernel.bin").read_bytes():
            p.error("La comparación requiere exactamente el mismo kernel")
        tiempos = [[], []]
        versiones = [args.comparar, args.carpeta]
        for par in range(6):
            for indice in ((0, 1) if par%2==0 else (1, 0)):
                version = versiones[indice]
                tiempos[indice].append(probar(version/"EFI/BOOT/BOOTIA32.EFI", version/"kernel.bin", 64))
        for etiqueta, muestras in zip(("anterior", "actual"), tiempos):
            print(f"{etiqueta}: mediana {statistics.median(muestras):.3f} s, "
                  f"intervalo {min(muestras):.3f}..{max(muestras):.3f} s", flush=True)
        raise SystemExit(0)
    if args.autoprueba:
        probar(args.carpeta/"EFI/BOOT/BOOTIA32.EFI", args.carpeta/"kernel.bin", 64, autoprueba=True)
        raise SystemExit(0)
    for memoria,danado in ((64,False),(1024,False),(64,True)):
        probar(args.carpeta/"EFI/BOOT/BOOTIA32.EFI",args.carpeta/"kernel.bin",memoria,danado)

    # El envoltorio de pruebas no forma parte del ejecutable de distribución.
    sys.path.insert(0,str(Path(__file__).resolve().parent))
    from empaquetar_uefi import empaquetar
    with tempfile.TemporaryDirectory(dir=RAIZ/"build") as temporal:
        kernel = args.carpeta/"kernel.bin"
        especial = empaquetar(kernel,Path(temporal),RAIZ/"pruebas/uefi_reintento.c")
        probar(especial,kernel,64,reintento=True)
