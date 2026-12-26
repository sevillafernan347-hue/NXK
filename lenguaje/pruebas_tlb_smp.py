"""Laboratorio BIOS y, con --uefi, IA32. Requiere build.ps1 -Architecture x86."""
import argparse
from pathlib import Path
import subprocess
import shutil
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
from empaquetar_uefi import empaquetar

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--uefi", action="store_true")
args = parser.parse_args()
raiz = Path(__file__).resolve().parents[1]
objetos = raiz/"build/x86"
carpeta = raiz/"build/tlb-smp"
carpeta.mkdir(parents=True, exist_ok=True)
zig = raiz/"tools/zig/zig.exe"
qemu = raiz/"tools/qemu/qemu-system-i386.exe"

exe = carpeta/"trabajo_hilos.exe"
subprocess.run([zig, "cc", "-target", "x86-windows-gnu", "-O2", "-Wall", "-Wextra",
                "-Werror", "-Ilib", "pruebas/trabajo_hilos.c", "-o", exe], cwd=raiz, check=True)
subprocess.run([exe], cwd=raiz, check=True, timeout=30)

def construir(imagen, ausencias=False):
    opciones = ["-DNXK_PROBAR_AUSENCIAS"] if ausencias else []
    binario = Path(imagen).with_suffix(".bin").name
    objeto = Path(imagen).with_suffix(".o").name
    for fuente in (("tlb_smp.c",) if ausencias else ("tlb_ap.S", "tlb_smp.c")):
        destino = objeto if fuente=="tlb_smp.c" else "tlb_ap.S.o"
        subprocess.run([zig, "cc", "-target", "x86-freestanding-none", "-ffreestanding",
                        "-fno-stack-protector", "-fno-pic", "-mno-sse", "-mno-sse2", "-mno-mmx",
                        *opciones, "-Os", "-Wall", "-Wextra", "-Werror", "-Ilib", "-c",
                        raiz/"pruebas"/fuente, "-o", carpeta/destino], cwd=raiz, check=True)
    modulos = ("acpi", "madt", "tlb", "espacios", "paginacion", "paginas", "memory", "procesos", "planificador")
    subprocess.run([zig, "ld.lld", "-T", raiz/"kernel/linker.ld", "--gc-sections",
                    "--oformat=binary", "tlb_ap.S.o", objeto,
                    *(objetos/(nombre+".o") for nombre in modulos), "-o", binario],
                   cwd=carpeta, check=True)
    boot = (objetos/"boot.bin").read_bytes()
    carga = (carpeta/binario).read_bytes()
    if len(boot)!=512 or boot[-2:]!=b"\x55\xaa" or not 0<len(carga)<=122880:
        raise RuntimeError("Imagen BIOS fuera de límites")
    (carpeta/imagen).write_bytes((boot+carga).ljust(1024*1024,b"\0"))

construir("prueba.img")
construir("ausencias.img", ausencias=True)

# Empaquetar exactamente el mismo código de laboratorio que carga BIOS.
if args.uefi:
    for nombre in ("prueba","ausencias"):
        empaquetar(carpeta/(nombre+".bin"),carpeta/nombre,raiz/"pruebas/uefi_smp.c")
firmware = qemu.parent/"share"
modos = (("CLASICA","-pae,-nx"),("PAE NX","+pae,+nx"))
casos = [(modo, opciones, n, False) for n in (1,2,4,6,8) for modo, opciones in modos]
casos.append(("RECHAZO","+pae,+nx",9,False))
casos.extend((modo, opciones, n, True) for n in (2,4) for modo, opciones in modos)
ensayos = [(False, caso) for caso in casos]
if args.uefi:
    ensayos.extend((True,(modo,opciones,n,fallos))
                   for n,fallos in ((4,False),(8,False),(4,True)) for modo,opciones in modos)
for uefi,(modo,opciones,cantidad,ausencias) in ensayos:
    imagen = "ausencias.img" if ausencias else "prueba.img"
    activos = max(1,cantidad-2) if ausencias else cantidad
    # Tres núcleos por socket dejan libre el ID 3 en la máquina de seis CPU.
    topologia = "6,sockets=2,cores=3,threads=1" if cantidad==6 else str(cantidad)
    ultimo = 6 if cantidad==6 else cantidad-1
    medio = ["-drive",f"file={imagen},format=raw,if=ide,snapshot=on","-boot","c"]
    memoria = "1024M" if uefi and cantidad==8 else "64M"
    if uefi:
        shutil.copyfile(firmware/"edk2-i386-vars.fd",carpeta/"vars.fd")
        medio = ["-drive",f"if=pflash,unit=0,format=raw,readonly=on,file={(firmware/'edk2-i386-code.fd').as_posix()}",
                 "-drive","if=pflash,unit=1,format=raw,file=vars.fd",
                 "-drive",f"if=ide,format=raw,snapshot=on,file=fat:ro:{Path(imagen).stem}"]
    print("UEFI IA32" if uefi else "BIOS", cantidad, modo, memoria, "fallos" if ausencias else "normal", flush=True)
    r = subprocess.run([qemu, "-machine", "pc", "-accel", "tcg,thread=multi", "-smp", topologia,
                        "-cpu", "qemu32,+apic,"+opciones, "-m", memoria, *medio,
                        "-display", "none", "-monitor", "none", "-serial", "none",
                        "-debugcon", "stdio", "-no-reboot", "-device",
                        "isa-debug-exit,iobase=0xf4,iosize=0x04"],
                       cwd=carpeta, capture_output=True, timeout=45)
    print(r.stdout.decode(errors="replace"), end="", flush=True)
    if modo=="RECHAZO":
        esperado = 42
        if r.returncode!=2*esperado+1 or b"BSP" not in r.stdout or b"AP CR3 OK" in r.stdout:
            raise RuntimeError(f"Rechazo de {cantidad} CPU, salida QEMU {r.returncode}")
        print(f"Límite de laboratorio comprobado con {cantidad} CPU")
        continue
    if b"REPARTO SMP OK" not in r.stdout:
        raise RuntimeError(f"Fallo de reparto en {cantidad} CPU, salida {r.returncode}: {r.stderr[-300:]!r}")
    if cantidad==1:
        if (r.returncode!=33 or modo.encode() not in r.stdout or b"APIC destino" in r.stdout
                or b"CPU UNICA: 16 rondas de memoria OK" not in r.stdout):
            raise RuntimeError(f"Fallo con una CPU en {modo}, salida {r.returncode}")
        continue
    if b"PILAS AP DINAMICAS OK" not in r.stdout:
        raise RuntimeError(f"Fallo de pilas con {cantidad} CPU, salida {r.returncode}")
    if ausencias:
        if (r.returncode!=33 or modo.encode() not in r.stdout or b"AP TARDIO AISLADO OK" not in r.stdout
                or b"GRUPO REDUCIDO" not in r.stdout):
            raise RuntimeError(f"Fallo de admisión con {cantidad} CPU, salida {r.returncode}")
        if activos==1:
            if b"BSP SOLO: 16 rondas de memoria OK" not in r.stdout or b"AP CR3 OK" in r.stdout:
                raise RuntimeError("No se recuperó el BSP")
            continue
    elif b"GRUPO REDUCIDO" in r.stdout:
        raise RuntimeError("Faltan secundarios en el arranque normal del laboratorio")
    if (r.returncode!=33 or b"GUARDAS PF OK" not in r.stdout or modo.encode() not in r.stdout or b"TLB SMP OK" not in r.stdout
            or f"APIC destino {ultimo:03d}".encode() not in r.stdout
            or f"SMP {activos} CPU: pilas, TSS y 16 rondas de memoria OK".encode() not in r.stdout
            or (b"CPL3 RO NX OK" if modo=="PAE NX" else b"CPL3 RO OK") not in r.stdout
            or b"CPL3 SMP: aislamiento, pila y fallo supervisor OK" not in r.stdout
            or b"CANCELACION TLB OK" not in r.stdout):
        raise RuntimeError(f"{modo}, salida QEMU {r.returncode}, {r.stderr[-600:]!r}")
