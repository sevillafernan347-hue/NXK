# NXK 0.0.66 · Recuperación selectiva en x86

Base 5019d50f0c149232d7ebaaf1ac85784b870eb6c6. Rama kernel/estabilidad-v066.
Implementación interna en el puente C de NXPD1.
Añadir catálogo y recuperación de un archivo bajo nombre libre en RAM desde
la generación actual o anterior. Mantener la carga completa, el formato en
disco, la ABI de usuario y el criterio de confirmación. No escribir sectores.

Archivos de almacenamiento en kernel/main.c, kernel/persistencia.c, lib/persistencia.h,
pruebas/persistencia_confirmacion.c, lenguaje/pruebas_persistencia.py,
lenguaje/pruebas_estabilidad.py, lib/version.h y documentación de entrega.

Ampliación por fallo observado en autoprueba BIOS x86 clásica de 64 MiB
(MUTEX FAIL 11). Añadir despacho acotado por activaciones en el planificador
cooperativo x86. Conservar el presupuesto temporal actual y sus comprobaciones.
Archivos adicionales en lib/tareas.h, kernel/planificador.c, kernel/tareas.c,
kernel/mutex.c y kernel/semaforos.c. Sin cambios de ABI de usuario.

## Ejemplo con una imagen NXPD1 nueva

Usa un [disco virtual de prueba](ENTREGA-PERSISTENCIA.md). Los dos
guardados del ejemplo reemplazan generaciones en ese disco.

```text
escribir nota primera
persistencia guardar
escribir nota segunda
persistencia guardar
escribir nota borrador
persistencia listar
persistencia listar anterior
persistencia recuperar anterior nota copia
leer copia
leer nota
```

El resultado esperado es `primera` en copia y `borrador` en nota. La
generación actual en disco conserva `segunda`. Para recuperarla en otro
archivo usa `persistencia recuperar actual nota reciente`.

El catálogo entrega hasta ocho nombres y longitudes por generación. Se
leen y validan los dos bancos antes de publicar resultados. Si solo hay
una copia válida se considera actual. La orden no busca un archivo ausente
en otra generación. Un error ATA o una confirmación pendiente bloquean
la operación. Se reutiliza el búfer de exportación de RAMFS y su importación
validada. Una colisión de nombre o la falta de espacio conservan la RAM.
Los nombres admiten entre uno y 23 caracteres ASCII de a a z, dígitos,
punto, guion y guion bajo. El límite por archivo es 256 bytes.

## Avanzar el planificador

```text
tareas preparar
tareas turno
tareas listar
tareas ejecutar
tareas limpiar
```

Tras el primer turno solo una tarea debe registrar una activación. El
presupuesto acepta de 1 a 1024 activaciones. Si ninguna tarea está lista
devuelve el control sin esperar la próxima interrupción. Los plazos de
mensajes y sincronización siguen el reloj. El límite sigue siendo cooperativo
y no interrumpe una tarea que nunca cede. Es una función interna de una CPU.

La prueba de abandono de mutex usaba un pulso como si garantizara que ambas
tareas ya habían corrido. Una interrupción entre activaciones podía agotar
ese presupuesto. Las pruebas de bloqueo ahora despachan hasta ocho turnos
antes de consultar el estado. Se mantienen comprobaciones de vencimiento
por reloj, rechazo sin interrupciones, espera, cancelación y orden circular.

## Verificación

- La primera ejecución de BIOS x86 clásica de 64 MiB paró en MUTEX FAIL 11.
  La prueba identificaba el escenario de abandono, sin distinguir qué
  aserción había fallado. Se eliminó la dependencia de un pulso para preparar
  el estado de espera. Pasaron las ocho combinaciones de 32, 64, 128 y 1024 MiB
  con paginación clásica y PAE/NX, y cinco arranques adicionales de 64 MiB
  en modo clásico con la misma imagen de autoprueba.
- `lenguaje/pruebas_planificador.py` verificó cancelación, reuso de recursos,
  métricas, mensajes, referencias, plazos, mutex y semáforos en QEMU.
- `lenguaje/pruebas_persistencia_host.py` con UBSan verificó nombres,
  contenidos de 0 y 256 bytes, colisiones tras huecos, RAM llena, fallo de
  importación y exportación, último sector ilegible y confirmación incierta.
  También pasaron los 5128 cortes del primer guardado, 10266 de reparación
  y 48 fallos de datos del modelo de almacenamiento.
- En QEMU, blkdebug inyectó errores de lectura en el sector 18 y escritura
  en el sector 11 de discos virtuales descartables. Se comprobaron resultados
  de error, conservación de RAM e imagen, y rescate tras otro arranque.
- Regresión x64 con BIOS, UEFI, rechazo de imágenes dañadas y salida GOP.
  Las operaciones nuevas están compiladas únicamente en x86 de 32 bits.
- `lenguaje/pruebas_persistencia.py` completó 90 arranques QEMU con 66
  comprobaciones registradas, incluidos catálogos, rescate de binarios,
  destinos ocupados, disco intacto y fallos de E/S.
- Autopruebas UEFI IA32, consola de 64 y 1024 MiB y laboratorio SMP con
  hasta ocho CPU. El kernel normal sigue arrancando con una CPU.
- `test.ps1 -Architecture x86 -MemoryMatrix -Uefi -RondasEstabilidad 6`
  terminó correctamente tras el ajuste. En BIOS y UEFI IA32 con ambos
  modos de paginación se comprobaron dos turnos individuales, recuperación
  selectiva y seis rondas por configuración sin cambios en los contadores
  de memoria respecto a la referencia tras el calentamiento.

Código original sobre las interfaces locales de NXPD1 y el planificador,
sin nuevas dependencias. Se usó el puente C existente y se mantuvo el
cambio de contexto NEXTRY ASM. Las pruebas se ejecutaron en el anfitrión
y en QEMU. Quedan las series prolongadas, los cortes eléctricos físicos y
la validación en una laptop real.
