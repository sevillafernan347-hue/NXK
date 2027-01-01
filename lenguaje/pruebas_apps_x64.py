"""Arranque real, NXFS de prueba en modo instantánea y servicios de CPL3."""
import argparse
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
from crear_volumen import crear
from nxe64 import ensamblar, paquete

raiz=Path(__file__).resolve().parents[1]
qemu=raiz/"tools/qemu"


def volumen_ipc(plazo_espera=3):
    def ejemplo(nombre):
        return ensamblar((raiz/f"lenguaje/ejemplos/{nombre}64.nxa64").read_text(encoding="utf8"))
    for linea in ("recibir -1","recibir 101","enviar -1","enviar 18446744073709551616"):
        try:
            ensamblar(linea+"\nsalir")
        except ValueError:
            continue
        raise AssertionError(linea)
    # El ensamblador limita el plazo. Construir también una entrada NX64
    # válida con un plazo fuera de contrato para verificar el rechazo en CPL3.
    plazo=bytes.fromhex("48 bf 65 00 00 00 00 00 00 00 48 b8 06 00 00 00 00 00 00 00 cd 31")
    maximo=paquete(plazo+ensamblar("enviar 0xffffffffffffffff\nsalir")[16:])
    return {"a.nxe":ejemplo("emisor"), "b.nxe":ejemplo("receptor"),
            "serie.nxe":ensamblar("".join(f"enviar {i}\n" for i in range(1,10))+"estadoipc\nsalir"),
            "leer.nxe":ensamblar("ceder\n"*14+"recibir\nsalir"),
            "vence.nxe":ensamblar(f"recibir {plazo_espera}\nestadoipc\nsalir"),
            "vacio.nxe":ensamblar("recibir\nestadoipc\nsalir"),
            "max.nxe":maximo,
            "quien.nxe":ensamblar("recibir 50\nremitente\nsalir")}


def comprobar_ipc(orden,mib):
    def cargar(nombre):
        datos=orden(f"proceso cargar {nombre}.nxe","PID x64")
        return int(re.search(r"PID x64 (\d+)",datos)[1])

    def enlazar(a,b,marca="activo"):
        orden(f"proceso enlazar {a} {b}","Enlace IPC "+marca)

    def ejecutar():
        orden("proceso ejecutar","Sin procesos pendientes")
        return orden("proceso listar")

    def comprobar(lista,pid,valor,marca=""):
        fila=next(linea for linea in lista.splitlines() if linea.startswith(f"PID {pid} "))
        assert f"resultado 0x{valor:016X}" in fila and marca in fila,fila
        assert f"banco {16 if mib>15360 else 8 if mib>7168 else 4 if mib>3072 else int(mib>1024)} " in fila,fila

    def hasta_servicio(pid):
        # Una IRQ puede consumir un turno antes de la primera llamada.
        for _ in range(8):
            orden("proceso ejecutar 1","Quedan procesos pendientes")
            lista=orden("proceso listar")
            fila=next(l for l in lista.splitlines() if l.startswith(f"PID {pid} "))
            if "llamadas 1 " in fila:
                return fila
        raise AssertionError(lista)

    def limpiar():
        orden("proceso limpiar","liberados")
        assert orden("salud")==salud

    orden("volumen montar","solo lectura")
    # El volumen mantiene una ventana en el heap después de su primer uso.
    cargar("a")
    orden("proceso limpiar")
    salud=orden("salud","SALUD OK")
    libres=int(re.search(r"libres=(\d+)",salud)[1])
    assert libres>(mib-128)*256,salud

    b,a=cargar("b"),cargar("a")
    enlazar(a,a,"rechazado")
    enlazar(a,b)
    lista=ejecutar()
    comprobar(lista,a,0)
    comprobar(lista,b,42,f"origen {a}")
    limpiar()

    a=cargar("max")
    assert "IPC 6" in hasta_servicio(a)
    limpiar()

    # La revocación impide nuevos envíos, no borra mensajes confirmados.
    a,b=cargar("a"),cargar("leer")
    enlazar(a,b)
    assert "IPC 0" in hasta_servicio(a)
    enlazar(a,0,"revocado")
    orden(f"proceso cancelar {a}","liberado")
    comprobar(ejecutar(),b,42,f"cola 0 origen {a}")
    limpiar()

    a,c,b=cargar("a"),cargar("a"),cargar("leer")
    enlazar(a,b)
    enlazar(c,b)
    lista=ejecutar()
    comprobar(lista,a,0)
    comprobar(lista,c,0)
    comprobar(lista,b,42,"cola 1")
    limpiar()

    b,a=cargar("b"),cargar("max")
    enlazar(a,b)
    lista=ejecutar()
    comprobar(lista,b,2**64-1,f"IPC 0 destino 0 cola 0 origen {a}")
    limpiar()

    b,a=cargar("quien"),cargar("a")
    enlazar(a,b)
    comprobar(ejecutar(),b,a)
    limpiar()

    a,b=cargar("serie"),cargar("leer")
    enlazar(a,b)
    lista=ejecutar()
    comprobar(lista,a,2,"IPC 2")
    comprobar(lista,b,1,f"cola 7 origen {a}")
    limpiar()

    a,b,c=cargar("a"),cargar("vacio"),cargar("vence")
    enlazar(a,b)
    enlazar(a,0,"revocado")
    lista=ejecutar()
    comprobar(lista,a,2**64-1,"IPC 3")
    comprobar(lista,b,1,"IPC 1")
    comprobar(lista,c,4,"IPC 4")
    limpiar()

    a,b=cargar("a"),cargar("vacio")
    enlazar(a,b)
    orden(f"proceso cancelar {b}","liberado")
    nuevo=cargar("vacio")
    assert b!=nuevo and b%256==nuevo%256
    enlazar(a,b,"rechazado")
    lista=ejecutar()
    comprobar(lista,a,2**64-1,"IPC 5")
    comprobar(lista,nuevo,1)
    limpiar()


def comprobar_reparto(orden,cpus,titular):
    # Todos los supervivientes reciben un proceso. Ninguno repite CPU ni
    # vuelve al BSP. Un presupuesto posterior de uno solo usa al titular.
    salud=orden("salud","SALUD OK")
    for _ in range(cpus-1):
        orden("proceso crear 4","PID x64")
    orden(f"proceso ejecutar {cpus-1}","Quedan procesos")
    primera=orden("proceso listar")
    usados=re.findall(r"listo desalojos 1 CPU (\d+) ",primera)
    assert sorted(map(int,usados))==list(range(1,cpus)),primera
    orden("proceso ejecutar 1","Quedan procesos")
    orden("proceso listar",f"desalojos 2 CPU {titular} ")
    orden("proceso ejecutar","Sin procesos pendientes")
    lista=orden("proceso listar")
    assert lista.count(" terminado ")==cpus-1 and " CPU 0 " not in lista,lista
    for ident in re.findall(r"PID (\d+) terminado",lista):
        assert f"resultado 0x{0x1234567800000000|int(ident):016X}" in lista,lista
    orden("proceso limpiar")
    assert orden("salud")==salud


def comprobar_retiro(orden,cpus,titular):
    # Una segunda avería no debe reenviar un encargo cancelado a la CPU 0.
    salud=orden("salud","SALUD OK")
    for _ in range(cpus-1):
        orden("proceso crear 3","PID x64")
    omitido=int(re.search(r"Omitir AP (\d+)",orden("prueba retiro","Omitir AP"))[1])
    assert 0<omitido<cpus and omitido!=titular
    orden(f"proceso ejecutar {cpus-1}","Quedan procesos")
    lista=orden("proceso listar")
    assert lista.count(f"desalojos 1 CPU {titular} ")==2,lista
    assert f" CPU {omitido} " not in lista and " CPU 0 " not in lista,lista
    cpu=orden("cpu",f"CPU x64 activas {cpus-2}")
    assert "reasignados 1" in cpu and f"Titular CPU {titular}" in cpu,cpu
    orden("proceso ejecutar","Sin procesos pendientes")
    final=orden("proceso listar")
    assert final.count(" terminado ")==cpus-1 and f" CPU {omitido} " not in final,final
    orden("proceso limpiar")
    assert orden("salud")==salud
    print(f"Retiro AP {omitido} y reasignacion al titular {titular} OK",flush=True)


RONDAS=("ronda","ronda tardia","ronda espera","ronda doble")


def comprobar_ronda(orden,modo,cpus,mib,uefi):
    def crear(comando):
        return int(re.search(r"PID x64 (\d+)",orden(comando,"PID x64"))[1])

    def memoria():
        datos=orden("salud","SALUD OK")
        return tuple(map(int,re.search(r"libres=(\d+) prestadas=(\d+)",datos).groups()))

    def filas():
        lista=orden("proceso listar")
        return {int(l.split()[1]):l for l in lista.splitlines() if l.startswith("PID ")}

    orden("volumen montar","solo lectura")
    crear("proceso cargar a.nxe")
    orden("proceso limpiar")
    # La inyección exige al menos cuatro encargos reales.
    orden("prueba ronda","No se alcanzo")
    libres,prestadas=memoria()
    ids=[crear("proceso crear 3"),crear("proceso crear 3"),
         crear("proceso cargar a.nxe"),crear("proceso cargar leer.nxe")]
    for _ in range(cpus-4):
        ids.append(crear("proceso crear 3"))
    origen,destino=ids[2:4]
    orden(f"proceso enlazar {origen} {destino}","Enlace IPC activo")
    assert memoria()==(libres-7*cpus,prestadas+7*cpus)
    salida=orden("prueba "+modo,"NXK: RELEVO CPU ")
    titular=int(re.search(r"RELEVO CPU (\d+)",salida)[1])
    espera=modo=="ronda espera"
    doble=modo=="ronda doble"
    tardia=modo=="ronda tardia"
    assert 0<titular<cpus and titular!=(2 if espera else 1),salida
    assert salida.count("RELEVO CPU")==1 and ("Planificador reanudado" in salida)==tardia,salida
    estado=orden("cpu",f"Titular CPU {titular}")
    assert f"CPU x64 activas {cpus-1-int(doble)}\n" in estado,estado
    assert f"BSP tardio detenido {int(tardia)}" in estado,estado
    mascara=3 if doble else 1
    cuarentena=0 if tardia or espera else mascara
    assert f"Retiradas (mascara) 0x{mascara:08X} cuarentena 0x{cuarentena:08X}" in estado,estado
    aislados=set(ids[:2 if doble else 0 if espera else 1])
    inicial=filas()
    assert set(inicial)==set(ids),inicial
    detectados={pid for pid,fila in inicial.items() if " aislado " in fila}
    assert detectados==aislados,inicial
    if mib>15360:
        assert all(" banco 16 " in fila for fila in inicial.values()),inicial
    if not tardia:
        # Un presupuesto de una ronda debe dejar exactamente un evento
        # por superviviente, incluso en el AP que ahora dirige la máquina.
        for cpu,pid in enumerate(ids):
            if pid in aislados:
                continue
            fila=inicial[pid]
            assert f" CPU {cpu} " in fila and " listo " in fila,fila
            eventos=sum(int(x) for x in re.findall(r"(?:desalojos|llamadas) (\d+)",fila))
            assert eventos==1,fila
        if "llamadas 1" in inicial[origen]:
            assert "cola 1 " in inicial[destino],inicial
        orden("proceso ejecutar","Sin procesos pendientes")
    final=filas()
    assert {pid for pid,fila in final.items() if " terminado " in fila}==set(ids)-aislados,final
    for pid in set(ids)-aislados-{origen,destino}:
        assert f"resultado 0x{0x1234567800000000|pid:016X}" in final[pid],final
    # Solo un envío confirmado. Un segundo envío dejaría cola 1 tras recibir.
    assert "resultado 0x0000000000000000" in final[origen],final
    mensaje=int(re.search(r"resultado (0x[0-9A-F]+)",final[destino])[1],16)
    cola,remitente=map(int,re.search(r"cola (\d+) origen (\d+)",final[destino]).groups())
    assert (mensaje,cola,remitente)==(42,0,origen),final
    retenidas=7*cuarentena.bit_count()
    orden("proceso limpiar","cuarentena" if retenidas else "liberados")
    assert memoria()==(libres-retenidas,prestadas+retenidas)
    nuevo=crear("proceso crear 2")
    assert nuevo!=ids[0] and (nuevo&255)==(ids[0]&255)
    orden(f"proceso liberar {ids[0]}","no valido")
    orden("proceso ejecutar","Sin procesos pendientes")
    assert " terminado " in filas()[nuevo]
    orden("proceso limpiar")
    fin=memoria()
    assert fin==(libres-retenidas,prestadas+retenidas)
    firmware="UEFI" if uefi else "BIOS"
    print(f"RONDA {firmware} {modo} cpu={cpus} aislados={len(detectados)} "
          f"retenidas={fin[1]-prestadas} mensaje={mensaje} cola={cola} OK",flush=True)


def comprobar_continuidad(orden,modo,cpus,mib):
    def cargar(nombre):
        return int(re.search(r"PID x64 (\d+)",orden(f"proceso cargar {nombre}.nxe","PID x64"))[1])
    def memoria():
        salud=orden("salud","SALUD OK")
        return tuple(map(int,re.search(r"libres=(\d+) prestadas=(\d+)",salud).groups()))
    orden("volumen montar","solo lectura")
    cargar("a")
    orden("proceso limpiar")
    libres,prestadas=memoria()
    if modo=="espera":
        pid=cargar("vence")
    else:
        # El primer despacho trata de enviar 42. El vecino debe ver
        # el buzón vacío aunque el emisor retorne tarde al núcleo.
        pid=cargar("a")
        otro=cargar("vacio")
        orden(f"proceso enlazar {pid} {otro}","Enlace IPC activo")
    salida=orden("prueba "+modo,"NXK: RELEVO CPU ")
    titular=int(re.search(r"RELEVO CPU (\d+)",salida)[1])
    assert 0<titular<cpus and salida.count("RELEVO CPU")==1,salida
    cpu=orden("cpu",f"Titular CPU {titular}")
    assert f"activas {cpus-1}\n" in cpu and "avisos sin respuesta 1" in cpu,cpu
    assert f"BSP tardio detenido {int(modo=='retorno')}" in cpu,cpu
    lista=orden("proceso listar")
    retenidas=7 if modo=="proceso" else 0
    if modo=="espera":
        assert "Planificador reanudado" in salida and f"PID {pid} terminado" in lista,lista
        assert f"resultado 0x0000000000000004 CPU {titular}" in lista,lista
    else:
        assert f"PID {pid} aislado" in lista and f"PID {otro} listo" in lista,lista
        assert "cola 1 " not in lista and "Planificador reanudado" not in salida,lista
        assert memoria()==(libres-7-retenidas,prestadas+7+retenidas)
        orden("proceso ejecutar","Sin procesos pendientes")
        orden("proceso listar","resultado 0x0000000000000001")
        orden(f"proceso liberar {pid}","liberado")
        nuevo=int(re.search(r"PID x64 (\d+)",orden("proceso crear 2","PID x64"))[1])
        assert nuevo!=pid and (nuevo&255)==(pid&255)
        orden(f"proceso liberar {pid}","no valido")
    orden("proceso limpiar","cuarentena" if retenidas else "liberados")
    assert memoria()==(libres-retenidas,prestadas+retenidas)
    comprobar_reparto(orden,cpus,titular)
    if modo=="proceso" and cpus>=4:
        comprobar_retiro(orden,cpus,titular)
    print(f"Continuidad {modo}: CPU {titular}, {cpus-1} activas, {retenidas} marcos retenidos ({mib} MiB)",flush=True)


def comprobar_relevo(orden,modo,cpus,mib):
    def cargar(nombre):
        return int(re.search(r"PID x64 (\d+)",orden(f"proceso cargar {nombre}.nxe","PID x64"))[1])
    orden("volumen montar","solo lectura")
    cargar("a")
    orden("proceso limpiar")
    base=orden("salud","SALUD OK")
    # Dejar un mensaje confirmado y un receptor que todavía no lo consume.
    a,b=cargar("a"),cargar("leer")
    orden(f"proceso enlazar {a} {b}","Enlace IPC activo")
    for _ in range(8):
        orden("proceso ejecutar 1","Quedan procesos")
        lista=orden("proceso listar")
        if "cola 1 " in lista:
            break
    else:
        raise AssertionError(lista)
    vence=cargar("vence")
    ocupado=modo=="relevo"
    if ocupado:
        orden("prueba ocupado","BSP ocupado conservado")
        orden("cpu",f"CPU x64 activas {cpus}")
        orden("proceso listar","cola 1 ")
    salida=orden("prueba "+modo,"NXK: RELEVO CPU ")
    titular=int(re.search(r"RELEVO CPU (\d+)",salida)[1])
    assert 0<titular<cpus and salida.count("RELEVO CPU")==1,salida
    cpu=orden("cpu",f"Titular CPU {titular}")
    assert f"activas {cpus-1}\n" in cpu and f"avisos sin respuesta {1+ocupado}" in cpu,cpu
    assert f"BSP tardio detenido {int(modo=='tardia')}" in cpu,cpu
    orden("cpu iniciar","bloqueada")
    orden("volumen montar","bloqueada")
    orden("proceso cargar a.nxe","bloqueada")
    orden("salud","SALUD OK")
    def reloj():
        return int(re.search(r"locales: (\d+)",orden("tiempo","xAPIC"))[1])
    antes=reloj()
    orden("proceso crear 4","PID x64")
    orden("proceso ejecutar","Sin procesos pendientes")
    lista=orden("proceso listar")
    for pid,valor in ((b,42),(vence,4)):
        fila=next(l for l in lista.splitlines() if l.startswith(f"PID {pid} "))
        assert " CPU 0 " not in fila and f"resultado 0x{valor:016X}" in fila,fila
        if pid==b:
            assert f"cola 0 origen {a}" in fila,fila
        if mib>15360:
            assert " banco 16 " in fila,fila
    assert reloj()>antes and " CPU 0 " not in lista and lista.count(" terminado ")==4,lista
    orden("proceso limpiar","liberados")
    assert orden("salud")==base
    orden("cpu",f"Titular CPU {titular}")
    comprobar_reparto(orden,cpus,titular)
    print(f"Relevo {modo} CPU {titular}, IPC, plazos y memoria OK ({mib} MiB)",flush=True)


def probar(cpus=1,uefi=False,ipc=False,mib=64,relevo=None):
    hola=ensamblar((raiz/"lenguaje/ejemplos/hola64.nxa64").read_text(encoding="utf8"))
    # Solicitar dos bytes desde el último de la página de datos.
    invalida=paquete(bytes.fromhex("48 bf ff 1f 00 00 80 00 00 00 48 be 02 00 00 00 00 00 00 00 "
                                   "48 b8 02 00 00 00 00 00 00 00 cd 31 cd 30"))
    archivos={"hola.nxe":hola, "id.nxe":ensamblar("reloj\nceder\npid\nsalir"),
              "lento.nxe":ensamblar("contar 50000000\ncpu\nsalir"),
              "rango.nxe":invalida,"corto.nxe":hola[:-1],"firma.nxe":b"!"+hola[1:],
              "op.nxe":paquete(b"\xff\xcd\x30"),"suma.nxe":hola}
    build=raiz/("build/x64-relevo" if relevo else "build")
    if ipc or relevo:
        archivos=volumen_ipc(100 if relevo=="espera" else 3)
    imagen=crear(archivos,version=2 if uefi else 1)
    if not ipc and not relevo:
        imagen[imagen.rfind(hola)+18]^=1
    with tempfile.TemporaryDirectory(dir=raiz/"build") as tmp:
        base=Path(tmp)
        (base/"apps.img").write_bytes(imagen)
        args=[qemu/"qemu-system-x86_64.exe","-accel","tcg","-cpu","qemu64","-smp",str(cpus),
              "-m",f"{mib}M","-display","none","-serial","stdio","-monitor","none","-no-reboot"]
        if uefi:
            shutil.copytree(build/"uefi/EFI",base/"esp/EFI")
            shutil.copyfile(qemu/"share/edk2-i386-vars.fd",base/"vars.fd")
            args+=["-drive",f"if=pflash,unit=0,format=raw,readonly=on,file={(qemu/'share/edk2-x86_64-code.fd').as_posix()}",
                   "-drive","if=pflash,unit=1,format=raw,file=vars.fd"]
            disco="fat:ro:esp"
        else:
            disco=(build/"nxk.img").as_posix()
        for i,nombre in enumerate((disco,"apps.img")):
            args+=["-drive",f"if=ide,index={i},format=raw,snapshot=on,file={nombre}"]
        serie=base/"serie"
        with serie.open("wb") as log,subprocess.Popen(args,cwd=base,stdin=subprocess.PIPE,stdout=log) as vm:
            def orden(s="",marca=""):
                inicio=serie.stat().st_size if s else 0
                if s:
                    for b in (s+"\n").encode():
                        vm.stdin.write(bytes([b]))
                        vm.stdin.flush()
                        time.sleep(.006)
                limite=time.monotonic()+18
                while vm.poll() is None and time.monotonic()<limite:
                    salida=serie.read_bytes()[inicio:].decode("ascii","replace").replace("\r","")
                    if "Shell> " in salida: raise RuntimeError(salida[:1100])
                    if "nxk> " in salida:
                        assert marca in salida,(s,salida)
                        return salida
                    time.sleep(.02)
                raise RuntimeError((s,serie.read_bytes()[-600:]))
            try:
                orden()
                if relevo:
                    orden("prueba relevo","requiere AP")
                elif cpus==1:
                    orden("prueba relevo","Comando desconocido")
                orden("cpu iniciar",f"CPU x64 activas {min(cpus,8)}")
                orden("cpu iniciar",f"CPU x64 activas {min(cpus,8)}")
                if relevo:
                    if relevo in RONDAS:
                        comprobar_ronda(orden,relevo,cpus,mib,uefi)
                    elif relevo in ("proceso","retorno","espera"):
                        comprobar_continuidad(orden,relevo,cpus,mib)
                    else:
                        comprobar_relevo(orden,relevo,cpus,mib)
                    assert (base/"apps.img").read_bytes()==imagen
                    return
                if ipc:
                    comprobar_ipc(orden,mib)
                    orden("cpu","BSP rearmes PIT 0 avisos sin respuesta 0")
                    assert (base/"apps.img").read_bytes()==imagen
                    print("UEFI" if uefi else "BIOS",cpus,"CPU",mib,"MiB: IPC NX64 OK",flush=True)
                    return
                orden("proceso cargar hola.nxe","rechazada")
                orden("volumen montar","solo lectura")
                for nombre in ("corto","firma","op","suma","ausente"):
                    orden("proceso cargar "+nombre+".nxe","rechazada")
                orden("proceso listar","Sin procesos")
                salud=orden("salud","SALUD OK")
                secundarios=min(cpus,8)-1
                assert f"prestadas={27*secundarios} " in salud,salud
                assert f"guardas={8*(1+secundarios)}" in salud,salud
                for app in ("hola","id","rango","lento"):
                    pid=int(re.search(r"PID x64 (\d+)",orden("proceso cargar "+app+".nxe","PID x64"))[1])
                    if app=="id":
                        identidad=pid
                orden("volumen desmontar")
                orden("proceso ejecutar 4","Quedan procesos")
                inicial=orden("proceso listar")
                for cpu in range(min(4,cpus)):
                    assert inicial.count(f" CPU {cpu} ")==1+(3-cpu)//cpus,inicial
                orden("proceso ejecutar","Sin procesos pendientes")
                resultado=orden("proceso listar","salida Hola desde NXK de 64 bits")
                assert "resultado 0x000000000000002A" in resultado,resultado
                assert f"resultado 0x{identidad:016X}" in resultado,resultado
                assert "resultado 0xFFFFFFFFFFFFFFFF" in resultado,resultado
                assert "llamadas 2 salida Hola" in resultado and "llamadas 3" in resultado,resultado
                assert resultado.count("terminado")==4,resultado
                assert re.search(fr"PID {pid} terminado desalojos [1-9][0-9]* resultado 0x0{{15}}[0-7]",resultado),resultado
                orden("proceso limpiar")
                assert salud==orden("salud")
                if cpus>1:
                    for _ in range(8):
                        orden("proceso crear 5","PID x64")
                    orden("proceso crear 5","No se pudo crear")
                    orden("proceso ejecutar 8","Quedan procesos")
                    lista=orden("proceso listar")
                    for cpu in range(min(8,cpus)):
                        assert lista.count(f"listo desalojos 1 CPU {cpu} ")==1+(7-cpu)//cpus,lista
                    orden("proceso ejecutar 3","Quedan procesos")
                    parcial=orden("proceso listar")
                    assert parcial.count("listo desalojos 2 ")==3,parcial
                    assert parcial.count("listo desalojos 1 ")==5,parcial
                    orden("proceso ejecutar","Sin procesos")
                    final=orden("proceso listar")
                    ids=re.findall(r"PID (\d+) listo",lista)
                    assert len(set(ids))==8 and final.count("terminado")==8,final
                    for ident in ids:
                        sello=0x1234567800000000|int(ident)
                        assert re.search(rf"PID {ident} terminado desalojos \d+ resultado 0x{sello:016X}",final),final
                    orden("proceso limpiar")
                    orden("usuario fallos","Seis fallos CPL3 contenidos")
                    orden("proceso demo","dos procesos aislados")
                    assert salud==orden("salud")
                    ap=orden("cpu","turnos AP")
                    cuentas=re.findall(r"turnos AP (0x[0-9A-F]+)",ap)
                    assert len(cuentas)==min(cpus,8)-1 and all(int(c,16)>=5 for c in cuentas),ap
                orden("cpu","BSP rearmes PIT 0 avisos sin respuesta 0")
                print("UEFI" if uefi else "BIOS",cpus,"CPU, NX64 OK",resultado,flush=True)
            finally:
                if vm.poll() is None:
                    vm.kill()
        assert (base/"apps.img").read_bytes()==imagen


if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--uefi",action="store_true")
    p.add_argument("--memoria-alta",action="store_true")
    p.add_argument("--relevo",action="store_true")
    opciones=p.parse_args()
    if opciones.relevo:
        for uefi in ([False,True] if opciones.uefi else [False]):
            for modo in RONDAS:
                alta=opciones.memoria_alta and modo=="ronda"
                probar(8 if modo=="ronda doble" else 4,uefi,relevo=modo,mib=17408 if alta else 128)
        probar(4,relevo="relevo",mib=17408 if opciones.memoria_alta else 64)
        probar(2,relevo="tardia")
        probar(4,relevo="espera")
        probar(4,relevo="proceso",mib=17408 if opciones.memoria_alta else 128)
        probar(2,relevo="retorno")
        if opciones.uefi:
            probar(4,True,relevo="tardia",mib=17408 if opciones.memoria_alta else 512)
            probar(4,True,relevo="relevo",mib=512)
            probar(4,True,relevo="espera",mib=128)
            probar(4,True,relevo="retorno",mib=17408 if opciones.memoria_alta else 256)
            probar(8,True,relevo="proceso",mib=256)
    if opciones.memoria_alta:
        probar(4,ipc=True,mib=17408)
        if opciones.uefi:
            probar(4,True,ipc=True,mib=17408)
    probar()
    probar(2)
    probar(8)
    probar(9)
    probar(1,ipc=True,mib=1152)
    probar(4,ipc=True,mib=5120)
    probar(4,ipc=True,mib=9216)
    if opciones.uefi:
        probar(4,True)
        probar(8,True)
        probar(4,True,ipc=True,mib=1536)
        probar(4,True,ipc=True,mib=5120)
        probar(4,True,ipc=True,mib=9216)
