"""Enlaza el kernel x86 de esta compilación en una aplicación UEFI IA32."""
import argparse
import subprocess
import zlib
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[1]

def empaquetar(kernel, carpeta, inicio=RAIZ/"boot/uefi32.c"):
    contenido = kernel.read_bytes()
    if not 0 < len(contenido) <= 120 * 1024:
        raise ValueError("El kernel x86 debe ocupar entre 1 byte y 120 KiB")
    carpeta.mkdir(parents=True, exist_ok=True)
    salida = carpeta / "EFI/BOOT/BOOTIA32.EFI"
    salida.parent.mkdir(parents=True, exist_ok=True)
    # La ruta relativa también permite construir en carpetas con espacios.
    (carpeta / "kernel.bin").write_bytes(contenido)
    (carpeta / "carga.S").write_text(
        '.section .rdata,"dr"\n.globl _carga_inicio, _carga_fin, _carga_crc\n'
        '_carga_inicio:\n.incbin "kernel.bin"\n_carga_fin:\n.balign 4\n'
        f'_carga_crc:\n.long {zlib.crc32(contenido)}\n', encoding="ascii")
    zig = str(RAIZ / "tools/zig/zig.exe")
    for fuente, obj in ((inicio,"inicio.obj"), (RAIZ/"boot/uefi32.S","salto.obj"),
                        (carpeta/"carga.S","carga.obj")):
        subprocess.run([zig,"cc","-target","x86-windows-gnu","-march=i386","-nostdlib","-Os",
                        "-ffreestanding","-fno-builtin","-fno-stack-protector","-mno-sse","-mno-sse2",
                        "-Wall","-Wextra","-Werror","-c",str(fuente),"-o",obj],cwd=carpeta,check=True)
    subprocess.run([zig,"lld-link","/machine:x86","/subsystem:efi_application","/entry:efi_main",
                    "/nodefaultlib","/safeseh:no","/dynamicbase","/fixed:no","/base:0x02000000",
                    "/out:"+str(salida),"inicio.obj","salto.obj","carga.obj"],cwd=carpeta,check=True)
    return salida

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("kernel", type=Path)
    p.add_argument("carpeta", type=Path)
    a = p.parse_args()
    print(empaquetar(a.kernel.resolve(), a.carpeta.resolve()))
