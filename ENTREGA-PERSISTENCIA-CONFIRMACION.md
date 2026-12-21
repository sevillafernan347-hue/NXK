# Confirmación de instantáneas NXPD1

Base `8d857f6`, rama `kernel/persistencia-confirmacion-v053`.

## Alcance

Distinguir la falla antes de publicar una cabecera del resultado incierto tras
intentar publicarla. Ante incertidumbre, una operación de recuperación vuelve
a validar el disco, pide una barrera ATA completa y verifica qué generación se
puede recuperar. Mientras se resuelve, el guardado y la carga de instantáneas
quedan bloqueados en la sesión. La recuperación consulta el disco y no importa
ni exporta archivos RAM.

Se mantiene el formato NXPD1, la protección de la unidad de arranque y la
validación de ambos bancos. NXFS sigue usando su contrato de lectura.
Archivos previstos: `kernel/persistencia.c`, su cabecera, consola, pruebas
host y pruebas de regresión x86.

## Comportamiento de 0.0.53

`persistencia guardar` devuelve error de E/S convencional cuando falla
antes de intentar publicar la cabecera. Desde ese intento, un error de
escritura, sincronización o verificación conserva el estado pendiente.
`persistencia guardar` y `persistencia cargar` evitan nuevas operaciones
de disco hasta que se resuelva.

`persistencia resolver` lee ambos bancos, reconoce únicamente la versión
previa o la que se intentaba guardar, solicita FLUSH y vuelve a leerlos.
Compara banco, generación y huella de los datos con el intento original.
Confirma el guardado nuevo o informa que se conserva el estado anterior.
Un nuevo error de E/S o un catálogo que no coincide deja pendiente la
confirmación. El comando no escribe sectores ni reemplaza archivos en RAM.
Puede terminar de hacer persistente una cabecera todavía en caché al
ejecutar la barrera ATA.

El registro del intento es volátil. Tras reiniciar NXK, la lectura aplica
la selección habitual de bancos. Si el primer guardado se interrumpe,
la [marca inicial](ENTREGA-PERSISTENCIA.md) permite reintentar en estados
reconocibles. Se mantiene el rechazo de medios ambiguos. El mecanismo depende de que ATA respete FLUSH y usa FNV para
detectar daños accidentales. La prueba no simula las garantías de todo
disco físico. El formato NXFS escribible sigue pendiente.

## Pruebas ejecutadas

- `test.ps1 -Architecture x86 -MemoryMatrix` pasó ocho arranques BIOS en QEMU
  con paginación clásica y PAE, a 32, 64, 128 y 1024 MiB. Incluye la prueba
  host de NXPD1 con UBSan, fallos antes y después de publicar, pérdida o
  persistencia de caché, relectura fallida y contenido inesperado.
- `lenguaje/pruebas_persistencia.py` pasó en QEMU con 32 MiB, sobre imágenes
  desechables. Verificó reinicios, cortes de sectores, cabeceras incompletas,
  rechazo de formato, archivos binarios y disco de arranque intacto.
- `test.ps1 -Architecture x64 -MemoryMiB 64` compiló y arrancó la imagen.
  La nueva operación de consola y persistencia se compilan solo en x86.
