# Entrega v0.0.47: archivos NXFS extensos

Base de trabajo: `480c073` (rama local `kernel/memoria-turnos-v046`).
Rama de implementación: `kernel/nxfs-stream-v047`, basada en el commit local
`480c073`. Objetivo: leer archivos de
disco mayores de 4 KiB en tramos comprobables, sin reservar RAM proporcional
al tamaño del archivo y sin cambiar la ABI NXE ni el descriptor kernel de
lectura diferida.

## Especificación funcional

NXFS1 conserva exactamente su formato y su límite actual de 4096 bytes.
NXFS2 es una extensión del encabezado y de las ocho entradas de 40 bytes:

- La versión del encabezado vale 2. La cabecera mantiene su huella FNV1a.
- Cada entrada conserva nombre, longitud, LBA de datos y los cuatro bytes
  reservados en cero.
- En NXFS2, el campo de huella de entrada contiene la huella FNV1a de una
  tabla de huellas por sector. Cada entero es little-endian y corresponde a un
  sector de datos; el último se calcula solo sobre los bytes del archivo.
- La tabla sigue inmediatamente al tramo de sectores de datos. Los datos
  usan al menos un sector, incluso para un archivo vacío; una entrada vacía
  tiene una tabla vacía cuya huella es el valor inicial FNV1a.
- El relleno de la tabla hasta el siguiente límite de sector es cero. Datos y
  tablas ocupan intervalos contiguos, no se solapan y deben caber en el disco
  identificado por ATA LBA28. Los cálculos de tamaño y fin se validan sin
  desbordamiento.
- Las lecturas por tramos validan primero la tabla y después cada sector de
  datos que van a entregar. Un error o una lectura pendiente conserva intacto
  el destino de ese tramo. `volumen verificar` valida la tabla y todos los
  sectores del archivo.
- El descriptor de lectura kernel y la ABI NXE se conservan. Los lectores
  reconocen NXFS2 mediante la entrada ya montada, comprobando que LBA,
  longitud y huella coincidan con el descriptor recibido.
- Las operaciones sincronicas de rango mantienen una ventana de staging de
  hasta 4096 bytes. `mostrar_archivo` procesa un archivo completo en tramos;
  `nxk_volumen_visitar` puede invocar al visitante una vez por tramo en NXFS2.
  El visitante debe aceptar tramos consecutivos, no ceder y no llamar al
  controlador de volumen. Los archivos NXFS1 siguen generando una sola visita.

El generador mantiene NXFS1 para imágenes pequeñas y crea NXFS2 cuando se
solicita explícitamente o cuando algún archivo supera 4096 bytes. Las imágenes
crecen para contener todos los intervalos, con un mínimo de 1 MiB como antes.
El controlador sigue siendo de solo lectura para NXFS. FNV1a detecta daños
accidentales; no autentica datos ni protege frente a modificaciones hostiles.

## Pruebas realizadas

| Comprobación | Resultado |
| --- | --- |
| `lenguaje/pruebas_volumen_secuencial.py` | NXFS1: regresión de montaje, 4 KiB, lecturas diferidas, errores ATA y cambios de revisión superada. |
| `lenguaje/pruebas_volumen_extenso.py` | NXFS2: 70.000 bytes; índice de 548 bytes en dos sectores; ventanas de 4 KiB; cruce entre los índices de sector 127 y 128; lectura cerca del EOF; archivo vacío. |
| Casos negativos host | Rechaza cabecera alterada, entrada solapada, disco truncado, relleno de tabla no nulo, suma de tabla y datos incorrectos; inyecta errores ATA en tabla/datos y conserva intactos los destinos síncrono y diferido. |
| `test.ps1 -Architecture x86 -MemoryMiB 64 -X86Paging Both` | Compilación completa y arranque BIOS en modo clásico y PAE con los chequeos del kernel. |
| `lenguaje/pruebas_usuario_volumen.py` | Diez casos previos de NEXTRY más NXFS2 de 10.000 bytes leído por una app CPL3 gestionada en QEMU con 32 MiB. |
| `test.ps1 -Architecture x64 -MemoryMiB 64` | Compilación y arranque BIOS long mode superados. |
| `py_compile` y `git diff --check` | Sin errores de sintaxis ni espacios problemáticos. |

La ruta QEMU usa una aplicación como proceso porque la demo directa
`usuario nextry` conserva un límite de 100 ticks. En una ejecución exploratoria
esa demo se detuvo cerca de 46 KiB; no se amplió el límite temporal. Los procesos CPL3
pueden reanudar varias veces `proceso ejecutar 1024` si el presupuesto de
planificación termina antes de que acabe una lectura larga.

Las pruebas no se han ejecutado en VirtualBox para NXFS2 ni en el portátil
físico. Tampoco incluyen fuzzing sistemático ni fallos ATA NXFS2 inyectados
durante cada fase.

## Límites de esta entrega

Esta entrega no amplía NXE2, el máximo de código de usuario, el límite de RAM
privada, directorios, escritura NXFS, múltiples volúmenes ni la compatibilidad
con DOOM. Hace posible transportar y leer archivos grandes desde aplicaciones
de usuario ejecutadas como procesos; todavía falta memoria virtual para que
una adaptación pueda cargar mapas de datos más amplios. El generador limita
las imágenes a 128 MiB. FNV1a detecta corrupción accidental, no autentica
contenido. El cambio conserva NXFS1 y no importa código de otros kernels.
