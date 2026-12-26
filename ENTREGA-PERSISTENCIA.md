# NXPD1: archivos que sobreviven al reinicio

Entrega experimental v0.0.7 sobre v0.0.6 (ccd3335). Implementacion original;
puentes C en kernel/persistencia.c, kernel/ata.c y kernel/archivos.c.

## Usar en la maquina virtual

Desde la carpeta del proyecto, crear una imagen nueva una sola vez:

```powershell
tools/python/python.exe lenguaje/crear_persistencia.py build/x86/datos.img
./run.ps1 -Architecture x86 -Persistencia build/x86/datos.img
```

El generador usa apertura exclusiva y rechaza reemplazar archivos existentes.
La imagen mide 9728 bytes (19 sectores). `run.ps1` comprueba archivo, extension,
tamano y firma; el kernel valida el formato entero antes de escribir.
El disco de arranque se abre con snapshot; solamente este archivo de datos
recibe escrituras persistentes. Las pruebas usan archivos virtuales descartables.

En NXK:

```text
escribir nota Hola desde NXK
persistencia guardar
```

Cerrar la maquina virtual y abrirla con el mismo comando. En NXK:

```text
persistencia cargar
leer nota
```

Guardar captura los ocho slots RAM (hasta 256 bytes por archivo, nombres de
hasta 23 caracteres); cargar REEMPLAZA todos los archivos RAM por esa captura.
Un guardado vacio tambien es valido. Guardar/cargar son explicitos: modificar
un archivo en RAM no lo guarda automaticamente. No hay montaje NXPD1 automatico.
`-Volumen` NXFS y `-Persistencia` son excluyentes porque ambos usan el esclavo IDE.
El lector NXFS existente sigue siendo de solo lectura y se rechaza para guardar.

## Recuperar un archivo en x86

Usa `persistencia listar` y `persistencia listar anterior` para ver
generación, nombres y tamaños. Para copiar solo un archivo a RAM, indica
`actual` o `anterior`, el nombre en disco y un nombre libre. Por ejemplo,
`persistencia recuperar actual nota copia`. La orden rechaza destinos
ocupados y conserva el resto de la RAM. La copia se perderá al reiniciar
si no se guarda. [Ejemplo completo](ENTREGA-RECUPERACION-SELECTIVA.md).

## Comprobar los cambios y recuperar el respaldo en x86

Antes de cargar, usa `persistencia comparar`. Compara con la generación más
reciente por nombre, tamaño y contenido. Los archivos **nuevos** solo están
en RAM, los **modificados** difieren y los **ausentes** solo están en el
disco. Una carga descarta los cambios en RAM. La comparación no escribe.

Si `persistencia estado` muestra una sola generación válida, incluso tras el
primer guardado, puedes usar `persistencia reparar`. Escribe en el otro banco
una réplica con generación nueva. **No guarda los cambios de RAM**. Después
de reparar, las dos generaciones contienen los mismos archivos. No recupera
los datos que ya estaban dañados. Con dos copias sanas preserva el historial.
Sin una copia válida no reconstruye nada. Si el resultado queda pendiente,
usa `persistencia resolver` y consulta de nuevo el estado. El código 9 indica
que se confirmó el destino pero falló la comprobación conjunta de las dos
copias. Conserva la imagen y revisa el estado antes de volver a escribir.

[Pruebas y límites de la reparación](ENTREGA-ESTABILIDAD-V065.md).

## Formato y confirmacion

Enteros little endian, sectores de 512 bytes:

| Sector | Contenido |
| --- | --- |
| 0 | Superbloque NXPD0001 |
| 1 | Cabecera banco A |
| 2..9 | Ocho registros banco A |
| 10 | Cabecera banco B |
| 11..18 | Ocho registros banco B |

Superbloque: firma ASCII NXPD0001 en 0..7; version1 en8; sectores19 en12;
entradas8 en16; bytes/sector512 en20; ceros24..507; FNV1a32 en508 sobre0..507.
Se exige capacidad ATA exactamente19, no se exploran particiones ni se formatea.

Cabecera de banco: firma NXPS en0..3; version1 en4; generacion no cero en8;
cantidad0..8 en12; FNV1a de los4096 bytes de datos en16; ceros20..507;
FNV1a de la propia cabecera0..507 en508.
Cada registro512: nombre24 (NUL y relleno0), longitud32bits en24, ceros28..31,
datos256 en32..287 (relleno0 desde longitud), ceros288..511. Slot vacio: todo0.
Se rechazan duplicados, nombres invalidos, longitudes excesivas y relleno sucio.

Antes de guardar se leen y verifican ambos bancos. Se elige el valido de mayor
generación. Se rechazan generaciones iguales válidas por ambigüedad. Si hay
una sola copia válida, primero se pone a cero la cabecera del destino,
se sincroniza y se comprueba por lectura. Se escriben los ocho sectores del
banco inactivo, se ejecuta FLUSH CACHE, se releen y comparan, se escribe su
cabecera como confirmacion y se vuelve a ejecutar FLUSH CACHE. Finalmente se
relee y verifica. La generacion UINT32_MAX impide nuevos guardados, sin wrap.
El banco anterior permanece disponible mientras se prepara el siguiente.

Una lectura ATA fallida aborta toda la operacion; no se trata como checksum
incorrecto. Un banco corrupto puede descartarse si el otro es valido. Si ambos
estan totalmente en cero se permite el primer guardado. Sin copia valida
solo se permite reintentar con la marca reconocida que se describe abajo.
El resto se rechaza sin modificar el medio ni la RAM.

Cargar valida disco y contenido antes de importar. Importar prepara y valida
los ocho archivos antes de reservar la tabla o modificarla; un error conserva
la RAM anterior. La tabla se reutiliza y una importacion vacia inicial no la crea.

## Consulta y recuperación de la copia anterior

Base b9a4b58. Codex amplía kernel/persistencia.c, lib/persistencia.h y
kernel/main.c con dos operaciones internas x86. Consulta sin escritura y
carga explícita de la generación anterior solo cuando ambas copias sean
válidas y distintas. No cambia el formato NXPD1, la ABI ni la carga normal.
Pruebas previstas en pruebas/persistencia_confirmacion.c y
lenguaje/pruebas_persistencia.py. Actualizar versión e índice de etiquetas.

En la consola de 32 bits, usar primero `persistencia estado` para consultar
las generaciones actual y anterior. Cero indica ausencia de esa copia.
Se avisa de bancos inválidos, primer intento interrumpido y generación
agotada. Si hay confirmación pendiente, usar `persistencia resolver`
antes de cargar o guardar. El diagnóstico nunca fuerza una confirmación.

**Atención**: `persistencia cargar anterior` sustituye los archivos en RAM.
Respaldar antes cualquier cambio sin guardar. Solo se acepta si hay dos
generaciones válidas y distintas. Sin una segunda copia no se importa nada.
El disco no cambia al cargar. Para volver a la última versión sin guardar
usar `persistencia cargar`. Guardar después de recuperar la anterior crea
una nueva generación en el banco inactivo.

La revisión 0.0.64 pasó 57 comprobaciones de persistencia en QEMU, con
carga anterior en ambas direcciones, discos defectuosos y comparación
del contenido del disco. En host se comprobó que las consultas y cargas
no emiten escrituras ni barreras y que los errores preservan la salida.
Pasaron test.ps1 en x86 con MemoryMatrix, Uefi y dos rondas por modo de
estabilidad, y en x64 con Uefi. Los nuevos comandos son exclusivos de x86.

## Recuperación del primer guardado

Base edc2779, rama kernel/estabilidad-x86. Alcance de Codex en
kernel/persistencia.c, pruebas/persistencia_confirmacion.c y
lenguaje/pruebas_persistencia.py. Se propone una marca transitoria en la
cabecera A antes del primer guardado. No cambia la disposición de sectores,
las cabeceras confirmadas ni la ABI. Los lectores anteriores rechazan
la marca si se interrumpe la primera operación.

En un medio nuevo el núcleo escribe 512 bytes A5 hexadecimales en el
sector 1, ejecuta FLUSH y relee el sector completo antes de escribir datos.
Tras sincronizar y verificar los datos, la cabecera NXPS de generación 1
sustituye la marca. Los guardados posteriores conservan su protocolo.

Con B completamente vacío y sin copia válida se reconoce la marca íntegra
o su prefijo seguido de ceros si los datos siguen vacíos. Con cabecera
parcial se requieren registros válidos, bytes intermedios coincidentes con
la cabecera calculada y un sufijo A5 desde al menos el último byte reservado
(desplazamiento 507). Puede quedar un prefijo A5 si se cortó otro reintento.
Si solo quedan indicios en la huella final se rechaza la cabecera inválida
como ambigua. El marcador no autentica el disco.

Cargar en un estado reconocido devuelve 1 y deja intactos los archivos RAM.
Guardar otra vez escribe el contenido actual de RAM. No se recuperan datos
que nunca llegaron a confirmarse. Tras un fallo incierto en la misma sesión,
usar primero persistencia resolver. Un disco antiguo incompleto sin marca
se conserva sin reparación automática. Mantener una copia antes de intervenir.

### Pruebas de recuperación inicial

- En memoria, 5128 cortes con reintento. Nueve sectores (marca y ocho
  datos) por 513 longitudes de prefijo, más 508 prefijos de cabecera
  y tres barreras fallidas. Se descarta la caché y se verifica la lectura
  del guardado siguiente. Dos pruebas adicionales de marca fallida
  comprueban que no se llega a escribir datos.
- Pasaron también los 48 fallos con una copia anterior y la resolución
  de confirmaciones inciertas. La simulación conserva el estado del
  controlador para probar la resolución en sesión.
- En QEMU, lenguaje/pruebas_persistencia.py pasó 56 comprobaciones.
  Las imágenes preparadas con cortes parciales se arrancan en máquinas
  nuevas. Se comprueban por separado los prefijos de 508 a 511 bytes
  ambiguos, las marcas incoherentes y la conservación del disco de arranque.
- La prueba cubre prefijos y estados concretos del disco. No reproduce
  cortes eléctricos físicos, escrituras arbitrariamente reordenadas ni
  dispositivos que ignoren FLUSH.

## API y errores

`nxk_persistencia_guardar()` / `nxk_persistencia_cargar()`:

| Retorno | Significado |
| --- | --- |
| 0 | Exito |
| 1 | Sin instantanea al cargar; RAM conservada |
| -1 | Disco ausente/no identificable |
| -2 | Formato o capacidad incorrectos |
| -3 | Sin banco valido o generaciones ambiguas |
| -4 | Error E/S o verificacion final |
| -5 | Generacion agotada |
| -6 | Error de exportacion/importacion RAM |
| -7 | Invocacion desde una tarea |
| -64 | Arquitectura no implementada |

`nxk_archivos_exportar/importar` usan arrays de ocho `nxk_archivo_imagen`, sin
solaparlos con la tabla interna. API kernel exterior a tareas, fuera de IRQ,
una CPU y sin reentrada. No se agrega syscall NXE ni palabra NEXTRY.

## Evidencia y limites

Matriz x86 QEMU32/64/128/1024MiB; regresion x64; pruebas RAMFS integradas con
importaciones validas/invalidas y heap estable. Pruebas de persistencia incluyen
reinicios reales de QEMU, ocho archivos, vacio, binario256, 18 interrupciones
simuladas de datos (segundo y tercer guardado), cuatro cabeceras parciales,
corrupcion de cabecera/datos/nombre/longitud/padding/duplicados, disco sin formato,
NXFS ajeno, generaciones ambiguas y agotadas, y primer guardado incompleto.
Se comprueba disco de arranque intacto y rechazo/carga sin escrituras extra.

Los cortes se simulan mezclando sectores de imagenes conocidas: no se ha
inyectado un fallo electrico real ni un error del dispositivo ATA. FNV detecta
corrupcion accidental, no autentica. Un error despues de enviar la confirmacion
puede dejar resultado incierto; releer determina que copia es valida. No hay
garantia contra un dispositivo que incumpla FLUSH o pierda ambos bancos.

Es persistencia inicial de instantaneas pequenas. Faltan directorios, archivos
grandes, permisos, almacenamiento concurrente y controladores modernos. No se
ha instalado en disco fisico ni certificado la ASUS. No es un sistema terminado.

Referencias del protocolo ATA (no codigo reutilizado):
- https://www.seagate.com/support/disc/manuals/ata/d1153r17.pdf
- https://wwwaem.seagate.com/content/dam/seagate/migrated-assets/www-content/product-content/skyhawk/en-us/docs/100870481a.pdf
