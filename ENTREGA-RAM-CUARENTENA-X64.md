# NXK 0.0.77 · RAM alta y aislamiento de CPU bloqueadas

Base `13d8f50`, rama `kernel/ram-alta-v077`.

## Contrato registrado antes del desarrollo

- `lib/limite_ram.h`, `lib/paginas.h`, `kernel/paginas.c`, `ram.c`,
  `paginacion.c`, `acpi.c` y `boot/uefi.c`. Direcciones físicas de ancho
  nativo, identidad supervisora hasta 8 GiB, intervalo 3 a 4 GiB excluido
  del asignador y ventana MMIO del xAPIC trasladada a 8 GiB. Se mantiene
  el contrato de 32 bits y el ancho de los índices de página.
- `kernel/procesos64.c`, `smp64.c`, sus cabeceras y `main.c`.
  Contexto de despacho independiente por AP. Tras vencer el rescate
  de un encargo adquirido, retirar al AP y aislar el proceso. Conservar
  los marcos hasta que el AP publique que restauró CR3. Descartar
  resultados tardíos. No repetir trabajo ya adquirido.
- Pruebas de memoria, CPU e IPC en BIOS y UEFI, scripts de ejecución,
  versión y documentación. Puentes C propios sin dependencias nuevas.

## Memoria y aplicaciones

La unidad del gestor sigue siendo una página de 4096 bytes. Las listas,
la reserva de regiones, las raíces y los marcos de cada proceso usan
`uintptr_t`. El índice cabe en 32 bits, pero se amplía **antes** de
multiplicar por 4096. La validación de una reserva compara la longitud
con el espacio restante antes de sumar para evitar un desbordamiento.

El cargador UEFI y el núcleo comparten los límites de `lib/limite_ram.h`.
Los dos mapas de bits x64 ocupan 512 KiB. El asignador recorta por
firmware y descarta el intervalo PCI, incluso si aparece como RAM.
El [mapa de memoria](MAPA-MEMORIA.md) detalla los directorios físicos.
El banco 3 permanece disponible para el vídeo de arranque. El xAPIC
conserva su dirección física y atributos de caché. Solo ha cambiado
su dirección virtual, a `0x200000000`.

La dirección física máxima es exclusiva. La ventana de 8 GiB cubre
dos intervalos asignables, desde 8 MiB hasta 3 GiB y desde 4 hasta
8 GiB. Descontando dispositivos, firmware y reservas quedan menos de
7 GiB utilizables. El resumen del firmware que muestra `mem` y el total
del asignador representan conceptos distintos. Las tablas ACPI que se
consultan directamente todavía deben estar por debajo de 3 GiB.

El planificador intenta reservar juntos los siete marcos de un proceso
a partir de 4 GiB. Si faltan, prueba desde 1 GiB y finalmente en toda
la RAM apta. El formato NX64, los PID y la ABI de usuario se conservan.
En x86 se mantienen el límite de 1 GiB y los dos modos de paginación.

## Si una CPU secundaria deja de responder

1. El BSP entrega una copia del contexto de proceso al AP. Cada AP
   tiene una posición exclusiva en una página supervisora reservada.
   Los marcos se comparten con el contexto original hasta la confirmación.
   El BSP solo confirma resultados e IPC después de la ronda.
2. Tras 100 pulsos PIT de espera, si nadie tomó el encargo se cancela
   atómicamente y el BSP lo ejecuta una vez. Si el AP ya lo tomó se
   solicita un desalojo mediante IPI, como en 0.0.76.
3. Si el encargo sigue tomado al cumplirse 200 pulsos, el BSP intenta
   cambiarlo a `AISLADO`. La finalización normal y el aislamiento compiten
   sobre la misma palabra atómica. Si gana el aislamiento, el AP queda
   fuera del reparto y el proceso se marca como aislado. Los siete marcos
   quedan a cargo de la CPU de arranque en una lista separada del PID.
   Las solicitudes de IPC de ese turno se descartan. No se repite el turno.
4. Si el AP vuelve, solo puede comunicar `DEVUELTO` tras salir del
   despachador y restaurar CR3. Se detiene y queda fuera del reparto.
   El BSP recoge el aviso al ejecutar `cpu`, `proceso limpiar` o al iniciar
   otra ejecución. Verifica la salida, borra y libera las páginas una sola
   vez. Un resultado tardío nunca sustituye el de un PID posterior.

Mientras no llegue el aviso se conservan los siete marcos (28 KiB por AP).
Limpiar el grupo permite reutilizar la ranura con una nueva generación
sin liberar anticipadamente esos marcos. Las pilas, tablas y guardas de
cada AP siguen reservadas hasta reiniciar. Esto presupone un BSP con PIT
operativo y encargos privados sin un cerrojo global retenido. No se cubren
el fallo del BSP, la pérdida general del reloj, errores de máquina ni la
reincorporación de una CPU averiada.

## Cómo comprobarlo

```powershell
.\test.ps1 -Architecture x64 -MemoryMatrix -Uefi
.\test.ps1 -Architecture x86 -MemoryMatrix -Uefi -RondasEstabilidad 2
.\tools\python\python.exe -X utf8 lenguaje/pruebas_dependencias.py
.\run.ps1 -Architecture x64 -Procesadores 4 -MemoryMiB 5120
```

En la imagen normal, ejecutar en orden

```text
cpu iniciar
mem
proceso crear 3
proceso crear 3
proceso ejecutar
proceso listar
proceso limpiar
salud
```

En una máquina QEMU de 5 GiB, `banco 4` indica que la raíz está por
encima del límite de una dirección de 32 bits. La consola `cpu` muestra
las máscaras de CPU retiradas y en cuarentena cuando hay retiros.
La inyección de fallos se compila únicamente con `NXK_TEST`.

## Evidencia de verificación

En las imágenes de prueba de cuatro CPU, el AP 1 perdió el temporizador,
el AP 2 dejó sin recoger un turno y el AP 3 completó trabajo normal
antes de quedar detenido en su pila de interrupción con la raíz de
usuario activa. El bloqueo se inyectó mediante un bucle sin interrupciones
en una compilación de pruebas. La CPU de arranque acabó el proceso vecino,
limpió el grupo y reutilizó la ranura con otra generación. Solo tras
autorizar el retorno del AP 3 recuperó los siete marcos. Una segunda
recogida conservó el total y se comprobaron el PID y el resultado del
nuevo proceso. BIOS y UEFI registraron `AP CUARENTENA CR3 OK`.

La prueba de páginas escribe y vuelve a leer tres marcos por cada banco
alto presente, rechaza reservas superpuestas y liberaciones duplicadas
y verifica el borrado. No examina cada byte de la RAM. Las pruebas
nativas de Windows reservan un intervalo dentro del propio proceso.
Verifican concurrencia con seis hilos y 7200 ciclos, una reserva parcial,
el hueco PCI y el rechazo de una dirección truncada a 32 bits.

| RAM de la VM BIOS x64 | Páginas libres al iniciar | Observación |
| --- | ---: | --- |
| 4096 MiB | 1 046 496 | RAM remapeada sobre el hueco PCI |
| 5120 MiB | 1 308 640 | Prueba de aislamiento con cuatro CPU |
| 7168 MiB | 1 832 928 | Extremo superior de la ventana |
| 8192 MiB | 1 832 928 | Recorte sin reutilizar direcciones bajas |

Las pruebas de 4096, 7168 y 8192 MiB se lanzaron directamente con QEMU
`pc`, `qemu64`, TCG y `nxk-test.img` en modo instantánea. Se comprobó
la salida 33 y las marcas `PAGINAS OK` y `BOOT PASS`. Los scripts de
ejecución ofrecen hasta 7168 MiB para x64 y mantienen el máximo de
4096 MiB de RAM virtual para x86. La memoria gestionada por el núcleo
x86 sigue limitada al primer GiB.

En BIOS y UEFI con 6144 MiB y ocho CPU se verificaron las aplicaciones
de IPC NX64 con sus raíces en el banco 4. La regresión independiente
`pruebas_dependencias.py` comprobó plazos, cancelación, retención,
ciclos y programas NEXTRY de 32 bits.

La matriz x64 superó BIOS con 32, 64, 128, 1024, 1152, 2560, 3072 y
5120 MiB y las autopruebas UEFI con 64 y 5120 MiB. Las pruebas incluyeron
GOP, consola sin COM1, rechazo de núcleo corrupto, casos sin NX y sin PIT,
pilas de emergencia, aplicaciones externas e IPC con cuatro CPU y 5120 MiB
en ambos firmwares.

La matriz x86 superó BIOS en modos clásico y PAE con 32, 64, 128 y
1024 MiB, UEFI IA32, pruebas de almacenamiento, el laboratorio SMP y
dos rondas de estabilidad en cada combinación de firmware y paginación.
Las imágenes x64 contienen 65 552 bytes de núcleo normal y 73 744 de
núcleo de prueba. La reserva de 192 KiB del enlazador se mantuvo intacta.

No se ha validado el arranque en hardware físico ni un fallo eléctrico
real de CPU. Los resultados de QEMU cubren el aislamiento de un AP
sin respuesta y su eventual devolución de marcos.
