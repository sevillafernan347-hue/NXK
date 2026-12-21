# NXK 0.0.65 · Redundancia de NXPD1

Base 97670dfd9c813e573941679063b53be915c7dcaa de main. Rama kernel/estabilidad-v065.
Alcance previsto en kernel/persistencia.c, lib/persistencia.h y kernel/main.c
para x86. Añadir comparación de RAM con la copia actual, reparación explícita
desde la única copia válida y aislamiento de cabeceras inválidas antes de
reutilizar el destino. Sin cambios del formato, las llamadas de usuario o la ABI.
Pruebas en pruebas/persistencia_confirmacion.c, lenguaje/pruebas_persistencia.py y lenguaje/pruebas_estabilidad.py.
Actualizar lib/version.h, README, ESTADO, CAMBIOS, VERSIONES, la guía de
persistencia y el flujo de integración de COLABORACION por indicación del dueño.

## Comportamiento verificado

`persistencia comparar` informa archivos nuevos, modificados y ausentes en
RAM respecto de la copia actual. Ignora la posición en la tabla. Incluye
archivos vacíos y bytes después de NUL. No importa archivos ni escribe.
`persistencia reparar` escribe solo con un origen válido. Usa los 4096 bytes
de ese banco sin importar ni exportar los archivos del usuario. Una segunda
ejecución sobre dos bancos válidos conserva la historia sin escribir.

Un destino con cabecera íntegra pero datos dañados podría recuperar su
validez al reescribir los datos antes de confirmar. La prueba usa una
cabecera huérfana de generación 99 frente a un origen de generación 1.
Tanto guardar como reparar anulan la cabecera inválida, sincronizan y
comprueban los ceros antes de emitir datos. Se repite la barrera incluso
si un intento anterior dejó los ceros en caché. Coste adicional cuando
solo hay una copia válida, incluido un destino vacío, de una escritura,
una sincronización y una lectura. El primer guardado conserva su marca.
Con dos bancos sanos, el guardado sigue el protocolo anterior.

La reparación comprueba al final ambas generaciones y los 4096 bytes.
Si la confirmación es incierta, se bloquean también comparación y reparación
hasta resolver. Si se confirma el destino pero falla la comprobación conjunta,
el resultado es -9. [Guía de consola](ENTREGA-PERSISTENCIA.md).

## Pruebas de la entrega

- `test.ps1 -Architecture x86 -MemoryMatrix -Uefi -RondasEstabilidad 5`.
  Compilaciones normal y de autoprueba, BIOS en 32, 64, 128 y 1024 MiB con
  paginación clásica y PAE/NX, UEFI IA32, ACPI y laboratorio SMP hasta ocho
  CPU superados. La última fase se detuvo al importar crear_persistencia
  con Python embebido. Tras corregir la ruta se repitió esa fase por separado
  con `python lenguaje/pruebas_estabilidad.py --rondas 5 --uefi`.
  Pasaron BIOS y UEFI IA32 en ambos modos de paginación, cinco rondas
  por configuración tras el calentamiento, con copia, reparación, carga y
  comprobación de los contadores de memoria sin deriva observada.
- `test.ps1 -Architecture x64 -Uefi` superó BIOS, UEFI x64, rechazo de
  corrupción y comprobaciones de GOP y serie. NXPD1 sigue limitado a x86.
- `python lenguaje/pruebas_persistencia_host.py` con UBSan superó 5128
  interrupciones del primer guardado, 10266 cortes de reparación en ambos
  sentidos (10 escrituras por 513 longitudes de corte y tres barreras por
  sentido), 48 fallos de datos y reintentos de anulación sin reiniciar.
- `python lenguaje/pruebas_persistencia.py` completó 84 arranques QEMU y
  61 comprobaciones registradas. Incluye pérdida posterior del origen,
  rechazo de ambigüedad y comprobación de la imagen de arranque intacta.
- `python lenguaje/pruebas_ata_consola.py` y `python lenguaje/pruebas_volumen.py`
  superaron diagnóstico y reinicio IDE, y 29 casos de volúmenes separados.

Código propio sobre NXPD1 y el controlador ATA existente, sin dependencias
nuevas. Se reutilizaron las herramientas del proyecto. La prueba de cortes
modela escrituras parciales y pérdida de caché. Falta validar interrupciones
físicas en hardware de prueba. Ambas copias residen en un solo dispositivo,
FNV no autentica los datos y un fallo total del medio puede perderlas.
Pendiente ampliar la duración de las pruebas y validar controladores físicos.
