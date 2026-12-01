"""Comprueba excepciones y protecciones en QEMU x86. --nx prueba solo NX."""
import argparse, os, pathlib, re, subprocess
entorno=os.environ.copy()
# Windows PowerShell debe reconstruir sus rutas, no heredar las de PowerShell 7.
entorno={k:v for k,v in entorno.items() if k.lower()!='psmodulepath'}
raiz=pathlib.Path(__file__).resolve().parents[1]
construir=['powershell.exe','-NoProfile','-ExecutionPolicy','Bypass','-File',str(raiz/'build.ps1'),'-Architecture','x86']
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--nx',action='store_true')
casos=((714,0x15),) if parser.parse_args().nx else (
    (3,0),(6,0),(13,0xfff8),(14,2),(114,3),(214,2),(314,0),(414,0),(514,0),(614,7),(714,0x15))
try:
    for vector,error in casos:
        subprocess.run(construir+['-Test','-ExceptionTest','-ExceptionVector',str(vector)],check=True,env=entorno)
        cpu='qemu32,+pae,+nx' if vector==714 else 'qemu32'
        p=subprocess.run([str(raiz/'tools/qemu/qemu-system-i386.exe'),'-machine','pc','-accel','tcg',
            '-cpu',cpu,'-m','32M','-drive','file=build/x86/nxk-test.img,format=raw,if=ide',
            '-display','none','-serial','stdio','-monitor','none','-no-reboot',
            '-device','isa-debug-exit,iobase=0xf4,iosize=0x04'],cwd=raiz,capture_output=True,timeout=30)
        (raiz/f'build/x86/excepcion-{vector}.log').write_bytes(p.stdout)
        if vector in (514,614,714):
            esperado=13 if vector==514 else 14
            patron=f'VECTOR: 0x{esperado:08X} ERROR: 0x{error:08X}'.encode()
            if p.returncode!=37 or patron not in p.stdout or b'CS: 0x0000002B' not in p.stdout:
                raise RuntimeError(f'Proteccion de usuario fallo: {p.stdout!r}')
            if vector==614 and b'CR2: 0x00010000' not in p.stdout: raise RuntimeError('Direccion protegida incorrecta')
            if vector==714:
                direccion=re.search(rb'CR2: 0x([0-9A-F]+)',p.stdout)
                eip=re.search(rb'EIP: 0x([0-9A-F]+)',p.stdout)
                if not direccion or not eip or direccion[1]!=eip[1] or b'NXK: PAGINACION PAE NX' not in p.stdout:
                    raise RuntimeError(f'El fallo NX no coincide con la instruccion: {p.stdout!r}')
                print('NX: lectura de instruccion bloqueada en pagina presente de CPL3.')
                continue
            print(f'USUARIO {vector}: acceso privilegiado bloqueado.')
            continue
        if vector==414:
            if p.returncode!=37 or b'USUARIO RING3 A KERNEL RING0 OK' not in p.stdout:
                raise RuntimeError(f'Transicion de privilegios fallo: {p.stdout!r}')
            print('USUARIO: transicion ring3 a ring0 verificada.')
            continue
        if vector==314:
            if p.returncode!=37 or b'DOBLE FALLO - PILA DE EMERGENCIA ACTIVA' not in p.stdout:
                raise RuntimeError(f'Pila de emergencia fallo: {p.stdout!r}')
            print('DOBLE FALLO: pila independiente verificada.')
            continue
        m=re.search(rb'VECTOR: 0x([0-9A-F]+) ERROR: 0x([0-9A-F]+) EIP: 0x([0-9A-F]+)',p.stdout)
        if p.returncode!=37 or not m or tuple(int(x,16) for x in m.groups()[:2])!=(14 if vector in (114,214) else vector,error):
            raise RuntimeError(f'Diagnostico incorrecto para vector {vector}: {p.stdout!r}')
        if not 0x10000<=int(m[3],16)<0x18000: raise RuntimeError('EIP fuera del kernel')
        if vector==14 and b'CR2: 0x00000000' not in p.stdout: raise RuntimeError('CR2 nulo incorrecto')
        if vector==214 and b'CR2: 0x00101000' not in p.stdout: raise RuntimeError('Guarda no detectada')
        if vector==114:
            cr2=re.search(rb'CR2: 0x([0-9A-F]+)',p.stdout)
            if not cr2 or not 0x10000<=int(cr2[1],16)<0x18000: raise RuntimeError('CR2 fuera de codigo')
        print(f'EXCEPCION {vector}: vector, error y EIP verificados.')
finally:
    subprocess.run(construir,check=True,env=entorno)
