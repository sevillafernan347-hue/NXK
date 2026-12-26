"""Persistencia en discos virtuales descartables: reinicio, corrupcion y commits cortados."""
import pathlib,subprocess,time,struct,sys
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parent))
from crear_persistencia import crear,huella
raiz=pathlib.Path(__file__).resolve().parents[1]
carpeta=raiz/'build/x86/persistencia-pruebas'; carpeta.mkdir(exist_ok=True)
arranque=raiz/'build/x86/nxk.img'; original=arranque.read_bytes()
numero=0
class Maquina:
    def __init__(self,disco,fallo=None):
        self.ruta=disco.as_posix()
        if fallo:
            evento,sector=fallo
            config=disco.with_suffix('.conf')
            config.write_text(f'[inject-error]\nevent = "{evento}"\nerrno = "5"\n'
                              f'sector = "{sector}"\nonce = "off"\n',encoding='ascii')
            self.ruta=f'blkdebug:{config.relative_to(raiz).as_posix()}:{disco.relative_to(raiz).as_posix()}'
    def __enter__(self):
        global numero
        numero+=1; self.log=carpeta/f'caso-{numero}.log'; self.f=self.log.open('wb',buffering=0)
        self.p=subprocess.Popen([str(raiz/'tools/qemu/qemu-system-i386.exe'),'-machine','pc','-accel','tcg','-cpu','qemu32','-m','32M',
            '-drive',f'file={arranque.as_posix()},format=raw,if=ide,index=0,snapshot=on',
            '-drive',f'file={self.ruta},format=raw,if=ide,index=1,cache=writeback',
            '-display','none','-serial','stdio','-monitor','none','-no-reboot'],cwd=raiz,
            stdin=subprocess.PIPE,stdout=self.f,stderr=self.f)
        try:self.esperar(0)
        except BaseException:self.__exit__(None,None,None);raise
        return self
    def esperar(self,desde):
        fin=time.monotonic()+15
        while time.monotonic()<fin:
            datos=self.log.read_bytes()[desde:]
            if b'nxk> ' in datos:return datos
            if self.p.poll() is not None:break
            time.sleep(.02)
        raise AssertionError(self.log.read_text(errors='replace'))
    def comando(self,texto,esperado):
        desde=self.log.stat().st_size
        for v in (texto+'\n').encode():self.p.stdin.write(bytes([v]));self.p.stdin.flush();time.sleep(.003)
        datos=self.esperar(desde)
        assert esperado in datos,(texto,datos)
        return datos
    def __exit__(self,*args):
        self.p.terminate();self.p.wait(timeout=5);self.f.close()

def imagen(nombre,datos):
    p=carpeta/(nombre+'.img');p.write_bytes(datos);return p

def comprobar(nombre,datos,esperado=b'ANTERIOR_0',fallo=False):
    p=imagen(nombre,datos)
    with Maquina(p) as m:
        if fallo:
            m.comando('persistencia estado',b'Persistencia fallo')
            m.comando('persistencia comparar',b'Persistencia fallo')
            m.comando('persistencia listar',b'Persistencia fallo')
            m.comando('persistencia recuperar actual f0 copia',b'Persistencia fallo')
            m.comando('persistencia reparar',b'Persistencia fallo')
            m.comando('persistencia cargar anterior',b'Persistencia fallo')
            m.comando('escribir testigo CONSERVADO',b'Archivo guardado')
            m.comando('persistencia cargar',b'Persistencia fallo')
            m.comando('leer testigo',b'CONSERVADO')
            m.comando('persistencia guardar',b'Persistencia fallo')
        else:
            m.comando('persistencia cargar',b'Instantanea recuperada')
            m.comando('leer f0',esperado)
    assert p.read_bytes()==datos,nombre+' modifico disco al rechazar/leer'
    print('PERSISTENCIA '+nombre+': OK',flush=True)

p=imagen('reinicios',crear())
with Maquina(p) as m:
    m.comando('persistencia cargar',b'Disco de datos sin instantanea')
    m.comando('persistencia estado',b'Disco de datos sin instantanea')
    m.comando('persistencia cargar anterior',b'Sin copia anterior valida')
    m.comando('persistencia resolver',b'No hay un guardado pendiente.')
    m.comando('persistencia reparar',b'Disco de datos sin instantanea')
    m.comando('persistencia comparar',b'Disco de datos sin instantanea')
    assert p.read_bytes()==crear()
    for i in range(8):m.comando(f'escribir f{i} ANTERIOR_{i}',b'Archivo guardado')
    m.comando('persistencia guardar',b'Instantanea guardada')
antigua=p.read_bytes()
with Maquina(p) as m:
    m.comando('persistencia cargar',b'Instantanea recuperada')
    m.comando('persistencia estado',b'NXPD1 actual=1 anterior=0')
    m.comando('persistencia cargar anterior',b'Sin copia anterior valida')
    m.comando('persistencia listar anterior',b'Copia no disponible')
    m.comando('persistencia recuperar anterior f0 copia',b'Copia no disponible')
    m.comando('discos reiniciar',b'Canal IDE reiniciado.')
    m.comando('leer f0',b'ANTERIOR_0')
    m.comando('persistencia cargar',b'Instantanea recuperada')
    for i in range(8):
        m.comando(f'leer f{i}',f'ANTERIOR_{i}'.encode())
        m.comando(f'escribir f{i} NUEVO_{i}',b'Archivo guardado')
    m.comando('persistencia guardar',b'Instantanea guardada')
nueva=p.read_bytes()
assert struct.unpack_from('<I',antigua,512+8)[0]==1
assert struct.unpack_from('<I',nueva,5120+8)[0]==2
with Maquina(p) as m:
    m.comando('persistencia cargar',b'Instantanea recuperada')
    for i in range(8):m.comando(f'leer f{i}',f'NUEVO_{i}'.encode())
    m.comando('persistencia estado',b'NXPD1 actual=2 anterior=1')
    m.comando('persistencia cargar anterior',b'Copia anterior recuperada')
    for i in range(8):m.comando(f'leer f{i}',f'ANTERIOR_{i}'.encode())
    m.comando('persistencia estado',b'NXPD1 actual=2 anterior=1')
    m.comando('leer f0',b'ANTERIOR_0')
    m.comando('persistencia cargar',b'Instantanea recuperada')
    m.comando('leer f0',b'NUEVO_0')
    assert p.read_bytes()==nueva
    antes=m.comando('mem',b'RAM')
    for _ in range(3):m.comando('persistencia cargar',b'Instantanea recuperada')
    assert m.comando('mem',b'RAM')==antes
    for i in range(8):m.comando(f'borrar f{i}',b'Archivo borrado')
    m.comando('persistencia guardar',b'Instantanea guardada')
with Maquina(p) as m:
    m.comando('escribir temporal DESCARTAR',b'Archivo guardado')
    m.comando('persistencia cargar',b'Instantanea recuperada')
    m.comando('leer f0',b'No se pudo leer')
    m.comando('leer temporal',b'No se pudo leer')
tercera=p.read_bytes()
with Maquina(p) as m:
    m.comando('persistencia estado',b'NXPD1 actual=3 anterior=2')
    m.comando('persistencia cargar anterior',b'Copia anterior recuperada')
    m.comando('leer f0',b'NUEVO_0')
assert p.read_bytes()==tercera
print('PERSISTENCIA ambas direcciones y RAM anterior sin escritura: OK',flush=True)
print('PERSISTENCIA reinicios, recuperacion IDE, 8 archivos, vacio y memoria estable: OK',flush=True)
# Las dos generaciones tienen nombres iguales con contenidos distintos.
p=imagen('selectiva',nueva)
with Maquina(p) as m:
    m.comando('escribir f0 EN_RAM',b'Archivo guardado')
    for sufijo,gen,n in [('',2,7),(' anterior',1,10)]:
        listado=m.comando('persistencia listar'+sufijo,f'generacion={gen} archivos=8'.encode())
        for i in range(8):assert f'f{i}  {n} bytes'.encode() in listado
    m.comando('persistencia recuperar actual f0 hoy',b'Archivo recuperado en RAM')
    m.comando('persistencia recuperar anterior f0 ayer',b'Archivo recuperado en RAM')
    m.comando('persistencia recuperar anterior f0 f0',b'El destino ya existe')
    m.comando('persistencia recuperar actual f0 ayer',b'El destino ya existe')
    m.comando('persistencia recuperar actual falta nueva',b'Archivo ausente')
    for args in ('actual','actual f0','otra f0 a','actual f0 a b','actual f0 a/b','actual f0 '+'a'*24):
        m.comando('persistencia recuperar '+args,b'Uso: persistencia recuperar')
    for nombre,valor in [('f0',b'EN_RAM'),('hoy',b'NUEVO_0'),('ayer',b'ANTERIOR_0')]:
        m.comando('leer '+nombre,valor)
    m.comando('persistencia cargar',b'Instantanea recuperada')
    m.comando('persistencia recuperar anterior f1 copia',b'RAM sin espacio')
    m.comando('leer f1',b'NUEVO_1')
assert p.read_bytes()==nueva
print('PERSISTENCIA catalogos y rescate de ambas copias sin sobrescribir: OK',flush=True)

p=imagen('selectiva-vacia',tercera)
with Maquina(p) as m:
    m.comando('persistencia listar',b'generacion=3 archivos=0')
    m.comando('persistencia recuperar actual f7 copia',b'Archivo ausente')
    m.comando('persistencia recuperar anterior f7 copia',b'Archivo recuperado')
    m.comando('leer copia',b'NUEVO_7')
assert p.read_bytes()==tercera
print('PERSISTENCIA sin sustitucion entre generaciones: OK',flush=True)

# Error de lectura en el último sector del banco B, con origen solicitado en A.
p=imagen('ata-lectura',nueva)
with Maquina(p,('read_aio',18)) as m:
    m.comando('escribir testigo INTACTO',b'Archivo guardado')
    salida=m.comando('persistencia listar anterior',b'Persistencia fallo; codigo 4')
    assert b'generacion=' not in salida
    m.comando('persistencia recuperar anterior f0 copia',b'Persistencia fallo; codigo 4')
    m.comando('leer testigo',b'INTACTO')
    m.comando('leer copia',b'No se pudo leer')
assert p.read_bytes()==nueva
print('PERSISTENCIA error ATA sin catalogo parcial ni cambio en RAM: OK',flush=True)

# El primer sector de datos de B falla. A debe seguir recuperable al reiniciar.
p=imagen('ata-escritura',antigua)
with Maquina(p,('write_aio',11)) as m:
    m.comando('escribir prueba NO_PUBLICAR',b'Archivo guardado')
    m.comando('persistencia guardar',b'Persistencia fallo; codigo 4')
    m.comando('leer prueba',b'NO_PUBLICAR')
assert p.read_bytes()==antigua
with Maquina(p) as m:
    m.comando('persistencia recuperar actual f0 copia',b'Archivo recuperado')
    m.comando('leer copia',b'ANTERIOR_0')
assert p.read_bytes()==antigua
print('PERSISTENCIA error ATA de escritura y recuperacion al reiniciar: OK',flush=True)

# Comparar RAM por contenido, incluso con huecos y ocho archivos ocupados.
p=imagen('diferencias',nueva)
with Maquina(p) as m:
    m.comando('persistencia cargar',b'Instantanea recuperada')
    m.comando('persistencia comparar',b'nuevos=0 modificados=0 ausentes=0')
    m.comando('borrar f1',b'Archivo borrado')
    m.comando('escribir extra TESTIGO',b'Archivo guardado')
    m.comando('escribir f7 NUEVO_X',b'Archivo guardado')
    m.comando('persistencia comparar',b'nuevos=1 modificados=1 ausentes=1')
    m.comando('persistencia reparar',b'Ya hay dos copias validas')
    m.comando('leer extra',b'TESTIGO')
    m.comando('leer f7',b'NUEVO_X')
assert p.read_bytes()==nueva
print('PERSISTENCIA comparacion y respaldo sano sin escrituras: OK',flush=True)

# Ambas direcciones, incluyendo un destino vacío y pérdida posterior del origen.
for caso,origen,danar in [('vacio',0,None),('datos-b',0,11*512+32),('cabecera-a',1,512)]:
    b=bytearray(antigua if danar is None else nueva)
    if danar is not None:b[danar]^=1
    p=imagen('reparar-'+caso,b)
    inicio=(1+9*origen)*512
    otro=(1+9*(1-origen))*512
    contenido=b'ANTERIOR_7' if not origen else b'NUEVO_7'
    with Maquina(p) as m:
        m.comando('escribir testigo NO_GUARDAR',b'Archivo guardado')
        m.comando('persistencia reparar',b'Respaldo reparado desde disco')
        m.comando('leer testigo',b'NO_GUARDAR')
        m.comando('persistencia comparar',b'nuevos=1 modificados=0 ausentes=8')
        m.comando('persistencia estado',f'actual={origen+2} anterior={origen+1}'.encode())
    copia=p.read_bytes()
    assert copia[:512]==b[:512] and copia[inicio:inicio+4608]==b[inicio:inicio+4608]
    assert copia[otro+512:otro+4608]==b[inicio+512:inicio+4608]
    with Maquina(p) as m:
        m.comando('persistencia cargar anterior',b'Copia anterior recuperada')
        m.comando('leer f7',contenido)
        m.comando('persistencia reparar',b'Ya hay dos copias validas')
    assert p.read_bytes()==copia
    solo_replica=bytearray(copia)
    solo_replica[inicio]^=1
    p.write_bytes(solo_replica)
    with Maquina(p) as m:
        m.comando('persistencia cargar',b'Instantanea recuperada')
        m.comando('leer f7',contenido)
        m.comando('leer testigo',b'No se pudo leer')
        m.comando('persistencia comparar',b'nuevos=0 modificados=0 ausentes=0')
    assert p.read_bytes()==solo_replica
    print('PERSISTENCIA reparacion y perdida del origen '+caso+': OK',flush=True)

# Reinicios reales de QEMU con sectores de una primera operación interrumpida.
# Una lectura nunca debe reemplazar la RAM con la copia parcial.
def reintentar(nombre,datos):
    p=imagen(nombre,datos)
    with Maquina(p) as m:
        m.comando('escribir testigo VIVO',b'Archivo guardado')
        m.comando('persistencia estado',b'Primer guardado interrumpido')
        m.comando('persistencia reparar',b'Disco de datos sin instantanea')
        m.comando('persistencia cargar anterior',b'Sin copia anterior valida')
        m.comando('persistencia cargar',b'Disco de datos sin instantanea')
        m.comando('leer testigo',b'VIVO')
        assert p.read_bytes()==datos
        m.comando('persistencia guardar',b'Instantanea guardada')
    with Maquina(p) as m:
        m.comando('persistencia cargar',b'Instantanea recuperada')
        m.comando('leer testigo',b'VIVO')
        m.comando('leer f0',b'No se pudo leer')
    print('PERSISTENCIA '+nombre+': OK',flush=True)

marca=bytes([0xa5])*512
for n in (1,255,511):
    b=bytearray(crear()); b[512:512+n]=marca[:n]
    reintentar('marca-'+str(n),b)
for n in (0,1,512,2049,4096):
    b=bytearray(crear()); b[512:1024]=marca
    b[1024:1024+n]=antigua[1024:1024+n]
    reintentar('inicio-datos-'+str(n),b)
for n in (1,20,507):
    b=bytearray(antigua); b[512+n:1024]=marca[n:]
    reintentar('inicio-cabecera-'+str(n),b)
# Si el corte solo deja bytes finales en la huella, no adivinar su origen.
for n in (508,509,510,511):
    b=bytearray(antigua); b[512+n:1024]=marca[n:]
    if b!=antigua: comprobar('inicio-ambiguo-'+str(n),b,fallo=True)
b=bytearray(antigua); b[512:1024]=marca; b[11*512]=1
comprobar('marca-con-otro-banco',b,fallo=True)
b=bytearray(antigua); b[512+20:1024]=marca[20:]; b[512+16]^=1
comprobar('marca-huella-incorrecta',b,fallo=True)
b=bytearray(crear()); b[512:1024]=marca; b[700]^=1
comprobar('marca-alterada',b,fallo=True)
# Interrumpir el segundo guardado tras 0..8 sectores conserva el primero.
for n in range(9):
    b=bytearray(antigua);b[11*512:(11+n)*512]=nueva[11*512:(11+n)*512]
    comprobar('corte-'+str(n),b)
comprobar('commit-completo',nueva,b'NUEVO_0')
# La tercera escritura reutiliza banco0: su vieja cabecera NO es un commit nuevo.
for n in range(9):
    b=bytearray(nueva);b[2*512:(2+n)*512]=tercera[2*512:(2+n)*512]
    comprobar('reutilizacion-corte-'+str(n),b,b'NUEVO_0')
for n in [1,16,256,510]:
    b=bytearray(nueva);b[2*512:10*512]=tercera[2*512:10*512]
    b[512:512+n]=tercera[512:512+n]
    comprobar('cabecera-parcial-'+str(n),b,b'NUEVO_0')

for nombre,pos in [('cabecera',10*512),('datos',11*512+32)]:
    b=bytearray(nueva);b[pos]^=1;comprobar(nombre,b)
    p=imagen('degradado-'+nombre,b)
    with Maquina(p) as m:
        estado=m.comando('persistencia estado',b'Aviso: un banco no es valido.')
        assert b'NXPD1 actual=1 anterior=0' in estado
        m.comando('persistencia cargar anterior',b'Sin copia anterior valida')
    assert p.read_bytes()==b
# Metadatos maliciosos con checksums recalculados tampoco entran a RAM.
for nombre in ['longitud','duplicado','relleno','nombre']:
    b=bytearray(nueva)
    if nombre=='longitud':struct.pack_into('<I',b,11*512+24,257)
    if nombre=='duplicado':b[12*512:12*512+24]=b[11*512:11*512+24]
    if nombre=='relleno':b[11*512+511]=1
    if nombre=='nombre':b[11*512:11*512+24]=b'x'*24
    struct.pack_into('<I',b,10*512+16,huella(b[11*512:19*512]))
    struct.pack_into('<I',b,10*512+508,huella(b[10*512:10*512+508]))
    comprobar(nombre,b)
b=bytearray(nueva);b[512]^=1;b[5120]^=1;comprobar('ambos-invalidos',b,fallo=True)
b=bytearray(nueva);b[24]=1;struct.pack_into('<I',b,508,huella(b[:508]));comprobar('superbloque',b,fallo=True)
b=bytearray(nueva);struct.pack_into('<I',b,5120+8,1);struct.pack_into('<I',b,5120+508,huella(b[5120:5628]));comprobar('generacion-ambigua',b,fallo=True)
b=bytearray(crear());b[1024:1536]=antigua[1024:1536];comprobar('primer-commit-cortado',b,fallo=True)
comprobar('sin-formato',bytes(9728),fallo=True)
from crear_volumen import crear as crear_nxfs
comprobar('nxfs-no-se-escribe',crear_nxfs({'leeme':b'ORIGINAL'}),fallo=True)
b=bytearray(nueva);struct.pack_into('<I',b,5120+8,0xffffffff);struct.pack_into('<I',b,5120+508,huella(b[5120:5628]))
p=imagen('generacion-agotada',b)
with Maquina(p) as m:
    m.comando('persistencia cargar',b'Instantanea recuperada')
    m.comando('leer f0',b'NUEVO_0')
    m.comando('persistencia estado',b'Generacion agotada; solo lectura.')
    m.comando('persistencia guardar',b'Persistencia fallo; codigo 5')
assert p.read_bytes()==b
b[512]^=1
p=imagen('sin-generaciones',b)
with Maquina(p) as m:
    m.comando('persistencia reparar',b'Persistencia fallo; codigo 5')
    m.comando('persistencia cargar',b'Instantanea recuperada')
    m.comando('persistencia comparar',b'nuevos=0 modificados=0 ausentes=0')
assert p.read_bytes()==b
# Archivo binario completo, incluyendo NUL, debe sobrevivir importacion/exportacion.
b=bytearray(antigua); contenido=bytes(range(256))
struct.pack_into('<I',b,1024+24,256); b[1024+32:1024+288]=contenido
struct.pack_into('<I',b,512+16,huella(b[1024:5120]))
struct.pack_into('<I',b,512+508,huella(b[512:1020]))
p=imagen('selectiva-binaria',b)
with Maquina(p) as m:
    m.comando('persistencia recuperar actual f0 binario',b'Archivo recuperado')
    m.comando('persistencia guardar',b'Instantanea guardada')
assert p.read_bytes()[11*512+32:11*512+288]==contenido
print('PERSISTENCIA recuperacion selectiva binaria: OK',flush=True)
p=imagen('binario',b)
with Maquina(p) as m:
    m.comando('persistencia cargar',b'Instantanea recuperada')
    m.comando('persistencia guardar',b'Instantanea guardada')
    m.comando('persistencia comparar',b'nuevos=0 modificados=0 ausentes=0')
assert p.read_bytes()[11*512+32:11*512+288]==contenido
print('PERSISTENCIA binario de 256 bytes: OK',flush=True)
assert arranque.read_bytes()==original,'Se altero disco de arranque'
print('PERSISTENCIA generacion agotada y disco de arranque intacto: OK',flush=True)
