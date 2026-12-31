"""Ensamblador mínimo en español del perfil NX64 v1 de NXE."""
import argparse
import struct
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
from crear_volumen import crear


def paquete(codigo, datos=b""):
    if len(codigo)+len(datos)>4080:
        raise ValueError("La aplicación no cabe en un archivo de 4096 bytes")
    return struct.pack("<4sIII",b"NX64",1,len(codigo),len(datos))+codigo+datos


def ensamblar(fuente):
    codigo=bytearray()
    datos=bytearray()
    terminado=False

    def mover(registro,valor):
        if not 0<=valor<2**64:
            raise ValueError("Se esperaba un entero sin signo de 64 bits")
        codigo.extend(bytes((0x48,registro))+struct.pack("<Q",valor))

    for numero,linea in enumerate(fuente.splitlines(),1):
        linea=linea.strip()
        if not linea or linea.startswith("#"):
            continue
        op,_,arg=linea.partition(" ")
        arg=arg.strip()
        if terminado:
            raise ValueError(f"Línea {numero} después del final")
        if op=="escribir" and arg and arg.isascii() and arg.isprintable():
            b=arg.encode("ascii")
            if len(datos)+len(b)>128:
                raise ValueError("Salida mayor de 128 bytes")
            mover(0xbf,0x8000001000+len(datos))
            mover(0xbe,len(b))
            datos.extend(b)
            mover(0xb8,2)
            codigo.extend(b"\xcd\x31")
        elif op=="enviar":
            if arg:
                mover(0xbe,int(arg,0))
            else:
                codigo.extend(b"\x48\x89\xc6")
            mover(0xb8,5)
            codigo.extend(b"\xcd\x31")
        elif op=="recibir":
            plazo=int(arg or "0",0)
            if not 0<=plazo<=100:
                raise ValueError("El plazo debe estar entre 0 y 100 pulsos")
            mover(0xbf,plazo)
            mover(0xb8,6)
            codigo.extend(b"\xcd\x31")
        elif op in ("pid","reloj","ceder","cpu","remitente","estadoipc") and not arg:
            mover(0xb8,{"pid":0,"reloj":1,"ceder":3,"cpu":4,"remitente":7,"estadoipc":8}[op])
            codigo.extend(b"\xcd\x31")
        elif op=="valor":
            mover(0xb8,int(arg,0))
        elif op=="sumar":
            codigo.extend(b"\x48\x05"+struct.pack("<i",int(arg,0)))
        elif op=="contar" and int(arg,0)>0:
            mover(0xb9,int(arg,0))
            codigo.extend(b"\x48\xff\xc9\x75\xfb")
        elif op=="salir" and not arg:
            codigo.extend(b"\xcd\x30")
            terminado=True
        else:
            raise ValueError(f"Línea {numero} inválida")
    if not terminado:
        raise ValueError("Falta salir")
    return paquete(codigo,datos)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("fuente",type=Path)
    p.add_argument("-o",type=Path,required=True)
    p.add_argument("--volumen",help="Generar un disco NXFS nuevo con este nombre de archivo")
    args=p.parse_args()
    app=ensamblar(args.fuente.read_text(encoding="utf8"))
    contenido=crear({args.volumen:app}) if args.volumen else app
    with args.o.open("xb") as salida:
        salida.write(contenido)
