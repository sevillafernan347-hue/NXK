# NXE version 2: aplicaciones de usuario x86

Formato original propio; conserva extension .nxe y magic NXE seguido de cero.
Version 1 usa API de punteros y ejecucion ring0. Version 2 usa servicios de
interrupcion y ejecucion CPL3. Los cargadores se distinguen explicitamente;
no se convierte una app antigua a usuario ni se acepta PE/EXE como NXE2.

Cabecera fija de 64 bytes, little-endian:

| Offset | Tipo | Valor |
| --- | --- | --- |
| 0 | 4 bytes | NXE seguido de cero |
| 4 | uint16 | Version 2 |
| 6 | uint16 | Arquitectura 1 (x86 32 bits) |
| 8 | uint32 | Cabecera 64 |
| 12 | uint32 | Base virtual 0x400000 |
| 16 | uint32 | Entrada relativa 0 |
| 20 | uint32 | Bytes de codigo/constantes: 1..4032 |
| 24 | uint32 | Memoria virtual 8192: codigo y pila |
| 28 | uint32 | FNV1a de bytes posteriores a cabecera |
| 32 | uint32 | ABI usuario 1 (INT 0x80 salida, INT 0x81 servicios) |
| 36 | 28 bytes | Reservados en cero |

Longitud de archivo exactamente 64 + payload, hasta 4096 para NXFS. Codigo y
constantes en pagina de solo lectura; pila en pagina escribible. No datos
globales, relocalizaciones, importaciones ni entry alternativo. FNV detecta
corrupcion, no autentica ni firma. El linker y empaquetador comprueban contrato.
Ejecucion correcta de NEXTRY finaliza con 0; fallo de runtime con 1. El 42 sigue
siendo marcador exclusivo de demostraciones de puente y resultado del ejemplo.

Compilar con salida propia: compilar-usuario.ps1 -Fuente mi_programa.nxf
-Salida build/x86/disco.nxe (una sola linea). Los intermedios de salida propia
no reemplazan el binario integrado al kernel. Crear imagen nueva:
tools/python/python.exe lenguaje/crear_volumen.py build/x86/mis-apps.img
--archivo disco.nxe=build/x86/disco.nxe (una sola linea). Iniciar run.ps1
-Volumen build/x86/mis-apps.img; comandos volumen montar y ejecutar usuario disco.nxe.
No es necesario reconstruir el kernel para cada aplicacion si ya tiene NXE2.

Solo lee desde NXFS montado; no ejecuta una copia RAM con el mismo nombre.
Valida antes de copiar/cambiar CR3. Un buffer de carga se reutiliza, con contexto
privado de usuario. Tras terminar, fallar o agotar diez ticks se restaura kernel.
No hay multiples procesos ni planificador entre apps; no es sandbox certificado
para codigo desconocido. Apps comparten archivos RAM sin ACL. Las escrituras a
disco aun no existen. Fallos sincronicos CPL3 se contienen, excepto NMI, doble
fallo y machine-check; fallos kernel permanecen fatales.

Pruebas: empaquetador con validacion de limite/ELF/cabecera; dieciseis imagenes NXFS
con app correcta, campos invalidos, checksum/truncamiento, bucle infinito y
BOUND fuera de rango. Se verifica que formatos rechazados no produzcan historial
de ejecucion, que consola siga operativa y que imagenes base no cambien.
Los diez escenarios de excepciones anteriores y matriz x86/x64 se conservan.

La entrada NEXTRY ASM limpia EAX/EBX/ECX/EDX/ESI/EDI/EBP antes de IRET;
ESP conserva la pila usuario. Una imagen raw verifica registros iniciales en
cero. Se mide heap antes/despues de cargas repetidas y un rechazo intermedio.

El ejemplo usuario_disco.nxf lee tambien leeme.txt del mismo volumen. Las
pruebas comparan heap antes/despues de tres cargas con rechazo intermedio y
verifican que compilar con -Salida conserve el binario integrado. VS Code
incluye tarea NXK: Compilar aplicacion NXE2 actual. La imagen de demostracion
generada por pruebas queda en build/x86/nxe-disco-pruebas/correcto.img, con
disco.nxe y leeme.txt; se puede conectar mediante run.ps1 -Volumen esa_ruta.

El ejemplo de disco tambien copia leeme.txt a RAM, agrega un marcador y borra
la copia al finalizar. Tres recargas comprueban que la orden copiar_archivo
funciona desde un NXE2 independiente sin conservar destinos ni consumir heap.

## Extension cooperativa opcional desde v0.0.13

INT81/EAX9 cede solo en la ruta `proceso`. El kernel conserva contexto y al
reanudar devuelve EAX0. El runtime NEXTRY expone `ceder`; la cabecera sigueABI1.
Rutas sin continuacion devuelven servicio no soportado y el runtime falla
explicitamente. Ver ENTREGA-PROCESOS-COOPERATIVOS.md para permisos y limites.

Desde v0.0.15 INT81/EAX10, EBX=ticks espera en procesos y retorna0 al despertar.
Cero equivale a ceder; maximo7fffffff. La ABI1 se mantiene. El plazo es interno
al kernel; no modifica EBX. Ver ENTREGA-DORMIR-PROCESOS.md.

Desde v0.0.16 hay servicios opcionales de mensajes para procesos gestionados:
INT81/EAX11 envia (EBXdestino, ECXvalor); EAX12 recibe (EBXbuffer8, EDXticks);
EAX13 consulta el ID actual. Recepcion0=mensaje,1=vacio/plazo, negativos=error.
Buffer solo pila privada y plazo0..7fffffff, validados antes de consumir datos.
ABI1 y cabecera sin cambios; legacy rechaza estas extensiones.
Ver ENTREGA-MENSAJES-PROCESOS.md y ejemplos proceso_mensajes/proceso_receptor.

Desde v0.0.17 INT81/EAX14 envia con espera: EBXdestino ECXvalor EDXticks.
INT81/EAX15 espera fin: EBXdestino ECXbuffer8{estado,codigo} EDXticks.
Ambos retornan 0 exito o 1 consulta/plazo; negativos son errores; solo ruta proceso.
Buffer15 en pila privada; ticks0..7fffffff. La ABI1 y cabecera no cambian.
INT80 ya acepta el codigo de finalizar NEXTRY. Ver entrega de dependencias.

Desde v0.0.19 INT81/EAX16 EBXmascara reduce permisos del proceso actual:
0exito,-1contrato,-5recuperacion prohibida. EAX17 retorna mascara0..15.
Operacion denegada de FS/salida/IPC retorna-5. Defaults15; solo quitarbits.
La ABI1 y cabecera no cambian. Rutas antiguas sin PCB mantienen su contrato.
Consulta ENTREGA-PERMISOS-PROCESOS.md para limites y comprobaciones.

Desde v0.0.20 INT81/EAX18 reserva una pagina privada de datos de4096bytes:
retorna una direccion entre0x402000 y0x405000 alineada a4096, o0 si no hay
cupo/memoria. Maximo cuatro paginas por espacio; inicialmente en cero.
INT81/EAX19 libera EBX=direccion exacta de la pagina: EAX0 exito o-1 error.
Solo procesos gestionados; legacy devuelve-2. Los otros registros se conservan.
Los buffers de archivos y mensajes siguen limitados a codigo/pila; no se
amplian a datos dinamicos en esta entrega. Cabecera y ABI1 sin cambios.
Ver ENTREGA-MEMORIA-PROCESOS.md y ejemplo pagina_memoria.nxf.

Desde v0.0.21 las llamadas de procesos gestionados aceptan buffers en paginas
de datos reservadas: servicios1..8,12 y15. Codigo solo lectura; pila y datos
escribibles. Se valida todo el rango y cada pagina antes de copiar o consumir;
un hueco, overflow o escritura en codigo retorna error sin efectos parciales.
Los nombres de archivos tambien pueden residir en datos privados.
Recepcion12 y resultado15 retienen las paginas del buffer mientras queda una
espera sin despachar; liberar una de ellas mediante la API kernel devuelve-5.
Cancelar/consumir/retirar el receptor elimina la retencion. No se agregan
servicios ni cambia ABI1; legacy mantiene los rangos anteriores. Consulta
ENTREGA-BUFFERS-PROCESOS.md para funciones NEXTRY, pruebas y limites.

Desde v0.0.22 INT81/EAX20 reduce archivos permitidos del proceso actual.
EBX apunta a ECX nombres contiguos de24bytes; ECX0..4, tabla completa legible
en codigo/pila/datos respaldados. Para ECX0 no se lee EBX. Cada nombre tiene
1..23 caracteres a-z,0-9,_,-,. y NUL. Se ignoran bytes posteriores al NUL.
EAX0 exito,-1 contrato,-5 expansion prohibida; legacy devuelve-2.
El primer filtro restringe, los siguientes deben ser subconjuntos. Cero
prohibe todos los archivos. FS2..8 exige permisos generales y nombre permitido;
copiar/renombrar exige ambos nombres. Cabecera/ABI1 se conservan. Consulta
ENTREGA-ARCHIVOS-PROCESOS.md y ejemplo proceso_archivos.nxf.

Desde v0.0.24 INT81/EAX21, EBX=cuota0..4, reduce paginas de datos del proceso
gestionado actual:0 exito,-1 contrato,-2 inferior al uso,-5 ampliacion.
INT81/EAX22 devuelve cuota0..4. Legacy devuelve-2 (no soportado). Una nueva
generacion comienza4; liberar paginas no aumenta cuota. ABI1 sin cambios.
Consulta ENTREGA-CUOTAS-MEMORIA.md y ejemplo cuota_memoria.nxf.

Desde v0.0.25 INT81/23 EBX=cantidad1..4 reserva un rango de datos virtualmente
contiguo: EAXbase o0, sin reservas parciales. INT81/24 EBXbase ECXcantidad
libera:0 exito,-1 rango/hueco,-5 retencion IPC, sin efectos parciales al rechazar.
Legacy devuelve-2. La cuota se conserva y ABI1/cabecera no cambian.
Ver ENTREGA-PAGINAS-LOTES.md y ejemplo paginas_lote.nxf.

Desde v0.0.26 INT81/25 EBX=base ECX=cantidad EDX=escritura0|1 cambia la
escritura de1..4 paginas de datos reservadas:0 exito,-1 contrato/rango,-5 buffer
IPC retenido al retirar escritura. Validacion completa antes de efectos.
INT81/26 EBX=base devuelve0 RO,1 RW o-1 direccion invalida. Solo bases exactas
de datos reservados; codigo y pila conservan sus permisos. Legacy devuelve-2.
Los servicios de salida/archivos pueden leer datos RO; leer archivos, recibir
mensajes y esperar resultados necesitan todo el destino escribible. El rechazo
no copia parcialmente ni consume mensajes. ABI1/cabecera siguen iguales.
Consulta ENTREGA-PROTECCION-PAGINAS.md y ejemplo proteccion_memoria.nxf.

Desde v0.0.27 INT81/27 EBX=tabla de DWORD, ECX=cantidad0..4 limita destinos
de mensajes del proceso actual. Valida todo el rango legible antes de copiar;
cantidad0 ignora EBX. Retorna0 exito,-1 contrato/IDs/duplicados,-5 ampliacion;
legacy-2. Sin filtro inicial; despues solo subconjuntos de IDs completos. No
exige destinatarios vivos al configurar. Revocar envios pendientes devuelve-5
al despachar, incluso tras plazo. Cabecera/ABI1 se conservan. Consulta entrega.

## Recorte de pila NXE3 dinámico (v0.0.62)

Extensión aditiva de INT 81h, EAX=29, EBX=4, ECX=EDX=0. El ESP se toma
del marco de la interrupción. EAX devuelve de 0 a 15 páginas liberadas o
`0xffffffff` al rechazar la petición en un proceso gestionado. El formato
del archivo no cambia. Los perfiles de pila fija rechazan la operación.
Ver [memoria dinámica](../ENTREGA-RECORTE-PILA.md).
