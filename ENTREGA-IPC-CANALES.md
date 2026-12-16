# Canales IPC internos

Base `4b6bf48`, rama `kernel/ipc-canales-v050`.

## Alcance

Crear hasta cuatro canales internos. Cada canal tiene un propietario que recibe,
autoriza emisores y cierra el objeto. Los emisores se identifican por ID completo,
incluida la generación, y siguen sujetos a los permisos generales y al filtro de
destinos. Las operaciones son no bloqueantes y usan el contexto supervisor
habitual de una CPU. La cola FIFO conserva los mensajes aceptados al revocar.
Cerrar o perder el propietario elimina la cola e invalida el ID. Una generación
agotada nunca se reutiliza.

La propuesta NXK-003 aportada por el usuario orienta estos requisitos. Este
incremento se limita a la API interna. Se conservan los buzones actuales y el ABI
NXE2. Los handles transferibles, el bloqueo con plazos y la exposición a CPL3
necesitan una entrega posterior.

Archivos previstos: `kernel/procesos.c`, `lib/canales.h`, `kernel/main.c` y
`test.ps1`. El núcleo reutiliza la validación de procesos y permisos existentes.

## Comportamiento

Se permiten cuatro canales con cuatro mensajes de dos enteros por canal.
El propietario recibe y administra. Cada autorización de envío queda ligada
a un ID completo. Las restricciones generales y de destino se comprueban
al enviar. Una revocación afecta los envíos futuros. Una cola llena devuelve
error y conserva el orden. El cierre explícito borra la cola y el canal de
un propietario finalizado o liberado se invalida al consultar o buscar cupo.
La API utiliza tablas fijas en el kernel y no reserva páginas ni heap.

El comando `proceso canales` permite comprobar el mecanismo desde la imagen
normal con la tabla de procesos libre. El código es un puente C sin llamadas
nuevas para NXE2. El próximo objetivo es definir los handles por proceso
y el contrato de espera y de permisos para exponerlos a CPL3.

## Pruebas de 0.0.50

- `test.ps1 -Architecture x86 -MemoryMatrix` pasó los ocho arranques QEMU
  con BIOS, paginación clásica y PAE, y 32, 64, 128 y 1024 MiB. Incluyó
  regresiones ATA, NXFS y los casos límite de E820.
- La prueba del kernel comprueba FIFO y vuelta del índice, agotamiento,
  denegación por permiso general y filtro de destino, revocación, cierre
  y reutilización de IDs de proceso y canal, además del recuento de páginas.
- En la imagen normal se ejecutó dos veces `proceso canales` en QEMU con
  32 MiB. El resumen `mem` fue idéntico antes y después.
- `test.ps1 -Architecture x64 -MemoryMiB 64` pasó la regresión de arranque.
