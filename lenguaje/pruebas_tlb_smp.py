"""Imagen independiente de laboratorio. Requiere build.ps1 -Architecture x86."""
from pathlib import Path
import subprocess

raiz = Path(__file__).resolve().parents[1]
objetos = raiz/"build/x86"
carpeta = raiz/"build/tlb-smp"
carpeta.mkdir(parents=True, exist_ok=True)
zig = raiz/"tools/zig/zig.exe"
qemu = raiz/"tools/qemu/qemu-system-i386.exe"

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
                              ("CLASICA","-pae,-nx",4),("PAE NX","+pae,+nx",4)):
    r = subprocess.run([qemu, "-machine", "pc", "-accel", "tcg,thread=multi", "-smp", str(cantidad),
                        "-cpu", "qemu32,+apic,"+opciones, "-m", "64M", "-drive",
                        "file=prueba.img,format=raw,if=ide,snapshot=on", "-boot", "c",
                        "-display", "none", "-monitor", "none", "-serial", "none",
                        "-debugcon", "stdio", "-no-reboot", "-device",
                        "isa-debug-exit,iobase=0xf4,iosize=0x04"],
                       cwd=carpeta, capture_output=True, timeout=25)
    print(r.stdout.decode(errors="replace"), end="", flush=True)
    if (r.returncode!=33 or modo.encode() not in r.stdout or b"TLB SMP OK" not in r.stdout
            or f"APIC destino {cantidad-1:03d}".encode() not in r.stdout
            or b"CANCELACION TLB OK" not in r.stdout):
        raise RuntimeError(f"{modo}, salida QEMU {r.returncode}, {r.stderr[-600:]!r}")
