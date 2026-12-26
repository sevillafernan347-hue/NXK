"""Resistencia de la imagen normal x86, con consola serie y discos temporales."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
from crear_persistencia import crear

RAIZ = Path(__file__).resolve().parents[1]
BUILD = RAIZ/"build/x86"
QEMU = RAIZ/"tools/qemu"
PROMPT = b"nxk> "
SALUD = re.compile(rb"SALUD OK libres=(\d+) prestadas=(\d+) excluidas=(\d+) bloques=(\d+) mayor=(\d+) heap=(\d+) guardas=(\d+)")
CARGA = (
    ("usuario fallos", b"Nueve casos de usuario contenidos; kernel operativo."),
    ("usuario bucle", b"Bucle interrumpido por PIT; consola recuperada."),
    ("usuario", b"Programa ring3 termino con 42; control devuelto al kernel."),
    ("proceso cancelar 4294967296", b"No se pudo cancelar proceso."),
    ("proceso preempcion", b"Preempcion: bucle suspendido, otro proceso completo y registros conservados."),
    ("proceso dependencias", b"Dependencias: resultado42 recibido y liberacion anticipada protegida."),
    ("proceso canales", b"Canales IPC: cola, permisos y ciclo de vida verificados."),
    ("mutex", b"Ocho tareas con propietario: 32 operaciones protegidas por mutex."),
    ("mutex cola", b"Mutex FIFO: relevo, cancelacion y error terminal verificados."),
    ("mutex recuperar", b"Abandono detectado; datos reparados y mutex consistente."),
    ("semaforos", b"Ocho tareas compartieron un recurso; 32 operaciones verificadas."),
)

def sondear(vm, lector, comando=None):
    if comando:
        for byte in (comando+"\n").encode("ascii"):
            vm.stdin.write(bytes([byte]))
            vm.stdin.flush()
            time.sleep(.003)
    limite = time.monotonic() + (12 if comando else 30)
    texto = bytearray()
    while time.monotonic() < limite:
        texto.extend(lector.read(4096))
        if vm.poll() is not None or len(texto)>131072:
            raise RuntimeError(f"Salida inesperada en {comando}: {texto[-300:]!r}")
        if texto.endswith(PROMPT):
            if comando and texto.count(PROMPT)!=1:
                raise RuntimeError(f"Más de una respuesta para {comando!r}")
            return bytes(texto[:-len(PROMPT)]).replace(b"\r",b"")
        time.sleep(.01)
    raise TimeoutError(f"Sin respuesta en {comando or 'arranque'}: {texto[-300:]!r}")

def comprobar(vm, lector, comando, marca):
    texto = sondear(vm,lector,comando)
    if marca not in texto.splitlines():
        raise RuntimeError(f"{comando}: respuesta inesperada {texto[-400:]!r}")

def estado(vm, lector):
    texto = sondear(vm,lector,"salud")
    encontrados = [m.groups() for linea in texto.splitlines() if (m:=SALUD.fullmatch(linea))]
    if len(encontrados)!=1 or b"SALUD ERROR" in texto:
        raise RuntimeError(f"Diagnóstico inválido {texto[-300:]!r}")
    return dict(zip(("libres","prestadas","excluidas","bloques","mayor","heap","guardas"),
                    map(int,encontrados[0])))

def guardar(informe, casos):
    # Sustituir solo el informe propio una vez escrita la instantánea completa.
    temporal = informe.with_suffix(".tmp")
    temporal.write_text(json.dumps(casos,indent=2),encoding="utf-8")
    temporal.replace(informe)

def ejecutar(carpeta, caso, rondas, uefi, pae, progreso):
    imagen = BUILD/("uefi/EFI/BOOT/BOOTIA32.EFI" if uefi else "nxk.img")
    caso["sha256"] = hashlib.sha256(imagen.read_bytes()).hexdigest()
    cpu = "qemu32,"+("+pae,+nx" if pae else "-pae,-nx")
    args = [QEMU/"qemu-system-i386.exe","-machine","pc","-accel","tcg","-cpu",cpu,
            "-m",str(caso["mib"]),"-display","none","-serial","stdio","-monitor","none","-no-reboot"]
    if uefi:
        boot = carpeta/"esp/EFI/BOOT"
        boot.mkdir(parents=True)
        shutil.copyfile(imagen,boot/imagen.name)
        shutil.copyfile(QEMU/"share/edk2-i386-vars.fd",carpeta/"vars.fd")
        args += ["-drive",f"if=pflash,unit=0,format=raw,readonly=on,file={(QEMU/'share/edk2-i386-code.fd').as_posix()}",
                 "-drive","if=pflash,unit=1,format=raw,file=vars.fd",
                 "-drive","if=ide,format=raw,snapshot=on,file=fat:ro:esp"]
    else:
        args += ["-drive",f"if=ide,format=raw,snapshot=on,file={imagen.as_posix()}","-boot","c"]
    # Cada arranque usa un esclavo NXPD1 descartable, también bajo OVMF.
    (carpeta/"datos.img").write_bytes(crear())
    args += ["-drive","if=ide,index=1,format=raw,cache=writeback,file=datos.img"]
    log = carpeta/"serie.log"
    with log.open("wb",buffering=0) as salida, log.open("rb",buffering=0) as lector:
        vm = subprocess.Popen(args,cwd=carpeta,stdin=subprocess.PIPE,stdout=salida,stderr=salida)
        try:
            sondear(vm,lector)
            comprobar(vm,lector,"mem",b"Paginacion x86: "+(b"PAE con NX." if pae else b"clasica."))
            # Nunca aceptar un prefijo de escritura truncado ni dos órdenes por CRLF.
            prefijo = "escribir s.txt "
            datos = "a"*(79-len(prefijo))
            comprobar(vm,lector,prefijo+datos,b"Archivo guardado en RAM.")
            for sufijo in ("x","x\b\r"):
                comprobar(vm,lector,prefijo+"b"*len(datos)+sufijo,b"Linea demasiado larga. Orden descartada.")
                comprobar(vm,lector,"leer s.txt",datos.encode())
            comprobar(vm,lector,"persistencia guardar",b"Instantanea guardada en disco.")
            comprobar(vm,lector,"borrar s.txt",b"Archivo borrado.")
            comprobar(vm,lector,"persistencia reparar",b"Respaldo reparado desde disco. RAM conservada.")
            comprobar(vm,lector,"persistencia comparar",b"RAM vs disco: nuevos=0 modificados=0 ausentes=1")
            comprobar(vm,lector,"persistencia cargar anterior",b"Copia anterior recuperada; RAM reemplazada. Disco sin cambios.")
            comprobar(vm,lector,"leer s.txt",datos.encode())
            comprobar(vm,lector,"borrar s.txt",b"Archivo borrado.")
            comprobar(vm,lector,"persistencia listar anterior",b"NXPD1 generacion=1 archivos=1")
            comprobar(vm,lector,"persistencia recuperar anterior s.txt copia",b"Archivo recuperado en RAM. Disco sin cambios.")
            comprobar(vm,lector,"leer copia",datos.encode())
            comprobar(vm,lector,"borrar copia",b"Archivo borrado.")
            caso["recuperacion_nxpd1"] = True
            comprobar(vm,lector,"tareas turno",b"Sin tareas pendientes.")
            comprobar(vm,lector,"tareas preparar",b"Ocho tareas preparadas; usa tareas listar y tareas ejecutar.")
            for cantidad in (1,2):
                comprobar(vm,lector,"tareas turno",b"Quedan tareas pendientes.")
                lista=sondear(vm,lector,"tareas listar")
                activaciones=re.findall(rb"; activaciones (\d+)",lista)
                if sorted(map(int,activaciones))!=[0]*(8-cantidad)+[1]*cantidad:
                    raise RuntimeError(f"Turno cooperativo incorrecto: {lista!r}")
            comprobar(vm,lector,"tareas ejecutar",b"Tareas pendientes completadas.")
            comprobar(vm,lector,"tareas limpiar",b"Lote de tareas liberado.")
            caso["turnos_verificados"] = True
            caso["inicio"] = estado(vm,lector)
            # Primer uso: se permiten reservas permanentes de las pilas de tareas.
            for vuelta in range(rondas+1):
                for comando,marca in CARGA:
                    comprobar(vm,lector,comando,marca)
                comprobar(vm,lector,"persistencia estado",b"NXPD1 actual=2 anterior=1")
                comprobar(vm,lector,"persistencia recuperar actual s.txt copia",b"Archivo recuperado en RAM. Disco sin cambios.")
                comprobar(vm,lector,"leer copia",datos.encode())
                comprobar(vm,lector,"borrar copia",b"Archivo borrado.")
                actual = estado(vm,lector)
                if not vuelta:
                    for campo in ("libres","prestadas","excluidas","bloques","mayor"):
                        if actual[campo]!=caso["inicio"][campo]:
                            raise RuntimeError(f"Variación inicial inesperada en {campo}: {actual}")
                    caso["base"] = actual
                elif actual != caso["base"]:
                    raise RuntimeError(f"Deriva de memoria en vuelta {vuelta}: {actual}")
                caso["completadas"] = vuelta
                if vuelta%10==0 or vuelta==rondas:
                    progreso()
        finally:
            if vm.poll() is None:
                vm.terminate()
            try:
                vm.wait(timeout=5)
            except subprocess.TimeoutExpired:
                vm.kill()
                vm.wait()
            vm.stdin.close()

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--rondas",type=int,default=5)
    p.add_argument("--arranques",type=int,default=1)
    p.add_argument("--uefi",action="store_true")
    a = p.parse_args()
    if not 1<=a.rondas<=10000 or not 1<=a.arranques<=100:
        p.error("Rondas 1..10000, arranques 1..100")
    if not (BUILD/"nxk.img").is_file() or (a.uefi and not (BUILD/"uefi/EFI/BOOT/BOOTIA32.EFI").is_file()):
        p.error("Compila primero con build.ps1 -Architecture x86 y añade -Uefi si corresponde")
    destino = Path(tempfile.mkdtemp(prefix="estabilidad-",dir=BUILD))
    informe = destino/"resultados.json"
    print(f"Registro: {informe}",flush=True)
    casos = []
    for arranque in range(a.arranques):
        for uefi in range(1+int(a.uefi)):
            for pae in (False,True):
                caso = dict(firmware="UEFI" if uefi else "BIOS",modo="PAE NX" if pae else "clasica",
                            mib=64 if uefi else 32,arranque=arranque+1,rondas=a.rondas,ok=False)
                casos.append(caso)
                inicio = time.monotonic()
                try:
                    with tempfile.TemporaryDirectory(dir=destino) as tmp:
                        try:
                            guardar(informe,casos)
                            ejecutar(Path(tmp),caso,a.rondas,uefi,pae,lambda: guardar(informe,casos))
                        finally:
                            log = Path(tmp)/"serie.log"
                            if log.exists():
                                shutil.copyfile(log,destino/f"serie-{len(casos)}.log")
                    caso["ok"] = True
                    print("ESTABILIDAD OK",caso["firmware"],caso["modo"],a.rondas,flush=True)
                except Exception as error:
                    caso["error"] = str(error)
                    raise
                finally:
                    caso["segundos"] = round(time.monotonic()-inicio,3)
                    guardar(informe,casos)

if __name__=="__main__":
    main()
