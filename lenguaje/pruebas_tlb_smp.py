"""Imagen independiente de laboratorio. Requiere build.ps1 -Architecture x86."""
from pathlib import Path
import subprocess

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

for fuente in ("tlb_ap.S", "tlb_smp.c"):
    subprocess.run([zig, "cc", "-target", "x86-freestanding-none", "-ffreestanding",
                    "-fno-stack-protector", "-fno-pic", "-mno-sse", "-mno-sse2", "-mno-mmx",
                    "-Os", "-Wall", "-Wextra", "-Werror", "-Ilib", "-c",
                    raiz/"pruebas"/fuente, "-o", carpeta/(fuente+".o")], cwd=raiz, check=True)
modulos = ("acpi", "madt", "tlb", "espacios", "paginacion", "paginas", "memory", "procesos", "planificador")
subprocess.run([zig, "ld.lld", "-T", raiz/"kernel/linker.ld", "--gc-sections",
                "--oformat=binary", "tlb_ap.S.o", "tlb_smp.c.o",
                *(objetos/(nombre+".o") for nombre in modulos), "-o", "prueba.bin"],
               cwd=carpeta, check=True)
boot = (objetos/"boot.bin").read_bytes()
carga = (carpeta/"prueba.bin").read_bytes()
if len(boot)!=512 or boot[-2:]!=b"\x55\xaa" or not 0<len(carga)<=122880:
    raise RuntimeError("Imagen BIOS fuera de límites")
(carpeta/"prueba.img").write_bytes((boot+carga).ljust(1024*1024,b"\0"))
for modo,opciones,cantidad in (("CLASICA","-pae,-nx",2),("PAE NX","+pae,+nx",2),
                              ("CLASICA","-pae,-nx",4),("PAE NX","+pae,+nx",4),
                              ("CLASICA","-pae,-nx",6),("PAE NX","+pae,+nx",6),
                              ("CLASICA","-pae,-nx",8),("PAE NX","+pae,+nx",8),
                              ("RECHAZO","-pae,-nx",1),("RECHAZO","+pae,+nx",9)):
    # Tres núcleos por socket dejan libre el ID 3 en la máquina de seis CPU.
    topologia = "6,sockets=2,cores=3,threads=1" if cantidad==6 else str(cantidad)
    ultimo = 6 if cantidad==6 else cantidad-1
    r = subprocess.run([qemu, "-machine", "pc", "-accel", "tcg,thread=multi", "-smp", topologia,
                        "-cpu", "qemu32,+apic,"+opciones, "-m", "64M", "-drive",
                        "file=prueba.img,format=raw,if=ide,snapshot=on", "-boot", "c",
                        "-display", "none", "-monitor", "none", "-serial", "none",
                        "-debugcon", "stdio", "-no-reboot", "-device",
                        "isa-debug-exit,iobase=0xf4,iosize=0x04"],
                       cwd=carpeta, capture_output=True, timeout=45)
    print(r.stdout.decode(errors="replace"), end="", flush=True)
    if modo=="RECHAZO":
        esperado = 41 if cantidad==1 else 42
        if r.returncode!=2*esperado+1 or b"BSP" not in r.stdout or b"AP CR3 OK" in r.stdout:
            raise RuntimeError(f"Rechazo de {cantidad} CPU, salida QEMU {r.returncode}")
        print(f"Límite de laboratorio comprobado con {cantidad} CPU")
        continue
    if (r.returncode!=33 or b"GUARDAS PF OK" not in r.stdout or modo.encode() not in r.stdout or b"TLB SMP OK" not in r.stdout
            or f"APIC destino {ultimo:03d}".encode() not in r.stdout
            or f"SMP {cantidad} CPU: pilas, TSS y 16 rondas de memoria OK".encode() not in r.stdout
            or b"CANCELACION TLB OK" not in r.stdout):
        raise RuntimeError(f"{modo}, salida QEMU {r.returncode}, {r.stderr[-600:]!r}")
