"""Enlaza el kernel en una aplicación UEFI IA32 o x64."""
import argparse
import subprocess
import zlib
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[1]

def empaquetar(kernel, carpeta, inicio=RAIZ/"boot/uefi.c", *, arquitectura="x86"):
    ia32 = arquitectura == "x86"
    maximo = (120 if ia32 else 56) * 1024
    contenido = kernel.read_bytes()
    if not 0 < len(contenido) <= maximo:
        raise ValueError(f"El kernel {arquitectura} debe ocupar entre 1 byte y {maximo//1024} KiB")
    carpeta.mkdir(parents=True, exist_ok=True)
    salida = carpeta / "EFI/BOOT" / ("BOOTIA32.EFI" if ia32 else "BOOTX64.EFI")
    salida.parent.mkdir(parents=True, exist_ok=True)
    (carpeta / "kernel.bin").write_bytes(contenido)
    prefijo = "_" if ia32 else ""
    a, b, c = (prefijo + nombre for nombre in ("carga_inicio", "carga_fin", "carga_crc"))
    (carpeta / "carga.S").write_text(
        f'.section .rdata,"dr"\n.globl {a}, {b}, {c}\n'
        f'{a}:\n.incbin "kernel.bin"\n{b}:\n.balign 4\n'
        f'{c}:\n.long {zlib.crc32(contenido)}\n', encoding="ascii")
    zig = str(RAIZ / "tools/zig/zig.exe")
    destino = "x86-windows-gnu" if ia32 else "x86_64-windows-gnu"
    flags = ["-march=i386"] if ia32 else ["-mno-red-zone"]
    salto = RAIZ / "boot" / ("uefi32.S" if ia32 else "uefi64.S")
    for fuente, obj in ((inicio,"inicio.obj"), (salto,"salto.obj"), (carpeta/"carga.S","carga.obj")):
        subprocess.run([zig,"cc","-target",destino,*flags,"-nostdlib","-Os",
                        "-ffreestanding","-fno-builtin","-fno-stack-protector","-mno-sse","-mno-sse2",
                        "-Wall","-Wextra","-Werror","-c",str(fuente),"-o",obj],cwd=carpeta,check=True)
    opciones = ["/machine:x86","/safeseh:no"] if ia32 else ["/machine:x64"]
    subprocess.run([zig,"lld-link",*opciones,"/subsystem:efi_application","/entry:efi_main",
                    "/nodefaultlib","/dynamicbase","/fixed:no","/base:0x02000000",
                    "/out:"+str(salida),"inicio.obj","salto.obj","carga.obj"],cwd=carpeta,check=True)
    return salida

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("kernel", type=Path)
    p.add_argument("carpeta", type=Path)
    p.add_argument("--arquitectura", choices=("x86","x64"), default="x86")
    a = p.parse_args()
    print(empaquetar(a.kernel.resolve(), a.carpeta.resolve(), arquitectura=a.arquitectura))
