# Propuesta v0.0.47: archivos NXFS extensos

Base de trabajo: `480c073` (rama local `kernel/memoria-turnos-v046`).
Rama de implementación: `kernel/nxfs-stream-v047`. Objetivo: leer archivos de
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

## Pruebas requeridas

1. Conservar las imágenes y las pruebas existentes de NXFS1 sin cambios.
2. Verificar NXFS2 con un archivo sintético mayor de 64 KiB, cuya tabla cruza
   un sector, y leer tramos al inicio, en el límite de tabla y cerca del EOF.
3. Corromper cabecera, tabla, relleno y sectores de datos; rechazar intervalos
   solapados, truncados y fuera del disco sin escribir el destino de CPL3.
4. Comprobar las lecturas diferidas, la cancelación, la revisión ATA y la
   recuperación después de un error.
5. Compilar y ejecutar la matriz x86 Legacy/PAE y la regresión x64.

## Límites de esta propuesta

Esta entrega no amplía NXE2, el máximo de código de usuario, el límite de RAM
privada, directorios, escritura NXFS, múltiples volúmenes ni la compatibilidad
con DOOM. Hace posible transportar y leer archivos grandes desde aplicaciones
de usuario; todavía falta memoria virtual para que una adaptación pueda cargar
mapas de datos más amplios. No se atribuye procedencia a código de otros
proyectos: el diseño usa el formato NXFS propio existente y FNV documentado.
