# Canales IPC desde NXE2

Base `9796c5b`, rama `kernel/ipc-usuario-v051`.

## Propuesta

Agregar el servicio 28 de INT 0x81, con cinco operaciones no bloqueantes para
procesos gestionados. El actor se toma del proceso activo. Se conserva el
formato NXE2, los servicios existentes y el buzón por proceso. Un proceso puede
poseer un canal y autorizar emisores por su ID completo. Los permisos generales
y los filtros de destino siguen aplicándose. La recepción valida los ocho bytes
del destino antes de extraer un mensaje. El propietario utiliza el ID del
canal junto con su identidad verificada por el núcleo.

Se prevén cambios en procesos, excepciones, cabeceras, compilador, runtime y
pruebas. Esta entrega no introduce esperas por canal ni transferencias de control
sobre el canal. Las aplicaciones pueden intercambiar el ID usando el buzón
existente y ceder el turno cuando una cola esté vacía o llena.

## Contrato publicado

EAX contiene 28, EBX selecciona operación, ECX contiene el ID del canal,
EDX contiene el argumento y ESI contiene el valor de permiso al autorizar.
Los números de operación son 0 crear, 1 autorizar, 2 enviar, 3 recibir y 4
cerrar. El kernel obtiene el actor del turno activo. El ID identifica el
objeto; cada operación exige la identidad del propietario o del emisor
habilitado. El ID puede compartirse por el buzón existente. La autorización
corresponde a un ID completo de proceso, incluida su generación.

Crear devuelve un ID, o cero al agotar la cuota. Las otras operaciones
devuelven cero al completar, 1 al no poder progresar (por ejemplo, cola llena
o vacía), 0xffffffff por argumento o ID inválido y 0xfffffffb por falta
de permiso. Un NXE2 sin gestor de procesos recibe servicio no disponible.
Recibir copia dos enteros de 32 bits en orden: ID de origen y valor.
Un rango inválido o de solo lectura no consume el mensaje. Los mensajes
aceptados permanecen en cola tras revocar la autorización de envío.

Los ejemplos `lenguaje/ejemplos/canal_receptor.nxf` y `canal_emisor.nxf`
se compilan como NXE2 y se cargan con `proceso cargar`. El operador envía
el ID del emisor al receptor por el buzón. La prueba automatiza este flujo
y alterna los turnos.

## Pruebas

- `test.ps1 -Architecture x86 -MemoryMiB 32`: arranques BIOS con paginación
  clásica y PAE, regresión kernel y pruebas host de ATA y NXFS.
- `lenguaje/pruebas_canales_usuario.py`: dos procesos NEXTRY en QEMU con
  32 MiB, CPU qemu32 y max. Cubre identidad, cuota, FIFO, rangos inválidos,
  RO, cola llena, revocación, IDs obsoletos y liberación de memoria. Verifica
  el rechazo del servicio 28 en una aplicación no gestionada.
- `lenguaje/pruebas_buffers_compilador.py`: aridad, tipos y generación C, incluida una llamada sin argumentos.
- `test.ps1 -Architecture x64 -MemoryMiB 64`: regresión de arranque.

Se conservan los buzones anteriores. Los handles transferibles, duplicación
con atenuación y esperas por canal quedan como objetivos posteriores.
