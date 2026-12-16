"""NEXTRY CPL3 leyendo NXFS; restaura imagen normal al terminar."""
import pathlib,subprocess,os,sys,time
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parent))
from crear_volumen import crear
raiz=pathlib.Path(__file__).resolve().parents[1]
entorno={k:v for k,v in os.environ.items() if k.lower()!='psmodulepath'}
construir=['powershell.exe','-NoProfile','-ExecutionPolicy','Bypass','-File',str(raiz/'build.ps1'),'-Architecture','x86']
carpeta=raiz/'build/x86/usuario-volumen-pruebas';carpeta.mkdir(exist_ok=True)
patron=bytes(33+(i*37+i//251)%90 for i in range(4096))
base=crear({'leeme.txt':b'NEXTRY_DISCO_VALIDO\n'})
corrupto=bytearray(base);corrupto[512]^=1
corrupto_final=crear({'leeme.txt':patron})
corrupto_final[512+len(patron)-1]^=1
casos={'correcto':base,'corrupto':corrupto,'grande':crear({'leeme.txt':b'G'*257}),'maximo':crear({'leeme.txt':patron}),'vacio':crear({'leeme.txt':b''}),'minimo':crear({'leeme.txt':b'@'}),'exacto':crear({'leeme.txt':b'E'*256}),
       'ausente':crear({'otro.txt':b'otro'}),'sin_montar':base,'corrupto_final':corrupto_final}
casos['nxfc-generaciones'] = crear({'leeme.txt': b'NXFC_DATO_ACTUAL'}, catalogo_doble=True,
                                  anteriores={'leeme.txt': b'NXFC_DATO_PREVIO'})
try:
    subprocess.run(construir+['-FuenteUsuario','lenguaje/ejemplos/usuario_volumen.nxf'],cwd=raiz,env=entorno,check=True,capture_output=True)
    for nombre,datos in casos.items():
        disco=carpeta/f'{nombre}.img';disco.write_bytes(datos);log=carpeta/f'{nombre}.log'
        with log.open('wb',buffering=0) as salida:
            p=subprocess.Popen([str(raiz/'tools/qemu/qemu-system-i386.exe'),'-machine','pc','-accel','tcg',
                '-cpu','qemu32','-m','32M','-drive','file=build/x86/nxk.img,format=raw,if=ide,index=0',
                '-drive',f'file={disco.as_posix()},format=raw,if=ide,index=1,snapshot=on','-snapshot',
                '-display','none','-serial','stdio','-monitor','none','-no-reboot'],cwd=raiz,
                stdin=subprocess.PIPE,stdout=salida,stderr=salida)
            def esperar(texto,n=1,plazo=15):
                fin=time.monotonic()+plazo
                while time.monotonic()<fin:
                    if log.read_bytes().count(texto)>=n:return
                    if p.poll() is not None:raise RuntimeError('QEMU termino')
                    time.sleep(.03)
                raise RuntimeError(log.read_bytes()[-2000:].decode(errors='replace'))
            def enviar(texto):
                for v in texto:p.stdin.write(bytes([v]));p.stdin.flush();time.sleep(.003)
            try:
                esperar(b'nxk> ')
                if nombre!='sin_montar':enviar(b'volumen montar\n');esperar(b'Volumen NXFS montado')
                enviar(b'usuario nextry\n')
                if nombre=='correcto':
                    esperar(b'NEXTRY_DISCO_VALIDO');esperar(b'Aplicacion NEXTRY protegida termino.')
                    enviar(b'escribir leeme.txt SOMBRA_RAM\nusuario nextry\n')
                    esperar(b'SOMBRA_RAM',2);esperar(b'Aplicacion NEXTRY protegida termino.',2)
                    enviar(b'escribir leeme.txt \nusuario nextry\n')
                    esperar(b'Aplicacion NEXTRY protegida termino.',3)
                    if log.read_bytes().count(b'NEXTRY_DISCO_VALIDO')!=1:raise RuntimeError('RAM vacio no debe buscar disco')
                    enviar(b'borrar leeme.txt\nusuario nextry\n')
                    esperar(b'NEXTRY_DISCO_VALIDO',2);esperar(b'Aplicacion NEXTRY protegida termino.',4)
                    enviar(b'leer leeme.txt\n');esperar(b'NEXTRY_DISCO_VALIDO',3)
                    # Una app pierde el acceso a NXFS al desmontar y lo recupera
                    # al montar otra vez. La copia previa no debe aparecer.
                    enviar(b'volumen desmontar\nusuario nextry\n')
                    esperar(b'Volumen NXFS desmontado.')
                    esperar(b'Aplicacion NEXTRY fallo.')
                    if log.read_bytes().count(b'NEXTRY_DISCO_VALIDO')!=3:
                        raise RuntimeError('NEXTRY leyo contenido tras desmontar')
                    enviar(b'volumen montar\nusuario nextry\n')
                    esperar(b'Volumen NXFS montado',2)
                    esperar(b'NEXTRY_DISCO_VALIDO',4)
                    esperar(b'Aplicacion NEXTRY protegida termino.',5)
                    # Un reinicio IDE invalida NXFS aunque el proceso no haya
                    # pedido desmontar. El siguiente montaje restaura el acceso.
                    prompts=log.read_bytes().count(b'nxk> ')
                    enviar(b'discos reiniciar\n')
                    esperar(b'Canal IDE reiniciado.')
                    esperar(b'nxk> ',prompts+1)
                    enviar(b'usuario nextry\n')
                    esperar(b'Aplicacion NEXTRY fallo.',2)
                    if log.read_bytes().count(b'NEXTRY_DISCO_VALIDO')!=4:
                        raise RuntimeError('NEXTRY uso un catalogo anterior a SRST')
                    enviar(b'volumen montar\nusuario nextry\n')
                    esperar(b'Volumen NXFS montado',3)
                    esperar(b'NEXTRY_DISCO_VALIDO',5)
                    esperar(b'Aplicacion NEXTRY protegida termino.',6)
                elif nombre == 'nxfc-generaciones':
                    esperar(b'NXFC_DATO_ACTUAL')
                    esperar(b'Aplicacion NEXTRY protegida termino.')
                    enviar(b'volumen montar anterior\nusuario nextry\n')
                    esperar(b'NXFC1 banco 1, generacion 1.')
                    esperar(b'NXFC_DATO_PREVIO')
                    esperar(b'Aplicacion NEXTRY protegida termino.', 2)
                    enviar(b'volumen montar\nusuario nextry\n')
                    esperar(b'NXFC_DATO_ACTUAL', 2)
                    esperar(b'Aplicacion NEXTRY protegida termino.', 3)
                    assert log.read_bytes().count(b'NXFC_DATO_PREVIO') == 1
                elif nombre in ('grande','maximo','vacio','minimo','exacto'):
                    esperado={'grande':b'G'*257,'maximo':patron,'vacio':b'','minimo':b'@','exacto':b'E'*256}[nombre]
                    if esperado: esperar(esperado)
                    esperar(b'Aplicacion NEXTRY protegida termino.')
                else:
                    esperar(b'Aplicacion NEXTRY fallo.')
                    if b'NEXTRY_DISCO_VALIDO' in log.read_bytes():raise RuntimeError('Contenido invalido publicado')
                    if nombre=='corrupto_final' and patron[:256] in log.read_bytes():
                        raise RuntimeError('Se publico un tramo antes de verificar el ultimo sector')
                enviar(b'help\n');esperar(b'help | version')
                print('USUARIO NXFS '+nombre+': correcto.')
            finally:p.terminate();p.wait(timeout=5)
        if disco.read_bytes()!=datos:raise RuntimeError('La imagen base cambio')

    # Un proceso CPL3 puede leer NXFS2 por tramos a lo largo de muchos turnos.
    fuente=carpeta/'usuario_extenso.nxf'
    fuente.write_text('funcion inicio\n    mostrar_archivo "leeme.txt"\nfin\n',encoding='utf-8')
    aplicacion=carpeta/'usuario_extenso.nxe'
    subprocess.run(['powershell.exe','-NoProfile','-ExecutionPolicy','Bypass','-File',
        str(raiz/'compilar-usuario.ps1'),'-Fuente',str(fuente),'-Salida',str(aplicacion)],
        cwd=raiz,env=entorno,check=True,capture_output=True)
    patron_extenso=bytes(33+(i*37+i//251)%90 for i in range(70000))
    datos=crear({'programa.nxe':aplicacion.read_bytes(),'leeme.txt':patron_extenso})
    disco=carpeta/'nxfs2-proceso.img';disco.write_bytes(datos);log=carpeta/'nxfs2-proceso.log'
    with log.open('wb',buffering=0) as salida:
        p=subprocess.Popen([str(raiz/'tools/qemu/qemu-system-i386.exe'),'-machine','pc','-accel','tcg',
            '-cpu','qemu32','-m','32M','-drive','file=build/x86/nxk.img,format=raw,if=ide,index=0',
            '-drive',f'file={disco.as_posix()},format=raw,if=ide,index=1,snapshot=on','-snapshot',
            '-display','none','-serial','stdio','-monitor','none','-no-reboot'],cwd=raiz,
            stdin=subprocess.PIPE,stdout=salida,stderr=salida)
        try:
            esperar(b'nxk> ')
            enviar(b'volumen montar\n');esperar(b'Volumen NXFS montado')
            enviar(b'proceso cargar programa.nxe\n');esperar(b'nxk> ',3)
            assert b'Proceso ID ' in log.read_bytes()
            # Separar la salida del programa de los mensajes de cada turno.
            orden=b'proceso ejecutar 128\n'
            mensajes=(b'Presupuesto agotado; quedan lecturas de disco pendientes.\n',
                      b'Presupuesto agotado; quedan procesos listos.\n',
                      b'Procesos sin pendientes.\n')
            recibido=bytearray()
            for lote in range(1,129):
                inicio=log.stat().st_size
                enviar(orden);esperar(b'nxk> ',3+lote)
                bloque=log.read_bytes()[inicio:].replace(b'\r\n',b'\n')
                assert bloque.startswith(orden) and bloque.endswith(b'nxk> '), bloque[-160:]
                salida_app=bloque[len(orden):-5]
                fin=next((m for m in mensajes if salida_app.endswith(m)),None)
                assert fin is not None, salida_app[-160:]
                recibido.extend(salida_app[:-len(fin)])
                if fin==mensajes[-1]: break
            else: raise RuntimeError('El proceso no terminó en 128 presupuestos')
            assert recibido==patron_extenso+b'\n' and lote>1
            enviar(b'proceso listar\n');esperar(b'normal, salida 0')
            print(f'NXFS2 CPL3: 70000 bytes exactos, salida 0, {lote} presupuestos.')
        finally:p.terminate();p.wait(timeout=5)
    if disco.read_bytes()!=datos:raise RuntimeError('La imagen NXFS2 cambio durante la lectura')
finally:subprocess.run(construir,cwd=raiz,env=entorno,check=True,capture_output=True)
